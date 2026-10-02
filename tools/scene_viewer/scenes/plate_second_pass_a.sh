#!/usr/bin/env bash
# PLAN-plate-redesign-second-pass, criterion 14 and playtest steps 1-3: every suit with the default
# suit model (mesh), at 1280x720 and 1920x1080.
# - standing: 3.5 m away from the front, the side, the back and three-quarter (the suit turned 45
#   degrees by a look at 0 ms, shot with the front camera at 400 ms; the others at 100 ms).
#   Output: <out>/<suit>_<size>/<view>/.
# - helmet: a 1.5 m close-up from the front and the side at 100 ms.
#   Output: <out>/<suit>_<size>_helmet/<view>/.
# - first person: holding the small gun (chaingun_s, switch:2), the look lowered to -60 degrees
#   at 500 ms, shots at 450 and 900 ms. Output: <out>/<suit>_<size>_look_down/.
# Correct (on top, not thinner): legs, arms and shins as thick as with suit_model = body or
# thicker, with plates sitting on them. The light has bare upper arms and thighs, a 2-chevron
# shoulder cap, straps over the shoulders into a band across the upper breast, and a bare waist.
# The medium and heavy are covered in small overlapping chevron scales from neck to ankle (not on
# joints, hands, feet or helmet), with the chest cascade, 4-chevron pauldron, forearm hull and shin
# chevrons over the scales. On every stack the lower chevron sits further out with a thin glow
# along its upper edge. Round things are round: smooth silhouettes and smooth shading on the
# helmet dome, the joints and the orbs; plates crisp-edged. Pack and straps: the pack reads as
# part of the suit (curved shell, a chevron spine, straps over the shoulders, pods in cups on its
# corners), not a box strapped on.
# Wrong: undersuit poking through scales or plates, a stack whose upper chevron is outside, plates
# flickering inside each other, a hip ball smaller than the thigh, visible facets on the dome or
# the orbs, a pod inside the pack. Over-corrected: the medium/heavy limbs look inflated (say which
# part and how much), or the scales read as noise at 10 m.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/plate_second_pass_a}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    if [[ "$suit" == light ]]; then
        weapons="melee,pistol,chaingun_s,none,none,none"
    else
        weapons="melee,pistol,chaingun_s,chaingun_m,none,none"
    fi
    for size in 1280x720 1920x1080; do
        for camera in front side back; do
            "$V" --out "$out/${suit}_${size}/$camera" --suit "$suit" --camera "$camera" \
                --distance 3500 --size "$size" --at 100 "$@"
        done
        "$V" --out "$out/${suit}_${size}/three_quarter" --suit "$suit" --camera front \
            --distance 3500 --size "$size" --do "look:45,0@0" --at 400 "$@"
        for camera in front side; do
            "$V" --out "$out/${suit}_${size}_helmet/$camera" --suit "$suit" --camera "$camera" \
                --distance 1500 --size "$size" --at 100 "$@"
        done
        "$V" --out "$out/${suit}_${size}_look_down" --suit "$suit" --weapons "$weapons" \
            --camera first --size "$size" --do "switch:2@0,look:0,-60@500" --at 450,900 "$@"
    done
done
