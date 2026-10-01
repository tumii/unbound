#!/usr/bin/env bash
# PLAN-deep-plates fix round 1 (art critic item 6): a close-up of the chest and neck of the medium
# and the heavy, front camera at 1.5 m, the suit turned 30 degrees by a look at 0 ms, shot at
# 400 ms, 1280x720 and 1920x1080, default suit model (mesh). Output: <out>/<suit>_<size>/.
# Correct: 4 + 3 separate chevron plates, each tucked under the one above, no dark marks inside a
# plate (no undersuit showing through); three clean stacked neck rings with no undersuit through
# their faces; the chest slits under the lowest chest chevron. Wrong: dotted dark stripes across a
# chevron, the neck undersuit poking through a ring.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/deep_plates_g_chest_closeup}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in medium heavy; do
    for size in 1280x720 1920x1080; do
        "$V" --out "$out/${suit}_${size}" --suit "$suit" --camera front --distance 1500 \
            --size "$size" --do "look:30,0@0" --at 400 "$@"
    done
done
