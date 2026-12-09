#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The raised buckler's block flash and break flash, per suit. The ego raises the buckler (`melee_hold`)
# and agent 1 (light, team 2, 4240 mm ahead) fires chaingun_s at it. A shot at m ms draws the world
# at tick m + 10 ms. Block run: one burst whose single round lands at world tick 750 ms (the trace's
# only `event buckler_block` line, dropped 0). Shots at 730, 750, 950 and 1250 ms in first person,
# third person, front and 2D: 730 the dome as without a hit (the last frame before the block); 750
# the peak, the dome (outside) and the half disc (2D) clearly brighter, in first person the screen
# edges tinted more strongly, smoothly (no rings) while the image centre stays clear; 950 in
# between; 1250 the same as 730. Break run: a held burst until the buckler breaks at world tick B
# (the first `event buckler_block` line ending in 1: 1730 ms light, 2780 ms medium, 4880 ms heavy).
# Shots at B-20, B-10, B+70 and B+150: B-20 the dome as without a hit or at a block flash; B-10 the
# break peak, the dome drawn although the buckler is down, brighter than the block run's 750 shot,
# the rim glowing; B+70 fainter; B+150 no dome. Wrong: no flare; the crosshair area clouded or
# ringed in first person; a flare lingering at 1250; no dome at B-10; a dome at B+150; a flare on
# the shooter. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary (run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/buckler_c"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer
shooter="suit=light,team=2,x=4240,y=0,yaw=180,weapons=sword;chaingun_s"
run() {
    local suit="$1" weapons="$2" slot="$3" break_ms="$4"
    local view
    for view in first third front 2d; do
        local args
        case "$view" in
            2d) args=(--backend 2d) ;;
            *) args=(--camera "$view") ;;
        esac
        "$V" --out "$out/$suit/block/$view" --map flat --ego-team 1 --suit "$suit" \
            --weapons "$weapons" --slot "$slot" --agent "$shooter" "${args[@]}" \
            --do "melee_hold:1500@100,1:aim_at:0@0,1:switch:1@0,1:fire_hold:260@500" \
            --at 730,750,950,1250 --size 1280x720 "${@:5}"
        "$V" --out "$out/$suit/break/$view" --map flat --ego-team 1 --suit "$suit" \
            --weapons "$weapons" --slot "$slot" --agent "$shooter" "${args[@]}" \
            --do "melee_hold:7000@100,1:aim_at:0@0,1:switch:1@0,1:fire_hold:6000@500" \
            --at "$((break_ms - 20)),$((break_ms - 10)),$((break_ms + 70)),$((break_ms + 150))" \
            --size 1280x720 "${@:5}"
    done
}
run light buckler,pistol,disc_launcher_s 2 1730 "$@"
run medium buckler,pistol,chaingun_s,chaingun_m 3 2780 "$@"
run heavy buckler,shotgun,chaingun_s,disc_launcher_m,mortar 3 4880 "$@"
