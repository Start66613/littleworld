#!/usr/bin/env python3
"""Extract only camera-matched pet crops and records from a host-only QA run."""
import argparse,json
from pathlib import Path
from PIL import Image

def extract(directory,trace,dest):
    if dest.exists() or dest.is_symlink():raise ValueError('Choose a new directory')
    dest.mkdir(parents=True)
    samples=[];draw=[]
    with trace.open('r',encoding='utf-8',errors='ignore')as f:
        for line in f:
            if line.startswith('WAKE_DRAW,'):
                entry=list(map(int,line.strip().split(',')[1:]))
                if len(entry)!=5:raise ValueError('Unknown probe')
                draw.append(entry)
            if not line.startswith('BED_QA,'):continue
            row=list(map(int,line.strip().split(',')[1:]))
            if len(row)!=10:raise ValueError('Unknown camera')
            samples.append(row)
            index=row[0]
            with Image.open(directory/f'frame-{index:06}.bmp')as im:
                if im.size!=(1024,600):raise ValueError('Expected a 1024 by 600 host frame')
                im.crop((721,300,984,467)).save(dest/f'{index:04}.png')
    if not samples:raise ValueError('No cat transition recorded')
    for name,items in [('samples',samples),('draw',draw)]:
        with (dest/(name+'.json')).open('x',encoding='utf-8')as f:json.dump(items,f)
    print('samples',len(samples),'drawn',len(draw))

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('frames',type=Path)
    p.add_argument('probe_stdout',type=Path)
    p.add_argument('new_crop_directory',type=Path)
    a=p.parse_args()
    extract(a.frames,a.probe_stdout,a.new_crop_directory)
if __name__=='__main__':main()
