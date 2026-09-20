#!/usr/bin/env bash
# PLAN-hurt-ring, review round 2's own added case: agent 2 (world +y, the ego's left) holds fire
# for 900ms starting at 500ms -- a chaingun_s burst landing a hit roughly every 70ms (510, 580,
# 650, ... 1350ms) well inside the ring's own 400ms flash. Frames at 700/900/1100/1300ms: the arc
# stays lit on the left throughout the burst but visibly PULSES -- each frame reads darker than the
# instant right after its own most recent hit, never settling into a flat, permanently-lit donut
# (hurtRingAlpha's quadratic ease-out is what makes this true; a linear fade would sit above 90% of
# peak for the whole burst instead). 1500ms, 100ms after the burst's last hit (fire_hold ends at
# 1400ms): the ring is visibly fading out. Wrong: a solid, unchanging arc across all four burst
# frames (the suppression-donut this scene exists to catch), or the ring already gone by 1500ms
# (it should still be fading, not zero -- age 150ms of 400ms). Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary (never builds it itself -- see STATUS.md "Scene
# viewer" for why it must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hurt_ring_d_sustained_burst}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default --match \
    --suit light --ego-team 1 \
    --agent "suit=light,team=2,x=0,y=4000,weapons=melee;chaingun_s" \
    --do "1:aim_at:0@0,1:switch:1@0,1:fire_hold:900@500" \
    --camera first \
    --size 1280x720 \
    --at 700,900,1100,1300,1500
