#include <microhttpd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <curl/curl.h>


// Query backend REST API to validate authentication cookie header (status code only)
int check_auth_with_api(const char* cookie_header) {
    CURL* curl;
    CURLcode res;
    int authenticated = 0;

    curl = curl_easy_init();
    if (!curl) {
        fprintf(stderr, "Failed to init CURL\n");
        return 0;
    }

    curl_easy_setopt(curl, CURLOPT_URL, "http://127.0.0.1:8000/api/is_authenticated");
    curl_easy_setopt(curl, CURLOPT_COOKIE, cookie_header);
    /* we don't care about the body; ask curl not to download it */
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);

    res = curl_easy_perform(curl);

    if (res != CURLE_OK) {
        fprintf(stderr, "CURL Error: %s\n", curl_easy_strerror(res));
        curl_easy_cleanup(curl);
        return 0;
    }

    long response_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);

    fprintf(stderr, "API Response Code: %ld\n", response_code);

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
    struct connection_info_struct *ci = coninfo_cls;
    (void)kind; (void)key; (void)filename; (void)content_type; (void)transfer_encoding; (void)off;

    if (!ci->fp)
        return MHD_NO;

    if (data && size > 0) {
        if (fwrite(data, 1, size, ci->fp) != size)
            return MHD_NO;
    }

    return MHD_YES;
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
    (void)cls; (void)url; (void)version;

    struct connection_info_struct *ci = *con_cls;

    if (ci == NULL) {
        /* first call for this connection; allocate state and check auth */
        ci = calloc(1, sizeof(*ci));
        if (!ci)
            return MHD_NO;
        ci->post_processor = NULL;
        ci->fp = NULL;

        const char *cookie = MHD_lookup_connection_value(connection, MHD_HEADER_KIND, "Cookie");
        ci->auth = cookie ? check_auth_with_api(cookie) : 0;

        /* if authenticated and this is a POST, create a post-processor and open a temp file */
        if (ci->auth && method && strcmp(method, "POST") == 0) {
            ci->post_processor = MHD_create_post_processor(connection, 16 * 1024, post_iterator, ci);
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
    if (*upload_data_size > 0) {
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
        /* if an upload was streamed to a temp file, report its size */
        if (ci->fp) {
            fflush(ci->fp);
            long sz = 0;
            if (fseek(ci->fp, 0, SEEK_END) == 0)
                sz = ftell(ci->fp);
            fprintf(stderr, "Saved upload to temp file (%ld bytes)\n", sz);
            /* here you could move the temp file to a permanent location or process it */
        }
        const char *page = "<html><body><h1>Authenticated (libmicrohttpd)</h1></body></html>";
        response = MHD_create_response_from_buffer(strlen(page), (void*)page, MHD_RESPMEM_PERSISTENT);
        ret = MHD_queue_response(connection, MHD_HTTP_OK, response);
    } else {
        const char *page = "<html><body><h1>403 Forbidden</h1></body></html>";
        response = MHD_create_response_from_buffer(strlen(page), (void*)page, MHD_RESPMEM_PERSISTENT);
        ret = MHD_queue_response(connection, MHD_HTTP_FORBIDDEN, response);
    }

    MHD_destroy_response(response);

    /* clean up connection state */
    if (ci->post_processor)
        MHD_destroy_post_processor(ci->post_processor);
    if (ci->fp)
        fclose(ci->fp);
    free(ci);
    *con_cls = NULL;

    return ret;
}

int main(void) {
    struct MHD_Daemon *daemon;

    daemon = MHD_start_daemon(MHD_USE_SELECT_INTERNALLY, 8888, NULL, NULL,
                              &request_handler, NULL, MHD_OPTION_END);
    if (NULL == daemon) {
        fprintf(stderr, "Failed to start HTTP daemon\n");
        return 1;
    }

    fprintf(stderr, "Listening on port 8888\n");
    getchar(); // wait for user to press enter

    MHD_stop_daemon(daemon);
    return 0;
}
