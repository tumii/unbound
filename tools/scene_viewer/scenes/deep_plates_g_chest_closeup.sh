#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A close-up of DEEP's chest and neck, medium and heavy (ego team 2), no gun (the strapped melee
# weapon only), default suit model (mesh), free camera in the body frame in front of and above the
# chest on the wearer's left, looking down onto the chest plate's top edge, shot at 400 ms,
# 1280x720 and 1920x1080. Output: <out>/<suit>_<size>/.
# Correct: a breastplate on the chest front whose edges show around the chevrons; on the medium
# 5 chest and 4 abdomen chevron plates, each lower one lapping outside the one above, every
# plate but the topmost with one thin unbroken glowing line along its top; bare shoulders, nothing
# running over them from the breastplate; the top of the chest and shoulders in the plain plate
# colour; on the heavy a two-layer shell plate on dark posts over the cascade's middle, chevrons
# framing it. Wrong: dotted or wide white lips, wing ends sunk into the body, plates floating off
# the chest, a strap over a shoulder, mail plates smeared over the chest's top face.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/deep_plates_g_chest_closeup"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in medium heavy; do
    if [ "$suit" = medium ]; then
        camera_at="-300,760,1750"
        look_at="0,0,1550"
    else
        camera_at="-350,850,1950"
        look_at="0,0,1720"
    fi
    for size in 1280x720 1920x1080; do
        "$V" --out "$out/${suit}_${size}" --ego-team 2 --suit "$suit" \
            --weapons sword,none,none,none,none,none --camera free --camera-frame body \
            --camera-at "$camera_at" --look-at "$look_at" --size "$size" --at 400 "$@"
    done
done
