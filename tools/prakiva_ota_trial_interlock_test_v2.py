#!/usr/bin/env python3
"""PRAKIVA fw-116f trial interlock test. Requires requests."""
from prakiva_auth_client import authenticate
import argparse
import getpass
import hashlib
import json
import time
import uuid
from pathlib import Path
import requests


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('host', help='Controller IP address')
    p.add_argument('firmware', type=Path)
    p.add_argument('--manifest', type=Path, required=True)
    p.add_argument('--signature', type=Path, required=True)
    p.add_argument('--port', type=int, default=8080)
    p.add_argument('--user', required=True)
    a = p.parse_args()
    image = a.firmware.read_bytes()
    digest = hashlib.sha256(image).hexdigest()
    base = f'http://{a.host}:{a.port}/api/v1'
    token = None
    started = False
    activated = False
    session = requests.Session()
    session.trust_env = False

    def checked(r):
        obj = r.json()
        if not r.ok or obj.get('status') != 'ok':
            raise RuntimeError(f'HTTP {r.status_code}: {obj.get("error", "Unknown error")}')
        return obj['data']

    def api(operation, **fields):
        body = dict(request_id=str(uuid.uuid4()), protocol_version='0.1', operation=operation, **fields)
        if token is not None:
            body['session_token'] = token
        return checked(session.post(base, json=body, timeout=(2, 12) if activated else (5, 120)))

    def verify_phase(expected):
        status = api('get_ota_status')
        assert status['transfer_state'] == expected, status
        assert status['administrative_operations_blocked'] is True
        assert status['external_actuator_operations_blocked'] is False
        for operation in ('set_configuration', 'set_sensor_calibration',
                          'clear_sensor_calibration', 'set_wifi_config',
                          'change_owner_password', 'set_system_timing',
                          'set_network_monitor', 'sync_time_phone', 'sync_time_ntp',
                          'set_schedule_offset', 'acknowledge_alerts',
                          'reboot_controller', 'factory_reset_controller',
                          'claim_controller', 'reset_controller'):
            try:
                api(operation)
            except RuntimeError as exc:
                if "'code': 'OTA_BUSY'" not in str(exc):
                    raise
                print(f'PASS {expected}: {operation} -> OTA_BUSY')
            else:
                raise RuntimeError(f'{operation} unexpectedly accepted')
        for operation in ('get_system_timing', 'get_network_monitor', 'get_alerts', 'get_last_boot_log'):
            api(operation)
            print(f'PASS {expected}: {operation} available')
        assert api('get_ota_status')['transfer_state'] == expected

    try:
        password = getpass.getpass('Owner password: ')
        token = authenticate(api, user_id=a.user, password=password)['session_token']
        before = api('get_ota_status')
        print(json.dumps(before, indent=2))
        if not before['staging_enabled'] or before['transfer_state'] != 'IDLE':
            raise RuntimeError('Expected staging-enabled firmware in IDLE state')
        if not 0 < len(image) <= before['max_image_bytes']:
            raise RuntimeError('Invalid image size')
        chunk_size = min(16384, before['max_chunk_bytes'])
        print(f'Image: {len(image)} bytes; SHA-256: {digest}')
        if input('Stage image in inactive partition? [y/N] ').lower() != 'y':
            return
        api('begin_ota', manifest=a.manifest.read_bytes().decode('utf-8'), signature_hex=a.signature.read_bytes().hex())
        started = True
        verify_phase('RECEIVING')
        start = time.monotonic()
        for offset in range(0, len(image), chunk_size):
            chunk = image[offset:offset+chunk_size]
            status = checked(session.post(base+'/ota/upload', headers={'X-Session-Token': token, 'X-OTA-Offset': str(offset)}, files={'chunk': ('chunk.bin', chunk, 'application/octet-stream')}, timeout=(5, 45)))
            count = offset + len(chunk)
            if status['received_bytes'] != count:
                raise RuntimeError('Unexpected received byte count')
            print(f'\r{count}/{len(image)} bytes ({100*count/len(image):.1f}%)  {count/max(time.monotonic()-start,0.001)/1024:.1f} KiB/s', end='', flush=True)
        print()
        api('finish_ota')
        verify_phase('IMAGE_STAGED')
        after = api('get_ota_status')
        print(json.dumps(after, indent=2))
        if after['transfer_state'] != 'IMAGE_STAGED' or after['received_bytes'] != len(image):
            raise RuntimeError('Image staging not confirmed')
        for key in ('running_partition', 'boot_partition', 'firmware_build'):
            if before[key] != after[key]:
                raise RuntimeError(f'Unexpected change in {key}')
        if input('Activate signed image and test trial boot? [y/N] ').lower() != 'y':
            api('abort_ota')
            started = False
            return 0
        manifest = json.loads(a.manifest.read_text())
        commit = api('commit_ota')
        assert commit['activation_pending'] is True, commit
        started = False
        activated = True
        print('Activation requested; waiting for trial boot...', flush=True)
        deadline = time.monotonic() + 100
        last_error = 'No response'
        token = None
        session.close()
        session = requests.Session()
        session.trust_env = False
        while time.monotonic() < deadline:
            try:
                if token is None:
                    token = authenticate(api, user_id=a.user, password=password)['session_token']
                    print('Reconnected and authenticated', flush=True)
                status = api('get_ota_status')
                print(f"Observed sequence={status['release_sequence']} image_state={status['running_image_state']} health={status['health_state']}", flush=True)
                if status['release_sequence'] == manifest['release_sequence']:
                    break
                token = None
            except (requests.RequestException, RuntimeError, ValueError, KeyError) as exc:
                last_error = f'{type(exc).__name__}: {exc}'
                print(f'Reconnect retry: {last_error}', flush=True)
                token = None
                session.close()
                session = requests.Session()
                session.trust_env = False
            time.sleep(0.5)
        else:
            raise RuntimeError(f'Candidate boot not observed; last error: {last_error}')
        print(json.dumps(status, indent=2))
        def require_trial(s):
            if not (s['running_image_state'] == 1 and s['administrative_operations_blocked'] is True and s['external_actuator_operations_blocked'] is True):
                raise RuntimeError('Trial window not observed or already ended; trial checks inconclusive')
        require_trial(status)
        for operation in ('set_configuration', 'set_sensor_calibration', 'clear_sensor_calibration',
                          'change_owner_password', 'set_system_timing', 'set_network_monitor',
                          'sync_time_phone', 'sync_time_ntp', 'set_schedule_offset', 'acknowledge_alerts',
                          'set_wifi_config', 'reboot_controller', 'factory_reset_controller',
                          'claim_controller', 'reset_controller', 'set_capability', 'invoke_actuator', 'set_slave_actuator'):
            try:
                api(operation)
            except RuntimeError as exc:
                if "'code': 'OTA_BUSY'" not in str(exc):
                    raise
                print(f'PASS TRIAL: {operation} -> OTA_BUSY', flush=True)
            else:
                raise RuntimeError(f'{operation} unexpectedly accepted')
        for operation in ('get_system_timing', 'get_network_monitor', 'get_alerts', 'get_last_boot_log'):
            api(operation)
            print(f'PASS TRIAL: {operation} available', flush=True)
        require_trial(api('get_ota_status'))
        print('PASS: trial interlock suite')
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline:
            final = api('get_ota_status')
            if final['running_image_state'] == 2:
                break
            time.sleep(0.5)
        else:
            raise RuntimeError('Trial acceptance not observed')
        assert final['release_sequence'] == manifest['release_sequence'], final
        assert final['firmware_build'] == manifest['firmware_build'], final
        assert final['running_partition'] == before['update_partition'], final
        assert final['boot_partition'] == final['running_partition'], final
        assert final['administrative_operations_blocked'] is False, final
        assert final['external_actuator_operations_blocked'] is False, final
        assert final['trial_watchdog_armed'] is False, final
        assert final['transfer_state'] == 'IDLE', final
        print(json.dumps(final, indent=2))
        print('PASS: trial accepted; both interlocks released')
    except (Exception, KeyboardInterrupt) as exc:
        print(f'\nFAIL: {exc}')
        if started:
            try:
                api('abort_ota')
                print('OTA transaction aborted.')
            except Exception as abort_error:
                print(f'Abort not confirmed: {abort_error}. Inspect OTA status before retrying.')
        return 1
    finally:
        session.close()
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
