#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The wrist laser goes off while the left hand is busy and comes back on its own, seen from the
# side and in first person at 1280x720. Each case has three shots: beam on, hand busy, beam back.
#   shotgun/  medium, laser held, the shotgun (switch:1) fired at 300 ms; at 290 ms the beam leaves
#             the back of the left hand along the aim; at 750 ms the left fist works the broken
#             breech with no beam; at 1400 ms the beam is back.
#   pistol/   medium, laser held, the pistol fired at 300 ms and reloaded at 350 ms; at 290 ms the
#             beam; at 850 ms the left fist holds the magazine with no beam; at 1600 ms the beam is
#             back.
#   switch/   medium, laser held, chaingun S (switch:2) then chaingun M (switch:3 at 400 ms); at
#             390 ms the beam; at 480 ms the draw runs with no beam; at 700 ms the beam is back.
#   melee/    medium, laser held, chaingun S drawn, sword swung at 300 ms; at 290 ms the beam; at
#             400 ms the fist sweeps with the swing and no beam; at 700 ms the beam is back.
#   lance/    heavy, mortar drawn (switch:4, its laser always on, no laser key), speed lance held
#             out from 700 to 1300 ms; at 600 ms the mortar beam; at 900 ms the lance out with no
#             beam on the lance hand; at 1500 ms the mortar beam is back.
# Wrong: any beam in a busy shot (pointing forward from the breech, sweeping with the fist,
# running along the view from the lance hand, in first person a line from the screen edge or a
# second bright line beside the lance tip); no beam in a beam-on or beam-back shot. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/human_hands_d_laser_busy}"
size=1280x720
for camera in side first; do
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$camera/shotgun" \
        --suit medium --weapons sword,shotgun,chaingun_s,chaingun_m,none,none --laser \
        --camera "$camera" --size "$size" \
        --do "switch:1@0,fire@300" \
        --at 290,750,1400
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$camera/pistol" \
        --suit medium --weapons sword,pistol,chaingun_s,chaingun_m,none,none --laser \
        --camera "$camera" --size "$size" \
        --do "switch:1@0,fire@300,reload@350" \
        --at 290,850,1600
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$camera/switch" \
        --suit medium --weapons sword,pistol,chaingun_s,chaingun_m,none,none --laser \
        --camera "$camera" --size "$size" \
        --do "switch:2@0,switch:3@400" \
        --at 390,480,700
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$camera/melee" \
        --suit medium --weapons sword,pistol,chaingun_s,chaingun_m,none,none --laser \
        --camera "$camera" --size "$size" \
        --do "switch:2@0,melee@300" \
        --at 290,400,700
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$camera/lance" \
        --suit heavy --weapons speed_lance,shotgun,chaingun_s,disc_launcher_m,mortar \
        --camera "$camera" --size "$size" \
        --do "switch:4@0,melee_hold:600@700" \
        --at 600,900,1500
done
