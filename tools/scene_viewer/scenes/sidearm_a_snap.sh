#!/usr/bin/env bash
# The side arm's wrist harness, 1280x720, mid detail (--suit-model body) and mesh mode, every
# suit, from the side and the front, the 20 ms draw at 2 ms steps:
# - draw_melee: settled on the melee slot, the pistol drawn at 300 (frames 300 to 320);
# - draw_small: settled on the small gun (slot 2), the pistol drawn at 300 (frames 300 to 320);
# - put_away: settled on the pistol, the melee slot drawn at 300 (frames 300 to 450);
# - rest_small: the pistol at rest while the small gun is held (frame 300).
# Output: <out>/<sequence>/<model>/<suit>/<camera>/.
# Correct: at rest the pistol lies along the top of the right forearm, muzzle toward the elbow, on a
# slim dark strap hinged at the thumb side of the wrist, clear of the forearm, the held gun and the
# tubes. Drawing, the arm comes forward and the hand opens (300 to 310), the pistol flips over the
# wrist into the open palm on its strap (310 to 317), the hand closes on it (317 to 320); from the
# small gun the right hand leaves the gun at once, the left hand takes it to the left tube. Putting
# away, the hand opens (300 to 315), the pistol flips back onto the forearm (315 to 350), then the
# hand goes on to the ready pose.
# Wrong: the pistol through the forearm, the fingers or the body; the strap stretching or leaving
# the wrist; the hand closed before the pistol arrives; the pistol floating unheld at 300.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/sidearm-snap}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

draw_at="300,302,304,306,308,310,312,314,316,318,320"
put_away_at="300,305,310,315,320,330,340,350,375,400,450"

shoot() {
    local sequence="$1" weapons="$2" actions="$3" at="$4"
    shift 4
    for model in body mesh; do
        for suit in light medium heavy; do
            for camera in side front; do
                "$V" --out "$out/$sequence/$model/$suit/$camera" --suit "$suit" \
                    --suit-model "$model" --weapons "$weapons" --camera "$camera" \
                    --do "$actions" --at "$at" --size 1280x720 "$@"
            done
        done
    done
}

shoot draw_melee "melee,pistol" "switch:0@0,switch:1@300" "$draw_at" "$@"
shoot draw_small "melee,pistol,chaingun_s" "switch:2@0,switch:1@300" "$draw_at" "$@"
shoot put_away "melee,pistol" "switch:1@0,switch:0@300" "$put_away_at" "$@"
shoot rest_small "melee,pistol,chaingun_s" "switch:2@0" "300" "$@"
