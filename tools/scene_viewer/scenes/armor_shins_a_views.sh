#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The mesh-mode shin armour, each suit, 1280x720, mesh mode. Output: <out>/<suit>/<view>/
# standing bare (`--weapons sword,none,none,none,none,none`) with views "front" (in front of the
# legs), "side" (to the right of the right leg) and "back_three_quarter" (behind, right and above
# the right leg).
# Correct: the lower legs read light < medium < heavy; the chevron guards hug the closed greave
# down into the boot, with no bare ankle and no open shell back; the heavy's shin and boot carry
# visibly separate, thicker, two-layer plates on dark posts, with chevrons showing above and below
# the shin plate.
# Wrong: plates standing off the ankle; a gap between greave and boot; a shell plate touching the
# chevrons (no visible gap); any plate in a flame at the boot orbs. Over-corrected: the heavy's
# shell hiding every chevron; shells so thick the heavy reads as wearing stilts.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/armor_shins"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

views=(
    "front:200,1500,500:100,0,400"
    "side:1500,0,500:100,0,400"
    "back_three_quarter:1100,-1100,600:100,0,400"
)

for suit in light medium heavy; do
    for view in "${views[@]}"; do
        IFS=: read -r name camera_at look_at <<<"$view"
        "$V" --out "$out/$suit/$name" --suit "$suit" --suit-model mesh \
            --weapons "sword,none,none,none,none,none" --camera free --camera-frame body \
            --camera-at "$camera_at" --look-at "$look_at" --at 100 --size 1280x720 "$@"
    done
done
