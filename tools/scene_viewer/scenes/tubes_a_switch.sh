#!/usr/bin/env bash
# ISSUE 26-11-17-02 Tube switch shots: barrels through the forearm, heavy chest blob
# ISSUE 26-11-23-10 Tube switch shots: stale scene header and leftover looks
# The CORE-style tubes through a switch, 1280x720, mid detail (--suit-model body) and mesh mode:
# every suit settles on the melee slot, draws its small gun (slot 1) at 300, and the medium and
# heavy then switch to their medium gun (slot 2) at 800, from the back, the side and the front.
# Output: <out>/<model>/<suit>/<camera>/.
# Correct: at rest every stowed gun points straight back from the pack with its grip to the right,
# held by two tubes from the pack's sides (the right tube at its rear, the left tube on the barrel);
# drawing, the gun leaves its stow by the rear, swings out to the right and tilts down beside the
# right hip (320 to 350), where the right hand takes it at 350 and brings it up to the aim (450);
# on the second switch the outgoing gun goes from the right hand to the left hand in front of the
# chest (820), to the left hip (900), where the left tube takes it by the barrel and swings it back
# onto its stow (950), while the incoming gun runs the right-hand path. The utility arm lifts over
# the right shoulder during each switch. In mesh mode the tubes carry three glowing stripes.
# Wrong: a gun through the body or a thruster; a tube end jumping; a gun with no tube or hand on it.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/tube-arms/tubes_a_switch}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        light) echo "sword,chaingun_s,pistol,none,none,railgun" ;;
        medium) echo "sword,chaingun_s,disc_launcher_m,pistol,none,railgun" ;;
        heavy) echo "sword,chaingun_s,disc_launcher_m,pistol,mortar,railgun" ;;
    esac
}

for model in body mesh; do
    for suit in light medium heavy; do
        actions="switch:0@0,switch:1@300"
        if [ "$suit" != light ]; then actions="$actions,switch:2@800"; fi
        for camera in back side front; do
            "$V" --out "$out/$model/$suit/$camera" --suit "$suit" --suit-model "$model" \
                --weapons "$(loadout "$suit")" --camera "$camera" --do "$actions" \
                --at 250,310,330,350,400,450,810,820,860,900,920,950 --size 1280x720 "$@"
        done
    done
done
