#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The thrusters of all three factions, mesh model, 1280x720: per faction (team 0 MERC, 1 CORE, 2
# DEEP) a heavy from the side at 3 m idle, jetting up, jetting down and dashing, then a medium from
# the back at 3 m jetting forward.
# Output: <out>/<faction>/<shot>/.
# Correct: CORE striped trunks and DEEP ringed antennae from a root on the body to a nozzle: a main
# thruster's from beside the spine ridge under the gun-carrier tube, straight down the back and
# bending to its nozzle only below the stowed gun (the heavy's in two stacked layers, the upper
# layer bending first), the heavy's waist thruster's in one bow from the outer edge of that bundle,
# every other in one bow from shoulder or shin; the trunk's end turned along the jet, every flame starting
# exactly where the MERC orb's flame starts; stripes and rings unbroken, in the effect colour's hue;
# MERC draws orbs on stilts from the same roots, a main's stilt bent once below the stowed gun.
# Wrong: flames starting anywhere else than in the
# MERC shot, a nozzle facing away from its flame, a stalk or stilt detached from the body or from
# its nozzle or orb, DEEP rings broken into wedges or
# merged over the sleeves, stripes or rings gone white. Extra arguments after the output directory
# go to the scene viewer. Re-shoot at range and in a warm colour: add `--distance 5000
# --effect-color F0783C`. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/faction_d_thrusters"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for faction in merc:0 core:1 deep:2; do
    name="${faction%%:*}"
    team="${faction##*:}"
    common=(--ego-team "$team" --suit-model mesh --distance 3000 --size 1280x720)
    "$V" --out "$out/$name/idle" "${common[@]}" --suit heavy --camera side --at 500 "$@"
    "$V" --out "$out/$name/jet_up" "${common[@]}" --suit heavy --camera side \
        --do "jet:800@0,thrust_z:u:800@0" --at 300 "$@"
    "$V" --out "$out/$name/jet_down" "${common[@]}" --suit heavy --camera side \
        --do "jet:800@0,thrust_z:d:800@0" --at 300 "$@"
    "$V" --out "$out/$name/dash" "${common[@]}" --suit heavy --camera side \
        --do "jet:800@0,move:f:800@0,dash@300" --at 350 "$@"
    "$V" --out "$out/$name/jet_forward" "${common[@]}" --suit medium --camera back \
        --do "jet:800@0,move:f:800@0" --at 300 "$@"
done
