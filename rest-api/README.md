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

Start the server (development):

```bash
python python/auth.py
```

or with uvicorn:

```bash
uvicorn python.auth:app --host 127.0.0.1 --port 8000
```

The API will be available at: **http://127.0.0.1:8000**

## API Endpoints

### 1. Login - `POST /api/login`

Authenticate user credentials and receive a session cookie.

**Request Example:**
```bash
curl -X POST http://127.0.0.1:8000/api/login \
  -H "Content-Type: application/json" \
  -d '{"username":"user1","password":"password123"}' \
  -c cookies.txt
```

**Response (Success - 200):**
```json
{
  "authenticated": true,
  "session_id": "session_user1_0",
  "message": "User user1 logged in successfully"
}
```

### 2. Check Authentication - `GET /api/is_authenticated`

Verify if a request is authenticated using the `session_id` cookie.

Using Cookie:
```bash
curl http://127.0.0.1:8000/api/is_authenticated -b cookies.txt
```

**Response (Authenticated - 200):**
```json
{
  "authenticated": true,
  "user": "user1"
}
```

### 3. Logout - `POST /api/logout`

Destroy the session and clear the authentication cookie:

```bash
curl -X POST http://127.0.0.1:8000/api/logout -b cookies.txt
```

### 4. Health Check - `GET /api/status`

```bash
curl http://127.0.0.1:8000/api/status
```

## Usage Tutorial

1. Login and save cookies:

```bash
curl -X POST http://127.0.0.1:8000/api/login \
  -H "Content-Type: application/json" \
  -d '{"username":"user1","password":"password123"}' \
  -c cookies.txt
```

2. Make authenticated requests:

```bash
curl http://127.0.0.1:8000/api/is_authenticated -b cookies.txt
```

3. Logout:

```bash
curl -X POST http://127.0.0.1:8000/api/logout -b cookies.txt
```

## Configuration

Edit default users and settings in `python/auth.py`.

## Security Considerations

- Use HTTPS in production
- Replace in-memory session store with Redis or a database for persistence
- Configure CORS and rate limiting appropriately

## Production Deployment

Run with Uvicorn/Gunicorn for production:

```bash
uvicorn python.auth:app --host 0.0.0.0 --port 8000 --workers 4
```

## Troubleshooting

- If cookies are not saved, ensure you use `-c cookies.txt` on login and `-b cookies.txt` for subsequent requests.
- If you need CORS support, add FastAPI CORS middleware.

## API Documentation

Interactive API docs available when the server is running:

- Swagger UI: http://127.0.0.1:8000/docs
- ReDoc: http://127.0.0.1:8000/redoc

## Dependencies

- fastapi
- uvicorn

License: MIT
