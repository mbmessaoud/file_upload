#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

COOKIES="/tmp/file_upload_test_cookies.txt"
LOG="/tmp/file_upload_rest.log"

# Start FastAPI app (uvicorn if available, else python script)
if command -v uvicorn >/dev/null 2>&1; then
  uvicorn rest-api.auth:app --host 127.0.0.1 --port 8000 &>"$LOG" &
else
  python rest-api.auth.py --host 127.0.0.1 --port 8000 &>"$LOG" &/auth.py &>"$LOG" &
fi
API_PID=$!

cleanup() {
  kill "$API_PID" 2>/dev/null || true
  rm -f "$COOKIES"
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

# Login (uses default test user if present in python/auth.py)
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

# Done
echo "Tests finished. See $LOG for server output."
exit 0
