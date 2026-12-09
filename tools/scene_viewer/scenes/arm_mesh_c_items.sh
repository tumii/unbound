#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The gripper arm in high detail (--suit-model mesh), 1280x720. <out>/idle_throw: the heavy from
# behind, 3.5 m, throwing at 100, shot at 100 (idle), 350, 600 (windup), 660, 800, 1100 (as
# arm_a_throw.sh). <out>/flag: the medium carrying a flag, from behind, 3 m, at 300 (as
# flag_a_stand_third_person.sh, closer). <out>/grapple: the heavy's grapple launcher charged from
# 300 for 600 ms, from the side, at 300, 450, 550, 700, 900, 1200 (as rails_g_grapple.sh).
# Correct: armour-coloured chamfered fingers around the grenade and the flag pole; dark hub ball;
# round sleeves with thin glowing lips; no colour change while holding (no hold cue in mesh mode).
# Wrong: fingers or claws in the player colour; a fallback primitive among the meshes.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/arm_mesh/arm_mesh_c_items"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

"$V" --out "$out/idle_throw" --suit heavy --suit-model mesh --camera back --distance 3500 \
    --size 1280x720 --do throw@100 --at 100,350,600,660,800,1100 "$@"
"$V" --out "$out/flag" --hud default --suit medium --suit-model mesh --camera back \
    --distance 3000 --size 1280x720 --flags --at 300 "$@"
"$V" --out "$out/grapple" --suit heavy --suit-model mesh --arm-item grapple --camera side \
    --hud default --do "throw_hold:600@300" --at 300,450,550,700,900,1200 --size 1280x720 "$@"
