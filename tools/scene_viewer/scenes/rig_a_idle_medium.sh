#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A medium (default loadout, back and side views at 100ms).
# Correct: the utility arm rises from the pack top, runs back and hangs its long segment down and
# back behind the guns; the two guns point straight back from the pack, the small one low, the
# medium one high, each held by its two tubes from the pack's sides. Wrong: any arm or gun through
# another gun or the body; a tube through the pack or a gun. Over-corrected: the arm's tail
# sticking out a metre behind the suit.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_a_idle_medium}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/back" \
    --suit medium \
    --camera back \
    --size 1280x720 \
    --at 100

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/side" \
    --suit medium \
    --camera side \
    --size 1280x720 \
    --at 100
