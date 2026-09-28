#!/usr/bin/env bash
# PLAN-weapon-muzzle-alignment, playtest step 4: a near aim point in third person. The medium
# looks 20 degrees down; the scripted aim point sits 10 m along that look ray from the eye
# (scene_runner's aimTargetFor), below the ground, so the crosshair ray meets the ground about
# 5 m ahead. 300 ms: before the shot -- the held chaingun M points from its firing position toward
# that aim point, a few degrees steeper than the view, not parallel to it. 420 ms: the round fired
# on the 410 ms tick leaves the ring-top barrel along the drawn gun and strikes the ground inside
# its first tick (~8 m per tick), so what shows is its impact/tracer on the line from the barrel
# toward the aim point, ahead and below the suit. Wrong: the gun level or parallel to the view
# while the round flies downward; the round leaving from between the barrels or from the chest.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_i_near_target_third_person}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --weapons melee,pistol,chaingun_m \
    --camera third \
    --size 1280x720 \
    --do "switch:2@0,look:0,-20@0,fire@400" \
    --at 300,420
