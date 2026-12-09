#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Shoulder thruster flames while jetting straight back, mesh model, self view high, 1280x720: per
# suit (light, medium, heavy), team 0, once in first person and once in third person, jet and back
# held with no up/down, shot at 700, 1000 and 1300 ms.
# Output: <out>/<suit>_<camera>/.
# Correct: both shoulder orbs lit with their flames pointing forward past the shoulders; in first
# person two flames enter the view from the left and right edges; in third person the flames run
# along the outside of the arms, clear of the shoulder balls.
# Wrong: no flame at all, or a flame through a shoulder ball. Over-corrected: a flame crossing the
# screen centre, or an orb visibly far from its shoulder. Extra arguments after the output
# directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/shoulder-pass-slide/thruster_shoulder_pass_a_jet_back"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    for camera in first third; do
        "$V" --out "$out/${suit}_${camera}" --ego-team 0 --map flat --spawn-xy 0,0 --suit "$suit" \
            --suit-model mesh --self-view high --camera "$camera" --size 1280x720 \
            --do "jet:1500@0,thrust_z:u:300@0,move:b:1500@0,look:0,0@0" \
            --at 700,1000,1300 "$@"
    done
done
