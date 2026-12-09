#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-11-17-03 Tasset plates: dashed lit lip from a quarter, banded inner face from below
# DEEP's plate mail around the hip and the bare shoulders, medium and heavy (ego team 2), standing,
# no gun (the strapped melee weapon only), suit model mesh, 1280x720, at 100 ms. Free camera in the
# body frame. Hip views, 0.8 m from the body's axis on the medium and 0.9 m on the heavy (outside
# the radius within which the viewer hides the body): hip_side and hip_back frame pelvis, lower
# abdomen and upper thighs from the side and from behind; hip_below looks up from behind and below
# at the pelvis underside between the thighs. Shoulder views, 0.8 m from the axis: shoulder_side
# and shoulder_back frame the shoulder, yoke and upper back; shoulder_above looks down from behind
# onto the top of the shoulders and the spine ridge. Output: <out>/<suit>_<view>/.
# Correct: plates of one size all round pelvis, abdomen and thigh, each row offset by half a plate,
# no stretched wedges and no vertical line where the pattern meets itself; the pelvis underside and
# the top of the shoulders fade to the plain plate colour with no swirl; nothing runs over the
# shoulders from the breastplate to the back; the narrow spine ridge carries plates of the same
# kind. Wrong: wedges fanning out from a point, a seam line down a part, plates of clearly
# different width on the two sides of a part, a band over a shoulder.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/deep_plates_h_mail_hip_shoulder"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in medium heavy; do
    if [ "$suit" = medium ]; then
        hip=1000
        hip_distance=800
        hip_below="0,-640,150:0,0,930"
        shoulder=1650
    else
        hip=1100
        hip_distance=900
        hip_below="0,-900,200:0,0,1030"
        shoulder=1800
    fi
    views=(
        "hip_side:$hip_distance,0,$hip:0,0,$hip"
        "hip_back:0,-$hip_distance,$hip:0,0,$hip"
        "hip_below:$hip_below"
        "shoulder_side:800,0,$shoulder:0,0,$shoulder"
        "shoulder_back:0,-800,$shoulder:0,0,$shoulder"
        "shoulder_above:0,-550,$((shoulder + 600)):0,0,$shoulder"
    )
    for view in "${views[@]}"; do
        name="${view%%:*}"
        rest="${view#*:}"
        "$V" --out "$out/${suit}_${name}" --ego-team 2 --suit "$suit" --suit-model mesh \
            --weapons sword,none,none,none,none,none --camera free --camera-frame body \
            --camera-at "${rest%%:*}" --look-at "${rest#*:}" --at 100 --size 1280x720 "$@"
    done
done
