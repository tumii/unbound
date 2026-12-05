#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Shot A: the default HUD layout over a first-person view, jet and forward caps lit. Run `bazel
# build //tools/scene_viewer` first; this only runs the already-built binary (never builds it
# itself; run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ui_a_hud}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default \
    --suit medium \
    --camera first \
    --size 1280x720 \
    --do jet:400@0,move:f:400@0 \
    --at 300
