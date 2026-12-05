#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A medium suit, seen from the side and the front at 1280x720 and 1920x1080, in four moments:
#   laser/   the small gun (switch:2) held with the wrist laser on (laser held from 300 ms), at 800
#            ms: the left arm points along the aim with a closed fist; a small player-coloured stud
#            on the back of the left hand, the beam leaving its front face without crossing the
#            hand.
#   melee/   the sword swung (switch:0, fire at 300 ms), at 330, 360 and 400 ms: the left fist
#            travels with the swing, pointing along it.
#   reload/  the pistol (switch:1) fired once at 100 ms and reloaded at 150 ms (a 1 s magazine
#            reload), at 650 ms (reload progress 0.5): the left fist holds the magazine just ahead
#            of its knuckles.
#   reload_shotgun/  the shotgun (switch:1) fired at 300 ms, at 390, 750 and 1110 ms (10 %, 50 % and
#            90 % of its 900 ms cooldown): the left fist, back of the hand up, at the broken breech.
# Wrong: the beam crossing the fingers; the laser stud floating off the hand; a palm-up
# or open hand at the shotgun's breech; the hand detached from
# the forearm; the magazine inside the hand. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/human_hands_b_laser_melee_reload}"
weapons=sword,pistol,chaingun_s,chaingun_m,none,none
for size in 1280x720 1920x1080; do
    for camera in side front; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/$size/$camera/laser" \
            --suit medium --weapons "$weapons" --camera "$camera" --size "$size" \
            --do "switch:2@0,laser:1000@300" \
            --at 800
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/$size/$camera/melee" \
            --suit medium --weapons "$weapons" --camera "$camera" --size "$size" \
            --do "switch:0@0,fire@300" \
            --at 330,360,400
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/$size/$camera/reload" \
            --suit medium --weapons "$weapons" --camera "$camera" --size "$size" \
            --do "switch:1@0,fire@100,reload@150" \
            --at 650
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/$size/$camera/reload_shotgun" \
            --suit medium --weapons sword,shotgun,chaingun_s,chaingun_m,none,none \
            --camera "$camera" --size "$size" \
            --do "switch:1@0,fire@300" \
            --at 390,750,1110
    done
done
