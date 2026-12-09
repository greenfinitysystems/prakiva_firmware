#!/usr/bin/env python3
"""OUT resource collision test (bench simulator only). Requires requests."""
from prakiva_auth_client import authenticate
import argparse
import getpass
import uuid
import requests


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('host')
    p.add_argument('--port', type=int, default=8080)
    p.add_argument('--user', required=True)
    p.add_argument('--expect-failure', action='store_true')
    a = p.parse_args()
    session = requests.Session()
    session.trust_env = False
    token = None

    def api(operation, expected_error=None, **fields):
        body = dict(request_id=str(uuid.uuid4()), protocol_version='0.1', operation=operation, **fields)
        if token is not None:
            body['session_token'] = token
        response = session.post(f'http://{a.host}:{a.port}/api/v1', json=body, timeout=(5, 60))
        obj = response.json()
        if expected_error:
            if obj.get('status') == 'ok' or obj.get('error', {}).get('code') != expected_error:
                raise RuntimeError(f'Expected {expected_error}: {obj}')
            return
        if not response.ok or obj.get('status') != 'ok':
            raise RuntimeError(str(obj))
        return obj['data']

    api('invoke_resource', expected_error='UNAUTHENTICATED', resource_id='bench_resource_out', value=1)
    api('get_resources', expected_error='UNAUTHENTICATED')
    api('get_resource', expected_error='UNAUTHENTICATED', resource_id='bench_resource_in')
    print('PASS: owner authentication required')
    token = authenticate(api, user_id=a.user, password=getpass.getpass('Owner password: '))['session_token']
    import time
    name = 'bench_resource_out'
    api('invoke_resource', expected_error='RESOURCE_DIRECTION_INVALID', resource_id='bench_resource_in', value=1)
    api('invoke_resource', expected_error='INVALID_REQUEST', resource_id=name)
    api('invoke_resource', expected_error='INVALID_REQUEST', resource_id=name, value='bad')
    api('invoke_resource', expected_error='RESOURCE_NOT_FOUND', resource_id='__unknown_resource__', value=1)
    print('PASS: command validation')
    def runtime():
        return api('get_resource', resource_id=name)['resource']['runtime']
    before = runtime()
    assert not before['busy']
    print('Before:', before)
    if input('Run collision test against bench simulator only? [y/N] ').lower() != 'y':
        return
    previous = None
    for value in (23.5, 42.0):
        accepted = api('invoke_resource', resource_id=name, value=value)
        assert accepted['accepted'] is True
        sequence = accepted['command_sequence']
        if previous is None:
            api('invoke_resource', expected_error='RESOURCE_BUSY', resource_id=name, value=99.0)
            print('PASS: overlapping command rejected (RESOURCE_BUSY)')
        deadline = time.monotonic() + before['interval_seconds'] + 20
        while time.monotonic() < deadline:
            r = runtime()
            if r['command_sequence'] == sequence and not r['busy']:
                break
            time.sleep(0.25)
        else:
            raise RuntimeError('Command completion timeout')
        print('OUT runtime:', r)
        assert r['command_status'] == ('FAILED' if a.expect_failure else 'SUCCEEDED')
        if not a.expect_failure:
            assert r['last_http_code'] == 200
        if previous is not None:
            assert (r['last_attempt_ms'] - previous) % (2**32) >= before['interval_seconds'] * 1000
        previous = r['last_attempt_ms']
    assert runtime()['command_sequence'] == before['command_sequence'] + 2
    print('PASS: rejected command did not increment sequence')
    print('PASS: command completion and attempt spacing')


if __name__ == '__main__':
    main()
