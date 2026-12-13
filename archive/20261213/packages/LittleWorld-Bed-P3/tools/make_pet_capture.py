#!/usr/bin/env python3
"""Create a host-only cropped-in-time test copy. Never edit the input."""
import argparse
from pathlib import Path
MARK='                if (frame_bmp(out,name)) {result=7;break;}'
FILTER="                const lw_cat_life_t *pet=&lw_v52_cat_life;\n                const unsigned phase=(unsigned)pet->phase;\n                const uint32_t age=pet->phase==CAT_NAPPING ?\n                    lv_tick_get()-pet->nap_started : pet->elapsed;\n                /* Diagnostic camera gate only. All simulation ticks and\n                 * receipts are retained in the unmodified main loop. */\n                if (w->caps.camera==0 && (pet->phase==CAT_TO_BED ||\n                    (pet->phase==CAT_NAPPING && age<2350u) ||\n                    (pet->phase==CAT_FROM_BED && age<2450u))) {\n                    printf(\"BED_QA,%u,%u,%u,%u,%u,%d,%d,%u\\n\",frames,t+50u,\n                           phase,age,(unsigned)pet->authored_bed_entry,\n                           pet->path_from,pet->path_to,(unsigned)pet->left);\n                    if (frame_bmp(out,name)) {result=7;break;}\n                }"
WAKE="                const lw_cat_life_t *pet=&lw_v52_cat_life;\n                const unsigned phase=(unsigned)pet->phase;\n                const uint32_t age=pet->phase==CAT_NAPPING ?\n                    lv_tick_get()-pet->nap_started : pet->elapsed;\n                /* Diagnostic camera gate only. All simulation ticks and\n                 * receipts are retained in the unmodified main loop. */\n                if (w->caps.camera==0 && (\n                    (pet->phase==CAT_NAPPING && (age<2350u || age+1050u>=pet->duration)) ||\n                    (pet->phase==CAT_FROM_BED && age<2450u))) {\n                    printf(\"BED_QA,%u,%u,%u,%u,%u,%d,%d,%u\\n\",frames,t+50u,\n                           phase,age,(unsigned)pet->authored_bed_entry,\n                           pet->path_from,pet->path_to,(unsigned)pet->left);\n                    if (frame_bmp(out,name)) {result=7;break;}\n                }"
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('input',type=Path);ap.add_argument('output',type=Path)
    ap.add_argument('--wake',action='store_true')
    a=ap.parse_args()
    s=a.input.read_text('utf-8')
    if s.count(MARK)!=1 or s.count('#include "v6_host.h"')!=1:
        ap.error('Unexpected host source')
    if a.output.is_symlink() or a.output.exists():ap.error('Use a new output')
    s=s.replace('#include "v6_host.h"','#include "v6_host.h"\n#include "lw_v52_cat_life.h"')
    with a.output.open('x',encoding='utf8',newline='\n') as f:f.write(s.replace(MARK,WAKE if a.wake else FILTER))
if __name__=='__main__':main()
