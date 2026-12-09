#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The overcharge indicator (a suit hit by a shock payload) is cyan -- k_overcharge_color derives
# from k_shock_color, no yellow remains. Agent 1 (light, team 2, 4000mm away) aims at the ego (light,
# team 1) and throws a shock grenade past its own arm spinup (throw_hold:600@0). front, side,
# distance 12000, --at 770,800,1100 (a `--camera back --distance 4000` would put the camera inside
# agent 1's own suit once it turned to face the ego, flooding the frame with cyan instead of showing
# the ego's indicator -- both variants sit much farther back, front looking at the ego's own front,
# side from the flank). 770ms: just after the shock hit lands (the blast travels ~4000mm at the
# grenade's own speed from its ~0ms throw); 800/1100ms: the ego's suit border blinks cyan
# (isOvercharged), alternating with blue on the OPPOSITE half-period from any shield-regen blink,
# and the HUD's own overcharge pulse (drawOverchargePulse) reads cyan too.
# Wrong: any yellow remaining on the suit border, the HUD pulse, or the arm row; the indicator never
# lighting at all. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/color_c_overcharge}"
V=bazel-bin/tools/scene_viewer/scene_viewer

for cam in front side; do
    "$V" \
        --out "$out/$cam" \
        --map flat \
        --hud default --match \
        --suit light --ego-team 1 \
        --agent "suit=light,team=2,x=-4000,y=0,grenade=impact:shock" \
        --do "1:aim_at:0@0,1:throw_hold:600@0" \
        --camera "$cam" \
        --distance 12000 \
        --size 1280x720 \
        --at 770,800,1100
done
