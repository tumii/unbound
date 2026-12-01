#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The voice menu open at its Global node ("VG") over the shipped HUD on the flat map, at 1280x720
# and 1920x1080. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary (never builds it itself; run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/vgs}"
for size in 1280x720 1920x1080; do
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/vg_$size" \
        --map flat \
        --hud configs/default.hud.cfg \
        --match \
        --voice-menu VG \
        --size "$size" \
        --at 300
done
