#!/usr/bin/env bash
# Every faction's helmet -- each suit alone (ego team 0 MERC, 1 CORE, 2 DEEP), standing, no gun (the
# strapped melee weapon only), with armour, from the front and the side at close range (1.5 m), plus
# one side shot per suit holding a two-handed gun at aim, at 1280x720. Output:
# <out>/team<team>_<suit>_<camera>_1280x720/ and <out>/team<team>_<suit>_gun_1280x720/. Correct:
# MERC and DEEP show the compound-optics helmet (a row of small glowing optics half sunk in the
# front, a chin guard flowing out of the dome); CORE shows a smooth head tapering into a longer,
# narrower chin with two large glowing orb eyes in the optics colour, each ringed by one thin dark
# gap, on all three suits. Wrong: a CORE head with small optics as well; domes floating off the head
# or buried in it; a gap around a dome wider than the dark ring; a pointed beak of a chin; a gun
# passing through a dome. Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/faction/faction_b_heads}"
shift || true
for team in 0 1 2; do
    for suit in light medium heavy; do
        for camera in front side; do
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/team${team}_${suit}_${camera}_1280x720" \
                --ego-team "$team" \
                --suit "$suit" \
                --weapons melee,none,none,none,none,none \
                --camera "$camera" \
                --distance 1500 \
                --size 1280x720 \
                --at 100 \
                --suit-model mesh \
                "$@"
        done
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/team${team}_${suit}_gun_1280x720" \
            --ego-team "$team" \
            --suit "$suit" \
            --weapons melee,pistol,chaingun_s,chaingun_m,none,none \
            --camera side \
            --distance 1500 \
            --size 1280x720 \
            --do "switch:3@0" \
            --at 300 \
            --suit-model mesh \
            "$@"
    done
done
