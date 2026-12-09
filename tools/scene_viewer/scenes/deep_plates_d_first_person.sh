#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# First person: each suit in first person with the default suit model (mesh), holding its small gun
# (chaingun_s, switch:2), at 1280x720 and 1920x1080. Output: <out>/<suit>_<size>_<pose>/.
# - level: a level look, shot at 400 ms.
# - look_down: the look lowered to -60 degrees at 500 ms, shots at 450 and 900 ms: the forearms
#   come into view below the gun.
# Correct: the forearm plates visible and on the outside of each forearm (the light's 60 % band
# away from the body, the medium's and heavy's all around); the hands on the grip as before.
# Wrong: plates on the inside of a forearm, a plate cutting the gun or the hand, a forearm lit
# from inside.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/deep_plates_d_first_person"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    if [[ "$suit" == light ]]; then
        weapons="sword,pistol,chaingun_s,none,none,none"
    else
        weapons="sword,pistol,chaingun_s,chaingun_m,none,none"
    fi
    for size in 1280x720 1920x1080; do
        base="$out/${suit}_${size}"
        "$V" --out "${base}_level" --suit "$suit" --weapons "$weapons" --camera first \
            --size "$size" --do "switch:2@0" --at 400 "$@"
        "$V" --out "${base}_look_down" --suit "$suit" --weapons "$weapons" --camera first \
            --size "$size" --do "switch:2@0,look:0,-60@500" --at 450,900 "$@"
    done
done
