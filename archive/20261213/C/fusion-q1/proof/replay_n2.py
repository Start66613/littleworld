"""Offline Windows N2 replay. Run against a clean I3 or N2 build of the optional audit target."""
from pathlib import Path as P
import hashlib,csv,json,re,subprocess as sp,os,sys,argparse
from PIL import Image
import numpy as np
ap=argparse.ArgumentParser()
for k in ('repo','vs','build','card','stage','actors','out'): ap.add_argument('--'+k,type=P,required=True)
args=ap.parse_args()
for path in [args.repo,args.vs,args.build,args.card,args.stage,args.actors,args.out]:
 assert path.is_absolute() and path.resolve()==path
for path in [args.repo,args.build,args.card,args.stage,args.actors]:
 assert path.is_dir() and not args.out.is_relative_to(path)
assert not args.out.exists()
r=args.repo
a=args.card
d=args.out.parent
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def git(*cmd):
 return sp.check_output(['git','--no-optional-locks',*cmd],cwd=r).decode('utf8').strip()
def content(rev,rel):
 return sp.check_output(['git','--no-optional-locks','show',rev+':'+rel],cwd=r).decode('utf8')
prior='f0ac15d332b14d65f756c52e55f09f66867f681a'
candidate='9e6e78403302734cc7745b5691c5aa51ced5e8c9'
assert git('rev-parse','HEAD') in (prior,candidate) and not git('status','--porcelain')
import ast,json,csv
from collections import Counter
def link_qa(review,kind,repo,build,texts):
 assert kind.isascii() and kind.replace('-','').replace('_','').isalnum()
 assert all(P(s).name==s and s.endswith('.c') for s in texts)
 out=review/kind
 assert not out.exists() and review.is_dir() and not review.is_symlink()
 out.mkdir();obj=out/'obj';obj.mkdir()
 ui=repo/'firmware/components/lw_ui/src'
 vs=args.vs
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

q1diag="\n#include \"src/display/lv_display_private.h\"\n#include <string.h>\n#define QA_LIMIT 1280\ntypedef struct {unsigned count, peak, overflow;lv_area_t boxes[LV_INV_BUF_SIZE];} check_damage_queue_t;\ntypedef struct {unsigned tick,requested,raw,after,raw_jump,after_jump,explicit_full,wind,miss,px;} record_t;\nstatic bool qa_active, qa_wind_pair;\nstatic lv_area_t qa_split_a,qa_split_b;\nstatic check_damage_queue_t qa_real,qa_old;\nstatic record_t qa_samples[QA_LIMIT+8];\nstatic unsigned qa_frame,qa_begin;\nvoid qa_pair_begin(lv_area_t a, lv_area_t b){qa_split_a=a;qa_split_b=b;qa_wind_pair=true;}\nvoid qa_pair_end(void){qa_wind_pair=false;}\nstatic void qa_area(check_damage_queue_t *q,lv_area_t a) {\n    if(a.x1<0)a.x1=0;\n    if(a.y1<0)a.y1=0;\n    if(a.x2>1023)a.x2=1023;\n    if(a.y2>599)a.y2=599;\n    if(a.x2<a.x1||a.y2<a.y1)return;\n    for(unsigned i=0;i<q->count;++i){\n        lv_area_t t=q->boxes[i];\n        if(a.x1>=t.x1 && a.y1>=t.y1 && a.x2<=t.x2 && a.y2<=t.y2)return;\n    }\n    if(q->count>=LV_INV_BUF_SIZE){\n        ++q->overflow;\n        if(q==&qa_real) {\n            unsigned now=lv_tick_get()-qa_begin;\n            for(unsigned k=0;k<=q->count;++k) {\n                const lv_area_t b=k==q->count?a:q->boxes[k];\n                fprintf(stderr,\"[queue-box] %u,%u,%d,%d,%d,%d\\n\",now,k,b.x1,b.y1,b.x2,b.y2);\n            }\n        }\n        q->count=0;\n        a=(lv_area_t){0,0,1023,599};\n    }\n    q->boxes[q->count++]=a;\n    if(q->count>q->peak)q->peak=q->count;\n}\nstatic void qa_view(lv_event_t *e) {\n    if(!qa_active || qa_frame>=QA_LIMIT+6)return;\n    lv_display_t *disp=lv_display_get_default();\n    record_t *row=qa_samples+qa_frame;\n    lv_event_code_t code=lv_event_get_code(e);\n    if(code==LV_EVENT_INVALIDATE_AREA){\n        const lv_area_t *current=lv_event_get_param(e);\n        if(!current)return;\n        if(qa_real.count!=disp->inv_p) ++row->miss;\n        if(current->x1==0 && current->y1==0 && current->x2==1023 && current->y2==599)++row->explicit_full;\n        ++row->requested;\n        qa_area(&qa_real,*current);\n        if(qa_wind_pair) {\n            qa_area(&qa_old,qa_split_a);qa_area(&qa_old,qa_split_b);\n            ++row->wind;\n        } else qa_area(&qa_old,*current);\n    }\n    if (code==LV_EVENT_REFR_READY) {\n        row->tick=lv_tick_get()-qa_begin;\n        row->raw=qa_old.peak;row->after=qa_real.peak;\n        row->raw_jump=qa_old.overflow;row->after_jump=qa_real.overflow;\n        if(qa_real.count||row->requested)++qa_frame;\n        memset(&qa_old,0,sizeof(qa_old));memset(&qa_real,0,sizeof(qa_real));\n    }\n}\nstatic void qa_mark(unsigned n) {\n    record_t *p=qa_samples+n;\n    fprintf(stderr,\"[q1] %u,%u,%u,%u,%u,%u,%u,%u,%u\\n\",p->tick,p->requested,p->raw,p->after,p->raw_jump,p->after_jump,p->explicit_full,p->wind,p->miss);\n}\nextern int qa_frame_check(int, unsigned);\nstatic int queue_test(void){\n    const char *sample=getenv(\"LW_LOCAL_RAW_ONLY\");\n    const bool redraw=sample==NULL||sample[0]!='1';\n    for(unsigned i=0;i<8;++i){v5_host_test_advance(100);yield_io();}\n    lv_display_add_event_cb(lv_display_get_default(),qa_view,LV_EVENT_INVALIDATE_AREA,NULL);\n    lv_display_add_event_cb(lv_display_get_default(),qa_view,LV_EVENT_REFR_READY,NULL);\n    unsigned different=0, max_px=0, bad=0;\n    qa_begin=lv_tick_get();qa_active=true;\n    for(unsigned i=0;i<QA_LIMIT;++i){\n        v5_host_test_advance(25);\n        if((i%16)==15)yield_io();\n        if(redraw) {\n            unsigned now=lv_tick_get();qa_active=false;\n            qa_frame_check(0,i);\n            lv_obj_invalidate(lv_screen_active());lv_refr_now(NULL);\n            unsigned n=(unsigned)qa_frame_check(1,i);\n            if (n){if (bad<4)fprintf(stderr,\"[q1-diff] %u,%u\\n\",i,n);++bad;}\n            if(n>max_px)max_px=n;\n            different+=n;\n            if(lv_tick_get()!=now) return 1;\n            qa_active=true;\n        }\n    }\n    qa_active=false;\n    for(unsigned i=0;i<qa_frame;++i)qa_mark(i);\n    fprintf(stderr,\"[q1-summary] %u,%u,%u,%u,%u,%u\\n\",qa_begin,lv_tick_get()-qa_begin,redraw?QA_LIMIT:0,bad,different,max_px);\n    return 0;\n}\n"
q1pixels="\n/* Test-only, no resident screenshot storage in shipping build. */\nint qa_frame_check(int compare, unsigned phase) {\n    (void)phase;\n    static uint16_t snapshot[sizeof(s_frame)/sizeof(s_frame[0])];\n    if (!compare) {memcpy(snapshot,s_frame,sizeof(s_frame)); return 0;}\n    if (!memcmp(snapshot,s_frame,sizeof(s_frame)))return 0;\n    int n=0;\n    unsigned lo=1024,hi=0,top=600,bottom=0,old=0,fresh=0;\n    for (unsigned i=0;i<sizeof(s_frame)/sizeof(s_frame[0]);++i) {\n        if(snapshot[i]==s_frame[i]) continue;\n        if (!n){old=snapshot[i];fresh=s_frame[i];}\n        ++n;unsigned x=i%1024,y=i/1024;\n        if (x<lo)lo=x;if (x>hi)hi=x;\n        if (y<top)top=y;if(y>bottom)bottom=y;\n    }\n    fprintf(stderr,\"[pixel-audit] %u,%d,%u,%u,%u,%u,%u,%u\\n\",phase,n,lo,top,hi,bottom,old,fresh);\n    return n;\n}\n"

src=r/'firmware/components/lw_ui/src'

def make_control(home,version,label):
 block={}
 ui='firmware/components/lw_ui/src/'
 code=content(version,ui+'lw_v52_scene_nav.h').replace('#pragma once','')
 code=code.replace('#include "lw_v52_thresholds.inc"',content(version,ui+'lw_v52_thresholds.inc'))
 for name in ('lw_v51_courtyard.c','lw_v51_room.c'):
  block[name]=content(version,ui+name).replace('#include "lw_v52_scene_nav.h"',code)
 start='static int exercise_scenes(const char *out)'
 mark='    if (frame_bmp(out,"04-yard") || sky!=w->state.sky) return 1;'
 host=content(version,'host/v6_host.c')
 assert host.count(start)==host.count(mark)==1
 host=host.replace(start,q1diag+'\n'+start).replace(mark,mark+'\n    if (queue_test()) return 1;')
 block['audit_probe.c']=content(version,'tools/art_native_audit/audit_probe.c').replace('#include "v6_host.c"',host)
 block['host_display.c']=content(version,'host/host_display.c')+'\n'+q1pixels
 return link_qa(home,label,r,args.build,block)[1]
def queue_trial(native,tag,wmo,hour,redraw=True):
 test=native.parent;out=test/tag;assert not out.exists()
 stage=args.stage;actors=args.actors
 env={**os.environ,'LW_ART_STAGE':str(stage),'LW_ART_ACTORS':str(actors),'LW_ART_TRACE':'','LW_LOCAL_RAW_ONLY':'0' if redraw else '1'}
 z=sp.run([str(native),'--life-check',str(a),str(out),'35','1','61212',str(wmo),str(hour),'0'],cwd=test,env=env,stdout=sp.PIPE,stderr=sp.STDOUT,timeout=130,creationflags=sp.CREATE_NO_WINDOW|sp.BELOW_NORMAL_PRIORITY_CLASS)
 msg=z.stdout.decode('utf8',errors='replace')
 if z.returncode:print(msg[-900:]);z.check_returncode()
 assert 'errors=0/0' in msg and 'PASS scene sequence' in msg
 keys=['tick','requests','peak_old','peak_new','overflow_old','overflow_new','explicit','wind_pairs','sync_disagreement']
 payload=[dict(zip(keys,map(int,s.split('] ')[1].split(',')))) for s in msg.splitlines()if s.startswith('[q1] ')]
 assert payload
 with (test/(tag+'.csv')).open('x',newline='',encoding='ascii')as f:
  wt=csv.DictWriter(f,fieldnames=keys);wt.writeheader();wt.writerows(payload)
 def total(k):return sum(v[k]for v in payload)
 fields=['baseline_tick','duration_ms','forced','failed_redraw','n_pixels','max_delta']
 answer=dict(zip(fields,map(int,re.search(r'\[q1-summary\] ([0-9,]+)',msg)[1].split(','))))
 answer.update(dict(tag=tag,wmo=wmo,hour=hour,events=len(payload),**{k:total(k) for k in keys[3:]}))
 answer['peak_new']=max(x['peak_new'] for x in payload);answer['peak_old']=max(x['peak_old'] for x in payload)
 answer['old_times']=[z['tick']for z in payload if z['overflow_old']]
 answer['new_times']=[z['tick']for z in payload if z['overflow_new']]
 for name,fields in [('pixel-audit','phase,pixels,x1,y1,x2,y2,old,fresh'),('queue-box','tick,index,x1,y1,x2,y2')]:
  items=[s.split('] ')[1] for s in msg.splitlines()if s.startswith('['+name+'] ')]
  if items:(test/(tag+'-'+name+'.csv')).write_text(fields+'\n'+'\n'.join(items)+'\n','ascii')
 answer['unexpected']=re.findall(r'\[q1-diff\] ([\d,]+)',msg)
 print('result',answer,flush=True)
 (test/(tag+'.json')).write_text(json.dumps(answer,indent=2),'utf8')
 return answer

args.out.mkdir()
versions=[make_control(args.out,ver,tag)for ver,tag in [(prior,'baseline'),(candidate,'door2')]]
report=[]
for case,wmo,hour in [('dry-base',0,12),('snow-base',71,10),('storm-base',95,20),('snow-night-base',71,22),('wet-base',61,14)]:
 result=[queue_trial(exe,case,wmo,hour,True) for exe in versions]
 assert result[1]['failed_redraw']==0 and result[1]['forced']==1280
 for name in ['01-living.bmp','04-yard.bmp']:
  with Image.open(args.out/'baseline'/case/name)as p,Image.open(args.out/'door2'/case/name)as q:
   assert np.array_equal(np.asarray(p)[530:580,32:172],np.asarray(q)[530:580,32:172])
 report.append({'case':case,'control':result[0],'candidate':result[1]})
(args.out/'verification.json').write_text(json.dumps(report,indent=2),'utf8')
print('PASS: 6400 full-vs-local comparisons; both 140x50 button regions agree in the source pair.')
