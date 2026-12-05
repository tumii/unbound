#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The disc launcher L held in first person, and the round just after release -- close to camera,
# large in frame. Companion to weapons_d_disc_l_flight.sh's top-down view. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_e_disc_l_first_person}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons sword,pistol,disc_launcher_s,disc_launcher_m,disc_launcher_l \
    --camera first \
    --size 1280x720 \
    --do "switch:4@0,fire@100" \
    --at 100,130,160
