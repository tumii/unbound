#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The voice menu's keyboard grid over the shipped HUD on the flat map, at 1280x720 and 1920x1080,
# one shot per page kind, each to $out/<name>_<size>:
#   root_vote      the root while a vote runs (Y and N in the row under the grid)
#   root_ready     the root while a ready poll runs (W Ready)
#   basics         all fifteen cells
#   flag, taunt    sparse pages; the empty positions keep the keyboard shape
#   capper         the capper's role page (directions open pages)
#   capper_to      "VRW": the digit row with its time hint under the "from" directions
#   capper_route   "VRWS": only the digit row under an empty grid
#   defense        the defense role page: directions, R/F/C and the digit row
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary (never
# builds it itself; run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/vgs}"

# shoot NAME PATH [extra scene_viewer flags...]
shoot() {
    local name="$1"
    local path="$2"
    shift 2
    for size in 1280x720 1920x1080; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${name}_$size" \
            --map flat \
            --hud configs/default.hud.cfg \
            --match \
            --voice-menu "$path" \
            --size "$size" \
            --at 300 \
            "$@"
    done
}

shoot root_vote V --poll vote
shoot root_ready V --poll ready
shoot basics VB
shoot flag VF
shoot taunt VT
shoot capper VR --voice-role capper
shoot capper_to VRW --voice-role capper
shoot capper_route VRWS --voice-role capper
shoot defense VR --voice-role defense
