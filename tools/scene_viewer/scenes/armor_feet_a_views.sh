#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-11-16-20 DEEP feet shots: shin line aliasing, heavy aux thruster on the boot, jet effects bury the suit
# The mesh-mode boots and foot orbs, each suit, 1280x720, mesh mode. Output:
# <out>/<suit>/<view>/ standing bare (`--weapons sword,none,none,none,none,none`) with views "heel"
# (body-frame camera behind, right and above the right heel), "side" (to the right of the right
# foot) and "front" (in front of the feet); then <out>/<suit>_jet/<camera>/ jetting straight down
# with the "back" and "side" cameras 3 m away.
# Correct: the boots read as solid armoured shoes, the medium's and heavy's clearly thicker than
# the light's; on every faction the heel orbs are bare orbs set into the heel's back-bottom
# corners (the heavy's two side by side), with no trunk; on the medium and heavy each orb sits in a
# round socket with a thin even gap and the boot falls away under, behind and outside it in one
# smooth bevel, the front two thirds of the boot unchanged.
# Wrong: a trunk or stalk on a heel orb, an orb floating clear of the heel, a jagged or stepped
# cut, or a heel cut away so far that the boot reads as a sandal. Over-corrected: clown
# shoes (boot wider than the drawn foot).
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/armor_feet"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

views=(
    "heel:600,-900,300:100,0,120"
    "side:1200,0,250:100,0,150"
    "front:300,1200,300:100,0,150"
)

for suit in light medium heavy; do
    for view in "${views[@]}"; do
        IFS=: read -r name camera_at look_at <<<"$view"
        "$V" --out "$out/$suit/$name" --suit "$suit" --suit-model mesh \
            --weapons "sword,none,none,none,none,none" --camera free --camera-frame body \
            --camera-at "$camera_at" --look-at "$look_at" --at 100 --size 1280x720 "$@"
    done
    for camera in back side; do
        "$V" --out "$out/${suit}_jet/$camera" --suit "$suit" --suit-model mesh --camera "$camera" \
            --distance 3000 --size 1280x720 --do "jet:800@0" --at 300 "$@"
    done
done
