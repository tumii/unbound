#!/usr/bin/env bash
# A close-up of the chest and neck of the medium and the heavy, front camera at 1.5 m, the suit
# turned 30 degrees by a look at 0 ms, shot at 400 ms, 1280x720 and 1920x1080, default suit model
# (mesh). Output: <out>/<suit>_<size>/.
# Correct: a breastplate on the chest front whose edges show around the chevrons; on the medium
# 5 chest and 4 abdomen chevron plates, each lower one lapping outside the one above, every lip but
# the topmost one thin unbroken glowing bevel along the seam under the plate above; two straps from the
# breastplate's top edge over the shoulders onto the pack's top; on the heavy a two-layer shell
# plate on dark posts over the cascade's middle, chevrons framing it. Wrong: dotted or wide white
# lips, wing ends sunk into the body, plates floating off the chest, a gap between strap and pack.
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
