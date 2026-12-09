#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Shot C: the map-select column at its team stage in a live shootout, with the compact scoreboard
# over its lower panels, six players with 32-byte names on two teams, at 1280x720 and 1920x1080.
# Run `bazel build //tools/scene_viewer //maps:all` first; this only runs the already-built binary
# (never builds it itself; run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/match_c_shootout_spawn_board}"
for size in 1280x720 1920x1080; do
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/${size#*x}" --size "$size" \
        --map bazel-bin/maps/ubdev_testbed.map.ubd --menu map-select --funnel-stage team \
        --hud configs/default.hud.cfg --ego-team 1 --name Core_Player_With_A_Long_Name_001 \
        --agent team=1,x=2000,y=0,name=Core_Player_With_A_Long_Name_002 \
        --agent team=1,x=4000,y=0,name=Core_Player_With_A_Long_Name_003 \
        --agent team=2,x=0,y=2000,name=Deep_Player_With_A_Long_Name_001 \
        --agent team=2,x=2000,y=2000,name=Deep_Player_With_A_Long_Name_002 \
        --agent team=2,x=4000,y=2000,name=Deep_Player_With_A_Long_Name_003 \
        --match --match-mode shootout --match-phase live \
        --at 0
done
