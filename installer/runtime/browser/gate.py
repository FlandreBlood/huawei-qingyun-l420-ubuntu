#!/usr/bin/python3 -I
"""One request, peer credentials only. Admit the packaged Firefox for its EGL startup."""
import os,sys,signal,fcntl,socket,struct,time,stat,select
from pathlib import Path as P
def require(expr):
 if not expr:raise SystemExit(1)
params=P('/sys/module/panfrost/parameters')
knob=params/'klvv_pid'
def read(name):
 return int((params/('klvv_'+name)).read_text())
def allow(n):
 knob.write_text(str(n)+'\n')
def is_user_app(pid,exe):
 p=P('/proc')/str(pid)
 try:
  uid=next(x for x in (p/'status').read_text().splitlines() if x.startswith('Uid:'))
  return uid.split()[1:]==['1000']*4 and (p/'exe').samefile(exe)
 except (OSError,StopIteration):return False
def stop(*_):
 raise SystemExit(2)
require(os.getuid()==0 and os.uname().release=='6.18.68-l420-rc21')
require(P('/sys/class/dmi/id/product_name').read_text().strip()=='HUAWEI QingYun L420 KLVV-W5821D')
require('lab.stage22=1' in P('/proc/cmdline').read_text().split())
require(P('/etc/l420-root-id').read_text().strip()=='L420-ROOT-@ROOT_UUID@')
app='/usr/lib/firefox/firefox-bin'
gnome='/usr/bin/gnome-shell'
for x in (app,gnome):
 st=os.stat(x)
 require(stat.S_ISREG(st.st_mode) and st.st_uid==0 and not st.st_mode & 0o022)
peer=socket.socket(fileno=0)
pid,uid,gid=struct.unpack('3i',peer.getsockopt(socket.SOL_SOCKET,socket.SO_PEERCRED,12))
require(uid==1000 and pid>1 and read('pass')==3 and read('failed')==0)
watch=select.poll()
watch.register(os.pidfd_open(pid),select.POLLIN)
def alive():
 return not watch.poll(0)
f=open('/run/klvv-ff22/gate.lock','w')
try:fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
except BlockingIOError:sys.exit(0)
old=read('pid')
require(old>1 and is_user_app(old,gnome))
oldfd=os.pidfd_open(old)
oldwatch=select.poll()
oldwatch.register(oldfd,select.POLLIN)
signal.signal(signal.SIGTERM,stop)
signal.signal(signal.SIGINT,stop)
peer.sendall(b'G')
end=time.monotonic()+1
while alive() and not is_user_app(pid,app) and time.monotonic()<end:
 time.sleep(.001)
if not alive() or not is_user_app(pid,app):sys.exit(0)
require(read('pid')==old and not oldwatch.poll(0) and is_user_app(old,gnome))
ok=False
try:
 allow(pid)
 end=time.monotonic()+9
 first=None
 while time.monotonic()<end and alive() and read('pid')==pid and not read('failed'):
  if not is_user_app(pid,app) or oldwatch.poll(0):break
  for info in P('/proc',str(pid),'fdinfo').glob('*'):
   try:
    if 'drm-driver:\tpanfrost' in info.read_text():
     if first is None:first=time.monotonic()
     ok=True;break
   except OSError:pass
  if first and time.monotonic()-first>=2.5:break
  time.sleep(.09)
finally:
 if read('pid')==pid:
  allow(old if not oldwatch.poll(0) and is_user_app(old,gnome) else 0)
 print('Firefox',pid,'panfrost',ok,'restore',read('pid'),'failed',read('failed'),flush=True)
