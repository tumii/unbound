#!/usr/bin/env bash
# PLAN-scene-viewer-hud-menus playtest step 3 shot A: the default HUD layout
# over a first-person view, jet and forward caps lit. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary
# (never builds it itself -- see STATUS.md "Scene viewer" for why it must
# run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ui_a_hud}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default \
    --suit medium \
    --camera first \
    --size 1280x720 \
    --do jet:400@0,move:f:400@0 \
    --at 300
