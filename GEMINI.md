# AI Project Context: File Upload System

## 1. Project Overview
A secure file upload pipeline utilizing Lighttpd as a proxy, a C-based upload manager for performance, and a FastAPI service for session-based authentication.

## 2. Technical Stack
- **Frontend/Proxy:** Lighttpd (Configured via `lighttpd_conf/`)
- **Auth Backend:** Python/FastAPI (`rest-api/auth.py`)
- **Upload Manager:** C/libmicrohttpd (`src/upload_manager.c`)
- **Inter-process Communication:** Unix Domain Sockets (`/tmp/upload_manager.sock`)
- **Build System:** Meson/Ninja

## 3. Implementation Details
- The C helper uses `libcurl` to verify `session_id` cookies against the FastAPI `/api/is_authenticated` endpoint.
- Signal handling in C is implemented using `sig_atomic_t` and `pause()` for graceful, low-CPU shutdowns.

## 4. Current Roadmap
- [ ] Transition from `tmpfile()` to a permanent storage directory in `src/upload_manager.c`.
- [ ] Integrate SQLite/SQLAlchemy into `rest-api/auth.py` for persistent session storage.
- [ ] Enforce a 100MB file size limit in `src/upload_manager.c` to prevent resource exhaustion.
- [ ] Standardize session cookie handling using a global `SESSION_COOKIE_NAME` constant in the FastAPI backend.
- [ ] Implement MIME type validation in the C helper to restrict uploads to safe file formats.
- [ ] Enhance observability by adding structured logging for authentication failures in the C manager.

## 5. Build & Test Commands
- Build: `meson compile -C builddir`
- Test: `./tests/run_tests.sh`