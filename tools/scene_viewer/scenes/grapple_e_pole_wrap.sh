#!/usr/bin/env bash
# A light suit with the grapple faces a 300 mm pole 8 m straight ahead (--pole 8000), holds F for
# 600 ms from 200 ms, releases aiming level at the pole, then strafes right so it swings around it.
# Shots: 760 ms (released, hook just launched), 820 ms (mid-flight), 950 ms (attached), 1600 ms (a
# quarter lap) and 2600 ms (a full lap). Correct: the hook flies a visible, slightly falling arc and
# holds on the pole's side; once the agent moves sideways the rope leaves the pole on a tangent and
# winds around it as a pink arc, the free part getting shorter lap by lap, never passing through
# the pole. Wrong: the rope cutting straight through the pole, an arc away from the pole's surface,
# no winding after a lap, the hook appearing on the pole the instant F is released. Over: the rope
# flickering between wrapped and straight from shot to shot, or snapping on a clear line.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/grapple_e_pole_wrap}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item grapple \
    --pole 8000 \
    --camera side \
    --distance 14000 \
    --size 1280x720 \
    --do "throw_hold:600@200,move:r:1800@950" \
    --at 760,820,950,1600,2600
