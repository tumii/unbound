#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-11-01-09 The orbit camera frames the pelvis at 1.5 m.
# The high-detail helmet -- each suit alone, standing, no gun (the strapped melee weapon only), with
# armour, shot from the front and the side at close range (1.5 m), at 1280x720. Output:
# <out>/<suit>_<camera>_1280x720/. Correct: an ovoid helmet (not a sphere) with a chin guard flowing
# out of it, a smooth team-colour dome without any secondary-colour plate; a row of glowing optics
# in the player colour (6 on the light, 8 on the medium and heavy) half sunk in the helmet front,
# wrapping
# slightly round the sides; a short neck. Wrong: optics floating in front of the helmet or hidden
# inside it; touching optics; a snout-like jaw box. Extra arguments after the output directory go to
# the scene viewer (anatomy_e_mid_eyes.sh passes `--suit-model`). Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/anatomy/anatomy_b_heads}"
shift || true
for suit in light medium heavy; do
    for camera in front side; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_${camera}_1280x720" \
            --suit "$suit" \
            --weapons sword,none,none,none,none,none \
            --camera "$camera" \
            --distance 1500 \
            --size 1280x720 \
            --at 100 \
            --suit-model mesh \
            "$@"
    done
done
