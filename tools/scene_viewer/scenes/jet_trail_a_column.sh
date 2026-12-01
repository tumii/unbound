#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Each suit jets straight up for 1.5 s from rest and falls back down its own column; the camera
# looks at the column side-on from the world frame. The jet trails should read thin and faint at
# 1500, widest at the bottom by 5000, fainter at 8000 and gone at 11600, with no discs at the
# segment joints. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/jet_trail_a_column}"

shoot() {
    local suit="$1" camera_at="$2" look_at="$3"
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$suit" \
        --suit "$suit" \
        --size 1280x720 \
        --do "jet:1500@0,thrust_z:u:1500@0" \
        --camera free \
        --camera-frame world \
        --camera-at "$camera_at" \
        --look-at "$look_at" \
        --at 1500,3000,5000,8000,11600
}

shoot light 25000,0,11364 0,0,11364
shoot medium 20000,0,7437 0,0,7437
shoot heavy 20000,0,5261 0,0,5261
