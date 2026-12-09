#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# How much of the own suit first person draws at each self_view level, 1280x720: every suit
# (light, medium, heavy) in mesh and body draws the arm-slot weapon with its loadout, looks to
# pitch <p> at 600 (<p> in -89, 0, 60) and is shot at 1400, once per level (none, low, med, high).
# Loadouts as arm_base_b_first_person.sh. Output: <out>/<suit>_<model>_<level>/pitch<p>/.
# Correct: none -- nothing of the own suit on screen. low -- guns and robot arms, no hands,
# forearms or sleeves. med -- forearms, hands and (at the edges) shoulders and upper arms, the
# same parts in mesh and body. high -- looking down shows torso, legs and feet; no helmet, visor
# or eye orb at any pitch; the hands draw once.
# Wrong: none -- a stray gun, arm or hand. low -- hands visible, a robot arm missing. med -- mesh
# and body showing different arm parts, a shoulder or upper-arm plate over the crosshair. high --
# helmet rim or orbs at the screen edge, doubled hands, chest or neck filling the bottom of the
# screen at level pitch.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/self-view/self_view_a_levels"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        light) echo "sword,pistol,chaingun_s,none,none,railgun" ;;
        medium) echo "sword,pistol,chaingun_s,disc_launcher_m,none,railgun" ;;
        heavy) echo "sword,shotgun,chaingun_s,disc_launcher_m,mortar,railgun" ;;
    esac
}

for suit in light medium heavy; do
    for model in mesh body; do
        for level in none low med high; do
            for pitch in -89 0 60; do
                "$V" --out "$out/${suit}_${model}_${level}/pitch$pitch" --suit "$suit" \
                    --suit-model "$model" --self-view "$level" --arm-item weapon \
                    --weapons "$(loadout "$suit")" --camera first --do "look:0,$pitch@600" \
                    --at 1400 --size 1280x720 "$@"
            done
        done
    done
done
