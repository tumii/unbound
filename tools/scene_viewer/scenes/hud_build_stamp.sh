#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# P-HUD-52 The HUD build stamp on the shipped player HUD and the spectator HUD, `tutorial` tdm
# match, first person, each at 1280x720 and 1920x1080.
# ISSUE 26-12-09-04 hud_build_stamp.sh header names the stamp without the game version
# Correct: top of screen, right of the score panel, small white text with a black outline,
# `<8 hex>_lnx tutorial_tdm`, starting 8 px right of the score panel at its top edge; the hash
# matches `git rev-parse --short=8 HEAD`. Readable over bright sky and dark terrain.
# Wrong: missing or wrong hash, `unknown`, no outline, or text under the score panel.
# Over-corrected: large or bold text that competes with the score.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hud_build_stamp}"
V=bazel-bin/tools/scene_viewer/scene_viewer
mkdir -p "$out"
shot() {
    local name="$1" size="$2"
    shift 2
    "$V" \
        --out "$out/${name}_${size}" \
        "$@" \
        --map ubd_tutorial \
        --hud configs/default.hud.cfg --match \
        --camera first \
        --size "$size" \
        --at 100
}
for size in 1280x720 1920x1080; do
    shot player "$size"
    shot spectator "$size" --spectator-hud
done
