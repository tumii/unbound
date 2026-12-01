#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A thrown flag: the ego carries a team-2 flag and throws it at 100 ms on the 400 m floor. It flies,
# lands and stays dropped: nothing grabs it back. Shots in flight (300 ms) and at rest (2500 ms).
# Checked with `scene_trace`: flag phase flying then dropped, no `event flag grabbed`.
# Wrong: the flag back in the suit's hand, or hanging in the air at 2500 ms.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/flag_c_thrown}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map flat \
    --flags \
    --camera side \
    --distance 16000 \
    --size 1280x720 \
    --do "throw@100" \
    --at 300,2500
