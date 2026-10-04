#!/usr/bin/env bash
# PLAN-weapon-arm-rails, art-critic scene: the medium suit draws the arm-slot pistol in third
# person. Correct: the pistol shows a broad flat rail and no trigger grip (it hangs on a robot
# arm); the pistol in the side-arm slot is not drawn here; the claws ride the rail while the gun
# hangs and through the draw. Accepted (developer 2026-10-04): the drawn small gun is out of the
# arm's reach at level aim, so at 500 and 700 ms the claws stop short of the rail on the line from
# the arm root. Judge whether the 80 mm rail under the 48 mm pistol reads as a mounting plate.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/weapon-arm-rails/rails_b_medium_pistol_draw}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --arm-item weapon \
    --weapons melee,pistol,chaingun_s,disc_launcher_m,none,pistol \
    --camera third \
    --do "switch:5@0" \
    --at 0,250,500,700 \
    --size 1280x720
