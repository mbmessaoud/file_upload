# FastAPI Authentication Service

A lightweight REST API for user authentication using FastAPI with cookie-based session management.

## Overview

This API provides secure authentication endpoints for managing user login, logout, and session verification using httponly cookies.

## Features

- **FastAPI** - High-performance async Python web framework
- **Cookie-based Authentication** - Secure session management with httponly cookies
- **Automatic Session Management** - In-memory session storage
- **Health Check Endpoint** - API status monitoring

## Installation

### Prerequisites

- Python 3.7+
- pip

### Install Dependencies

```bash
pip install fastapi uvicorn
```

## Running the API

Start the server:

```bash
python python/auth.py
```

The API will be available at: **http://127.0.0.1:8000**

## API Endpoints
# File Upload Project (FastAPI + C helper)

This repository contains a FastAPI authentication service plus a C-based upload helper and example lighttpd configurations.

Project layout (concise):

```
README.md
lighttpd_conf/
	lighttpd.conf
	conf.d/
		00-security
		10-modules.conf
		20-debug.conf
		30-upload.conf
		50-fast-api.conf
python/
	auth.py
src/
	meson.build
	upload_manager.c
build/ (build artifacts)
builddir/ (meson builddir)
```

See `rest-api/README.md` for the full Python / FastAPI details and API examples.

Build the C upload helper (Debian/Ubuntu example dependencies):

```bash
sudo apt install build-essential meson ninja-build libmicrohttpd-dev libcurl4-openssl-dev
# Configure and build with Meson/Ninja (produces an `upload_manager` executable):
meson setup builddir
meson compile -C builddir
# To install the binary and config files system-wide (may write to /usr/local and /etc):
sudo meson install -C builddir

# or a quick manual compile (produces `upload_manager`):
gcc -o upload_manager src/upload_manager.c -lcurl -lmicrohttpd
```

Check `lighttpd_conf/` to adapt configs for your environment.

Notes
-----
- The C helper calls `http://127.0.0.1:8000/api/is_authenticated` to validate session cookies; ensure the FastAPI service is reachable.

## Quick Smoke Test

A simple test script is provided at `tests/run_tests.sh` to exercise the REST API once the server is running. It:

- Starts the FastAPI server (uses `uvicorn` if available, otherwise runs `python python/auth.py`)
- Waits for `/api/status` to become available
- Logs in as the default test user (`user1/password123`) and saves cookies
- Calls `/api/is_authenticated` using the saved cookie to verify authentication works

License: MIT
