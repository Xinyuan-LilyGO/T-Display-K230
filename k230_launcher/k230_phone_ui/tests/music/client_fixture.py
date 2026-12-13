#!/usr/bin/env python3
"""Run the real C client against a bounded synthetic Subsonic HTTP fixture."""
import hashlib
import http.server
import json
import subprocess
import sys
import threading
import urllib.parse

salts = set()
errors = []
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass  # Request targets contain replayable auth parameters.
    def do_GET(self):
        parsed = urllib.parse.urlsplit(self.path)
        query = urllib.parse.parse_qs(parsed.query)
        try:
            salt = query['s'][0]
            assert len(salt) == 32 and salt not in salts
            salts.add(salt)
            assert query['u'] == ['fixture & user']
            assert query['t'] == [hashlib.md5(('fixture-password' + salt).encode()).hexdigest()]
            assert query['f'] == ['json'] and 'p' not in query
            if parsed.path.endswith('/getCoverArt.view'):
                assert query['id'] == ['cover/& +?中'] and query['size'] == ['320']
        except Exception:
            errors.append('authentication validation failed')
        mode = parsed.path.split('/')[1]
        if mode == 'redirect':
            self.send_response(302)
            self.send_header('Location', '/ok/rest/ping.view')
            self.end_headers()
            return
        payload = b'{broken' if mode == 'malformed' else b'x' * (2 * 1024 * 1024 + 1) if mode == 'oversized' else json.dumps({'subsonic-response': {'status': 'failed', 'error': {'code': 40}} if mode == 'auth' else {'status': 'ok'}}).encode()
        self.send_response(200)
        self.send_header('Content-Length', str(len(payload)))
        self.end_headers()
        try:
            self.wfile.write(payload)
        except (BrokenPipeError, ConnectionResetError):
            pass

server = http.server.HTTPServer(('127.0.0.1', 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
try:
    result = subprocess.run([sys.argv[1], f'http://127.0.0.1:{server.server_port}'], check=False)
    assert result.returncode == 0 and not errors
    assert len(salts) >= 8
finally:
    server.shutdown()
