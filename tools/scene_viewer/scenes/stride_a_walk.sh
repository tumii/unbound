#!/usr/bin/env bash
# PLAN-stride-and-surface-lean, criterion 10 (walking): each suit holds its largest hand-held gun
# (the light's small grenade launcher, the medium's and heavy's medium chaingun) at a level look on
# the open drop map (`--spawn-xy 60000,0`), at 1280x720 and 1920x1080. Output:
# <out>/<suit>_<size>_<shot>/.
# - walk_forward (side view): walking forward from 200 ms, sampled every 80 ms from 1200 to 1840
#   ms, so the settled stride is seen at about every quarter of its cycle (the cadence depends on
#   the suit's walking speed; pick the frames nearest phase 0, 1/4, 1/2 and 3/4).
# - walk_sideways (front view from 6 m, both feet and the ground in frame): walking to the right,
#   sampled likewise; a side step: the right foot reaches out to the right, the left closes up to
#   at most its rest place beside it.
# Correct: the feet step along the travel direction, one foot down while the other swings and
# lifts; the feet below the knees; the knees bent forward a little; no leg through the other; the
# upper body, gun and hands as when standing but a few centimetres lower (the walking knee bend).
# Wrong: both feet lifted or both down through the whole cycle; a knee bent backward; the legs
# crossing (an X from the front). Extra arguments after the output directory go to the
# scene viewer (`--body-motion off` shows the rigid legs). Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/stride_a_walk}"
shift || true
at="1200,1280,1360,1440,1520,1600,1680,1760,1840"
for suit in light medium heavy; do
    if [[ "$suit" == light ]]; then
        weapons="melee,pistol,grenade_launcher_s,none,none,none"
        largest_slot=2
    else
        weapons="melee,pistol,chaingun_s,chaingun_m,none,none"
        largest_slot=3
    fi
    for size in 1280x720 1920x1080; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_${size}_walk_forward" \
            --suit "$suit" \
            --weapons "$weapons" \
            --camera side \
            --distance 3500 \
            --size "$size" \
            --map drop \
            --spawn-xy 60000,0 \
            --do "switch:${largest_slot}@0,move:f:1800@200" \
            --at "$at" \
            "$@"
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_${size}_walk_sideways" \
            --suit "$suit" \
            --weapons "$weapons" \
            --camera front \
            --distance 6000 \
            --size "$size" \
            --map drop \
            --spawn-xy 60000,0 \
            --do "switch:${largest_slot}@0,move:r:1800@200" \
            --at "$at" \
            "$@"
    done
done
