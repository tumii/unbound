#!/usr/bin/env bash
# A medium in front of an enemy flag. At 2000mm the arm stands up behind the head and its hand
# swings over the helmet toward the flag; at 1400mm it grabs on the first tick and pulls the flag
# in: on the grab the flag flies to the hand, which turns back into the carry over 300ms. Correct:
# after the grab the flag rides behind the head, upright, pole down, and nothing of it shows in
# first person. Wrong: the flag in view; the pole horizontal; a pop longer than one frame after 300ms.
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
