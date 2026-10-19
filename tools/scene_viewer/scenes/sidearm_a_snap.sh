#!/usr/bin/env bash
# The side arm's link, 1280x720, mid detail (--suit-model body) and mesh mode, every suit, from
# the side and the front (and first person for draw_small and rest_small), the 20 ms draw at
# sub-tick 2 ms steps:
# A switch scripted at 300 takes effect on the next tick, so its 20 ms draw runs 310 to 330.
# - draw_melee: settled on the melee slot, the pistol drawn at 300 (frames 310 to 330);
# - draw_small: settled on the small gun (slot 2), the pistol drawn at 300 (frames 310 to 330);
# - put_away: settled on the pistol, the melee slot drawn at 300 (frames 310 to 460);
# - rest_small: the pistol at rest while the small gun is held (frame 300);
# - rest_melee: the pistol at rest with the melee slot current (frame 300);
# - draw_up75, draw_down75: draw_melee looking 75 degrees up and down (frames 310 to 330);
# - rest_impaler: the pistol at rest while the impaler S is held (frame 300).
# Output: <out>/<sequence>/<model>/<suit>/<camera>/.
# Correct: at rest the pistol lies snug under the right forearm, muzzle forward, its front just
# behind the wrist, on a small steel-grey link (with the hand in the ready pose it lies along the
# forearm's outer side), clear of the forearm, the held gun, the tubes and the helmet; in first
# person it stays out of the view's centre. Drawing: 310 to 320 the arm comes forward and the hand opens; 320 to 326 the
# pistol swings down, forward and up, level, beside the open palm; 326 to 328 it slides sideways
# onto the grip; 328 to 330 the hand closes. From the small gun the right hand leaves the gun at
# once and the left hand takes it to the left tube. Putting away: the hand opens (310 to 320), the
# pistol slides off the grip (320 to 330) and swings back under the forearm (330 to 360), then the
# hand turns on to the ready pose.
# Wrong: a gun hanging below the forearm on a long strap at rest; the pistol through the fingers,
# the forearm, the body or the helmet; the link stretching;
# the hand closed before the pistol is seated; frames 312 to 328 identical (the snap not shown).
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/sidearm-snap}"
shift || true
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

shoot draw_melee "melee,pistol" "switch:0@0,switch:1@300" "$draw_at" "side front" "$@"
shoot draw_small "melee,pistol,chaingun_s" "switch:2@0,switch:1@300" "$draw_at" \
    "side front first" "$@"
shoot put_away "melee,pistol" "switch:1@0,switch:0@300" "$put_away_at" "side front" "$@"
shoot rest_small "melee,pistol,chaingun_s" "switch:2@0" "300" "side front first" "$@"
shoot rest_melee "melee,pistol" "switch:0@0" "300" "side front" "$@"
shoot draw_up75 "melee,pistol" "switch:0@0,look:0,75@0,switch:1@300" "$draw_at" "side front" "$@"
shoot draw_down75 "melee,pistol" "switch:0@0,look:0,-75@0,switch:1@300" "$draw_at" "side front" \
    "$@"
shoot rest_impaler "melee,pistol,impaler_s" "switch:2@0" "300" "side front first" "$@"
