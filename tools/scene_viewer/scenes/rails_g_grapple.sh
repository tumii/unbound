#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The heavy's grapple launcher is charged (throw held for 600 ms from 300) and cast. Correct: the
# launcher swings on its three legs as before but rolls steadily, shows a rail along its underside,
# and the arm's claws ride it; the elbow does not flip. Known (Doxygen of armPose): the arm cuts
# into the launcher mid-swing (up to about 13 mm on the heavy), and at level aim the drawn launcher
# is out of the heavy arm's reach. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/weapon-arm-rails/rails_g_grapple}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --arm-item grapple \
    --camera side \
    --hud default \
    --do "throw_hold:600@300" \
    --at 300,450,550,700,900,1200 \
    --size 1280x720
