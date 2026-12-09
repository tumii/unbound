#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The light's H harness: the breast band wraps round both flanks into the pack and the straps run
# over the shoulders and down the back into the pack top. Light, mesh mode, front, side and back,
# 1.5 m away, at 1280x720, only the strapped melee weapon. Output: <out>/<camera>/.
# Correct: chevron straps over both shoulders down the back, buried in the pack; every band row
# continuing round the flank and ending in the pack. Wrong: a strap or band end in the air.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/compact-pods/mounts_c_harness"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for camera in front side back; do
    "$V" --out "$out/$camera" --suit light --suit-model mesh --camera "$camera" --distance 1500 \
        --size 1280x720 --weapons sword,none,none,none,none,none --at 100 "$@"
done
