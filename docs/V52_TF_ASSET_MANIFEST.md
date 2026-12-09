# Little World V5.2 final TF manifest

`python tools/package_v52_weather.py NEW_DIRECTORY` creates the demo card
under `NEW_DIRECTORY/littleworld/`. Run
`python tools/package_v52_weather.py --verify NEW_DIRECTORY/littleworld`
to check missing, unlisted, changed files and wet-paint metadata without writing
to the card. Compare a fresh card or immutable copy: a played card can contain
local state that was never part of the distribution. The reserved `device/`
tree is never packaged or read by the verifier; do not publish local state.

`card-assets.json` describes the **assembled** files (excluding itself), with
sizes, SHA-256, types, and placement/anchors where defined. It is distinct from
`docs/v52/weather-assets.json`, the production ledger for overlay source art.
The intentional precedence is recorded per file: base assets remain on
collisions (including ordinary rain with painted-in pets); overlay storm art
wins because its face animation and independent pets are registered to that
painting. The original paired animation is copied separately as needed.

The little-endian 40-byte `weather/wet-layout.bin` is the runtime subset:
`LWWP0001`, then 4 fixed records (rain day, rain night, storm day, storm night).
Each record is CRC32 of the expected LWR byte range, a mode byte and 3 zero padding bytes.
Modes: 0 unknown, 1 pets already painted, 2 pets rendered live, 3 live pets and
aligned authored face/bench overlays. Keep mode 3 only for locally verified
geometry matching the supplied animation. Custom card generators can call
`write_manifests` with explicit modes; arbitrary art must not inherit a mode
from its filename. Runtime checks CRC32 on the card worker, once per successful
load, with no extra full-frame allocation. This is a compatibility check, not
cryptographic authentication. Offline verification uses SHA-256 for every file.

A missing/malformed index is supported as a legacy card (the six old sampled
signatures). If a new index is valid but the plate bytes differ, the firmware
keeps the painting and avoids potentially doubled pets/mismatched overlays.
A dry scene doesn't read the wet index. Old firmware can ignore both metadata
files entirely. No source artwork is changed.
