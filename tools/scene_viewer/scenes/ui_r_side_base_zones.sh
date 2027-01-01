#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The spawn screen over the side-base map with team 1 hovered, per owner of the side base: nobody
# (owner_0), team 1 (owner_1) and team 2 (owner_2), in the 3D and the 2D map view.
# Output: <out>/<3d|2d>/owner_<t>/.
# Correct: team 1's home zone is in the full tint in every shot and team 2's never shows. The side
# base (the circle on the +x side) is weakly tinted in hueless grey, outline and building included,
# for owner_0, in team 1's full tint for owner_1, and is not drawn at all, neither fill nor outline,
# for owner_2. 3D and 2D agree.
# Wrong: no side base for owner_0, one in red or any other hue, or one as strong as the home zone;
# any zone in team 2's colour.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer //maps:all` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/ui_r_side_base_zones"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="$1"
    shift
fi

for backend in 3d 2d; do
    for owner in 0 1 2; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/$backend/owner_$owner" \
            --map ubdev_side_base \
            --backend "$backend" \
            --menu map-select \
            --funnel-hover 1 \
            --zone-owner "$owner" \
            --size 1280x720 \
            --at 0 \
            "$@"
    done
done
