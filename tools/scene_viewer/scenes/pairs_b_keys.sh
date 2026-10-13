#!/usr/bin/env bash
# ISSUE 26-10-13-01 Carrier-pair scene scripts do not show the poses they name
# The carrier pairs at the two hand-over keys, mid detail (--suit-model body), 1280x720: every suit
# with its fullest hand-held loadout (the small gun in slot 1). Hand-over: switch to slot 1 at 0,
# shot at 70 (the viewer shoots on 10 ms ticks only; 70 is the last tick before half the 150 ms
# switch): the small gun nearly hangs muzzle down at the right hip, the right hand on its grip, the
# small pair's right member on its end. Hand-back: switch to slot 1 at 0, then at 300 to slot 2
# (the medium gun on the medium and heavy; the melee slot on the light, which has no medium pair),
# shot at 370 (the last tick before half the put-away): the small gun nearly hangs muzzle down at
# the left hip, the left hand on its grip, the small pair's left member arriving at its end. From
# the front, the side and the back. Output: <out>/<suit>_<key>/<camera>/.
# Correct: the holding arm bent with the elbow back; the pair member reaching the gun's end
# without passing through the hip, the thigh or the hand.
# Wrong: the elbow flared out; a pair link through the hip, the thigh or the hand.
# Not judged here: the motion between the keys.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/carrier-pairs/pairs_b_keys}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        light) echo "melee,disc_launcher_s,pistol,none,none,railgun" ;;
        medium) echo "melee,disc_launcher_s,disc_launcher_m,pistol,none,railgun" ;;
        heavy) echo "melee,disc_launcher_s,disc_launcher_m,pistol,mortar,railgun" ;;
    esac
}

for suit in light medium heavy; do
    back_slot=2
    if [ "$suit" = light ]; then back_slot=0; fi
    for camera in front side back; do
        "$V" --out "$out/${suit}_hand_over/$camera" --suit "$suit" --suit-model body \
            --weapons "$(loadout "$suit")" --camera "$camera" --do "switch:1@0" --at 70 \
            --size 1280x720 "$@"
        "$V" --out "$out/${suit}_hand_back/$camera" --suit "$suit" --suit-model body \
            --weapons "$(loadout "$suit")" --camera "$camera" \
            --do "switch:1@0,switch:$back_slot@300" --at 370 --size 1280x720 "$@"
    done
done
