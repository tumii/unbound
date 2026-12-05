#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# P-HUD-38 The shipped player HUD (`configs/default.hud.cfg`) in a match, first person: light,
# medium and heavy on `tutorial`, plus medium on the default stage, each at 1280x720 and 1920x1080.
# Correct: every box 8 px from the screen edge, fps then ping right of the minimap on one line,
# touching neither each other, the minimap nor the score bar; the weapons box ends right above its
# top row for each suit; the tutorial minimap box narrower than tall with no bars inside its border;
# the event log in the top-right corner, ending above the right speed bar.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hud_b_layout}"
V=bazel-bin/tools/scene_viewer/scene_viewer
mkdir -p "$out"
shot() {
    local name="$1" size="$2"
    shift 2
    "$V" \
        --out "$out/${name}_${size}" \
        "$@" \
        --hud configs/default.hud.cfg --match \
        --camera first \
        --size "$size" \
        --at 100
}
for size in 1280x720 1920x1080; do
    for suit in light medium heavy; do
        shot "tutorial_$suit" "$size" --map ubd_tutorial --suit "$suit"
    done
    shot stage_medium "$size" --suit medium
done
