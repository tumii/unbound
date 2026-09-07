#!/usr/bin/env bash
# PLAN-arm-alternatives, playtest step 6 (fix round 1, art-critic re-time/recompose): the
# grapple's dummy cast -- a single F tap (throw@200, a one-tick press then release: the grapple
# fires on release with no spin-up -- stepArm's fix round 1 edge requirement) at a 2m-cube box
# 10m straight ahead (--box 10000, the agent's default view_yaw-0 facing) draws a bright pink line
# from the arm's hand to the box's near face for 1s. Shot from a fixed side orbit (--camera side/
# --distance, not the mouselook third-person camera) so the cord's own angle and endpoint read
# clearly in profile. 150ms: idle, before the tap. 220ms: line just cast (the tap's held tick is
# 200ms, so stepWorld's release-edge launch lands on the very next tick, 210ms). 500/900ms: still
# visible (grapple_remaining_ns counts down from 1s). 1300ms: line gone. Wrong: the line ending
# short of or past the box's face, ending in mid-air instead of on it, still visible at 1300ms, or
# gone already at 900ms, or never appearing at all (the fix round 1 bug this re-verifies). Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_d_grapple_line}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item grapple \
    --box 10000 \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do throw@200 \
    --at 150,220,500,900,1300
