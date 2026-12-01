#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-11-17-02 Tube switch shots: heavy chest blob
# ISSUE 26-11-23-10 Tube switch leftover looks
# The CORE-style tubes through a switch, 1280x720, mid detail (--suit-model body) and mesh mode:
# every suit settles on the melee slot, draws its small gun (slot 1) at 300, and the medium and
# heavy then switch to their medium gun (slot 2) at 800, from the back, the side and the front.
# Output: <out>/<model>/<suit>/<camera>/.
# Correct: at rest every stowed gun lies across the pack, barrel left, grip back, held at both end
# faces by two tubes from the ridge, each hooked over the gun's upper edge in a flat U; drawing,
# the gun slides straight back off its stow behind the lower-back thrusters (300 to 310), turns
# about its right end, barrel swinging down, with the tube's bend barely moving (310 to 330), then
# hangs barrel down and travels round the right hip to beside the thigh (330 to 365), where the
# right hand takes it and brings it up to the aim (450); on the second switch the outgoing gun goes
# from the right hand to the left hand in front of the chest (820), which leads it by its muzzle
# down to the left hip (885). There the left tube takes the barrel-up gun, carries it back round
# the hip, turns it up from below into the stow plane (920 to 940) and pushes it forward onto its
# stow (940 to 950), while the right tube reaches for its grip on the stow. Meanwhile the incoming
# gun runs the right-hand path. During each switch the utility arm lifts its hand segment level,
# pointing back. In mesh mode the tubes carry three glowing stripes.
# Wrong: a gun through the body, a thruster or the other stowed gun; a quarter turn within one
# frame; a gun hanging inside the thruster cluster; a tube end jumping; a gun with no tube or hand
# on it. On the heavy the switching gun clears the hanging large gun.
# Over-corrected: the gun swinging further out from the hip than a forearm's length, or still
# horizontal beside the hip.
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
                --at 250,300,310,320,330,340,350,360,370,400,450,810,820,860,880,900,920,930,940,950 \
                --size 1280x720 "$@"
        done
    done
done
