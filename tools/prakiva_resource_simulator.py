#!/usr/bin/env python3
"""Bench LAN simulator; stop/restart to test recovery. No physical outputs."""
import argparse
import json
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit, parse_qs

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--port', type=int, default=8090)
p.add_argument('--delay', type=float, default=0)
p.add_argument('--invalid', action='store_true')
a = p.parse_args()

class Handler(BaseHTTPRequestHandler):
    def reply(self, payload):
        path = urlsplit(self.path).path
        if path not in ('/bench/read', '/bench/write'):
            self.send_error(404)
            return
        print('OUT command:' if path == '/bench/write' else 'Arguments:', payload, flush=True)
        time.sleep(a.delay)
        body = json.dumps({'status': 'ok'} if path == '/bench/write' else {'status': 'ok', 'value': 'wrong type' if a.invalid else 23.75, 'valid': True}).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass
    def do_GET(self):
        self.reply(parse_qs(urlsplit(self.path).query))
    def do_POST(self):
        try:
            size = int(self.headers.get('Content-Length', '0'))
            if not 0 <= size <= 8192:
                self.send_error(413)
                return
            payload = json.loads(self.rfile.read(size))
        except ValueError:
            self.send_error(400)
            return
        self.reply(payload)

print(f'Bench simulator listening on port {a.port}', flush=True)
ThreadingHTTPServer(('0.0.0.0', a.port), Handler).serve_forever()
