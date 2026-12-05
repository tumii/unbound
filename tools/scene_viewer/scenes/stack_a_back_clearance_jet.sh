#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# With the main booster firing straight up, flames go down from the outlets and the raised back
# stack sits clear above the thruster body -- no weapon box intersects a flame cone. Run `bazel
# build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/stack_a_back_clearance_jet}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera back \
    --distance 3500 \
    --size 1280x720 \
    --do "jet:1000@0,thrust_z:u:1000@0" \
    --at 500
