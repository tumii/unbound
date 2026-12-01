#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The heavy with two medium guns; the disc launcher M in position 3 is the large carrier's
# (carrierClass), drawn at 300 after the pistol at 0. Correct: the disc launcher M rides the large
# arm's claws on a rail, with no trigger grip; the chaingun M stays on its tube stow with its
# trigger grip. Known: drawn at level aim the large arm reaches the disc launcher M only from +30
# degrees up, so the claws stop short. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/weapon-arm-rails/rails_f_heavy_medium_on_large}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons sword,pistol,chaingun_m,disc_launcher_m,none,none \
    --camera side \
    --do "switch:1@0,switch:3@300" \
    --at 300,450,600,800 \
    --size 1280x720
