
# Re-link two test-only translation units against the current compiled Windows audit.
import subprocess as sp,os,hashlib,re,sys,shutil
from pathlib import Path as P
from PIL import Image
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def run_review(folder,repo,build,card,stage,actors,hook,previous_source,kind):
 if kind not in ('stock','candidate','fail'):raise ValueError(kind)
 out=folder/kind
 assert not out.exists() and folder.is_dir() and not folder.is_symlink()
 out.mkdir();obj=out/'obj';obj.mkdir()
 ui=repo/'firmware/components/lw_ui/src'
 fixture=ui/'lw_v6_rooms_fixtures.c';art=ui/'lw_v6_food_art.inc'
 assert sha(fixture)=='c5801a80b8db6cc4bcd33528458f0ac8b9e2dffe54f50b337c70d0cae4e99fda' and sha(art)=='e7cc2f1a4baec9eb689c4d3eecb6c345d1b1cdf6a644db42b511928a41fef0c3'
 assert hashlib.sha256(previous_source.encode('utf8')).hexdigest()=='c8c979bbf8cfb53d11462866359f97244a8952331e59e976f3c3ef31a08f6ebd'
 assert sha(hook)=='eddb928d439df83aa959a825665b7c2ef75991af04d6660e1678930c0ef4132e'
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
 text=(repo/'host/v6_host.c').read_text('utf8')
 anchor='    if (frame_bmp(out,"02-kitchen") || sky!=w->state.sky) return 1;'
 assert text.count(anchor)==1
 seam='    {extern int lw_review_table(const char *); if (lw_review_table(out)) return 1;}'
 (obj/'v6_host.c').write_text(text.replace(anchor,anchor+'\n'+seam),'utf8',newline='\n')
 fx=previous_source if kind=='stock' else fixture.read_text('utf8')
 if kind=='fail':
  original=art.read_text('utf8')
  mark='table_art.pixels = lw_pixel_alloc(2u * TABLE_ART_SLOT_BYTES);'
  assert original.count(mark)==1
  (obj/art.name).write_text(original.replace(mark,'table_art.pixels = NULL; /* test-only allocation failure */'),'utf8',newline='\n')
 texts={fixture.name:fx+'\n'+hook.read_text('utf8'),'audit_probe.c':(repo/'tools/art_native_audit/audit_probe.c').read_text('utf8')}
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
 binary=out/'KitchenOnlyReview.exe'
 run([ld,'/nologo','/machine:x64','/INCREMENTAL:NO','/subsystem:console','/OUT:'+str(binary),'@'+str(rsp)])
 print('built QA-only',kind,len(objects),'objects',binary.stat().st_size,flush=True)
 env['LW_ART_STAGE']=str(stage);env['LW_ART_ACTORS']=str(actors);env['LW_ART_TRACE']=''
 for label,h in [('day',12),('night',22)]:
  directory=out/label
  with (out/(label+'.log')).open('xb') as f:
   proc=sp.run([str(binary),'--life-check',str(card),str(directory),'35','1','61212','0',str(h),'0'],env=env,cwd=obj,stdout=f,stderr=sp.STDOUT,timeout=120,creationflags=sp.CREATE_NO_WINDOW)
  msg=(out/(label+'.log')).read_text('utf8',errors='replace')
  if proc.returncode:print(msg[-550:]);proc.check_returncode()
  assert 'life/actors.lwa6' in msg and f'rooms/kitchen-{label}.lwrm' in msg
  assert '[meal-review] local scratch recipe transitions: PASS' in msg and 'errors=0/0' in msg
  files=sorted(directory.glob('qa-*.bmp'));assert len(files)==36
  ticks=re.findall(r'\[meal-timer\] \d+ to \d+ in (\d+) virtual ms',msg)
  assert len(ticks)==16
  print(kind,label,'captures',len(files),'steam periods',sorted(set(ticks)),'errors=0/0',flush=True)
  for f in files:
   if f.stem.endswith(('04-served','02-heat','00-empty','08-finished','09-clear')):
    with Image.open(f) as pic:pic.save(f.with_suffix('.png'))
