#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
echo "Running tests from $ROOT"
COOKIES="/tmp/file_upload_test_cookies.txt"
LOG="/tmp/file_upload_rest.log" # Keep this log
LOG_SOCAT="/tmp/file_upload_socat.log" # Keep this log

# Path to upload_manager binary (provided by Meson test target)
UPLOAD_BIN="${1:-$ROOT/upload_manager}"

# Check for binary in common build locations if not found at default
if [ ! -x "$UPLOAD_BIN" ]; then
  if [ -x "$ROOT/builddir/src/upload_manager" ]; then
    UPLOAD_BIN="$ROOT/builddir/src/upload_manager"
  elif [ -x "$ROOT/src/builddir/src/upload_manager" ]; then
    UPLOAD_BIN="$ROOT/src/builddir/src/upload_manager"
  elif [ -x "$ROOT/src/builddir/upload_manager" ]; then
    UPLOAD_BIN="$ROOT/src/builddir/upload_manager"
  elif [ -x "$ROOT/src/upload_manager" ]; then
    UPLOAD_BIN="$ROOT/src/upload_manager"
  fi
fi

if [ ! -x "$UPLOAD_BIN" ]; then
  echo "Error: upload_manager binary not found. Please build it first." >&2
  echo "Tried: $ROOT/upload_manager and builddir variants." >&2
  exit 1
fi

# Start FastAPI app (uvicorn if available)
if command -v uvicorn >/dev/null 2>&1; then
  # rest-api is not a valid python module name, so use --app-dir
  uvicorn auth:app --app-dir rest-api --host 127.0.0.1 --port 8000 &>"$LOG" &
else
  echo "uvicorn not found; cannot start FastAPI server using unix socket" >&2
  exit 1
fi
API_PID=$!

cleanup() {
  kill "$API_PID" 2>/dev/null || true
  kill "${UPLOAD_PID:-}" 2>/dev/null || true
  kill "${LIGHTTPD_PID:-}" 2>/dev/null || true
  kill "${SOCAT_PID:-}" 2>/dev/null || true
  rm -f "$COOKIES" "/tmp/upload_manager.sock" "/tmp/upload_manager_real.sock" "$ROOT/lighttpd_conf/lighttpd_test_$$.conf"
}
trap cleanup EXIT

# wait for API to be ready
for i in {1..20}; do
  if curl -s --max-time 1 http://127.0.0.1:8000/api/status >/dev/null; then
    break
  fi
  sleep 0.5
done

echo "API should be ready (log: $LOG). Running tests..."

# Login (uses default test user if present in rest-api/auth.py)
echo "-> Logging in (saving cookies to $COOKIES)"
curl -s -X POST http://127.0.0.1:8000/api/login \
  -H "Content-Type: application/json" \
  -d '{"username":"user1","password":"password123"}' \
  -c "$COOKIES" -o /tmp/login_resp.json

echo "Login response:"; cat /tmp/login_resp.json; echo

# Check authentication with cookie
echo "-> Checking authentication using cookie"
curl -s http://127.0.0.1:8000/api/is_authenticated -b "$COOKIES" -o /tmp/auth_resp.json

echo "is_authenticated response:"; cat /tmp/auth_resp.json; echo

# Start upload helper and test file upload
REAL_SOCK="/tmp/upload_manager_real.sock"
UPLOAD_SOCK="/tmp/upload_manager.sock" # Lighttpd connects here, socat listens here

echo "-> Starting upload_manager (unix socket: $REAL_SOCK)"
"$UPLOAD_BIN" --socket "$REAL_SOCK" &>/dev/null &
UPLOAD_PID=$!

# Wait for actual upload_manager socket to be created
for i in {1..20}; do
  if [ -S "$REAL_SOCK" ]; then
    break
  fi
  sleep 0.1
done

echo "-> Starting socat proxy ($UPLOAD_SOCK -> $REAL_SOCK)"
rm -f "$UPLOAD_SOCK"
socat -v -v UNIX-LISTEN:"$UPLOAD_SOCK",fork,mode=777 UNIX-CONNECT:"$REAL_SOCK" &>"$LOG_SOCAT" &
SOCAT_PID=$!

# Wait for proxy socket
for i in {1..20}; do
  if [ -S "$UPLOAD_SOCK" ]; then
    break
  fi
  sleep 0.1
done

echo "-> Starting lighttpd (port 8090)"
LIGHTTPD_TEST_CONF="$ROOT/lighttpd_conf/lighttpd.conf"

# Create a temporary config to override errorlog for non-root execution
# Place temp config in the same dir to support relative includes
TEMP_CONF="$ROOT/lighttpd_conf/lighttpd_test_$$.conf"

# Copy config but disable errorlog/accesslog so we can override them without duplicates
sed -e 's/^[[:space:]]*server\.errorlog[[:space:]]*=/ # &/' \
    -e 's/^[[:space:]]*accesslog\.filename[[:space:]]*=/ # &/' \
    -e 's/^[[:space:]]*server\.port[[:space:]]*=/ # &/' \
    "$LIGHTTPD_TEST_CONF" > "$TEMP_CONF"

echo "server.errorlog = \"/tmp/lighttpd_error.log\"" >> "$TEMP_CONF"
echo "accesslog.filename = \"/tmp/lighttpd_access.log\"" >> "$TEMP_CONF"
echo "server.port = 8090" >> "$TEMP_CONF"

lighttpd -f "$TEMP_CONF" -D &
LIGHTTPD_PID=$!

# Wait for Lighttpd to accept connections on port 8090
for i in {1..20}; do
  if curl -s --max-time 1 http://127.0.0.1:8090/ >/dev/null 2>&1; then
    break
  fi
  sleep 0.5
done

# Login (uses default test user if present in rest-api/auth.py)
echo "-> Logging in (saving cookies to $COOKIES)"
curl -s -X POST http://127.0.0.1:8000/api/login \
  -H "Content-Type: application/json" \
  -d '{"username":"user1","password":"password123"}' \
  -c "$COOKIES" -o /tmp/login_resp.json

echo "Login response:"; cat /tmp/login_resp.json; echo

# Check authentication with cookie
echo "-> Checking authentication using cookie"
curl -s http://127.0.0.1:8000/api/is_authenticated -b "$COOKIES" -o /tmp/auth_resp.json

echo "is_authenticated response:"; cat /tmp/auth_resp.json; echo

echo "-> Uploading a test file via Lighttpd"
UPLOAD_FILE="/tmp/file_upload_test.txt"
echo "hello world" > "$UPLOAD_FILE"

curl -v -s -X POST http://127.0.0.1:8090/upload -b "$COOKIES" -F "file=@$UPLOAD_FILE" -o /tmp/upload_resp.html

echo "Upload response:"; cat /tmp/upload_resp.html; echo

echo "Tests finished. See $LOG for server output, and $LOG_SOCAT for proxy output."
exit 0
