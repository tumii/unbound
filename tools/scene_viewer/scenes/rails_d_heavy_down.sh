#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The heavy draws the arm-slot railgun while looking 30 degrees down. Correct: the railgun swings
# and rolls steadily; the claws hold the rail while the arm reaches it; the elbow does not flip.
# Known (Doxygen of armPose): the heavy's drawn railgun is reached from -15 degrees up, so at -30
# the drawn claws stop short of the rail on the line from the arm root.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/weapon-arm-rails/rails_d_heavy_down}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --arm-item weapon \
    --weapons sword,shotgun,chaingun_s,disc_launcher_m,mortar,railgun \
    --camera side \
    --do "look:0,-30@0,switch:5@0" \
    --at 0,250,500,700 \
    --size 1280x720
