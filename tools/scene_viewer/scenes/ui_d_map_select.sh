#!/usr/bin/env bash
# PLAN-scene-viewer-hud-menus playtest step 3 shot D: the map-select screen
# (bird's-eye camera, spawn zones, the funnel "Loadout" panel at its first
# stage, the join prompt, the disabled "Spawn Here" button) over the testbed
# map. Run `bazel build //tools/scene_viewer //maps:all` first; this only
# runs the already-built binary (never builds it itself -- see STATUS.md
# "Scene viewer" for why it must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ui_d_map_select}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map bazel-bin/maps/testbed.fpsmap \
    --menu map-select \
    --size 1280x720 \
    --at 0
