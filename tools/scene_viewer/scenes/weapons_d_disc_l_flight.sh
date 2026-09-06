#!/usr/bin/env bash
# PLAN-visual-fidelity-weapons-arm, playtest step 4: the held disc launcher L is a flat long box;
# the round in flight is a flat disc seen edge-on (thin), 160mm radius. Re-run by hand with
# `--camera top` added to see the disc face-on as a full circle. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_d_disc_l_flight}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,disc_launcher_s,disc_launcher_m,disc_launcher_l \
    --camera side \
    --distance 6000 \
    --size 1280x720 \
    --do "switch:4@0,fire@100" \
    --at 300,600
