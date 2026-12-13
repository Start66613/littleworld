#!/usr/bin/env python3
"""Extract only the shelf/cast crop and timing metadata; no page text or screenshots shared."""
import argparse,json
from pathlib import Path
from PIL import Image

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('capture_folder',type=Path)
    p.add_argument('host_stdout',type=Path)
    p.add_argument('fresh_crops_directory',type=Path)
    arg=p.parse_args()
    output=arg.fresh_crops_directory
    lines=arg.host_stdout.read_text('utf8',errors='ignore').splitlines()
    trace=[list(map(int,line.split(',')[1:])) for line in lines if line.startswith('READ_QA,')]
    if len(trace)!=1100 or any(len(row)!=13 for row in trace):raise ValueError('Watch 55 s at 20 Hz')
    output.mkdir()
    (output/'trace.json').write_text(json.dumps(trace))
    for row in trace:
        if row[-1]!=1:continue
        j=row[0]
        if j<0 or j>=1100:raise ValueError('Outside recording')
        with Image.open(arg.capture_folder/f'frame-{j:06}.bmp')as im:
            if im.size!=(1024,600):raise ValueError('Expected 1024 x 600')
            im.crop((722,183,950,455)).save(output/f'{j:04}.png')
if __name__=='__main__':main()
