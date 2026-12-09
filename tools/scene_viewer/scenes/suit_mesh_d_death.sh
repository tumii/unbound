#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Death: death_debris_a_blast_kill.sh's scene with `--suit-model mesh`. Agent 1 (light, team 2)
# stands at x=5000mm; the ego (heavy, team 1, medium disc launcher) fires an aimed disc at it at
# 600, 2500, 4500 and 6500 ms until one kills it. Front camera at 13 m, at 1280x720 and 1920x1080.
# The scene viewer renders only at shot times and a suit falls apart only when an earlier rendered
# frame drew it, so the shots run every 100 ms from 500 ms: the frame before the death is always
# rendered. A shot named N shows the world after the step starting at N. The judged shots: the last
# shot with the victim standing (D - 100 ms), the first shot without it (the death frame, D), D +
# 200 ms and D + 1 s; the others only keep the frames connected.
# Correct: the pieces are the body's own meshes (the dark smooth limbs and torso, the pack, the
# visor band, the two palms as boxes), each turning rigidly as one piece, flying away from the
# blast and lying on the ground at D + 1 s. Wrong: a piece drawn as a primitive box or tube other
# than the palms, a piece inside-out, pieces of another suit's size. Extra arguments after the
# output directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/suit_mesh_d_death"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
shots="$(seq -s, 500 100 8000)"
for size in 1280x720 1920x1080; do
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${size}" \
        --map flat \
        --agent "suit=light,team=2,x=5000" \
        --suit heavy \
        --ego-team 1 \
        --weapons "sword,shotgun,chaingun_s,disc_launcher_m,mortar,none" \
        --do "0:aim_at:1@0,0:switch:3@0,0:fire_hold:100@600,0:aim_at:1@2400,0:fire_hold:100@2500,0:aim_at:1@4400,0:fire_hold:100@4500,0:aim_at:1@6400,0:fire_hold:100@6500" \
        --camera front \
        --distance 13000 \
        --size "$size" \
        --suit-model mesh \
        --at "$shots" \
        "$@"
done
