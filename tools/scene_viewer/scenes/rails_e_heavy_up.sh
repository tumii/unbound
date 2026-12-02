#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# As rails_d_heavy_down.sh while looking 30 degrees up.
# Correct: the drawn railgun's rail is in the claws (reached at +30 on the heavy); the elbow stays
# below and outward of the root through the draw.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/weapon-arm-rails/rails_e_heavy_up}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --arm-item weapon \
    --weapons sword,shotgun,chaingun_s,disc_launcher_m,mortar,railgun \
    --camera side \
    --do "look:0,30@0,switch:5@0" \
    --at 0,250,500,700 \
    --size 1280x720
