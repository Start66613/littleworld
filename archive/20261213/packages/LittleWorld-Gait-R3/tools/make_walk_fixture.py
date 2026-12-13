#!/usr/bin/env python3
"""Make a separate host-only route fixture. Does not edit original sources."""
import argparse
from pathlib import Path
MARK='    if (exercise) result=exercise_scenes(out);'
PROBE="    /* Host-only art QA: one legal living-room route. No image, pose,\n     * heading, shadow, cadence, shader, camera or frame index is set here.\n     * The ordinary walker will compute the direction and present pixels.\n     * We never mount this fixture in a production or interactive build. */\n    if (getenv(\"LW_ART_GAIT\") && !exercise) {\n        if (!w->caps.experiment || w->caps.camera || w->state.people[1].room) return 89;\n        lw_life_t *sim=(lw_life_t *)(void *)w;\n        lw_life_person_t *p=&sim->state.people[1];\n        lw_life_plan_t *route=&sim->plan[1];\n        int direction=atoi(getenv(\"LW_ART_GAIT\"));\n        if (direction<2 || direction>9) return 90;\n        const lw_v6_room_point_t centre={658,461};\n        /* 2 S, 3 W, 4 E, 5 N, 6 SW, 7 SE, 8 NW, 9 NE. */\n        const signed char axes[8][2]={{0,1},{-1,0},{1,0},{0,-1},{-1,1},{1,1},{-1,-1},{1,-1}};\n        int rx=axes[direction-2][0]*67,ry=axes[direction-2][1]*67;\n        p->seat=0;\n        p->x=(int16_t)(centre.x-rx);p->y=(int16_t)(centre.y-ry);\n        route->segment_start=(lw_v6_room_point_t){p->x,p->y};\n        route->route_index=0;route->segment_q8=0;route->walk_ms=0;\n        route->route.length=1;\n        route->route.point[0]=(lw_v6_room_point_t){(int16_t)(centre.x+rx),(int16_t)(centre.y+ry)};\n        route->goal=route->route.point[0];\n        lw_life_phase(sim,1,LW_PHASE_WALK,0);\n        if (!lw_life_verify(sim)) return 91;\n        printf(\"DIRECTIONAL_ART_QA actor=1 from=%d,%d to=%d,%d\\n\",p->x,p->y,route->goal.x,route->goal.y);\n    }\n"

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('input',type=Path,help='Read-only host/v6_host.c from the reviewed branch')
    ap.add_argument('output',type=Path,help='New temporary v6_host_probe.c, outside source')
    a=ap.parse_args()
    if a.output.is_symlink() or a.output.exists(): ap.error('Output must be a fresh path')
    h=a.input.read_text(encoding='utf8')
    include='#include "lw_v6_runtime.h"'
    if h.count(MARK)!=1 or h.count(include)!=1: ap.error('Host version mismatch')
    code=h.replace(include,include+'\n#include "lw_v6_life_internal.h"').replace(MARK,PROBE+MARK)
    with a.output.open('x',encoding='utf8',newline='\n') as f: f.write(code)
    print('Test only. Re-link instead of v6_host.c in an offline, isolated host test; do not ship.')
if __name__=='__main__':main()
