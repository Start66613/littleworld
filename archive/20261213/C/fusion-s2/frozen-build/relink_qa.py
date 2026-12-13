from pathlib import Path as P
import os, sys, re, subprocess as sp, shutil

import ast,json,csv
from collections import Counter
def link_qa(review,kind,repo,build,texts):
 assert kind.isascii() and kind.replace('-','').replace('_','').isalnum()
 assert all(P(s).name==s and s.endswith('.c') for s in texts)
 out=review/kind
 assert not out.exists() and review.is_dir() and not review.is_symlink()
 out.mkdir();obj=out/'obj';obj.mkdir()
 ui=repo/'firmware/components/lw_ui/src'
 vs=P(r'C:\Program Files\Microsoft Visual Studio\2022\Community')
 vc=vs/'VC/Auxiliary/Build/vcvars64.bat'
 assert vc.is_file()
 cmd=P(os.environ['SystemRoot'])/'System32/cmd.exe'
 env=dict(os.environ)
 raw=sp.check_output([str(cmd),'/d','/c','call vcvars64.bat >nul && (set INCLUDE & set LIB & set PATH)'],cwd=vc.parent,encoding='mbcs',errors='replace',creationflags=sp.CREATE_NO_WINDOW)
 for rec in raw.splitlines():
  if '=' in rec:
   key,value=rec.split('=',1)
   if key.upper() in {'INCLUDE','LIB','LIBPATH','PATH'}:env[key.upper()]=value
 cache=(build/'CMakeCache.txt').read_text('utf8').splitlines()
 def tool(tag):
  f=P(next(k.split('=',1)[1] for k in cache if k.startswith(tag+':FILEPATH=')))
  assert f.is_file() and f.resolve().is_relative_to(vs.resolve())
  return f
 cc=tool('CMAKE_C_COMPILER');ld=tool('CMAKE_LINKER')
 ninja=(build/'build.ninja').read_text('utf8').splitlines()
 def options(item,key):
  st=next(i for i,line in enumerate(ninja) if line.startswith('build ') and 'LittleWorldArtAudit' in line and item+':' in line)
  raw=next(k.split(' = ',1)[1] for k in ninja[st+1:st+10] if k.startswith('  '+key+' = '))
  assert '$' not in raw
  return [item.replace('\\"','"') for item in raw.split()]
 def run(args):
  with (out/'build.log').open('ab') as f:
   z=sp.run([str(i) for i in args],cwd=obj,env=env,stdout=f,stderr=sp.STDOUT,creationflags=sp.CREATE_NO_WINDOW)
  if z.returncode:
   print((out/'build.log').read_text('mbcs',errors='replace')[-1800:],flush=True);z.check_returncode()

 alt={}
 for leaf,content in texts.items():
  unit=obj/leaf;unit.write_text(content,'utf8',newline='\n')
  target=leaf+'.obj'
  defs=options(target,'DEFINES');includes=options(target,'INCLUDES')
  assert all(k.startswith('-D') for k in defs) and all(k.startswith(('-I','-external:I')) or k=='-external:W0' for k in includes)
  run([cc,'/nologo','/std:c11','/utf-8','/O2','/Ob2','/MD','/DNDEBUG','/DWIN32','/D_WINDOWS','/W3','/c',*defs,*includes,'/FI'+str(repo/'tools/art_native_audit/audit_gate.h'),'/Fo'+str(obj/target),unit])
  alt[target]=obj/target
 linkrow=next(line for line in ninja if line.startswith('build LittleWorldArtAudit.exe: '))
 objects=[build/o for o in linkrow.split(' | ')[0].split() if o.endswith('.obj')]
 assert len(objects)>50 and all(o.is_file() and o.resolve().is_relative_to(build.resolve()) for o in objects)
 assert all(sum(obj1.name==name for obj1 in objects)==1 for name in alt)
 items=[alt.get(o.name,o) for o in objects]
 for lib in options('LittleWorldArtAudit.exe','LINK_LIBRARIES'):
  assert lib.lower().endswith('.lib') and not lib.startswith('/')
  if '\\' in lib or (build/lib).exists():
   base=build/lib
   assert base.is_file() and base.resolve().is_relative_to(build.resolve());items.append(base)
  else:items.append(lib)
 rsp=obj/'link.rsp';rsp.write_text('\n'.join('"'+str(i)+'"' for i in items)+'\n',encoding='ascii')
 binary=out/'NativeLocalReview.exe'
 run([ld,'/nologo','/machine:x64','/INCREMENTAL:NO','/subsystem:console','/OUT:'+str(binary),'@'+str(rsp)])
 print('built QA-only',kind,len(objects),'objects',binary.stat().st_size,flush=True)

 return out,binary
