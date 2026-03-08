from fastapi import FastAPI, Cookie, Response, HTTPException
from pydantic import BaseModel
from typing import Optional

app = FastAPI()

# Simple in-memory user store (replace with database in production)
VALID_USERS = {
    'user1': 'password123',
    'user2': 'password456'
}

# Store active sessions (replace with Redis/database in production)
active_sessions = {}  # {session_id: username}


class LoginRequest(BaseModel):
    username: str
    password: str


@app.get('/api/is_authenticated')
def is_authenticated(
    session_id: Optional[str] = Cookie(None)
):
    """
    Check if the request is authenticated.
    
    Supports cookie-based authentication only.
    Uses session_id cookie for validation.
    
    Returns:
        JSON: {'authenticated': true/false}
    """
    # Check Session Cookie
    if session_id and session_id in active_sessions:
        return {
            'authenticated': True,
            'user': active_sessions[session_id]
        }
    
    # No valid authentication found
    return {'authenticated': False}


@app.post('/api/login')
def login(login_data: LoginRequest, response: Response):
    """
    Login endpoint to authenticate user and create session.
    
    Expects JSON: {'username': 'user1', 'password': 'password123'}
    Returns: {'authenticated': true, 'session_id': 'cookie_value'} or error
    """
    username = login_data.username
    password = login_data.password
    
    if not username or not password:
        raise HTTPException(
            status_code=400,
            detail='Username and password required'
        )
    
    # Verify credentials
    if username in VALID_USERS and VALID_USERS[username] == password:
        # Create session ID
        session_id = f"session_{username}_{len(active_sessions)}"
        active_sessions[session_id] = username
        
        # Set cookie on the response object
        response.set_cookie(
            key='session_id',
            value=session_id,
            httponly=True,
            max_age=3600,  # 1 hour expiration
            samesite='lax'
        )
        
        return {
            'authenticated': True,
            'session_id': session_id,
            'message': f'User {username} logged in successfully'
        }
    
    raise HTTPException(
        status_code=401,
        detail='Invalid credentials'
    )


@app.post('/api/logout')
def logout(
    session_id: Optional[str] = Cookie(None),
    response: Response = None
):
    """
    Logout endpoint to destroy session and clear cookie.
    
    Uses session_id from cookies
    Returns: {'message': 'Logged out'}
    """
    if session_id and session_id in active_sessions:
        del active_sessions[session_id]
        response.delete_cookie(key='session_id')
        return {'message': 'Logged out successfully'}
    
    return {'message': 'No active session to logout'}


@app.get('/api/status')
def status():
    """
    Health check endpoint.
    
    Returns: {'status': 'ok'}
    """
    return {'status': 'ok'}


if __name__ == '__main__':
    import uvicorn
    # Run on localhost:8000
    # Change reload=False in production
    uvicorn.run(app, host='127.0.0.1', port=8000)
