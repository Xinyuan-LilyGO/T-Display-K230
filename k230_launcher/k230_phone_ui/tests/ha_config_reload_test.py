#!/usr/bin/env python3
"""External editor writes reload the real HA worker without restarting it."""
import ctypes as C,http.server,json,pathlib,secrets,sys,tempfile,threading,time
class Options(C.Structure):_fields_=[('config_path',C.c_char_p),('interval',C.c_uint),('timeout',C.c_uint)]
class Config(C.Structure):_fields_=[('base_url',C.c_char*512),('configured',C.c_bool)]
secret=[secrets.token_urlsafe(24) for _ in range(2)];seen=set()
class Handler(http.server.BaseHTTPRequestHandler):
 def log_message(self,*_):pass
 def do_GET(self):
  index=1 if self.path.startswith('/second/') else 0
  if self.headers.get('Authorization')!='Bearer '+secret[index]:self.send_error(401);return
  seen.add(index)
  data=json.dumps({'unit_system':{'temperature':'C'}} if self.path.endswith('/config') else []).encode()
  self.send_response(200);self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data)
server=http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler)
threading.Thread(target=server.serve_forever,daemon=True).start()
lib=C.CDLL(sys.argv[1]);lib.ha_client_init.argtypes=[C.POINTER(Options)];lib.ha_client_get_config.argtypes=[C.POINTER(Config)]
def wait(predicate):
 for _ in range(100):
  if predicate():return
  time.sleep(.05)
 raise AssertionError('reload did not complete')
with tempfile.TemporaryDirectory() as d:
 f=pathlib.Path(d)/'ha.json';url=f'http://127.0.0.1:{server.server_port}'
 def write(index):f.write_text(json.dumps({'base_url':url+('/second' if index else ''),'token':secret[index],'selected_entities':[]}));f.chmod(0o600)
 write(0);assert lib.ha_client_init(C.byref(Options(str(f).encode(),1,2)))==0
 wait(lambda:0 in seen)
 f.write_text('{incomplete');time.sleep(1.2);c=Config();lib.ha_client_get_config(C.byref(c));assert c.base_url.decode()==url
 write(1);wait(lambda:1 in seen);lib.ha_client_get_config(C.byref(c));assert c.base_url.decode()==url+'/second'
 lib.ha_client_shutdown()
server.shutdown();print('PASS: external URL/token edit, worker reload without restart, incomplete write preserves last valid configuration')
