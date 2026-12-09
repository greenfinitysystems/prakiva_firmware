#!/usr/bin/env python3
"""Read-only diagnostics and durable CSV endurance logging (requires requests)."""
from prakiva_auth_client import authenticate as authenticate_owner
import argparse
import csv
import datetime
import getpass
import json
import time
import uuid
import requests


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('host')
    p.add_argument('--port', type=int, default=8080)
    p.add_argument('--user', required=True)
    p.add_argument('--interval', type=float, default=30)
    p.add_argument('--csv', default='prakiva-diagnostics.csv')
    p.add_argument('--once', action='store_true')
    a = p.parse_args()
    if a.interval <= 0:
        p.error('interval must be positive')
    password = getpass.getpass('Owner password: ')
    session = requests.Session()
    session.trust_env = False
    token = None

    def api(op, **fields):
        body = dict(request_id=str(uuid.uuid4()), protocol_version='0.1', operation=op, **fields)
        if token:
            body['session_token'] = token
        return session.post(f'http://{a.host}:{a.port}/api/v1', json=body, timeout=(5, 15)).json()

    def checked(obj):
        if obj.get('status') != 'ok':
            raise RuntimeError(str(obj.get('error', 'API error')))
        return obj['data']

    def authenticate():
        nonlocal token
        token = None
        token = authenticate_owner(lambda operation, **fields: checked(api(operation, **fields)), user_id=a.user, password=password)['session_token']

    def sample():
        nonlocal token
        if not token:
            authenticate()
        obj = api('get_system_diagnostics')
        if obj.get('error', {}).get('code') == 'UNAUTHENTICATED':
            authenticate()
            obj = api('get_system_diagnostics')
        return checked(obj)

    # Fail early for wrong firmware or credentials rather than logging misleading samples.
    assert api('get_system_diagnostics').get('error', {}).get('code') == 'UNAUTHENTICATED'
    authenticate()
    assert checked(api('get_capabilities'))['operations']['get_system_diagnostics']
    print('PASS: owner authentication and capability advertisement')
    previous = None
    fields = ['timestamp_utc', 'event', 'uptime_ms', 'reset_reason', 'heap_free_bytes', 'heap_minimum_free_bytes', 'heap_largest_free_block_bytes', 'psram_free_bytes', 'loop_stack_min_free_bytes', 'control_max_us', 'loop_max_us', 'loop_slow_samples', 'loop_peak_sample', 'loop_peak_start_uptime_ms', 'loop_peak_stage', 'loop_peak_network_json', 'filesystem_free_bytes', 'nvs_available_entries', 'storage_json', 'resources_json', 'authentication_worker_json', 'error']
    # Exclusive creation prevents accidental loss of an earlier endurance log.
    with open(a.csv, 'x', newline='', encoding='utf-8') as f:
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader()
        try:
            while True:
                row = {'timestamp_utc': datetime.datetime.now(datetime.timezone.utc).isoformat()}
                try:
                    d = sample()
                    uptime = d['uptime_ms']
                    event = 'RESTART_DETECTED' if previous is not None and uptime < previous else 'SAMPLE'
                    previous = uptime
                    h = d['internal_heap']
                    row.update(event=event, uptime_ms=uptime, reset_reason=d['reset_reason'], heap_free_bytes=h['free_bytes'], heap_minimum_free_bytes=h['minimum_free_bytes'], heap_largest_free_block_bytes=h['largest_free_block_bytes'], psram_free_bytes=d['psram']['free_bytes'], loop_stack_min_free_bytes=d['loop_stack_min_free_bytes'], control_max_us=d['control_processing']['max_us'], loop_max_us=d['main_loop']['max_us'], resources_json=json.dumps(d['resources'], separators=(',', ':')))
                    storage = d.get('storage', {})
                    row['authentication_worker_json'] = json.dumps(d.get('authentication_worker', {}), separators=(',', ':'))
                    peak = d['main_loop'].get('max_iteration') or {}
                    row.update(loop_slow_samples=d['main_loop'].get('slow_samples'), loop_peak_sample=peak.get('sample'), loop_peak_start_uptime_ms=peak.get('start_uptime_ms'), loop_peak_stage=peak.get('slowest_stage'), loop_peak_network_json=json.dumps(peak.get('network', {}), separators=(',', ':')), filesystem_free_bytes=storage.get('filesystem', {}).get('free_bytes'), nvs_available_entries=storage.get('nvs', {}).get('available_entries'), storage_json=json.dumps(storage, separators=(',', ':')))
                    print(json.dumps(d, indent=2) if a.once else f"{row['timestamp_utc']} {event} uptime={uptime} heap={h['free_bytes']} min={h['minimum_free_bytes']} largest={h['largest_free_block_bytes']} reset={d['reset_reason']}", flush=True)
                except (requests.RequestException, RuntimeError, ValueError, KeyError) as exc:
                    token = None
                    row.update(event='ERROR', error=str(exc))
                    print(row, flush=True)
                    if a.once:
                        writer.writerow(row); f.flush(); raise
                writer.writerow(row)
                f.flush()
                if a.once:
                    break
                time.sleep(a.interval)
        except KeyboardInterrupt:
            print('\nMonitoring stopped; CSV retained.')


if __name__ == '__main__':
    main()
