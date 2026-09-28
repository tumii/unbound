#!/usr/bin/env bash
# PLAN-weapon-muzzle-alignment, playtest step 1: chaingun L rounds alternate between the ring top
# of the left and of the right barrel cluster, and the box does not move between shots. Seen from
# above (--camera top) so both clusters and the rounds' paths are in frame. Timing: the heavy
# spawns already holding chaingun L (switch:4@0 is a no-op, see ISSUES "Modelling-firing-positions
# leftovers" (c)), fire_hold starts at 100 ms and the first round leaves on the 110 ms tick;
# chaingun L's fire cooldown is 40 ms, so rounds leave at 110 + 40 k ms: 310 ms (spawn count 5,
# the suit's right cluster) and 350 ms (count 6, left cluster) are two consecutive shots, and
# 390 ms (count 7, right) follows. Frames every 10 ms from 300 to 360 ms. Every frame must show
# the gun box at the same place; 310-340 ms a fresh round (and its tracer) leaving the right
# cluster's barrels, 350-360 ms the next one leaving the left cluster's, each on a line that
# converges with the other toward the aim point ahead. Wrong: all rounds from one side or from
# between the clusters; the box shifting sideways between frames. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_h_chaingun_l_alternate}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera top \
    --distance 2500 \
    --size 1280x720 \
    --do "switch:4@0,fire_hold:1000@100" \
    --at 300,310,320,330,340,350,360
