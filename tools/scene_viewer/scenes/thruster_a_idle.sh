#!/usr/bin/env bash
# PLAN-jetpack-blast Phase B, playtest step 4 shot A: idle -- dim outlets, no
# flames. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary (never builds it itself -- see STATUS.md "Scene
# viewer" for why it must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/thruster_a_idle}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera back \
    --distance 3000 \
    --size 1280x720 \
    --at 500
