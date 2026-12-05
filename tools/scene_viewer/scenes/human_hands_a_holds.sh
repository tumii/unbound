#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A medium suit holding its pistol (switch:1, the sidearm carrier), a small gun (switch:2, chaingun
# S) and a medium gun (switch:3, chaingun M), each after its switch has settled, seen from the side
# and the front at 1280x720 and 1920x1080. Correct: the hand is attached to the forearm's end (the
# wrist ball), a flat palm with thumb, index finger and a three-finger block; the gripping right
# hand closes around the trigger box under the gun, fingers on the grip side, thumb on top, back of
# the hand outward; with the small and medium gun the left palm lies flat under the gun's left edge.
# Wrong: a hand above or inside the gun; the hand detached from the forearm; fingers on the outside
# of the grip; a round ball instead of a hand. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/human_hands_a_holds}"
for size in 1280x720 1920x1080; do
    for camera in side front; do
        for slot in 1 2 3; do
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/$size/$camera/slot$slot" \
                --suit medium \
                --weapons sword,pistol,chaingun_s,chaingun_m,none,none \
                --camera "$camera" \
                --size "$size" \
                --do "switch:$slot@0" \
                --at 400
        done
    done
done
