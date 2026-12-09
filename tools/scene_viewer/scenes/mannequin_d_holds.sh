#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The arms holding guns (measured, not promised) -- each suit with the weapon lists of
# body_motion_a_standing_pitch.sh, holding its largest hand-held gun (the light's small grenade
# launcher, switch:2; the medium's and heavy's medium chaingun, switch:3) and then the pistol
# (switch:1), seen from the front and the side at 300 ms (after the switch), at 1280x720 and
# 1920x1080. Output: <out>/<suit>_<weapon>_<camera>_<size>/. Correct: the ball hands at the grips,
# the elbows bent outward and down, the guns outside the body. Known and accepted: a held gun or a
# hand may touch the chest or the other hand; weapon grips are not seated inside the hand
# ellipsoids. Extra arguments after the output directory go to the scene viewer. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
# The script passes `--suit-model body` itself (the scene viewer defaults to mesh); a later
# `--suit-model` among the extra arguments overrides it.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/mannequin/mannequin_d_holds"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for suit in light medium heavy; do
    if [[ "$suit" == light ]]; then
        weapons="sword,pistol,grenade_launcher_s,none,none,none"
        largest=grenade_launcher_s
        largest_slot=2
    else
        weapons="sword,pistol,chaingun_s,chaingun_m,none,none"
        largest=chaingun_m
        largest_slot=3
    fi
    for held in "${largest}:${largest_slot}" "pistol:1"; do
        name="${held%%:*}"
        slot="${held##*:}"
        for camera in front side; do
            for size in 1280x720 1920x1080; do
                bazel-bin/tools/scene_viewer/scene_viewer \
                    --out "$out/${suit}_${name}_${camera}_${size}" \
                    --suit "$suit" \
                    --weapons "$weapons" \
                    --camera "$camera" \
                    --size "$size" \
                    --do "switch:${slot}@0" \
                    --at 300 \
                    --suit-model body \
                    "$@"
            done
        done
    done
done
