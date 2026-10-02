#!/usr/bin/env bash
# PLAN-ski-board-visuals, criterion 16 (the wall lock): each suit stands beside a 2 m box (`--box`
# ahead along +x, `--box-yaw 90`, its near face about 200 mm beyond the suit's capsule), looks
# along the face (+y, the face on the right), taps forward for 60 ms (about 1 m/s along the
# face), holds ski and attach from 0 ms and jets up off the floor (light 150 ms, medium 250 ms,
# heavy 350 ms) so the face is nearer than the floor; the lock then holds the height and the
# suit glides along the face. Verified with `scene_trace` (the same arguments plus `--until
# 1600 --trace -`): light locked at z 508 mm from about 450 to 800 ms (y 0.55 to 1.0 m), medium
# at z 550 mm from about 500 to 1100 ms, heavy at z 702 mm from about 600 to 1400 ms, each
# moving along +y at constant height and draining energy (the steadying jets). The shots are
# inside those windows. At 1280x720 and 1920x1080. Output: <out>/<suit>_<size>_<shot>/.
# - third (`--camera third`, behind the look), front and side (fixed orbit cameras).
#   Correct: the body leans slightly (10 degrees) toward the wall and stays over its hit
#   capsule; the feet roll much further onto a lens board tilted 45 degrees toward the wall,
#   long along the wall; the lit pods all exhaust parallel, down and away from the wall,
#   orthogonal to the board (pods whose exact direction is blocked stay dark); no part of the
#   suit inside the box. Wrong: an upright body, a board flat against the wall, no lit pod,
#   flames not parallel or pointing into the wall, the legs or board visibly beside the capsule.
# - first_33 and first_0 (`--camera first`, `--tilt-percent 33` and `0`). Correct at 33: the
#   horizon rolls toward the wall by about a third of the board's 45 degrees (about 15 degrees)
#   once the motion settles; at 0: a level horizon. The crosshair stays centred in both.
# Shift times if the lock is not reached (check with scene_trace as above: z constant, y
# growing). Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ski_board_b_wall_lock}"
shift || true
for suit in light medium heavy; do
    case "$suit" in
        light)
            box=1500
            jet=150
            at=600,700,800
            ;;
        medium)
            box=1700
            jet=250
            at=700,900,1100
            ;;
        heavy)
            box=1900
            jet=350
            at=800,1000,1200
            ;;
    esac
    actions="look:90,0@0,move:f:60@0,ski:2000@0,attach:2000@0,jet:${jet}@0,thrust_z:u:${jet}@0"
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
                --box-yaw 90 \
                --size "$size" \
                "${view[@]}" \
                --do "$actions" \
                --at "$at" \
                "$@"
        done
    done
done
