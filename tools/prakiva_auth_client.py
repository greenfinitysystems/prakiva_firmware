"""Shared bounded sign-in for controller integration tools. No network calls on import."""
import re
import time

def authenticate(api, *, user_id, password):
    """api(operation, **fields) returns unwrapped data, raising on protocol errors."""
    deadline = time.monotonic() + 60
    data = api('authenticate_owner', user_id=user_id, password=password)
    ticket = None
    while data.get('authenticated') is not True:
        current = data.get('authentication_id')
        if data.get('authentication_pending') is not True or not isinstance(current, str) or not re.fullmatch('[a-f0-9]{32}', current) or (ticket is not None and ticket != current):
            raise RuntimeError('Invalid controller sign-in response')
        ticket = current
        if time.monotonic() >= deadline:
            raise RuntimeError('Controller sign-in timed out')
        time.sleep(.25)
        data = api('get_authentication_result', authentication_id=ticket)
    if time.monotonic() >= deadline:
        raise RuntimeError('Controller sign-in timed out')
    return data
