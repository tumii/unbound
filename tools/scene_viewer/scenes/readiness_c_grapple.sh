#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A light suit with the grapple holds the arm key for 600ms from 300ms, seen from the side with the
# default HUD. Correct: at 300ms (the hold's first tick) the launcher hangs at rest and the arm row
# is clear or wholly grey; at 550ms the launcher is half way up and the right half of the arm row
# grey (clearing from the left); at 800ms the launcher is at the firing pose and the arm row clear;
# at 1200ms (the hook launched on the release, ~910ms) the launcher is still up (the hook still
# flying, which it does for up to 1 s, or attached). Wrong: the launcher at the firing pose at
# 300ms; the launch before 800ms; a white bar instead of the grey veil. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/readiness_c_grapple}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item grapple \
    --camera side \
    --size 1280x720 \
    --hud default \
    --do "throw_hold:600@300" \
    --at 300,550,800,1200
