#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-11-17-05 Jet visuals: flame through the stowed gun, ground-wash dome, one exhaust hue for every faction
# Shot B: jet straight up. Every orb whose field allows straight down fires exactly down
# (thrusterFiring); the others stay dark, their dishes turned the same way. Run `bazel build
# //tools/scene_viewer` first.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/thruster_b_jet_up}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera side \
    --distance 3000 \
    --size 1280x720 \
    --do "jet:800@0,thrust_z:u:800@0" \
    --at 300
