#!/usr/bin/env bash
# DEEP's plate mail around the hip and the bare shoulders, medium and heavy (ego team 2), standing,
# no gun (the strapped melee weapon only), suit model mesh, 1280x720, at 100 ms. Free camera in the
# body frame, 0.8 m from the body's axis: the hip from the side, from behind and from the side
# below (looking up at the pelvis underside), the shoulders from the side, from behind and from
# above behind. Output: <out>/<suit>_<view>/.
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

out="${1:-/tmp/unbound_sv/deep_plates_h_mail_hip_shoulder}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in medium heavy; do
    if [ "$suit" = medium ]; then
        hip=1000
        shoulder=1650
    else
        hip=1100
        shoulder=1800
    fi
    views=(
        "hip_side:800,0,$hip:0,0,$hip"
        "hip_back:0,-800,$hip:0,0,$hip"
        "hip_below:650,150,$((hip - 450)):0,0,$hip"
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
