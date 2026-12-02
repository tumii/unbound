#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A light (default loadout, back and side views at 100ms).
# Correct: the utility arm rises from the pack top, runs back and hangs its long segment down and
# back behind the gun; the light's one stowed gun points straight back from the lower pack, held by
# its two tubes from the pack's sides. Wrong: any arm or gun through another gun or the body; a tube
# through the pack or the gun. Over-corrected: the arm's tail sticking out a metre behind the suit.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_a_idle_light}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/back" \
    --suit light \
    --camera back \
    --size 1280x720 \
    --at 100

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/side" \
    --suit light \
    --camera side \
    --size 1280x720 \
    --at 100
