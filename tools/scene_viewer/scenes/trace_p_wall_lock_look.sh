#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Wall lock by look direction (scene_trace, flat map, each suit): the 2 m box and jet hop of
# ski_board_b_wall_lock.sh, ski and attach held. Looking along the face (+y): it locks and holds.
# Looking straight at the face (+x): it never locks. Looking at the face while hovering on jet
# beside it, then turning along it at 1000 ms with forward held: no lock before the turn, a lock
# right after it. Wrong: a lock while looking at the wall, or none looking along it.
# expect[along]: ever agent0.ski_locked == 1 during start..1000
# expect[along]: always agent0.ski_locked == 1 during 1000..2000
# expect[at]: never agent0.ski_locked == 1 during start..end
# expect[turn]: never agent0.ski_locked == 1 during start..990
# expect[turn]: ever agent0.ski_locked == 1 during 1000..1100
# ISSUE 26-12-11-88 the turn case leaves the lock again at about 1430-1780 ms with jet and forward held
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

for suit in light medium heavy; do
    case "$suit" in
        light) box=1500 jet=150 hold=400 ;;
        medium) box=1700 jet=250 hold=500 ;;
        heavy) box=1900 jet=350 hold=600 ;;
    esac
    hop="move:f:60@0,ski:2000@0,attach:2000@0,jet:${jet}@0,thrust_z:u:${jet}@0,move:f:1600@${hold}"
    base=(--map flat --suit "$suit" --box "$box" --box-yaw 90)
    "$trace" --out /dev/null "${base[@]}" --until 2000 --do "look:90,0@0,${hop}" \
        --expect "$scene" --expect-tag along --verify-determinism
    "$trace" --out /dev/null "${base[@]}" --until 2000 --do "look:0,0@0,${hop}" \
        --expect "$scene" --expect-tag at --verify-determinism
    "$trace" --out /dev/null "${base[@]}" --until 2500 \
        --do "look:0,0@0,look:90,0@1000,move:f:60@0,ski:2500@0,attach:2500@0,jet:2500@0,thrust_z:u:${jet}@0,move:f:1500@1000" \
        --expect "$scene" --expect-tag turn --verify-determinism
done
