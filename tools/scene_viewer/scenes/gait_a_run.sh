#!/usr/bin/env bash
# Running: each suit holds its largest hand-held gun (the light's small grenade launcher, the
# medium's and heavy's medium chaingun) at a level look on the open drop map (`--spawn-xy 60000,0`),
# at 1280x720. Output: <out>/<suit>_<shot>/.
# - run_forward (side view): running forward from 200 ms, sampled every 40 ms from 1200 to 1640 ms,
#   one cycle at top speed.
# - run_sideways (front view from 6 m, both feet and the ground in frame): running to the right,
#   sampled likewise.
# Correct: a run at about two strides a second, a long reach, heels kicking up behind, both feet in
# the air between landings; sideways a quick side run with the feet on their own sides; the upper
# body, gun and hands as when standing but a few centimetres lower. Wrong: fast scurrying or a walk;
# a knee bent backward; the legs crossing (an X from the front). Extra arguments after the output
# directory go to the scene viewer (`--body-motion off` shows the rigid legs). Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/gait_a_run}"
shift || true
at="1200,1240,1280,1320,1360,1400,1440,1480,1520,1560,1600,1640"
for suit in light medium heavy; do
    if [[ "$suit" == light ]]; then
        weapons="melee,pistol,grenade_launcher_s,none,none,none"
        largest_slot=2
    else
        weapons="melee,pistol,chaingun_s,chaingun_m,none,none"
        largest_slot=3
    fi
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${suit}_run_forward" \
        --suit "$suit" \
        --weapons "$weapons" \
        --camera side \
        --distance 3500 \
        --size 1280x720 \
        --map drop \
        --spawn-xy 60000,0 \
        --do "switch:${largest_slot}@0,move:f:1800@200" \
        --at "$at" \
        "$@"
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${suit}_run_sideways" \
        --suit "$suit" \
        --weapons "$weapons" \
        --camera front \
        --distance 6000 \
        --size 1280x720 \
        --map drop \
        --spawn-xy 60000,0 \
        --do "switch:${largest_slot}@0,move:r:1800@200" \
        --at "$at" \
        "$@"
done
