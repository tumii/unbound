#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A light suit with the grapple faces a 300 mm pole 8 m straight ahead (--pole 8000), holds F for
# 600 ms from 200 ms and releases aiming level at the pole, so the hook flies a short arc and holds
# on the pole's side. From 950 ms it skis (ski held) and strafes right while its view is steered
# round the pole, so the pre-tensioned rope swings it into an orbit about the pole. Shots from a
# fixed world camera 16 m off the pole at suit height, on the 400 m floor: 1300 ms (attached, the
# agent starting to swing out), then 2000, 2600, 3200, 3800 and 4400 ms around the orbit, 5000 ms
# (about one full lap since the hook held), plus close/ at 5000 ms for the arc. Correct: the rope
# stays straight while it clears the pole; once the agent passes behind the face the hook holds on,
# the rope leaves the pole on a tangent and winds round it as a pink arc that grows as the agent
# goes round; the hook head is a small lighter-pink ball at the rope's end. Wrong: the rope cutting
# straight through the pole, an arc floating off the pole's surface, no winding by 5000 ms, the hook
# appearing on the pole the instant F is released. Over: the rope flickering between wrapped and
# straight from shot to shot, or snapping on a clear line.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

acts="throw_hold:600@200,ski:5000@950,move:r:5000@950,look:0.0,0@950,look:1.5,0@1050,"\
"look:5.4,0@1150,look:10.4,0@1250,look:16.2,0@1350,look:23.3,0@1450,look:32.3,0@1550,"\
"look:44.1,0@1650,look:58.9,0@1750,look:74.8,0@1850,look:88.5,0@1950,look:99.7,0@2050,"\
"look:108.9,0@2150,look:116.5,0@2250,look:122.9,0@2350,look:128.5,0@2450,"\
"look:133.8,0@2550,look:139.0,0@2650,look:145.0,0@2750,look:151.9,0@2850,"\
"look:159.8,0@2950,look:169.0,0@3050,look:179.1,0@3150,look:-170.1,0@3250,"\
"look:-159.3,0@3350,look:-149.1,0@3450,look:-139.7,0@3550,look:-130.8,0@3650,"\
"look:-121.9,0@3750,look:-112.8,0@3850,look:-103.9,0@3950,look:-95.0,0@4050,"\
"look:-85.7,0@4150,look:-76.3,0@4250,look:-66.9,0@4350,look:-57.2,0@4450,"\
"look:-47.4,0@4550,look:-37.4,0@4650,look:-27.2,0@4750,look:-16.8,0@4850,"\
"look:-6.3,0@4950"

out="${1:-/tmp/unbound_sv/grapple_e_pole_wrap}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map flat \
    --suit light \
    --arm-item grapple \
    --pole 8000 \
    --camera free \
    --camera-frame world \
    --camera-at 8000,-16000,1000 \
    --look-at 8000,0,1000 \
    --size 1280x720 \
    --do "$acts" \
    --at 1300,2000,2600,3200,3800,4400,5000
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/close" \
    --map flat \
    --suit light \
    --arm-item grapple \
    --pole 8000 \
    --camera free \
    --camera-frame world \
    --camera-at 10500,-2500,3000 \
    --look-at 8000,0,1500 \
    --size 1280x720 \
    --do "$acts" \
    --at 5000
