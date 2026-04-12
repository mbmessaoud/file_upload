#include <microhttpd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <curl/curl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <syslog.h>
#include <signal.h>

/* Global flag for graceful shutdown */
static volatile sig_atomic_t keep_running = 1;

static void sig_handler(int sig) {
    (void)sig;
    keep_running = 0;
}

/* Callback to discard response data */
static size_t discard_response_callback(void *ptr, size_t size, size_t nmemb, void *userdata) {
    (void)ptr; (void)userdata;
    return size * nmemb;
}

// Query backend REST API to validate authentication cookie header (status code only)
int check_auth_with_api(const char* cookie_header) {
    CURL* curl;
    CURLcode res;
    int authenticated = 0;

    curl = curl_easy_init(); // Initialize CURL
    if (!curl) { 
        syslog(LOG_ERR, "Failed to init CURL");
        return 0;
    }
    // Set CURL options
    curl_easy_setopt(curl, CURLOPT_URL, "http://127.0.0.1:8000/api/is_authenticated");
    curl_easy_setopt(curl, CURLOPT_COOKIE, cookie_header);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);
    /* Discard body to prevent it from printing to stdout, but use GET for compatibility */
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, discard_response_callback);
    /* Required for thread-safety in multi-threaded environments */
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    res = curl_easy_perform(curl);

    if (res != CURLE_OK) {
        syslog(LOG_ERR, "CURL Error: %s", curl_easy_strerror(res));
        curl_easy_cleanup(curl);
        return 0;
    }

    long response_code = 0; // Variable to store the HTTP response code
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);

    syslog(LOG_INFO, "API Response Code: %ld", response_code); // Print the response code for debugging

    /* treat 200 as authenticated (adjust logic if API uses different codes) */
    authenticated = (response_code == 200);

    curl_easy_cleanup(curl);
    return authenticated;
}

// connection-specific state used during a request
struct connection_info_struct {
    int auth;
    struct MHD_PostProcessor *post_processor;
    FILE *fp; /* temp file to stream upload into */
};

/* post-processor iterator: write received parts straight to file */
static enum MHD_Result
post_iterator(void *coninfo_cls,
              enum MHD_ValueKind kind,
              const char *key,
              const char *filename,
              const char *content_type,
              const char *transfer_encoding,
              const char *data, uint64_t off, size_t size)
{
    // Access the connection info struct
    struct connection_info_struct *ci = coninfo_cls;
    (void)kind; (void)key; (void)filename; (void)content_type; (void)transfer_encoding; (void)off;

    // Check if the temporary file pointer is valid
    if (!ci->fp)
        return MHD_NO;

    if (data && size > 0) { // Write data to the temporary file
        if (fwrite(data, 1, size, ci->fp) != size)
            return MHD_NO;
    }

    return MHD_YES;
}

/* Helper to log headers for debugging */
static enum MHD_Result
print_headers(void *cls, enum MHD_ValueKind kind, const char *key, const char *value)
{
    (void)cls; (void)kind;
    syslog(LOG_INFO, "Header: %s: %s", key, value ? value : "");
    return MHD_YES;
}

/* Cleanup callback: called when a request is fully finished or interrupted */
static void
request_completed(void *cls, struct MHD_Connection *connection,
                  void **con_cls, enum MHD_RequestTerminationCode toe)
{
    struct connection_info_struct *ci = *con_cls;
    (void)cls; (void)connection; (void)toe;

    if (!ci) return;

    if (ci->post_processor) MHD_destroy_post_processor(ci->post_processor);
    if (ci->fp) fclose(ci->fp);
    free(ci);
    *con_cls = NULL;
}

// HTTP request handler for libmicrohttpd
static enum MHD_Result request_handler(void *cls,
                           struct MHD_Connection *connection,
                           const char *url,
                           const char *method,
                           const char *version,
                           const char *upload_data,
                           size_t *upload_data_size,
                           void **con_cls) {
    // Avoid unused parameter warnings
    (void)cls; (void)url; (void)version;

    struct connection_info_struct *ci = *con_cls;

    if (ci == NULL) {
        /* first call for this connection; allocate state and check auth */
        ci = calloc(1, sizeof(*ci)); // Allocate memory for connection info
        if (!ci)
            return MHD_NO;
        ci->post_processor = NULL;
        ci->fp = NULL;

        /* Log all headers for debugging */
        MHD_get_connection_values(connection, MHD_HEADER_KIND, print_headers, NULL);

        const char *cookie = MHD_lookup_connection_value(connection, MHD_HEADER_KIND, "Cookie");
        syslog(LOG_INFO, "Cookie header: %s", cookie ? cookie : "(none)"); // Log the Cookie header for debugging
        ci->auth = cookie ? check_auth_with_api(cookie) : 0;

        /* if authenticated and this is a POST, create a post-processor and open a temp file */
        if (ci->auth && method && strcmp(method, "POST") == 0) { // Handle POST requests for authenticated users
            ci->post_processor = MHD_create_post_processor(connection, getpagesize(), post_iterator, ci);
            ci->fp = tmpfile();
            if (!ci->post_processor || !ci->fp) {
                if (ci->post_processor) MHD_destroy_post_processor(ci->post_processor);
                if (ci->fp) fclose(ci->fp);
                free(ci);
                return MHD_NO;
            }
        }

        *con_cls = ci;
        /* don't return yet; fall through so any upload_data sent with first call gets processed */
    }

    /* if there is upload data, feed it to the post-processor only when present */
    if (*upload_data_size > 0) { // Process upload data if available
        if (ci->post_processor) {
            if (MHD_post_process(ci->post_processor, upload_data, *upload_data_size) != MHD_YES)
                return MHD_NO;
        }
        /* consume chunk regardless of auth; we don't buffer unauthenticated data */
        *upload_data_size = 0;
        return MHD_YES;
    }

    /* request is finished, send response */
    struct MHD_Response *response;
    enum MHD_Result ret;

    if (ci->auth) {
        /* If an upload was streamed to a temp file, report its size */
        if (ci->fp) {
            fflush(ci->fp);
            long sz = 0; // Get the size of the uploaded file
            if (fseek(ci->fp, 0, SEEK_END) == 0)
                sz = ftell(ci->fp);
            syslog(LOG_INFO, "Saved upload to temp file (%ld bytes)", sz);
            /* here you could move the temp file to a permanent location or process it */
        }
        const char *page = "<html><body><h1>Authenticated (libmicrohttpd)</h1></body></html>";
        response = MHD_create_response_from_buffer(strlen(page), (void*)page, MHD_RESPMEM_PERSISTENT);
        ret = MHD_queue_response(connection, MHD_HTTP_OK, response);
    } else {
        const char *page = "<html><body><h1>403 Forbidden</h1></body></html>"; // 403 Forbidden response
        response = MHD_create_response_from_buffer(strlen(page), (void*)page, MHD_RESPMEM_PERSISTENT);
        ret = MHD_queue_response(connection, MHD_HTTP_FORBIDDEN, response);
    }

    MHD_destroy_response(response);

    /* clean up connection state */
    if (ci->post_processor) // Clean up resources
        MHD_destroy_post_processor(ci->post_processor);
    if (ci->fp)
        fclose(ci->fp);
    free(ci);
    *con_cls = NULL;

    return ret;
}

int main(int argc, char **argv) {
    struct MHD_Daemon *daemon;
    const char *socket_path = "/tmp/upload_manager.sock";
    int listen_fd = -1;

    /* Setup signal handling for graceful exit */
    struct sigaction sa;
    sa.sa_handler = sig_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    openlog("upload_manager", LOG_PID, LOG_USER);
    /* Global init is required once per process */
    if (curl_global_init(CURL_GLOBAL_ALL) != CURLE_OK) {
        syslog(LOG_ERR, "Failed to initialize libcurl");
        return 1;
    }

    for (int i = 1; i < argc; ++i) {
        if ((strcmp(argv[i], "--socket") == 0 || strcmp(argv[i], "-s") == 0) && i + 1 < argc) {
            socket_path = argv[++i];
        }
    }


    struct sockaddr_un addr;
    listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        syslog(LOG_ERR, "socket: %m");
        return 1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, socket_path, sizeof(addr.sun_path) - 1);

    unlink(socket_path);
    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        syslog(LOG_ERR, "bind: %m");
        close(listen_fd);
        return 1;
    }
    if (listen(listen_fd, 1) != 0) {
        syslog(LOG_ERR, "listen: %m");
        close(listen_fd);
        return 1;
    }

    daemon = MHD_start_daemon(MHD_USE_EPOLL_INTERNALLY, 0, NULL, NULL,
                              request_handler, NULL,
                              MHD_OPTION_LISTEN_SOCKET, listen_fd,
                              MHD_OPTION_NOTIFY_COMPLETED, request_completed, NULL,
                              MHD_OPTION_END);

    if (NULL == daemon) {
        syslog(LOG_ERR, "Failed to start HTTP daemon");
        close(listen_fd);
        return 1;
    }

    syslog(LOG_INFO, "Listening on unix socket %s", socket_path);

    while (keep_running) {
        pause(); // Wait for any signal to be caught
    }

    syslog(LOG_INFO, "Shutting down...");
    MHD_stop_daemon(daemon);
    close(listen_fd);
    curl_global_cleanup();
    unlink(socket_path);

    return 0;
}
