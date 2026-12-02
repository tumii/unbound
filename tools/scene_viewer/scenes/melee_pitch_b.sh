#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Companion to melee_pitch_a.sh, looking DOWN instead of up -- the ego looks 30 degrees down
# (`look:0,-30@0`) before committing a swing (`fire@100`); the swing should read as tilted below
# level from the same fixed side orbit (see melee_pitch_a.sh's own comment for why a side camera at
# yaw 0 shows the latched pitch unambiguously). 150ms/300ms sample the same two points across the
# 250ms swing (unbound/common/weapon/melee_table.hpp) as melee_pitch_a.sh, so the two scenes are
# directly
# comparable. Wrong: the blade reads level regardless of the look angle, or points up instead of
# down. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/melee_pitch_b}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --camera side \
    --distance 4200 \
    --size 1280x720 \
    --do "look:0,-30@0,fire@100" \
    --at 150,300
