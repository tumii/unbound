#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The raised buckler's projector bubble and dome, per suit. The ego carries the buckler in its
# melee slot and holds the melee key from 100 ms to 700 ms (`melee_hold`). Shots at 50, 200, 400
# and 800 ms in first person, first person at `--self-view none`, third person, front, side and
# the 2D view: 50 ms nothing; 200 ms the projector bubble (a small tinted half orb over the left
# fist, the fist showing through) half grown and the dome (a translucent effect-coloured half
# sphere in front of the body, its flat face through the capsule centre across the look) at half
# strength; 400 ms both full, the dome's rim glowing faintly from outside; 800 ms both gone. In
# first person (every self-view, `none` included) a faint tint, nearly clear around the image
# centre and a little stronger toward the edges, no rim in view; with the self-view on, the
# bubble sits over the left fist. In 2D a translucent half disc on the facing side of the capsule,
# clipped at the feet, and a small half disc at the left fist. `look60` / `look-60` (front and
# first, 400 ms, view pitch +-60 degrees): the dome tilts with the look, its clear centre stays on
# the image centre in first person. Wrong: no dome in first person at self-view none; the dome
# wrapping the body like a capsule; the dome on the back side; the clear spot off the image
# centre; a solid glowing ball on the fist; a dome or a bubble at 800 ms; the outside dome hiding
# the suit's colours. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary (run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/buckler_b"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer
run() {
    local suit="$1" weapons="$2" slot="$3"
    local view
    for view in first first_none third front side 2d; do
        local args
        case "$view" in
            first_none) args=(--camera first --self-view none) ;;
            2d) args=(--backend 2d) ;;
            *) args=(--camera "$view") ;;
        esac
        "$V" --out "$out/$suit/$view" --map flat --suit "$suit" --weapons "$weapons" \
            --slot "$slot" "${args[@]}" --do "melee_hold:600@100" --at 50,200,400,800 \
            --size 1280x720 "${@:4}"
    done
    for pitch in 60 -60; do
        for camera in front first; do
            "$V" --out "$out/$suit/look$pitch/$camera" --map flat --suit "$suit" \
                --weapons "$weapons" --slot "$slot" --camera "$camera" \
                --do "look:0,$pitch@0,melee_hold:600@100" --at 400 --size 1280x720 "${@:4}"
        done
    done
}
run light buckler,pistol,disc_launcher_s 2 "$@"
run medium buckler,pistol,chaingun_s,chaingun_m 3 "$@"
run heavy buckler,shotgun,chaingun_s,disc_launcher_m,mortar 3 "$@"
