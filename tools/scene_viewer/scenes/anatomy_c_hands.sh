#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The mesh-mode hands -- a medium suit holding its pistol (switch:1), a small gun (switch:2) and a
# medium gun (switch:3), side and front, then first person with the small gun, at 1280x720. Output:
# <out>/<camera>/slot<n>/ and <out>/first/small_gun/. Correct: gloved hands of a palm, a thumb and
# finger boxes with rounded edges, attached at the wrist, the fingers closing on each grip. Wrong:
# boxing-glove balls, hands detached from the forearm, missing hands. Known and accepted: fingers
# may pass into a grip. Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/anatomy/anatomy_c_hands"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
weapons=sword,pistol,chaingun_s,chaingun_m,none,none
for camera in side front; do
    for slot in 1 2 3; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/$camera/slot$slot" \
            --suit medium --weapons "$weapons" --camera "$camera" --size 1280x720 \
            --do "switch:$slot@0" \
            --at 400 \
            --suit-model mesh \
            "$@"
    done
done
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/first/small_gun" \
    --suit medium --weapons "$weapons" --camera first --size 1280x720 \
    --do "switch:2@0" \
    --at 400 \
    --suit-model mesh \
    "$@"
