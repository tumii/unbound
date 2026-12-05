#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Shot E: the "Connecting to ..." box. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary (never builds it itself; run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ui_e_connecting}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --menu connecting \
    --size 1280x720 \
    --at 0
