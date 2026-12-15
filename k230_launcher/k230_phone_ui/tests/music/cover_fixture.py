#!/usr/bin/env python3
"""Synthetic local-only account, album IDs and generated PPM artwork; no real data."""
import hashlib
import http.server
import json
import subprocess
import sys
import threading
import urllib.parse

count = int(sys.argv[2]) if len(sys.argv) > 2 else 4
counts = {'cover_requests': 0, 'metadata_requests': 0, 'auth_failures': 0}
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass
    def do_GET(self):
        query = urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
        token = hashlib.md5(('fixture' + query.get('s', [''])[0]).encode()).hexdigest()
        if query.get('u') != ['fixture'] or query.get('t') != [token]:
            counts['auth_failures'] += 1
            self.send_error(401)
            return
        method = self.path.split('?')[0].rsplit('/', 1)[-1].split('.')[0]
        if method == 'getCoverArt':
            counts['cover_requests'] += 1
            cover = query.get('id', [''])[0]
            if cover == 'invalid':
                data = b'invalid image'
            else:
                i = int(cover.split('-')[-1])
                data = b'P6\n2 2\n255\n' + bytes([32 + (i * 29) % 200, (i * 47) % 256, 160]) * 4
        else:
            counts['metadata_requests'] += 1
            albums = [{'id': f'album-{i}', 'name': f'Album {i}', 'artist': 'Synthetic artist', 'coverArt': f'cover-{i}'} for i in range(count)]
            data = json.dumps({'subsonic-response': {'status': 'ok', 'albumList2': {'album': albums}}}).encode()
        self.send_response(200)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)
server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
try:
    result = subprocess.run([sys.argv[1], f'http://127.0.0.1:{server.server_port}', str(count)], check=False, timeout=60)
    print(json.dumps({'server': counts, 'exit_code': result.returncode}), flush=True)
    sys.exit(result.returncode)
finally:
    server.shutdown()
