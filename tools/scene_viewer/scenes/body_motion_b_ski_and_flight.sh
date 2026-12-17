#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Skiing and flying: each suit holds its largest hand-held gun (the light's small grenade launcher,
# the medium's and heavy's medium chaingun) at a level look, at 1280x720 and 1920x1080. Output:
# <out>/<suit>_<weapon>_<size>_<shot>/.
# - ski (side view): the ski key held on the ground from 200 ms, sampled at 900 ms. Correct: the
#   knees bent forward, both feet on the ground on the dish, the pelvis, chest and head lower, the
#   gun level in the hands and outside the body.
# - fly_forward (side view): spawned in the air over the open drop map (`--map ubd_drop --spawn air
#   --spawn-xy 60000,0`, clear of any wall), jetting and moving forward from 0 ms, sampled at 600,
#   1000 and 1500 ms. Correct: the body leans forward into the flight about the shoulders, the
#   legs trailing behind; the head, shoulders and gun stay put.
# - fly_sideways (front view): the same, moving to the right. Correct: the body rolls toward the
#   travel side about the shoulders (the right key adds its own roll from the first frame), and
#   the straight legs swing away from the travel side: to the suit's left, about 35 degrees from
#   the body, along the plume (about 45 from vertical when hovering; travelling, the roll grows
#   with the speed, so the angle from vertical has no fixed value).
# Wrong in every shot: the pack, stowed guns or thrusters left behind the body; the gun inside the
# body; the hands off the gun. The flight speed a shot reaches depends on the suit; the lean is
# largest at 20 m/s. Extra arguments after the output directory go to the scene viewer
# (`--body-motion off` shows the rigid body). Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/body_motion_b_ski_and_flight"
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
    for size in 1280x720 1920x1080; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_${largest}_${size}_ski" \
            --suit "$suit" \
            --weapons "$weapons" \
            --camera side \
            --distance 3500 \
            --size "$size" \
            --do "switch:${largest_slot}@0,ski:1000@200" \
            --at 900 \
            "$@"
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_${largest}_${size}_fly_forward" \
            --suit "$suit" \
            --weapons "$weapons" \
            --camera side \
            --distance 3500 \
            --size "$size" \
            --map ubd_drop \
            --spawn air \
            --spawn-xy 60000,0 \
            --do "switch:${largest_slot}@0,jet:1600@0,move:f:1600@0" \
            --at 600,1000,1500 \
            "$@"
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_${largest}_${size}_fly_sideways" \
            --suit "$suit" \
            --weapons "$weapons" \
            --camera front \
            --distance 3500 \
            --size "$size" \
            --map ubd_drop \
            --spawn air \
            --spawn-xy 60000,0 \
            --do "switch:${largest_slot}@0,jet:1600@0,move:r:1600@0" \
            --at 600,1000,1500 \
            "$@"
    done
done
