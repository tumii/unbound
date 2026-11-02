#!/usr/bin/env bash
# The thrusters of all three factions, mesh model, 1280x720: per faction (team 0 MERC, 1 CORE, 2
# DEEP) a heavy from the side at 3 m idle, jetting up, jetting down and dashing, then a medium from
# the back at 3 m jetting forward.
# Output: <out>/<faction>/<shot>/.
# Correct: CORE striped trunks and DEEP ringed antennae in the orbs' places, straight along the rest
# direction at idle, nozzles turned along the jet with the trunk bending into them, every flame
# starting exactly where the MERC orb's flame starts; stripes and rings unbroken, in the effect
# colour's hue; MERC orbs as before. Wrong: flames starting anywhere else than in the MERC shot,
# trunks reaching visibly past the old orb's size, nozzles facing away from their flame, rings
# merged over the sleeves. Extra arguments after the output directory go to the scene viewer.
# Re-shoot at range and in a warm player colour: add `--distance 5000 --body-color F0783C`. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/faction_d_thrusters}"
shift || true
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
