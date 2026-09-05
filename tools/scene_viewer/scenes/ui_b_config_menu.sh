#!/usr/bin/env bash
# PLAN-scene-viewer-hud-menus playtest step 3 shot B: the settings menu on
# its dim backdrop. UNBOUND_CONFIG_DIR points at a fresh scratch directory so
# the menu's per-domain load/save-as combos are identical across machines
# (openConfigMenu lists that directory's files). Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary
# (never builds it itself -- see STATUS.md "Scene viewer" for why it must
# run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ui_b_config_menu}"
export UNBOUND_CONFIG_DIR
UNBOUND_CONFIG_DIR="$(mktemp -d)"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default \
    --menu config \
    --size 1280x720 \
    --at 0
