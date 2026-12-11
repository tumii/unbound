#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.
# ISSUE 26-12-11-89 the lock-start times below are stale (trace: 180 / 300 / 410 ms)

# The wall lock: each suit stands beside a 2 m box (`--box` ahead along +x, `--box-yaw 90`, its near
# face about 200 mm beyond the suit's capsule), looks along the face (+y, the face on the right),
# taps forward for 60 ms, holds ski and attach from 0 ms, jets up off the floor (light 150 ms,
# medium 250 ms, heavy 350 ms) and holds forward again from the lock on (light 400 ms, medium 500
# ms, heavy 600 ms) so the board is directional, long along the wall. At 1280x720 and 1920x1080.
# Output: <out>/<suit>_<size>_<shot>/ and <out>/<suit>_<size>_rising_<shot>/. Checked with
# `scene_trace` (the same arguments plus `--until 2000 --trace -`; the agent lines carry skiing,
# ski_locked, ski_lock_assisting and the ski axis): every suit is `ski_locked` with
# `ski_lock_assisting` and a nonzero ski axis along +y from the times below to 2000 ms, gliding
# along the face (toward -y once forward is held again, at 0.9 to 2 m/s) at a height the lock holds
# above the floor's minimum (physics/ski_field.hpp `skiLockMinHeight`): light from about 200 ms (y
# 0.5 to -0.4 m), medium from about 400 ms (y 0.4 to -0.9 m), heavy from about 600 ms (y 0.4 to -0.9
# m). The shots are inside those windows.
# Stands on the 400 m floor (`--map flat`). The front camera stands along the look, in the open
# beside the box; the side camera is a free camera on the open side, 3.5 m from the suit.
# - third (`--camera third`, behind the look), third_wide (a free camera behind and on the open
#   side, the whole suit and the shin pods in frame), open_side (`--camera back --distance 4500`:
#   from the open floor looking at the wall, the whole suit and the board in frame), front (an orbit
#   camera) and side (the free camera above). Every camera reads the scripted look, so the pods pose
#   alike and the steadying jets can be judged on any of them.
#   Correct: the body hangs slightly (about 6 degrees) out from the wall and stays over its hit
#   capsule; the feet roll much further onto a lens board rolled 45 degrees with its sole against
#   the wall (its up tipped away from the wall), long along the wall, its outer (low) edge above
#   the floor; the lit pods all exhaust parallel, down and away from the wall, along the board's
#   up with its vertical part negated (pods whose exact direction is blocked stay dark); no part
#   of the suit or board inside the box. Wrong: the head toward the wall, an upright body, the
#   board inside the wall or reaching into the floor, no lit pod, flames not parallel or pointing
#   into the wall, the legs or board visibly beside the capsule.
# - first_33 and first_0 (`--camera first`, `--tilt-percent 33` and `0`). Correct at 33: the
#   horizon rolls away from the wall by about a third of the board's 45 degrees (about 15 degrees)
#   once the motion settles; at 0: a level horizon. The crosshair stays centred in both.
# - rising_* (medium only): the same box on the drop map's slope (`--map ubd_drop --spawn-xy
#   55000,7000`), where the floor rises toward the wall. A 250 ms jet does not lock there (the
#   leaned board would not fit over the higher ground under its low edge: the minimum height);
#   a 400 ms jet locks at about 400 ms and holds about 1.5 m over the floor to 2000 ms. Shots
#   rising_side (a free camera along the wall that keeps the box in frame) and open_side at 1000,
#   1400 and 1800 ms. Correct: as above. A long rising-floor
#   ride (the lock line moving up with the ground) is ski_board_c_rising_wall.sh; the half-pipe is
#   ski_board_d_half_pipe.sh.
# Shift times if the lock is not reached (check with scene_trace as above). Extra arguments
# after the output directory go to the scene viewer. Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/ski_board_b_wall_lock"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
view_for() {
    case "$1" in
        third) view=(--camera third) ;;
        third_wide) view=(--camera free --camera-at -1500,-5000,2000 --look-at 0,0,900) ;;
        open_side) view=(--camera back --distance 4500) ;;
        rising_side) view=(--camera free --camera-at 0,-6500,1500 --look-at 1000,0,500) ;;
        front) view=(--camera front --distance 3500) ;;
        side) view=(--camera free --camera-at -3500,0,1000 --look-at 0,0,1000) ;;
        first_33) view=(--camera first --tilt-percent 33) ;;
        first_0) view=(--camera first --tilt-percent 0) ;;
    esac
}
for suit in light medium heavy; do
    case "$suit" in
        light)
            box=1500
            jet=150
            hold=400
            at=600,1000,1400
            ;;
        medium)
            box=1700
            jet=250
            hold=500
            at=800,1100,1400
            ;;
        heavy)
            box=1900
            jet=350
            hold=600
            at=900,1200,1500
            ;;
    esac
    actions="look:90,0@0,move:f:60@0,ski:2000@0,attach:2000@0,jet:${jet}@0,thrust_z:u:${jet}@0,move:f:1600@${hold}"
    for size in 1280x720 1920x1080; do
        for shot in third third_wide open_side front side first_33 first_0; do
            view_for "$shot"
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/${suit}_${size}_${shot}" \
                --suit "$suit" \
                --map flat \
                --box "$box" \
                --box-yaw 90 \
                --size "$size" \
                "${view[@]}" \
                --do "$actions" \
                --at "$at" \
                "$@"
        done
        if [[ "$suit" == medium ]]; then
            for shot in rising_side open_side; do
                view_for "$shot"
                bazel-bin/tools/scene_viewer/scene_viewer \
                    --out "$out/${suit}_${size}_rising_${shot}" \
                    --suit "$suit" \
                    --map ubd_drop \
                    --spawn-xy 55000,7000 \
                    --box "$box" \
                    --box-yaw 90 \
                    --size "$size" \
                    "${view[@]}" \
                    --do "look:90,0@0,move:f:60@0,ski:2000@0,attach:2000@0,jet:400@0,thrust_z:u:400@0,move:f:1600@600" \
                    --at 1000,1400,1800 \
                    "$@"
            done
        fi
    done
done
