#!/usr/bin/env python3
"""Generate a camera-only host test source for the shelf transaction."""
import argparse,hashlib
from pathlib import Path
MARK='                if (frame_bmp(out,name)) {result=7;break;}'
GATE=r'''                /* Camera-only audit. No calls to a planner, no actor writes,
                 * no forcing a shelf transaction or exposing any book text. */
                const lw_life_pose_t pose=lw_life_pose(w,1);
                const lw_life_plan_t *q=&w->plan[1];
                const bool watch=pose.kind==LW_CEL_TAKE || pose.kind==LW_CEL_PUT ||
                    (pose.kind==LW_CEL_READ && (q->phase_ms<=4600u ||
                                               q->duration_ms-q->phase_ms<1700u)) ||
                    (t>=10900u && t<13000u) || (t>=51500u && t<53700u);
                const bool keep=w->caps.camera==0 && pose.room==0 && watch;
                printf("READ_QA,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%u,%u,%u\n",
                    frames,t+50u,w->caps.camera,pose.room,(unsigned)q->phase,
                    q->phase_ms,q->duration_ms,(unsigned)pose.kind,pose.x,pose.y,
                    (unsigned)pose.frame,(unsigned)pose.reading,(unsigned)keep);
                if (keep && frame_bmp(out,name)) {result=7;break;}'''

def create(src,dest):
    host=src.read_text('utf8')
    if hashlib.sha256(host.encode()).hexdigest()!='0d3d54224931b206dd9c2060b0b227b9c3e53a2dbc14599213b811495655879b':
        raise ValueError('Use stock host/v6_host.c')
    if dest.exists() or dest.is_symlink() or host.count(MARK)!=1:
        raise ValueError('Use a fresh test source')
    with dest.open('xb')as f:f.write(host.replace(MARK,GATE).encode())

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('source',type=Path)
    ap.add_argument('output',type=Path)
    a=ap.parse_args()
    create(a.source,a.output)
if __name__=='__main__':main()
