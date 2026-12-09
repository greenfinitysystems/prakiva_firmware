#!/usr/bin/env python3
"""Read-only resource discovery test. Requires requests."""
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

    api('get_resources', expected_error='UNAUTHENTICATED')
    api('get_resource', expected_error='UNAUTHENTICATED', resource_id='bench_resource_in')
    print('PASS: owner authentication required')
    token = authenticate(api, user_id=a.user, password=getpass.getpass('Owner password: '))['session_token']
    caps = api('get_capabilities')
    assert caps['operations']['get_resources'] and caps['operations']['get_resource']
    data = api('get_resources')
    assert data['resource_manager_ready'] is True
    assert data['runtime_endpoint_count'] == data['user_count']
    rows = data['resources']
    active = [r for r in rows if r['registered']]
    assert len(active) == data['registered_count'] == data['product_count'] + data['user_count']
    assert len({r['id'] for r in rows}) == len(rows)
    print('PASS: registry counts and unique IDs', data['registered_count'])
    expected = {'bench_resource_in': 'AVAILABLE', 'bench_resource_in_2': 'AVAILABLE', 'bench_resource_in_3': 'HTTP_ERROR', 'bench_resource_in_4': 'HTTP_ERROR'}
    for name, state in expected.items():
        row = next(r for r in rows if r['id'] == name)
        runtime = row['runtime']
        print(name, runtime)
        assert row['registered'] and row['direction'] == 'out'
        assert runtime['execution_enabled'] is True
        assert runtime['state'] in (state, 'QUEUED', 'RUNNING'), (name, state, runtime)
        assert runtime['valid'] == (state == 'AVAILABLE')
        if state == 'AVAILABLE':
            assert runtime['values'] == {'value': 23.75, 'valid': True}
        else:
            assert runtime['values'] is None or isinstance(runtime['values'], dict)
        if name.endswith('_3'):
            assert runtime['last_http_code'] == -11
    out = next(r for r in rows if r['id'] == 'bench_resource_out')
    print('OUT runtime:', out['runtime'])
    assert out['runtime']['execution_enabled'] is True
    print('PASS: independent OUT acquisition caches and failure states')
    product = next(r for r in rows if r['origin'] == 'product')
    assert product['runtime'] is None
    assert api('get_resource', resource_id=product['id'])['resource'] == product
    api('get_resource', expected_error='RESOURCE_NOT_FOUND', resource_id='__unknown_resource__')
    api('get_resource', expected_error='INVALID_REQUEST')
    print('PASS: product lookup and invalid requests')
    print('Read-only test complete; no configuration changes or reboot.')


if __name__ == '__main__':
    main()
