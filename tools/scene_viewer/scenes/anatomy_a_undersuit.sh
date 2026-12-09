#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The high-detail anatomy undersuit without armour (`--mesh-armor off`) -- light (agent 1, 2.5 m to
# the suits' left), medium (the ego, centre) and heavy (agent 2, 2.5 m to the suits' right),
# standing, facing +x, no gun (the strapped melee weapon only), shot from the front, the side and
# the back (the side shot offsets them along x), at 1280x720. Output: <out>/<camera>_1280x720/.
# Correct: a plain, smooth dark undersuit without muscles and without a pack; the light reads lean,
# the medium clearly V-shaped, the heavy massive; a neck that narrows under the heavy's helmet; no
# trunks under the pelvis; gloved hands of seven boxes. Wrong: bulges on chest or limbs, a slab on
# the back. Extra arguments after the
# output directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/anatomy/anatomy_a_undersuit"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for camera in front side back; do
    light_at="y=2500"
    heavy_at="y=-2500"
    if [ "$camera" = side ]; then
        light_at="x=2500"
        heavy_at="x=-2500"
    fi
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${camera}_1280x720" \
        --map flat \
        --suit medium \
        --agent "suit=light,$light_at" \
        --agent "suit=heavy,$heavy_at" \
        --weapons sword,none,none,none,none,none \
        --camera "$camera" \
        --distance 9000 \
        --size 1280x720 \
        --at 100 \
        --suit-model mesh \
        --mesh-armor off \
        "$@"
done
