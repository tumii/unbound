#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Shot G: the map-select screen (bird's-eye camera, spawn zones, the funnel column at its first
# stage) over the skatepark map. Look for the hill's spawn-zone fills lying on the hill, the
# floor zones on the floor, and the terrain shading showing the hill bright. Run
# `bazel build //tools/scene_viewer //maps:all` first; this only runs the already-built binary
# (never builds it itself; run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ui_g_map_select_skatepark}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map bazel-bin/maps/ubd_skatepark.map.ubd \
    --menu map-select \
    --size 1280x720 \
    --at 0
