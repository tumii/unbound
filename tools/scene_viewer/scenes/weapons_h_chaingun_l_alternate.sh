#!/usr/bin/env bash
# PLAN-weapon-muzzle-alignment, playtest step 1: chaingun L rounds alternate between the ring top
# of the left and of the right barrel cluster, and the box does not move between shots. Timing:
# the heavy spawns already holding chaingun L (switch:4@0 is a no-op, see ISSUES "Modelling-
# firing-positions leftovers" (c)), fire_hold starts at 100 ms and the first round leaves on the
# 110 ms tick; chaingun L's fire cooldown is 40 ms, so shots leave at 110 + 40 k ms, and the four
# consecutive shots after 300 ms leave at 310, 350, 390 and 430 ms (spawn counts 5, 6, 7, 8: the
# barrel is the count's parity, so the four frames go the suit's own right, left, right, left).
# Each frame shows its own round one tick out of the barrel. Correct: consecutive frames show the
# fresh round (and
# its tracer) at the other cluster's upper barrel, the gun box itself at the same place in all
# four frames. Wrong: every round from the same side or from between the clusters; the box
# shifting sideways between frames. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_h_chaingun_l_alternate}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera front \
    --size 1280x720 \
    --do "switch:4@0,fire_hold:1000@100" \
    --at 310,350,390,430
