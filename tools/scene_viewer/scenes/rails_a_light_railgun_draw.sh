#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The light suit draws the arm-slot railgun (switch to the arm slot at 0, the 500 ms draw), seen
# from the side. Correct: the railgun swings from the back over the right shoulder on the same path
# as before and rolls steadily (no half-turn flip in one frame); the claws sit under its flat 80 mm
# rail; the arm's elbow stays below and outward of the root and never flips; at 700 ms the drawn
# railgun's rail is in the claws. Wrong: the gun flips its roll within a frame, the elbow jumps
# across, the claws float far from the rail at level aim. Known (Doxygen of armPose): the arm cuts
# into the railgun mid-draw (up to about 60 mm) and the drawn arm grazes the light chest by about 11
# mm.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/weapon-arm-rails/rails_a_light_railgun_draw}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons sword,pistol,chaingun_s,none,none,railgun \
    --camera side \
    --do "switch:5@0" \
    --at 0,125,250,375,500,700 \
    --size 1280x720
