#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The boom blaster, 1280x720, mid detail (--suit-model body) and mesh mode. Output:
# <out>/<run>/<model>/<camera>/.
# Run "fire": the heavy draws the boom blaster (slot 4) at 0 and fires at 600 at a light standing
# 3 m ahead on the flat test floor (16 x 16 m, so 5 m of open floor lie behind the light); frames at
# 0 (hung), 300 (held), 600, 640, 680, 760 (the cluster at about 0, 2.8, 5.6 and 11 m) and 900 (the
# light flying), from the side, the front and the back, plus one first-person frame at 640, a wide
# free camera from the side of the line, and the light's own eye looking back at the heavy.
# Run "jump": the heavy looks 85 degrees down and fires at the floor at its feet at 600 (a boom
# jump needs that steep an aim: the parts bounce as points); frames at 600 to 800.
# Run "mortar": the mortar held and hung, for its rounded long edges.
# Correct: a broad, flat charcoal slab on the large arm, hanging across the back without touching
# the tubes or the utility arm and held without entering the body; the shot is a dark translucent
# cluster of seven spheres, one in the centre and six around it, growing and fading as it flies,
# denser where they overlap, with no tracer; the light is thrown away from the heavy unhurt; shot
# at the floor the spheres bounce back up through the heavy and it rises. The mortar is a box whose
# four long edges are rounded, its flat front and rear faces unchanged.
# Wrong: a gun through the body or a tube; a hole in the middle of the cluster; a tracer behind a
# sphere; the light not moving; no lift off the floor shot; a cube-looking mortar.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/boom-blaster"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

blaster="sword,chaingun_s,disc_launcher_m,pistol,boom_blaster,railgun"
mortar="sword,chaingun_s,disc_launcher_m,pistol,mortar,railgun"

for model in body mesh; do
    for camera in side front back; do
        "$V" --map flat --out "$out/fire/$model/$camera" --suit heavy --suit-model "$model" \
            --weapons "$blaster" --agent suit=light,x=3000 --camera "$camera" \
            --do "switch:4@0,fire@600" --at 0,300,600,640,680,760,900 --size 1280x720 "$@"
        "$V" --map flat --out "$out/jump/$model/$camera" --suit heavy --suit-model "$model" \
            --weapons "$blaster" --camera "$camera" --do "switch:4@0,look:0,-85@0,fire@600" \
            --at 600,620,640,660,700,800 --size 1280x720 "$@"
        "$V" --map flat --out "$out/mortar/$model/$camera" --suit heavy --suit-model "$model" \
            --weapons "$mortar" --camera "$camera" --do "switch:4@0" --at 0,600 \
            --size 1280x720 "$@"
    done
    "$V" --map flat --out "$out/fire/$model/first" --suit heavy --suit-model "$model" \
        --weapons "$blaster" --agent suit=light,x=3000 --camera first \
        --do "switch:4@0,fire@600" --at 640 --size 1280x720 "$@"
done
"$V" --map flat --out "$out/fire/wide" --suit heavy --suit-model mesh --weapons "$blaster" \
    --agent suit=light,x=3000 --camera free --camera-frame world --camera-at 1500,-9000,2500 \
    --look-at 1500,0,1200 --do "switch:4@0,fire@600" --at 600,640,680,720,800,900 \
    --size 1280x720 "$@"
"$V" --map flat --out "$out/fire/target_eye" --suit light --suit-model mesh --camera first \
    --agent "suit=heavy,x=3000,yaw=180,weapons=sword;chaingun_s;disc_launcher_m;pistol;boom_blaster;railgun" \
    --do "1:aim_at:0@0,1:switch:4@0,1:fire@600" --at 600,620,640,660,700,800 --size 1280x720 "$@"
