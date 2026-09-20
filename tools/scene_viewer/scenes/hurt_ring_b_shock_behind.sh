#!/usr/bin/env bash
# PLAN-hurt-ring's own Test contract smoke scene, second half: agent 2 stands behind the ego
# (world -x) and throws a shock grenade that lands a direct hit plus its own splash on the ego at
# 760ms, overcharging it. 770ms: a bright YELLOW (not red) arc at the BOTTOM of the ring. 900ms:
# the same yellow arc, clearly fainter. 1200ms: no ring at all -- the suit's own overcharge blink
# (PLAN-overcharge-visuals, a separate cue) is still live for another ~560ms, but the ring itself
# is gone. Wrong: a red (not yellow) arc, the arc anywhere but the bottom, no colour change from
# hurt_ring_a_left_chaingun.sh's ordinary-damage red. Run `bazel build //tools/scene_viewer` first;
# this only runs the already-built binary (never builds it itself -- see STATUS.md "Scene viewer"
# for why it must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hurt_ring_b_shock_behind}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default --match \
    --suit light --ego-team 1 \
    --agent "suit=light,team=2,x=-4000,y=0,grenade=impact:shock" \
    --do "1:aim_at:0@0,1:throw_hold:600@0" \
    --camera first \
    --size 1280x720 \
    --at 770,900,1200
