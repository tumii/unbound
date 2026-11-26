#!/usr/bin/env bash
# ISSUE 26-11-17-02 Tube switch shots: barrels through the forearm, heavy chest blob
# ISSUE 26-11-23-10 Tube switch shots: stale scene header and leftover looks
# The CORE-style tubes through a switch, 1280x720, mid detail (--suit-model body) and mesh mode:
# every suit settles on the melee slot, draws its small gun (slot 1) at 300, and the medium and
# heavy then switch to their medium gun (slot 2) at 800, from the back, the side and the front.
# Output: <out>/<model>/<suit>/<camera>/.
# Correct: at rest every stowed gun lies across the pack, barrel left, grip back, held at both end
# faces by two tubes from the ridge, each hooked over the gun's upper edge in a flat U; drawing,
# the gun slides off its stow, swings about its right end to point back and tilts down beside the
# right hip (300 to 350), where the right hand takes it at 350 and brings it up to the aim (450);
# on the second switch the outgoing gun goes from the right hand to the left hand in front of the
# chest (820), which leads it by its muzzle down to the left hip (900). There the left tube takes
# the muzzle and swings the gun back onto its stow (950), while the right tube reaches for its
# grip on the stow. Meanwhile the incoming gun runs the right-hand path. During each switch the
# utility arm lifts its hand segment level, pointing back. In mesh mode the tubes carry three
# glowing stripes.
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
