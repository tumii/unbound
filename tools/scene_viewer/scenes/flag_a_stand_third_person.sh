#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A team-2 flag at home on its stand, seen from behind the agent in third person -- the grey 3m disc
# + smaller socket cylinder on the ground, a pole with a T-bar and a 1m square team-coloured patch
# standing in the socket, about 3 m tall (one and a half medium capsules).
# Wrong: no disc under the pole, the patch not team-coloured (team 2's hue), the pole shorter than
# about 3 m, the flag floating or sunk into the ground, the flag hidden behind the agent's own
# body (it stands 4m ahead and 2.5m to the right of the agent, off its forward axis). Run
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
