from pathlib import Path
from struct import pack
import os,zlib,hashlib,subprocess,sys
src=Path(sys.argv[1]).resolve()
target=Path(sys.argv[2]).resolve()
if (target/'life').exists() or (target/'rooms').exists():raise SystemExit('Use fresh fixture only')
exec(Path(sys.argv[3]).read_text().split('exe,card,out=')[0])
(target/'life').mkdir()
(target/'life/actors.lwa6').write_bytes(bank())
(target/'rooms').mkdir()
for name in ('kitchen-day','kitchen-dusk','kitchen-night','bedroom'):
 payload=pack('<H',0x6b2d)*(1024*600)
 (target/'rooms'/(name+'.lwrm')).write_bytes(pack('<4sHHII',b'LRM1',1024,600,len(payload),zlib.crc32(payload))+payload)
for phase,git_hash,plate_hash in [('day','de376d0dd890fa23dd97f8a1d74a580ea74aa9ec','e284d8e72c71d0fefa9cfab3c51f24c7f91b391835ca342a937b9c46530fe644'),('night','d310c77143a276030279c8accbf8e32c4038a9ee','de662fdb38b53bc53c9feca49f01f69f6c50b6052a3baa8b164cdb054c1ab792')]:
 png=src/('courtyard-'+phase+'.png')
 assert subprocess.check_output(['git','hash-object',str(png)]).decode().strip()==git_hash
 rgb=subprocess.check_output(['magick',str(png),'-depth','8','rgb:-'])
 assert len(rgb)==3*1024*600
 raw=bytearray(pack('<8sHHI',b'LWSR0001',1024,600,0))
 for r,g,b in zip(rgb[::3],rgb[1::3],rgb[2::3]):
  raw+=pack('<H',((r>>3)<<11)|((g>>2)<<5)|(b>>3))
 digest=hashlib.sha256(raw).hexdigest()
 print('V6 plate',phase,digest)
 assert digest==plate_hash
 (target/'weather'/('courtyard-bench-empty-'+phase+'.lwr')).write_bytes(raw)
