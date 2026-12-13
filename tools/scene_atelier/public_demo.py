#!/usr/bin/env python3
"""Create a separate PUBLIC demo using the final art overlay. Refuses any
real personal card. Does not write to either source or the physical board.
"""
import argparse,json,sys,shutil,tempfile,hashlib,zlib
from pathlib import Path

def compose(public,overlay,out):
    if out.exists() or out.is_relative_to(public) or out.is_relative_to(overlay):
        raise ValueError("Use a fresh output folder outside the sources")
    inventory = public/'card-assets.json'
    if (not inventory.resolve().is_relative_to(public) or
        hashlib.sha256(inventory.read_bytes()).hexdigest()!='46c67c258c12146ba1ae26156ad3dbe594f6c20a2005d0e593071e25a241874f'):
        raise ValueError("This command requires the exact reviewed 104-resource PUBLIC fixture")
    if any(p.is_symlink() for p in public.rglob('*')):
        raise ValueError("Public test fixture must not contain symlinks")
    if any((public/i).exists() for i in ('life','rooms','photos','journal','books')) or any(public.rglob('*.lwph')):
        raise ValueError("Public demonstration fixture required. Do not supply a live or private card.")
    from package_v52_weather import write_manifests,verify_manifests
    if verify_manifests(public):raise ValueError("Invalid source demo inventory")
    root=json.loads((public/'card-assets.json').read_text(encoding='utf-8'))
    src={i['file']:i for i in root['resources']}
    modes={k:r['pet_layout'] for k,r in src.items() if 'pet_layout' in r}
    origins={k:r['origin'] for k,r in src.items()}
    entry=json.loads((overlay/'scene-art.json').read_text(encoding='utf-8'))
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        d=Path(tmp)/'staged'
        shutil.copytree(public,d)
        for row in entry['resources']:
            rel=row['file']
            if not (overlay/rel).resolve().is_relative_to(overlay.resolve()) or not (d/rel).resolve().is_relative_to(d.resolve()):raise ValueError("Bad path")
            if rel in src and row['source']!=src[rel]['sha256']:raise ValueError("Wrong source: "+rel)
            if rel not in src and rel not in ('daily-room.lwr','daily-room-day.lwr','daily-room-night.lwr'):raise ValueError("Not a public render: "+rel)
            if hashlib.sha256((overlay/rel).read_bytes()).hexdigest()!=row['result']:raise ValueError("Bad proof: "+rel)
            shutil.copyfile(overlay/rel,d/rel)
            origins[rel]=origins.get(rel,'public-v4')+'+camellia-house'
        write_manifests(d,origins,modes,src)
        errs=verify_manifests(d)
        if errs:raise ValueError(str(errs))
        d.rename(out)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('tools','public','overlay','out'):p.add_argument(n,type=Path)
    a=p.parse_args();sys.path.insert(0,str(a.tools.resolve(strict=True)))
    compose(a.public.resolve(strict=True),a.overlay.resolve(strict=True),a.out.resolve())
