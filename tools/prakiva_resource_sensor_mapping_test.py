#!/usr/bin/env python3
"""T04: Add physical sensor mappings to existing bench outgoing information-source resource; preserves other configuration fields. Requires requests."""
from prakiva_auth_client import authenticate
import argparse
import copy
import getpass
import json
import uuid
from pathlib import Path
import requests


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('host')
    p.add_argument('--port', type=int, default=8080)
    p.add_argument('--user', required=True)
    p.add_argument('--backup', type=Path, default=Path('resource-t04-backup.json'))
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

    token = authenticate(api, user_id=a.user, password=getpass.getpass('Owner password: '))['session_token']
    original_record = api('get_configuration')
    expected_revision = original_record.get('configuration_revision', 0)
    original = original_record.get('configuration')
    if not isinstance(original, dict):
        raise RuntimeError('Save a normal app configuration first; this test will not create a replacement configuration.')
    config = copy.deepcopy(original)
    resources = config.setdefault('user_resources', {})
    resource = resources['bench_resource_in']
    if resource.get('direction') != 'out' or not resource.get('returns'):
        raise RuntimeError('Expected bench outgoing information-source resource')
    request = resource.setdefault('request', {})
    request['sensor_mappings'] = [
        {'component_id': 'ambient_temperature_sensor_driver', 'field': 'temperature', 'include': True},
        {'component_id': 'ambient_humidity_sensor_driver', 'field': 'humidity', 'include': True},
        {'component_id': 'water_temperature_sensor_driver', 'field': 'water_temperature', 'include': True},
    ]
    print(json.dumps(resource, indent=2))
    if input('Save bench configuration? [y/N] ').lower() != 'y':
        return
    with a.backup.open('x', encoding='utf-8') as f:
        json.dump(original, f, indent=2)
    api('set_configuration', expected_revision=expected_revision, configuration=config)
    if api('get_configuration')['configuration'] != config:
        raise RuntimeError('Persisted configuration differs from submitted configuration')
    print('PASS: configuration persisted; inspect serial registry counts after reboot.')
    print('Reboot separately from Maintenance to activate the changed OUT acquisition declarations.')


if __name__ == '__main__':
    main()
