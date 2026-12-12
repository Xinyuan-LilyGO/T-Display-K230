#!/usr/bin/env python3
"""Run against a native shared build of ha_client.c, no HA credentials required.
Usage: python3 ha_client_integration.py /absolute/path/libha_client_test.so
"""
import ctypes as C
import http.server
import json
import math
import os
from pathlib import Path
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time

class Number(C.Structure):
    _fields_ = [('present', C.c_bool), ('value', C.c_double)]
class Entity(C.Structure):
    _fields_ = [('entity_id', C.c_char * 256), ('name', C.c_char * 256),
                ('state', C.c_char * 128), ('available', C.c_bool),
                ('capabilities', C.c_uint32), ('power_known', C.c_bool), ('power_on', C.c_bool),
                ('brightness', Number), ('cover_position', Number), ('target_temperature', Number),
                ('min_temperature', Number), ('max_temperature', Number), ('temperature_step', Number),
                ('temperature_unit', C.c_char * 16)]
class Snapshot(C.Structure):
    _fields_ = [('connection', C.c_int), ('error', C.c_int), ('http_status', C.c_int),
                ('version', C.c_uint64), ('config_generation', C.c_uint64),
                ('last_success_unix_ms', C.c_uint64), ('stale', C.c_bool),
                ('entity_count', C.c_size_t), ('entities', C.POINTER(Entity))]
class Config(C.Structure):
    _fields_ = [('base_url', C.c_char * 512), ('token_configured', C.c_bool)]
class Options(C.Structure):
    _fields_ = [('config_path', C.c_char_p), ('refresh_interval_seconds', C.c_uint), ('timeout_seconds', C.c_uint)]
class Result(C.Structure):
    _fields_ = [('id', C.c_uint64), ('action', C.c_int), ('state', C.c_int),
                ('error', C.c_int), ('http_status', C.c_int), ('snapshot_version', C.c_uint64)]
class Selection(C.Structure):
    _fields_ = [('count', C.c_size_t), ('entity_ids', (C.c_char * 256) * 64)]

lib = C.CDLL(sys.argv[1])
for name, args, result in [
    ('init', [C.POINTER(Options)], C.c_int), ('shutdown', [], None),
    ('get_config', [C.POINTER(Config)], C.c_int),
    ('get_snapshot', [C.POINTER(Snapshot)], C.c_int), ('release_snapshot', [C.POINTER(Snapshot)], None),
    ('test_connection', [C.c_char_p, C.c_char_p, C.POINTER(C.c_int)], C.c_uint64),
    ('save_config', [C.c_char_p, C.c_char_p, C.POINTER(C.c_int)], C.c_uint64),
    ('refresh', [C.POINTER(C.c_int)], C.c_uint64),
    ('get_request_result', [C.c_uint64, C.POINTER(Result)], C.c_int),
    ('release_request', [C.c_uint64], C.c_int),
    ('set_entity_power', [C.c_char_p, C.c_bool, C.POINTER(C.c_int)], C.c_uint64),
    ('set_light_brightness', [C.c_char_p, C.c_uint, C.POINTER(C.c_int)], C.c_uint64),
    ('set_cover_position', [C.c_char_p, C.c_uint, C.POINTER(C.c_int)], C.c_uint64),
    ('set_climate_temperature', [C.c_char_p, C.c_double, C.POINTER(C.c_int)], C.c_uint64),
    ('get_selected_entities', [C.POINTER(Selection)], C.c_int),
    ('set_selected_entities', [C.POINTER(Selection)], C.c_int),
]:
    fn = getattr(lib, 'ha_client_' + name)
    fn.argtypes, fn.restype = args, result

def entity(id, value, **attrs):
    return dict(entity_id=id, state=value, attributes=attrs)
class Handler(http.server.BaseHTTPRequestHandler):
    mode = 'ok'
    after_control_mode = None
    gate_entered = threading.Event()
    gate_release = threading.Event()
    calls = []
    states = [entity('light.test', 'off', friendly_name='测试 "灯"', supported_color_modes=['brightness'], brightness=0),
              entity('switch.test', 'on'),
              entity('light.binary', 'on', supported_color_modes=['onoff']),
              entity('light.unavailable', 'unavailable', supported_color_modes=['brightness'], brightness=None),
              entity('cover.test', 'open', supported_features=4, current_position=0),
              entity('climate.test', 'heat', supported_features=1, temperature=0, min_temp=-10, max_temp=40, target_temp_step=0.5),
              entity('sensor.test', '0', friendly_name='Nested', nested={'entity_id': 'fake'})]
    def log_message(self, *_):
        pass
    def respond(self, code, value):
        data = json.dumps(value, ensure_ascii=True).encode()
        self.send_response(code)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        try:
            self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass
    def do_GET(self):
        Handler.calls.append(('GET', self.path, self.headers.get('Authorization')))
        if Handler.mode == 'gate':
            Handler.gate_entered.set()
            assert Handler.gate_release.wait(5)
        if Handler.mode == 'drop':
            self.connection.shutdown(socket.SHUT_RDWR)
            self.connection.close()
            return
        if Handler.mode == 'timeout':
            time.sleep(1.5)
        if Handler.mode == 'redirect':
            self.send_response(302)
            self.send_header('Location', self.server.other_url + '/stolen')
            self.end_headers()
            return
        if self.headers.get('Authorization') != 'Bearer mock-only-secret' or Handler.mode == 'auth':
            self.respond(401, {'message': 'Unauthorized'})
        elif Handler.mode == 'bad':
            self.respond(200, {'wrong': 'shape'} if self.path.endswith('states') else {})
        elif self.path.endswith('/api/config'):
            self.respond(200, {'unit_system': {'temperature': '°C'}, 'version': 'mock'})
        elif self.path.endswith('/api/states'):
            self.respond(200, Handler.states)
        else:
            self.respond(404, {})
    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        Handler.calls.append(('POST', self.path, body))
        assert self.headers['Authorization'] == 'Bearer mock-only-secret'
        state = next(item for item in Handler.states if item['entity_id'] == body['entity_id'])
        if self.path.endswith('/turn_off'):
            state['state'] = 'off'
        elif self.path.endswith('/turn_on'):
            state['state'] = 'on'
            if 'brightness' in body:
                state['attributes']['brightness'] = body['brightness']
        elif self.path.endswith('/set_cover_position'):
            state['attributes']['current_position'] = body['position']
        elif self.path.endswith('/set_temperature'):
            state['attributes']['temperature'] = body['temperature']
        else:
            raise AssertionError(self.path)
        if Handler.after_control_mode:
            Handler.mode, Handler.after_control_mode = Handler.after_control_mode, None
        self.respond(200, [])

def start_server(tls=None):
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
    server.daemon_threads = True
    if tls:
        server.socket = tls.wrap_socket(server.socket, server_side=True)
    server.other_url = ''
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    return server

def submit(name, *args, expected_submit=0):
    error = C.c_int()
    request = getattr(lib, 'ha_client_' + name)(*args, C.byref(error))
    assert error.value == expected_submit, (name, error.value, expected_submit)
    assert bool(request) == (expected_submit == 0)
    return request

def wait(request, expected=0):
    deadline = time.monotonic() + 8
    result = Result()
    while time.monotonic() < deadline:
        assert lib.ha_client_get_request_result(request, C.byref(result)) == 0
        if result.state == 2:
            assert result.error == expected, (request, result.error, expected, result.http_status)
            repeat = Result()
            assert lib.ha_client_get_request_result(request, C.byref(repeat)) == 0
            assert repeat.error == expected
            assert lib.ha_client_release_request(request) == 0
            assert lib.ha_client_get_request_result(request, C.byref(repeat)) == 15
            return result
        time.sleep(.01)
    raise AssertionError('request never completed')

def read_snapshot():
    snapshot = Snapshot()
    assert lib.ha_client_get_snapshot(C.byref(snapshot)) == 0
    return snapshot

def values():
    snapshot = read_snapshot()
    result = {item.entity_id.decode(): Entity.from_buffer_copy(item) for item in snapshot.entities[:snapshot.entity_count]}
    lib.ha_client_release_snapshot(C.byref(snapshot))
    return result

with tempfile.TemporaryDirectory() as directory:
    server, other = start_server(), start_server()
    url = f'http://127.0.0.1:{server.server_port}'.encode()
    other_url = f'http://127.0.0.1:{other.server_port}'.encode()
    server.other_url = other_url.decode()
    path = Path(directory) / 'ha.json'
    options = Options(str(path).encode(), 1, 1)
    try:
        assert lib.ha_client_init(C.byref(options)) == 0
        assert read_snapshot().connection == 0
        submit('refresh', expected_submit=5)
        wait(submit('test_connection', url, b'bad'), 10)
        assert not path.exists()
        wait(submit('save_config', url + b'/', b'mock-only-secret'))
        assert path.stat().st_mode & 0o777 == 0o600
        config = Config()
        assert lib.ha_client_get_config(C.byref(config)) == 0
        assert config.base_url == url and config.token_configured
        initial = read_snapshot()
        assert not initial.stale and initial.entity_count == 7
        entries = values()
        assert entries['light.test'].name.decode() == '测试 "灯"'
        assert entries['light.test'].brightness.present and entries['light.test'].brightness.value == 0
        assert not entries['light.binary'].brightness.present and entries['light.binary'].capabilities == 1
        assert not entries['light.unavailable'].available and not entries['light.unavailable'].brightness.present
        assert entries['cover.test'].cover_position.present and entries['cover.test'].cover_position.value == 0
        assert entries['climate.test'].target_temperature.present and entries['climate.test'].target_temperature.value == 0
        assert entries['climate.test'].temperature_step.value == .5
        assert entries['climate.test'].temperature_unit.decode() == '°C'
        submit('set_light_brightness', b'light.test', 256, expected_submit=1)
        submit('set_cover_position', b'cover.test', 101, expected_submit=1)
        submit('set_climate_temperature', b'climate.test', math.nan, expected_submit=1)
        wait(submit('set_entity_power', b'light.unavailable', True), 16)
        wait(submit('set_entity_power', b'sensor.test', True), 17)
        wait(submit('set_light_brightness', b'light.binary', 128), 17)
        wait(submit('set_climate_temperature', b'climate.test', 41), 1)
        wait(submit('set_entity_power', b'light.test', True))
        assert values()['light.test'].power_on
        wait(submit('set_entity_power', b'switch.test', False))
        assert not values()['switch.test'].power_on
        wait(submit('set_light_brightness', b'light.test', 128))
        assert values()['light.test'].brightness.value == 128
        wait(submit('set_cover_position', b'cover.test', 75))
        assert values()['cover.test'].cover_position.value == 75
        wait(submit('set_climate_temperature', b'climate.test', 21.5))
        assert values()['climate.test'].target_temperature.value == 21.5
        assert [c[1] for c in Handler.calls if c[0] == 'POST'] == [
            '/api/services/light/turn_on', '/api/services/switch/turn_off',
            '/api/services/light/turn_on', '/api/services/cover/set_cover_position', '/api/services/climate/set_temperature']
        Handler.after_control_mode = 'drop'
        wait(submit('set_entity_power', b'light.test', False), 7)
        snapshot = read_snapshot()
        assert snapshot.stale
        lib.ha_client_release_snapshot(C.byref(snapshot))
        Handler.mode = 'ok'
        wait(submit('refresh'))
        assert not values()['light.test'].power_on
        print('PASS availability, missing/zero attributes, capabilities, four control services and readback')
        selected = Selection(count=2)
        selected.entity_ids[0].value, selected.entity_ids[1].value = b'cover.test', b'light.test'
        assert lib.ha_client_set_selected_entities(C.byref(selected)) == 0
        submit('save_config', other_url, b'', expected_submit=6)
        wait(submit('save_config', url, b''))
        assert initial.entities[0].state == b'off'  # independent snapshot ownership
        lib.ha_client_release_snapshot(C.byref(initial))
        lib.ha_client_shutdown()
        assert lib.ha_client_init(C.byref(options)) == 0
        restored = Selection()
        assert lib.ha_client_get_selected_entities(C.byref(restored)) == 0
        assert restored.count == 2 and restored.entity_ids[0].value == b'cover.test'
        wait(submit('refresh'))
        Handler.mode = 'gate'
        request = submit('save_config', other_url, b'mock-only-secret')
        assert Handler.gate_entered.wait(3)
        old_control = submit('set_entity_power', b'light.test', True)
        Handler.mode = 'ok'
        Handler.gate_release.set()
        wait(request)
        wait(old_control, 18)
        snapshot = read_snapshot()
        assert snapshot.connection == 2 and not snapshot.stale
        lib.ha_client_release_snapshot(C.byref(snapshot))
        assert lib.ha_client_get_selected_entities(C.byref(restored)) == 0 and restored.count == 0
        print('PASS secure atomic persistence, blank token retention, server change and restart')
        for mode, code in [('auth', 10), ('drop', 7), ('timeout', 8), ('bad', 13), ('redirect', 12)]:
            Handler.mode = mode
            wait(submit('refresh'), code)
            snapshot = read_snapshot()
            assert snapshot.stale and snapshot.error == code
            lib.ha_client_release_snapshot(C.byref(snapshot))
            Handler.mode = 'ok'
            deadline = time.monotonic() + 6
            while time.monotonic() < deadline:
                snapshot = read_snapshot()
                recovered = not snapshot.stale and snapshot.connection == 2
                lib.ha_client_release_snapshot(C.byref(snapshot))
                if recovered:
                    break
                time.sleep(.05)
            assert recovered, mode
        print('PASS authentication errors, disconnect, timeout, malformed JSON, redirect refusal and automatic recovery')
        pending = [submit('test_connection', other_url, b'mock-only-secret') for _ in range(64)]
        submit('refresh', expected_submit=3)
        for request in pending:
            wait(request)
        print('PASS bounded request results and explicit release')
        lib.ha_client_shutdown()
        bad_options = Options(str(Path(directory) / 'missing' / 'ha.json').encode(), 1, 1)
        assert lib.ha_client_init(C.byref(bad_options)) == 0
        wait(submit('save_config', url, b'mock-only-secret'), 14)
        assert lib.ha_client_get_config(C.byref(config)) == 0 and not config.token_configured
        lib.ha_client_shutdown()
        path.write_text('{broken')
        assert lib.ha_client_init(C.byref(options)) == 14
        wait(submit('save_config', url, b'mock-only-secret'))
        print('PASS failed save preserves configuration and corrupt config can be repaired')
        certificate, key = Path(directory) / 'cert.pem', Path(directory) / 'key.pem'
        subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                        '-subj', '/CN=localhost', '-keyout', str(key), '-out', str(certificate)],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(certificate, key)
        tls_server = start_server(context)
        try:
            wait(submit('test_connection', f'https://127.0.0.1:{tls_server.server_port}'.encode(), b'mock-only-secret'), 9)
        finally:
            tls_server.shutdown()
        print('PASS HTTPS rejects an untrusted certificate')
    finally:
        lib.ha_client_shutdown()
        server.shutdown()
        other.shutdown()
print('All Home Assistant core integration checks passed')
