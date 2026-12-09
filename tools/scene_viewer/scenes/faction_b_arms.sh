#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The robot arms of all three factions, mesh model, 1280x720. Per faction (team 0 MERC, 1 CORE,
# 2 DEEP) three subjects, each 3 m from the camera: a heavy with its default loadout from the back
# at 200ms, a medium's throw cycle from the side and a light at idle from the side.
# Output: <out>/<faction>_{heavy_back,medium_throw,light_idle}/.
# Correct: CORE's utility arm and large arm are one smooth round tube from the pack to the gripper
# with three glowing stripes following it, the gripper and held items where MERC's are; MERC keeps
# its jointed arm of cylinders and balls; DEEP's arms are conic sleeves in the team colour along
# CORE's curve, a ring in the player's hue at every junction, the gripper where MERC's is. Wrong:
# kinks or gaps at the old joints, the tube missing the hub, stripes off the tube, a CORE arm through
# the helmet, DEEP sleeves detached, rings white or off the tube. Extra arguments after
# the output directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/faction_b_arms"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for faction in merc:0 core:1 deep:2; do
    name="${faction%%:*}"
    team="${faction##*:}"
    common=(--ego-team "$team" --suit-model mesh --distance 3000 --size 1280x720)
    "$V" "${common[@]}" \
        --out "$out/${name}_heavy_back" \
        --suit heavy \
        --weapons sword,shotgun,chaingun_s,disc_launcher_m,mortar,none \
        --camera back \
        --at 200 \
        "$@"
    "$V" "${common[@]}" \
        --out "$out/${name}_medium_throw" \
        --suit medium \
        --camera side \
        --do throw@100 \
        --at 100,350,600,660,800,1100 \
        "$@"
    "$V" "${common[@]}" \
        --out "$out/${name}_light_idle" \
        --suit light \
        --camera side \
        --at 200 \
        "$@"
done
