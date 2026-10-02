#!/usr/bin/env bash
# PLAN-suit-mesh-pipeline, criteria 4 and 10 (moving and looking up): each suit with
# `--suit-model mesh`, seen from the side at 1280x720 and 1920x1080, holding its largest hand-held
# gun (the light's small grenade launcher, switch:2; the medium's and heavy's medium chaingun,
# switch:3). Output: <out>/<suit>_<size>_<shot>/.
# - stride: walking forward on the ground from 200 ms, sampled at 150 ms (standing, the frame before
#   it moves) and at 400, 550, 700 and 850 ms (mid-stride, as far as the animation on main moves
#   the legs while walking).
# - look_up: standing, the look raised to +89 degrees at 200 ms, sampled at 150 ms (level, the
#   frame before the change) and at 600 ms (settled).
# Correct: every part follows its bone exactly as the boxes and tubes of `--suit-model body` did;
# the meshes stay attached at shoulders, elbows, hips and knees in every frame; a limb does not
# twist visibly; the head and visor follow the look, the torso stays one form from the shoulders
# to the hips while it bends. Wrong: a gap or a step at a joint; a limb mesh pointing another way
# than its segment; a part inside-out. Extra arguments after the output directory go to the scene
# viewer (`--suit-model body` shows the same shots with the primitive body). Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/suit_mesh_b_stride_and_look_up}"
shift || true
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
            --out "$out/${suit}_${size}_stride" \
            --suit "$suit" \
            --weapons "$weapons" \
            --camera side \
            --distance 3500 \
            --size "$size" \
            --suit-model mesh \
            --do "switch:${largest_slot}@0,move:f:800@200" \
            --at 150,400,550,700,850 \
            "$@"
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_${size}_look_up" \
            --suit "$suit" \
            --weapons "$weapons" \
            --camera side \
            --distance 3500 \
            --size "$size" \
            --suit-model mesh \
            --do "switch:${largest_slot}@0,look:0,89@200" \
            --at 150,600 \
            "$@"
    done
done
