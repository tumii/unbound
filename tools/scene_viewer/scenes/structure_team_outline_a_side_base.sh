#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The outlines of the side-base map's three boxes, each marked for its base's team, per owner of
# the side base: nobody (owner_0), team 1 (owner_1) and team 2 (owner_2).
# Output: <out>/<3d|2d|map>/owner_<t>/.
# 3d: the east box (the side base's) from about 20 m, standing on flat ground.
# 2d: the side view with the ego standing on the east box's roof, so the roof line and the upper
#   part of both sides show.
# map: the 3D spawn screen with team 1 picked and the map active, all three boxes from above: the
#   south box in team 1's spawn zone, the north box, the east box on the +x side.
# Correct: in 3d and 2d the box's outline is the map's black for owner_0, team 1's effect colour for
# owner_1 and team 2's for owner_2; fill and grid are the same in every shot. In map the south box
# has team 1's outline and the north box team 2's whoever owns the side base, and the east box's
# goes black, team 1's, team 2's. A spawn zone's tint lies over the outlines of the boxes in it.
# Wrong: a coloured outline on the east box for owner_0, a black one for owner_1 or owner_2; a home
# box that is black, or that changes with the owner; an outline colour that differs between the
# views; fill or grid in a team's colour.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer //maps:all` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/structure_team_outline_a_side_base"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="$1"
    shift
fi

shot() {
    local name="$1" owner="$2"
    shift 2
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$name/owner_$owner" \
        --map ubdev_side_base \
        --zone-owner "$owner" \
        --size 1280x720 \
        "$@"
}

for owner in 0 1 2; do
    shot 3d "$owner" --camera free --camera-frame world \
        --camera-at 69000,-12000,7000 --look-at 85000,0,3000 --at 300 "$@"
    shot 2d "$owner" --backend 2d --spawn-xy 85000,0 --at 300 "$@"
    shot map "$owner" --menu map-select --funnel-stage spawn --at 0 "$@"
done
