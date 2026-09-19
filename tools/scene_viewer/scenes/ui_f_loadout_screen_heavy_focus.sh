#!/usr/bin/env bash
# PLAN-loadout-screen-v2 playtest step 3: the loadout screen's two-column layout with row 3 (the
# Heavy default) selected and its own large-slot weapon (the mortar) focused, so the right
# column's weapon block (dps/rate/speed/splash) is photographed too, not just the suit/capacity
# blocks ui_c_loadout_screen.sh already covers. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary (never builds it itself -- see STATUS.md "Scene viewer" for
# why it must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ui_f_loadout_screen_heavy_focus}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --menu loadout \
    --loadout 3 \
    --menu-focus weapon_4 \
    --size 1280x720 \
    --at 0
