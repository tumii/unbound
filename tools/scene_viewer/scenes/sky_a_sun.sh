#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The sun on `--map ubd_rabbit_hole` (P-REN-68), seen from a world camera 400 m up, looking along the
# baked sun direction (azimuth 20, elevation 50 degrees: 0.604023, 0.219846, 0.766044), 1000 m out.
# Correct: one round warm-white disc at the image centre, about 6 px across, on the blue gradient,
# no stars. Wrong: no disc, a disc off centre, a square or ragged disc. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/sky_a_sun}"

shoot() {
    local name="$1"
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$name" \
        --map ubd_rabbit_hole \
        --suit medium \
        --spawn-xy 0,0,300 \
        --camera free \
        --camera-frame world \
        --camera-at 0,0,400000 \
        --look-at 604023,219846,1166044 \
        --size 1280x720 \
        --at 500
}

shoot sun
