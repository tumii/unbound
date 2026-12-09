#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Both hands on the speed lance, per suit and per current gun. The ego carries the speed lance in
# its melee slot and a gun current (`--slot`), and holds the melee key from 100 ms to 700 ms
# (`melee_hold`), so the lance comes out with the gun in hand. Shots, for side, front and first
# person: 50 ms the gun in the hands, the lance grip on the left forearm rail; 200 ms the lance
# out: the gun at its rest (the side arm on the right forearm with its strap folded, a tube gun on
# its tube, the heavy's mortar hanging from the large arm), the left fist closed under the shaft
# ahead of the left shoulder with the left upper arm outside the shaft, the right hand palm-up
# under the shaft a hand's width farther forward; in first person the tip on the image centre,
# any visible hand on the shaft, no gun in view; 800 ms retracted, the gun back in the hands.
# `pitch30` / `pitch-30` (side, 200 ms, view pitch +-30 degrees): both hands still on the shaft.
# Wrong: a gun floating in front of the body while the lance is out; a hand off the shaft; the
# lance through the upper arm; a reload hand while the lance is out. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary (run it outside
# the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/speed_lance_c"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer
run() {
    local suit="$1" weapons="$2" slot="$3"
    for camera in side front first; do
        "$V" --out "$out/$suit/slot$slot/$camera" --map flat --suit "$suit" --weapons "$weapons" \
            --slot "$slot" --camera "$camera" --do "melee_hold:600@100" --at 50,200,800 \
            --size 1280x720 "${@:4}"
    done
    for pitch in 30 -30; do
        "$V" --out "$out/$suit/slot$slot/pitch$pitch" --map flat --suit "$suit" --weapons "$weapons" \
            --slot "$slot" --camera side --do "look:0,$pitch@0,melee_hold:600@100" --at 200 \
            --size 1280x720 "${@:4}"
    done
}
run light speed_lance,pistol,disc_launcher_s 1 "$@"
run light speed_lance,pistol,disc_launcher_s 2 "$@"
run medium speed_lance,pistol,chaingun_s,chaingun_m 1 "$@"
run medium speed_lance,pistol,chaingun_s,chaingun_m 3 "$@"
run heavy speed_lance,shotgun,chaingun_s,disc_launcher_m,mortar 1 "$@"
run heavy speed_lance,shotgun,chaingun_s,disc_launcher_m,mortar 3 "$@"
run heavy speed_lance,shotgun,chaingun_s,disc_launcher_m,mortar 4 "$@"
