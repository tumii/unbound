#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The testbed map from a world camera that stands under the testbed's slab and looks up along its
# ceiling. Correct: the ceiling fills the upper part of the frame, in its own colours, with the blue
# terrain paint circle (r 3 m about (6000, 10000)) on it. Wrong: sky or
# the clear colour where the ceiling should be (a ceiling culled from below). Run `bazel build
# //tools/scene_viewer //maps:all` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_d_testbed_ceiling}"

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map bazel-bin/maps/ubdev_testbed.map.ubd \
    --suit medium \
    --camera free \
    --camera-frame world \
    --camera-at 6000,2000,2500 \
    --look-at 6000,12300,5500 \
    --size 1280x720 \
    --at 100
