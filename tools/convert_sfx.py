"""Bake provenance-pinned Little World sound effects for the TF card."""
import argparse
from array import array
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import wave

RATE = 22050

# Path, source key, in/out in seconds, peak cap, nominal RMS for loops,
# high-pass and low-pass in Hz. One-shots are gain matched and gently faded.
JOBS = [
    ("weather/rain.wav", "rain", 3.2, 20.3, .16, .016, 150, 6500),
    ("weather/thunder.wav", "thunder", 0, 7.6, .43, None, 65, 4000),
    ("weather/wind.wav", "wind", 1.2, 17.3, .12, .010, 140, 5200),
    ("weather/birds.wav", "birds", 0, .33, .20, None, 180, 8000),
    ("sfx/cat-meow.wav", "cat", 0.04, 0.38, 0.23, None, 185, 6800),
    ("sfx/cat-meow-2.wav", "cat-2", 0, 0.66, 0.24, None, 190, 7000),
    ("sfx/cat-meow-3.wav", "cat-3", 6.58, 6.93, 0.21, None, 200, 6600),
    ("sfx/dog-bark.wav", "dog", 0.396, 0.665, 0.165, None, 210, 4700),
    ("sfx/dog-bark-2.wav", "dog-2", 2.02, 2.31, 0.15, None, 210, 4700),
    ("sfx/dog-bark-3.wav", "dog-3", 3.68, 3.96, 0.148, None, 210, 4700),
    ("sfx/door-open.wav", "door", 0, 1.15, .26, None, 95, 6500),
    ("sfx/door-close.wav", "door", 2.18, 2.75, .28, None, 95, 6500),
    ("sfx/click.wav", "click", 0, .12, .12, None, 160, 6000),
    ("sfx/notify.wav", "notify", 0, .72, .20, None, 170, 7800),
    ("sfx/rain-drop.wav", "rain-drop", 3.07, 3.34, .105, None, 170, 7000),
    ("sfx/water-drop.wav", "water-drop", .265, .60, .15, None, 150, 7000),
    ("sfx/slime-hop.wav", "slime-hop", 1.18, 1.40, .18, None, 120, 6400),
    ("sfx/splash.wav", "splash", 0, 1.0, .25, None, 120, 6200),
    ("sfx/step-water.wav", "step-water", .10, .64, .21, None, 110, 6200),
]

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def read_samples(ffmpeg, path, start, end, high, low):
    result = subprocess.check_output([
        ffmpeg, "-v", "error", "-ss", str(start), "-i", str(path),
        "-t", str(end-start), "-af", f"highpass=f={high},lowpass=f={low}",
        "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-",
    ])
    x = array("f", result)
    if sys.byteorder == "big":
        x.byteswap()
    if len(x) < .04 * RATE:
        raise ValueError(f"clip too short: {path.name}")
    return x

def fades(x):
    for start, count, direction in [(0, min(88,len(x)//6), 1),
                                     (len(x)-1, min(440,len(x)//6), -1)]:
        for i in range(count):
            x[start+i*direction] *= i/count
    return x

def crossfade(x):
    n = RATE
    if len(x) < 3*n:
        raise ValueError("loop needs at least three seconds of source")
    y = x[n:-n]
    for i in range(n):
        t = i/(n-1)
        y.append(x[len(x)-n+i]*(1-t) + x[i]*t)
    return y

def render(ffmpeg, src_dir, output, rows):
    results = []
    for rel,k,start,end,cap,rms,high,low in JOBS:
        src = rows[k]
        if src["license"] != "CC0-1.0":
            raise ValueError(f"unexpected license: {k}")
        path = src_dir / src.get("input", k + ".mp3")
        if sha(path) != src["sha256"]:
            raise ValueError(f"source checksum mismatch: {path.name}")
        override = src.get("trim")
        if override:
            start, end = override
        x = read_samples(ffmpeg,path,start,end,high,low)
        x = crossfade(x) if rms else fades(x)
        peak = max(map(abs,x))
        if not math.isfinite(peak) or peak < .0002:
            raise ValueError(f"no audio activity: {rel}")
        gain = cap/peak if not rms else min(cap/peak, rms/math.sqrt(sum(v*v for v in x)/len(x)))
        data = array("h",(round(v*gain*32767) for v in x))
        info = {"file":rel,"bytes":0,"seconds":round(len(x)/RATE,3),
                "peak_dbfs":round(20*math.log10(max(map(abs,data))/32768),1),
                "loop":bool(rms),"trim_seconds":[start,end],
                "source_page":src["page"],"author":src["author"],"license":src["license"],
                "input":path.name,"source_sha256":src["sha256"],"source_url":src["download"]}
        if sys.byteorder == "big":
            data.byteswap()
        dest = output/rel
        dest.parent.mkdir(exist_ok=True,parents=True)
        with wave.open(str(dest),"wb") as f:
            f.setparams((1,2,RATE,0,"NONE","not compressed"))
            f.writeframes(data.tobytes())
        info["bytes"] = dest.stat().st_size
        info["sha256"] = sha(dest)
        results.append(info)
    return results

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--ffmpeg",default="ffmpeg")
    p.add_argument("--sources",type=Path,required=True)
    p.add_argument("--source-index",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    args=p.parse_args()
    rows=json.loads(args.source_index.read_text(encoding="utf-8"))
    items=render(args.ffmpeg,args.sources,args.output,rows)
    print(json.dumps({"total_bytes":sum(x["bytes"] for x in items),
      "total_credits":0, "format":"PCM s16le / 22050 Hz / mono", "items":items},indent=2))
