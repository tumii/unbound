#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Same hit as shield_flash_a_t0.sh (agent 1's single chaingun_s round lands on the ego around
# 505ms), sampled at 1200ms -- age ~695ms, past the 600ms flash duration. No shield graphics at all
# should remain on the ego's own suit: the flash has fully expired and the shield is not yet
# regenerating (still inside k_shield_regen_delay's 3s no-damage gate), so neither a permanent
# border nor the flash has anything to draw. Wrong: any blue border/shell still visible here. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/shield_flash_c_t700ms}"
V=bazel-bin/tools/scene_viewer/scene_viewer

for cam in front side; do
    "$V" \
        --out "$out/$cam" \
        --map flat \
        --hud default --match \
        --suit light --ego-team 1 \
        --agent "suit=light,team=2,x=-3000,y=3000,weapons=sword;chaingun_s" \
        --do "1:aim_at:0@0,1:switch:1@0,1:fire@500" \
        --camera "$cam" \
        --distance 3000 \
        --size 1280x720 \
        --at 1200
done
