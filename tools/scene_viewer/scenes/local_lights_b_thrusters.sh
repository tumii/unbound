#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Each suit jets straight up for 1.5 s from rest over flat ground; the camera looks at it side-on.
# Correct: a soft pool in the suit's effect colour on the ground under and around the suit, widest
# at 100 ms, narrower at 300 ms and gone once the suit is above about 6 m; the heavy's pool
# brighter than the light's. Wrong: no pool; a dark spot straight under the suit inside a lit ring;
# the pool stays after the flames go out. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/local_lights_b_thrusters}"

for suit in light medium heavy; do
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$suit" --suit "$suit" --map flat \
        --size 1280x720 --camera side --distance 8000 \
        --do "jet:1500@0,thrust_z:u:1500@0" --at 100,300,600
done
