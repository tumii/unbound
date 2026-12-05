#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Shot C: the loadout screen with its nine rows. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary (never builds it itself; run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ui_c_loadout_screen}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --menu loadout \
    --size 1280x720 \
    --at 0
