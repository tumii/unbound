#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The raised buckler's pose, per suit and per current gun. The ego carries the buckler in its melee
# slot and a gun current (`--slot`), and holds the melee key from 100 ms to 700 ms (`melee_hold`).
# Shots, for side, front, first and third person: 50 ms the buckler down, its grip resting on the
# left forearm, the gun in the hands; 200 ms and 400 ms the buckler up: the left fist straight out
# along the view with the back of the hand up and the buckler grip closed across it (gone from the
# forearm), the gun still in the right hand, no left hand on the gun; 800 ms released, the left
# arm back at its rest and the grip back on the forearm. No shell or dome is drawn yet.
# `pitch60` / `pitch-60` (side, 400 ms, view pitch +-60 degrees): the fist still along the view.
# Wrong: the left arm through the body or the gun at any pitch; the grip left on the forearm while
# up; the left hand steadying or grabbing the gun while up; a laser beam while up. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary (run it outside
# the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/buckler_a"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer
run() {
    local suit="$1" weapons="$2" slot="$3"
    for camera in side front first third; do
        "$V" --out "$out/$suit/slot$slot/$camera" --map flat --suit "$suit" --weapons "$weapons" \
            --slot "$slot" --camera "$camera" --do "melee_hold:600@100" --at 50,200,400,800 \
            --size 1280x720 "${@:4}"
    done
}
pitches() {
    local suit="$1" weapons="$2" slot="$3"
    for pitch in 60 -60; do
        "$V" --out "$out/$suit/pitch$pitch" --map flat --suit "$suit" --weapons "$weapons" \
            --slot "$slot" --camera side --do "look:0,$pitch@0,melee_hold:600@100" --at 400 \
            --size 1280x720 "${@:4}"
    done
}
run light buckler,pistol,disc_launcher_s 1 "$@"
run light buckler,pistol,disc_launcher_s 2 "$@"
pitches light buckler,pistol,disc_launcher_s 1 "$@"
run medium buckler,pistol,chaingun_s,chaingun_m 1 "$@"
run medium buckler,pistol,chaingun_s,chaingun_m 3 "$@"
pitches medium buckler,pistol,chaingun_s,chaingun_m 3 "$@"
run heavy buckler,shotgun,chaingun_s,disc_launcher_m,mortar 1 "$@"
run heavy buckler,shotgun,chaingun_s,disc_launcher_m,mortar 3 "$@"
run heavy buckler,shotgun,chaingun_s,disc_launcher_m,mortar 4 "$@"
pitches heavy buckler,shotgun,chaingun_s,disc_launcher_m,mortar 4 "$@"
