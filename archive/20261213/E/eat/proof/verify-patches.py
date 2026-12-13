"""Verify the three-patch stack on a throwaway Git index, without checkout or branch edits.
Usage: python verify-patches.py PATH_TO_AN_ISOLATED_2EC07C4_CHECKOUT
"""
from pathlib import Path
import subprocess,sys,tempfile,hashlib,os,json
def verify(repo,parts,manifest,dir):
    env=dict(os.environ)
    for k in ('GIT_DIR','GIT_WORK_TREE','GIT_INDEX_FILE','GIT_COMMON_DIR','GIT_ALTERNATE_OBJECT_DIRECTORIES','GIT_OBJECT_DIRECTORY'):
        env.pop(k,None)
    def g(*args,data=None):
        return subprocess.check_output(['git','-c','core.autocrlf=false','--no-optional-locks',*args],cwd=repo,env=env,input=data,timeout=120).decode('utf8').strip()
    here=Path(dir).resolve()
    obj=here/'objects';obj.mkdir()
    src=Path(g('rev-parse','--git-common-dir'))
    if not src.is_absolute():src=repo/src
    env.update(GIT_INDEX_FILE=str(here/'isolated.index'),GIT_OBJECT_DIRECTORY=str(obj),GIT_ALTERNATE_OBJECT_DIRECTORIES=str((src/'objects').resolve()))
    def require(value,label):
        if not value:raise ValueError(label)
    a5=manifest['base_tree']
    g('read-tree',a5)
    require(g('write-tree')==a5,'2ec07c4 source tree')
    results=[]
    def apply(row,rev):
        p=parts[row['path']]
        require(hashlib.sha256(p).hexdigest()==row['sha256'],row['path'])
        opt=['apply','--cached']+(['--reverse'] if rev else [])
        g(*opt,'--check','--whitespace=error-all','-',data=p)
        g(*opt,'--whitespace=error-all','-',data=p)
        actual=g('write-tree')
        require(actual==row['parent_tree' if rev else 'tree'],row['path']+' tree')
        results.append([row['path'],'reverse' if rev else 'forward',actual])
    for row in manifest['series']:apply(row,False)
    for row in reversed(manifest['series']):apply(row,True)
    return results
if __name__=='__main__':
    base=Path(__file__).resolve().parent
    manifest=json.loads((base/'manifest.json').read_text(encoding='utf-8'))
    parts={f:(base/f).read_bytes()for f in manifest['sha256']}
    for f,buf in parts.items():
        if hashlib.sha256(buf).hexdigest()!=manifest['sha256'][f]:raise ValueError(f)
    if os.name=='nt' and Path(tempfile.gettempdir()).resolve().drive.upper()=='C:':
        raise RuntimeError('Set TEMP, TMP and TMPDIR to an existing non-C: temporary directory first.')
    with tempfile.TemporaryDirectory(prefix='lw-meal-verify-') as work:
        for rec in verify(Path(sys.argv[1]).resolve(),parts,manifest,work):print(*rec)
