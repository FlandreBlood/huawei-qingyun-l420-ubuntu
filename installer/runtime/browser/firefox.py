#!/usr/bin/python3 -I
"""User launcher. No saved prefs, browser arguments, or changes to the default Firefox."""
import os,socket,sys
from pathlib import Path as P
if os.getuid()!=1000:sys.exit(1)
base='/run/l420-shell20/pan'
ff='/usr/lib/firefox/firefox-bin'
def plain():
 os.execv('/usr/bin/firefox',['firefox'])
if not P(base,'l420.json').is_file() or os.environ.get('XDG_SESSION_TYPE')!='wayland':plain()
if len(sys.argv)!=1:sys.exit(2)
env=dict(os.environ)
for k in ('GALLIUM_DRIVER','LIBGL_ALWAYS_SOFTWARE','MESA_LOADER_DRIVER_OVERRIDE','MOZ_WEBRENDER_SOFTWARE'):
 env.pop(k,None)
env.update(MOZ_WEBRENDER='1',MOZ_ENABLE_WAYLAND='1',LD_LIBRARY_PATH='/usr/lib/firefox:'+base+'/lib',GBM_BACKENDS_PATH=base+'/lib/gbm',__EGL_VENDOR_LIBRARY_FILENAMES=base+'/l420.json')
try:
 with socket.socket(socket.AF_UNIX,socket.SOCK_STREAM) as sock:
  sock.settimeout(2)
  sock.connect('/run/klvv-ff22.sock')
  if sock.recv(1)!=b'G':plain()
except OSError:plain()
os.execve(ff,[ff],env)
