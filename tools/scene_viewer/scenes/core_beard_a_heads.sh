#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The CORE chin beard -- each CORE suit alone (ego team 1), standing, mesh model with armour, no gun
# (the strapped melee weapon only), looking level, 30 degrees up, 30 degrees down, fully up and
# fully down, from the front, the side and a quarter view at 1.2 m from the beard (body-frame free
# camera at beard height); plus per suit a level quarter shot from 2.6 m that shows the beard next
# to the back's tentacle arms, and a level front shot from 10 m. 1280x720.
# Output: <out>/<suit>_<look>_<view>_1280x720/.
# Correct: 4 (light), 8 (medium), 14 (heavy) tapering tentacles growing in a ring round the chin
# and back along the jaw, symmetric left and right, of alternating length, the outer ones splayed
# outward; the light's hang free, the heavy's reach the upper chest without entering it and end
# above the translucent chest dome while it looks level or up; dim
# stripes in the player colour along each, clearly dimmer than the stripes of the tentacle arms in
# the 2.6 m shot; looking up the beard lifts off the chest and hangs from the chin; looking down it
# stays on the chest and sinks with the chin; at 10 m it is gone or a dark smudge.
# Wrong: a tentacle passing through the chest while the chin is clear of it; a gap between a
# tentacle's root and the chin; a kinked or folded tentacle; tentacles merged into one slab or one
# flat blade in profile; a heavy tentacle's tip turning milky under the chest dome; a beard brighter than the eyes; a beard that hides the medium's chest muscles.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/core_beard/core_beard_a_heads"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

suits=("light:1500" "medium:1630" "heavy:1750")
looks=("level:0" "up30:30" "down30:-30" "upfull:89" "downfull:-89")

for row in "${suits[@]}"; do
    suit="${row%%:*}"
    height="${row#*:}"
    for look in "${looks[@]}"; do
        look_name="${look%%:*}"
        pitch="${look#*:}"
        for view in "front:0,1200" "side:1200,60" "quarter:850,850"; do
            view_name="${view%%:*}"
            "$V" --out "$out/${suit}_${look_name}_${view_name}_1280x720" --ego-team 1 \
                --suit "$suit" --suit-model mesh --weapons sword,none,none,none,none,none \
                --camera free --camera-frame body --camera-at "${view#*:},$height" \
                --look-at "0,60,$height" --do "look:0,${pitch}@0" --at 800 --size 1280x720 "$@"
        done
    done
    "$V" --out "$out/${suit}_level_arms_1280x720" --ego-team 1 \
        --suit "$suit" --suit-model mesh --weapons sword,none,none,none,none,none \
        --camera free --camera-frame body --camera-at "1840,1840,$height" \
        --look-at "0,0,$((height - 250))" --at 800 --size 1280x720 "$@"
    "$V" --out "$out/${suit}_level_far_1280x720" --ego-team 1 \
        --suit "$suit" --suit-model mesh --weapons sword,none,none,none,none,none \
        --camera free --camera-frame body --camera-at "0,10000,$height" \
        --look-at "0,60,$height" --at 800 --size 1280x720 "$@"
done
