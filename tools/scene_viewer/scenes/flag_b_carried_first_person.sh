#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The flag carried in first person -- the utility arm holds it up behind the head (segments 1-2
# straight up, the forearm straight back), upright, gripped 100 mm below the cloth, so nothing of
# the flag shows in the view; the arm row reads "Flag" with one full pip.
# Wrong: the patch or the pole anywhere in the view. Run `bazel build //tools/scene_viewer` first;
# this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/flag_b_carried_first_person}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default \
    --suit medium \
    --camera first \
    --size 1280x720 \
    --flags \
    --at 300
