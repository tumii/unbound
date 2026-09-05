#!/usr/bin/env bash
# PLAN-scene-viewer-hud-menus playtest step 3 shot C: the loadout screen with
# its nine rows. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary (never builds it itself -- see STATUS.md "Scene
# viewer" for why it must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ui_c_loadout_screen}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --menu loadout \
    --size 1280x720 \
    --at 0
