#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The medium suit draws the arm-slot small disc launcher in third person. Correct: the gun shows a
# broad flat rail and no trigger grip (it hangs on a robot arm); the claws ride the rail while the
# gun hangs and through the draw. Accepted: the drawn small gun is out of the arm's reach at level
# aim, so at 500 and 700 ms the claws stop short of the rail on the line from the arm root. Judge
# whether the rail under the gun reads as a mounting plate. Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/weapon-arm-rails/rails_b_medium_small_draw}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --arm-item weapon \
    --weapons sword,pistol,chaingun_s,disc_launcher_m,none,disc_launcher_s \
    --camera third \
    --do "switch:5@0" \
    --at 0,250,500,700 \
    --size 1280x720
