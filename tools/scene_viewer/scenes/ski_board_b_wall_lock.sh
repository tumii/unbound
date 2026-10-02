#!/usr/bin/env bash
# PLAN-ski-board-visuals, criterion 16 (the wall lock): each suit stands beside a 2 m box (`--box`
# ahead along +x, its near face 200 mm beyond the suit's capsule), turns to look along the face
# (+y, the face on the right), holds ski and attach from 0 ms, jets up off the floor for 450 ms
# so the face is nearer than the floor, then moves forward along the face; at 1280x720 and
# 1920x1080. Output: <out>/<suit>_<size>_<shot>/.
# - third (`--camera third`, behind the look), front and side (fixed orbit cameras), at 900,
#   1100 and 1300 ms. Correct: the body leans slightly (10 degrees) toward the wall and stays
#   over its hit capsule; the feet roll much further onto a lens board tilted 45 degrees toward
#   the wall, long along the wall; the pack and shin pods lit, exhausting down and away from the
#   wall, orthogonal to the board; no part of the suit inside the box. Wrong: an upright body, a
#   board flat against the wall, unlit pods, flames pointing into the wall, the legs or board
#   visibly beside the capsule.
# - first_33 and first_0 (`--camera first`, `--tilt-percent 33` and `0`), same times. Correct at
#   33: the horizon rolls toward the wall by about a third of the board's 45 degrees (about 15
#   degrees); at 0: a level horizon. The crosshair stays centred in both.
# Shift times if the lock is not reached at these times (a lock needs the face within 0.5 m and
# nearer than the floor; the box is only 2 m long, so a long run leaves it). Extra arguments
# after the output directory go to the scene viewer. Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ski_board_b_wall_lock}"
shift || true
actions="look:90,0@0,ski:1600@0,attach:1600@0,jet:450@0,thrust_z:u:450@0,move:f:1000@500"
for suit in light medium heavy; do
    case "$suit" in
        light) box=1500 ;;
        medium) box=1700 ;;
        heavy) box=1900 ;;
    esac
    for size in 1280x720 1920x1080; do
        for shot in third front side first_33 first_0; do
            case "$shot" in
                third) view=(--camera third) ;;
                front) view=(--camera front --distance 3500) ;;
                side) view=(--camera side --distance 3500) ;;
                first_33) view=(--camera first --tilt-percent 33) ;;
                first_0) view=(--camera first --tilt-percent 0) ;;
            esac
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/${suit}_${size}_${shot}" \
                --suit "$suit" \
                --box "$box" \
                --size "$size" \
                "${view[@]}" \
                --do "$actions" \
                --at 900,1100,1300 \
                "$@"
        done
    done
done
