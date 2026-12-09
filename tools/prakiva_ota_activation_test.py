#!/usr/bin/env python3
"""PRAKIVA fw-115d staging and optional bench activation test. Requires requests."""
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
    p.add_argument('--commit', action='store_true', help='Explicitly activate staged image after confirmation')
    a = p.parse_args()
    image = a.firmware.read_bytes()
    digest = hashlib.sha256(image).hexdigest()
    base = f'http://{a.host}:{a.port}/api/v1'
    token = None
    started = False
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
        return checked(session.post(base, json=body, timeout=(5, 120)))

    try:
        token = authenticate(api, user_id=a.user, password=getpass.getpass('Owner password: '))['session_token']
        before = api('get_ota_status')
        print(json.dumps(before, indent=2))
        if not before['staging_enabled'] or before['transfer_state'] != 'IDLE':
            raise RuntimeError('Expected staging-enabled firmware in IDLE state')
        if not 0 < len(image) <= before['max_image_bytes']:
            raise RuntimeError('Invalid image size')
        if a.commit and not (before.get('upgrade_enabled') or before.get('bench_activation_enabled')):
            raise RuntimeError('OTA activation is not enabled')
        chunk_size = min(16384, before['max_chunk_bytes'])
        print(f'Image: {len(image)} bytes; SHA-256: {digest}')
        if input('Stage image in inactive partition? [y/N] ').lower() != 'y':
            return
        api('begin_ota', manifest=a.manifest.read_bytes().decode('utf-8'), signature_hex=a.signature.read_bytes().hex())
        started = True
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
        after = api('get_ota_status')
        print(json.dumps(after, indent=2))
        if after['transfer_state'] != 'IMAGE_STAGED' or after['received_bytes'] != len(image):
            raise RuntimeError('Image staging not confirmed')
        for key in ('running_partition', 'boot_partition', 'firmware_build'):
            if before[key] != after[key]:
                raise RuntimeError(f'Unexpected change in {key}')
        started = False
        print('PASS: image staged; running firmware and boot partition unchanged.')
        if a.commit:
            if input('Activate staged image and reboot controller? [y/N] ').lower() != 'y':
                api('abort_ota')
                print('Staged transaction aborted; activation cancelled.')
                return 0
            print('Sending commit_ota; monitor serial output. Do not retry blindly if response is lost.')
            result = api('commit_ota')
            print(json.dumps(result, indent=2))
            if not result.get('activation_pending') or result['boot_partition'] != before['update_partition']:
                raise RuntimeError('Activation response not confirmed; inspect controller before retrying')
            print('PASS: activation requested; verify trial boot and health on serial monitor.')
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
