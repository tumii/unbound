#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The speed lance's rings lighting with the wielder's own speed along the lance. Agent 1 (light,
# body #33ccff, drawn through the remote path) falls from 400 m looking straight down with the lance
# held out the whole scene (`1:fire_hold:9500@0`), so its speed along the lance rises through the
# light and medium one-shot speeds; the orbit camera follows it (`--camera-agent 1`). The traced
# fall speed is about 9.8, 32.4 and 62.6 m/s at the three shots; the light ring's threshold is
# crossed near 3.0 s, the medium's near 6.85 s. Shots: 1000 ms no ring lit; 3500 ms ring 0 (nearest
# the tip) glows; 8500 ms rings 0 and 1 glow, ring 2 dark. Every ring is in the agent's body colour,
# dark when unlit. The heavy ring is left to the unit tests and the playtest. Wrong: a ring lit at
# 1000 ms; the ring nearest the wielder lighting first; rings white or in another colour; a blade
# swing or trail. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary (run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/speed_lance_b"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer
"$V" --out "$out" --map flat --suit light \
    --agent "suit=light,team=2,x=0,y=4000,z=400000,pitch=-89,slot=0,weapons=speed_lance,body=#33ccff" \
    --do "1:fire_hold:9500@0" --camera side --camera-agent 1 --distance 4200 \
    --at 1000,3500,8500 --size 1280x720 "$@"
