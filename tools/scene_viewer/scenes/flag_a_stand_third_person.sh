#!/usr/bin/env bash
# PLAN-flag: a team-2 flag at home on its stand, seen from behind the agent in third person -- the
# grey 3m disc + smaller socket cylinder on the ground, a pole with a T-bar and a 1m square
# team-coloured patch standing in the socket, roughly two capsule heights tall. Wrong: no disc
# under the pole, the patch not team-coloured (team 2's hue), the pole shorter than about two
# capsule heights (light suit ~1.8m each), the flag floating or sunk into the ground. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/flag_a_stand_third_person}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default \
    --suit medium \
    --camera back \
    --distance 7000 \
    --size 1280x720 \
    --flags \
    --at 300
