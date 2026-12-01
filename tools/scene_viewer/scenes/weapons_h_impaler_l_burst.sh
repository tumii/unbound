#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-09-16-03 Impaler model reads poorly (limb spin, silhouette)
# A heavy suit with the impaler L in the large slot (4), holding fire for 1200ms from 100ms: long
# enough to empty its 6-round magazine at the 150ms burst interval (shots at 100/250/400/550/700/850ms)
# and well into the 850ms reload after the 6th shot. Back camera, along the spin axis (forward), so the
# crossbow's limb spin (one step per shot, ccw looking along forward) reads as a turning silhouette.
# 110ms: one limb-step in, one bolt out. 270/420ms: mid-burst, two and three bolts in the air (side
# shots, out/side). 900ms: magazine empty, the limbs frozen at the last spin angle. 1500/1650ms: still
# reloading: the freeze holds. s_*: the S (dual crossbow) silhouette on a medium, back and side.
# Wrong: any limb motion between shots, a limb jump larger than one step, a spin still advancing after
# the magazine empties, a single bolt in the air at 420ms.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_h_impaler_l_burst}"
V=bazel-bin/tools/scene_viewer/scene_viewer
"$V" \
    --out "$out/back" \
    --map flat \
    --suit heavy \
    --weapons sword,pistol,chaingun_s,disc_launcher_m,impaler_l \
    --camera back \
    --distance 3000 \
    --size 1280x720 \
    --do "switch:4@0,fire_hold:1200@100" \
    --at 110,270,420,900,1500,1650
"$V" \
    --out "$out/side" \
    --map flat \
    --suit heavy \
    --weapons sword,pistol,chaingun_s,disc_launcher_m,impaler_l \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do "switch:4@0,fire_hold:1200@100" \
    --at 270,420
for camera in back side; do
    "$V" \
        --out "$out/s_$camera" \
        --map flat \
        --suit medium \
        --weapons sword,impaler_s,chaingun_s \
        --camera "$camera" \
        --distance 3000 \
        --size 1280x720 \
        --do "switch:1@0" \
        --at 600
done
