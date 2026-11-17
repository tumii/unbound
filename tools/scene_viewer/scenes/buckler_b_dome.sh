#!/usr/bin/env bash
# The raised buckler's emitter and shell, per suit. The ego carries the buckler in its melee slot
# and holds the melee key from 100 ms to 700 ms (`melee_hold`). Shots at 50, 200, 400 and 800 ms in
# first person, first person at `--self-view none`, third person, front, side and the 2D view:
# 50 ms nothing; 200 ms the emitter (a small opaque effect-coloured lens on the left fist's
# knuckles) half grown and the shell (an effect-coloured half capsule hugging the body, slightly
# larger than the suit, on the look side, cut by the plane through the capsule centre across the
# look) at half strength; 400 ms both full, the emitter a round dome on the front of the folded
# fingers, its top level with the back of the hand and clear of the laser stud, glowing with a
# small halo,
# the fist and the grip plain around it, the shell's edge glowing faintly from outside; 800 ms both
# gone. In first person (every self-view, `none` included) a faint tint, nearly clear around the
# image centre and a little stronger toward the edges, no rim in view; with the self-view on, the
# lens sits on the left fist. In 2D a translucent half stadium (the capsule outline grown a
# little, cut through its centre) on the facing side of the capsule and a small half disc at the
# left fist. `look60` / `look-60` (front and first, 400 ms, view pitch +-60 degrees): the shell's
# cut tilts with the look, its clear centre stays on the image centre in first person, and only
# the lens shows at the fist above or below the shell. Wrong: no dome in first person at self-view
# none; a large half sphere reaching well beyond the body; the shell on the back side; the clear
# spot off the image centre; a tinted bubble or a second dome around the fist; the lens hidden
# inside the fist, detached from it, touching or swallowing the laser stud on the back of the
# hand, or its halo washing out the shell or the left of the first
# person view; a shell or a lens at 800 ms; the outside shell hiding the suit's colours. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary (run it
# outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/buckler_b}"
shift || true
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
