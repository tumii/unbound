#!/usr/bin/env bash
# PLAN-utility-arm-rig, playtest step 6: a medium in front of an enemy flag. At 2000mm the arm
# leans halfway toward the flag's pole below the cloth; at 1400mm it grabs on the first tick and
# pulls the flag in over 300ms. Correct: after the grab the flag rides behind the head, upright,
# pole down, and nothing of it shows in first person. Wrong: the flag in view; the pole horizontal;
# a pop longer than one frame after 300ms.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_f_flag_reach}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/reach" \
    --suit medium \
    --flag-ahead 2000 \
    --camera side \
    --size 1280x720 \
    --at 50

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/grab" \
    --suit medium \
    --flag-ahead 1400 \
    --camera side \
    --size 1280x720 \
    --at 0,100,200,300,400

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/first" \
    --suit medium \
    --flag-ahead 1400 \
    --camera first \
    --size 1280x720 \
    --at 400
