#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The side arm on its forearm mount, 1280x720, mid detail (--suit-model body) and mesh mode, every
# suit, from the side and the front (and first person for draw_small and rest_small), the 20 ms
# draw at sub-tick 2 ms steps:
# A switch scripted at 300 takes effect on the next tick, so its 20 ms draw runs 310 to 330.
# - draw_melee: settled on the melee slot, the pistol drawn at 300 (frames 310 to 330);
# - draw_small: settled on the small gun (slot 2), the pistol drawn at 300 (frames 310 to 330);
# - put_away: settled on the pistol, the melee slot drawn at 300 (frames 310 to 460);
# - rest_small: the pistol at rest while the small gun is held (frame 300);
# - rest_melee: the pistol at rest with the melee slot current (frame 300);
# - draw_up75, draw_down75: draw_melee looking 75 degrees up and down (frames 310 to 330);
# - rest_impaler: the pistol at rest while the impaler S is held (frame 300).
# Output: <out>/<sequence>/<model>/<suit>/<camera>/.
# Correct: at rest the pistol lies along the outer (pinky) side of the right forearm armour, its
# top on the armour's centre line (the ridge), its muzzle at the armour's front edge pointing at
# the hand, its grip pointing away from the arm; a grey strap runs from a pin on the ridge to the
# back of the grip. In body mode it sits a little inside the thicker forearm; a long side arm
# reaches past the elbow. Drawing: 310 to 320 the arm comes forward and the hand opens; 320 to 328
# the pistol swings in one arc about the pin, the strap turning about it, into the open palm; 328
# to 330 the hand closes. Putting away: the hand opens, the pistol arcs back onto the forearm
# armour by about 360, then the hand turns on to its next pose. The rest follows the forearm bone,
# never the wrist: with the small gun held the pistol stays on the armour while the hand bends.
# Wrong: a gap between gun and armour in mesh mode, the gun sunk into the armour in mesh mode, the
# gun under the forearm behind the wrist, the gun tilted with the hand; two separate motions
# (swing, then a sideways slide), the pin moving along the arm, the strap stretching visibly on a
# straight wrist, frames 320 to 328 identical. Clipping through the forearm, hand, body or
# thrusters on the way is accepted.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/sidearm-snap"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

draw_at="310,312,314,316,318,320,322,324,326,328,330"
put_away_at="310,315,320,325,330,340,350,360,385,410,460"

shoot() {
    local sequence="$1" weapons="$2" actions="$3" at="$4" cameras="$5"
    shift 5
    for model in body mesh; do
        for suit in light medium heavy; do
            for camera in $cameras; do
                "$V" --out "$out/$sequence/$model/$suit/$camera" --suit "$suit" \
                    --suit-model "$model" --weapons "$weapons" --camera "$camera" \
                    --do "$actions" --at "$at" --size 1280x720 "$@"
            done
        done
    done
}

shoot draw_melee "sword,pistol" "switch:0@0,switch:1@300" "$draw_at" "side front" "$@"
shoot draw_small "sword,pistol,chaingun_s" "switch:2@0,switch:1@300" "$draw_at" \
    "side front first" "$@"
shoot put_away "sword,pistol" "switch:1@0,switch:0@300" "$put_away_at" "side front" "$@"
shoot rest_small "sword,pistol,chaingun_s" "switch:2@0" "300" "side front first" "$@"
shoot rest_melee "sword,pistol" "switch:0@0" "300" "side front" "$@"
shoot draw_up75 "sword,pistol" "switch:0@0,look:0,75@0,switch:1@300" "$draw_at" "side front" "$@"
shoot draw_down75 "sword,pistol" "switch:0@0,look:0,-75@0,switch:1@300" "$draw_at" "side front" \
    "$@"
shoot rest_impaler "sword,pistol,impaler_s" "switch:2@0" "300" "side front first" "$@"
