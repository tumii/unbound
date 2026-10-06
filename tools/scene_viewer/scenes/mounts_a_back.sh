#!/usr/bin/env bash
# PLAN-compact-pods: the pack merged into the torso, the orbs' pans, struts, yokes and the arm
# sockets, per suit, mesh mode, no gun (only the strapped melee weapon, the one slot the scene
# viewer cannot leave empty), 3 m away from the back, the side and three-quarter back, at 1280x720;
# once more with `--mesh-armor off`. Output: <out>/<suit>_<camera>/ and <out>/<suit>_<camera>_bare/.
# Correct: the pack is one piece with the back (team colour, no gap); each main orb sits in a pan
# under the pack; each shoulder orb rests just over its shoulder joint on a strut running down and
# inward to the pack or back, the heavy's hip orbs on a strut from the pack's side edge, each held by
# a dark Y-fork (no pan); the ankle orbs sit in pans on the shins; cups under the arm roots. Wrong: floating pans or struts, a strut entering a shoulder, a gap between pack
# and back. Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/compact-pods/mounts_a_back}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

views=(
    "back|--camera back"
    "side|--camera side"
    "three_quarter|--camera back --do look:45,0@0"
)

for suit in light medium heavy; do
    for entry in "${views[@]}"; do
        name="${entry%%|*}"
        read -r -a view <<<"${entry#*|}"
        common=(--suit "$suit" --suit-model mesh --weapons melee,none,none,none,none,none
            --distance 3000 --size 1280x720 --at 400 "${view[@]}")
        "$V" --out "$out/${suit}_${name}" "${common[@]}" "$@"
        "$V" --out "$out/${suit}_${name}_bare" "${common[@]}" --mesh-armor off "$@"
    done
done
