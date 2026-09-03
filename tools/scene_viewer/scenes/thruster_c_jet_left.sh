#!/usr/bin/env bash
# PLAN-jetpack-blast Phase B, playtest step 4 shot C: jet left -- left
# shoulder off, right shoulder + back firing, outlets turned to blow right.
# Run `bazel build //tools/scene_viewer` first.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/thruster_c_jet_left}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera back \
    --distance 3000 \
    --size 1280x720 \
    --do "jet:800@0,move:l:800@0" \
    --at 300
