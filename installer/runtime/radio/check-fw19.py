#!/usr/bin/python3
# Run on L420. Only read public firmware and selected transport properties.
from pathlib import Path as P
import hashlib,re
p=P('/vendor/firmware/hi1105/pilot')
assert P('/sys/class/dmi/id/product_name').read_text().strip()=='HUAWEI QingYun L420 KLVV-W5821D'
assert P('/sys/module/kl_ufs_stage/parameters/faults').read_text().strip()=='0'
sets={}
for n in ('wifi_cfg','bfgx_cfg','bfgx_and_wifi_cfg'):
 data=(p/n).read_text(encoding='latin1')
 active=[s.strip() for s in data.splitlines() if s.strip() and not s.lstrip().startswith('@')]
 assert 'PARA_VERSION=Hi1105V100;' in active
 assert active[-1]==('PARA_WRITEM=2,0x50000e04,0;' if n=='bfgx_cfg' else 'QUIT;')
 paths={}
 for s in active:
  if not s.startswith('ADDR_FILE_FILES='):continue
  key,addr,path=s.rstrip(';').split(',')
  assert key=='ADDR_FILE_FILES=1' and P(path).parent==p
  f=P(path);b=f.read_bytes()
  assert b and f.name not in paths
  paths[f.name]=int(addr,0)
  print(n,f.name,len(b),hashlib.sha256(b).hexdigest())
 sets[n]=paths
assert set(sets['wifi_cfg'])=={'WL_ITCM.bin','PLAT_RAM_EXCEPTION.bin'}
assert set(sets['bfgx_cfg'])=={'VECTORS.bin','RAM_VECTOR.bin'}
assert sets['bfgx_and_wifi_cfg']=={**sets['wifi_cfg'],**sets['bfgx_cfg']}
ini=P('/vendor/etc/cfg_noah_nr_vb.ini').read_text(encoding='latin1')
for key, want in [('board_info.wlan_download_channel','pcie'), ('board_info.bfgx_download_channel','pcie'), ('baudrate','4000000'), ('buck_mode','0x0000')]:
 vals=[line.partition('=')[2].split(';')[0].split('#')[0].strip() for line in ini.splitlines() if line.partition('=')[0].strip()==key]
 assert vals==[want],key
 print(key+'='+want)
print('PASS 3 configurations reference 4 nonempty binaries, combined mapping matches; calibration not checked')
