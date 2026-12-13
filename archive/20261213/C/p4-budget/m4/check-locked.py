
import pathlib,sys,yaml,hashlib,json
from idf_component_tools.hash_tools.validate import validate_hash_eq_hashdir
top=pathlib.Path.cwd()
cache=pathlib.Path(sys.argv[1]).resolve(strict=True)
items=yaml.safe_load((top/'stage/firmware/dependencies.os.lock').read_text('utf8'))
expected=items['dependencies'];assert len(expected)==19
res={};size=0
for name,spec in expected.items():
 if name=='idf': continue
 key=name.replace('/','__')
 candidate=key+'_'+spec['version']+'_'+spec['component_hash'][:8]
 location=cache/candidate
 assert location.resolve(strict=True)==location and location.parent==cache
 validate_hash_eq_hashdir(location,spec['component_hash'])
 checks=json.loads((location/'CHECKSUMS.json').read_bytes())
 assert checks['algorithm']=='sha256'
 for item in checks['files']:
  source=location/item['path']
  assert source.resolve(strict=True)==source and source.is_relative_to(location)
  assert source.stat().st_size==item['size'] and hashlib.sha256(source.read_bytes()).hexdigest()==item['hash']
  size+=item['size']
 res[key]={'name':name,'version':spec['version'],'digest':spec['component_hash'],'files':len(checks['files']),'directory':candidate}
 print('OK',key,spec['version'],len(checks['files']),flush=True)
print('OK',len(res),'components;',size,'bytes',flush=True)
(top/'locked-inventory.json').write_text(json.dumps(res,indent=2),'utf8')
