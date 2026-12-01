#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The heavy draws the mortar on the large arm (switch to slot 4 at 300 after the shotgun at 0), then
# the arm-slot railgun at 1200. Correct: both arms clamp their gun's rail in the claws, the large
# arm mirrored on the left; the mortar's own path is the one from before; neither elbow flips; the
# mortar's rail stays clear of the large arm. Wrong: the mortar's path changed; an elbow jumps;
# claws far off a rail at level aim. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/weapon-arm-rails/rails_c_heavy_both_arms}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --arm-item weapon \
    --weapons sword,shotgun,chaingun_s,disc_launcher_m,mortar,railgun \
    --camera side \
    --do "switch:1@0,switch:4@300,switch:5@1200" \
    --at 250,400,500,600,1300,1450,1700,1900 \
    --size 1280x720
