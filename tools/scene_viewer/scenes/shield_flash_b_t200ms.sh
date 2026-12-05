#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Same hit as shield_flash_a_t0.sh (agent 1's single chaingun_s round lands on the ego around
# 505ms), sampled at 700ms -- age ~195ms into the 600ms flash (k_shield_flash_tau_ns 150ms, so alpha
# has decayed to roughly a quarter of its peak). The blue border/shell should still be clearly
# visible on the ego's own suit, but noticeably dimmer than shield_flash_a_t0.sh's near-peak shot.
# Wrong: no visible fade between the two shots (a hard-coded alpha rather than a real decay), or the
# border already fully gone here. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/shield_flash_b_t200ms}"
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
        --at 700
done
