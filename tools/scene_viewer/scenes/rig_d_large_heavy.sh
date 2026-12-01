#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A heavy (which spawns with the mortar drawn) switches to its shotgun at 0 and back to the mortar
# (position 4) at 800; side views from the suit's right and from its left (the large arm's side).
# Correct: at 700 the mortar rests muzzle up on the short two-segment arm held straight back from
# the pack's top left; from 800 it swings up over the left shoulder with the arm on it (840, 870,
# 950). Wrong: a gap between the grip and the mortar while it hangs or swings; the mortar through
# the head.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_d_large_heavy}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/right" \
    --suit heavy \
    --camera side \
    --size 1280x720 \
    --do "switch:1@0,switch:4@800" \
    --at 700,840,870,950

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/left" \
    --suit heavy \
    --camera free \
    --camera-frame body \
    --camera-at "-3200,-400,1500" \
    --look-at "0,-400,1400" \
    --size 1280x720 \
    --do "switch:1@0,switch:4@800" \
    --at 700,840,870,950
