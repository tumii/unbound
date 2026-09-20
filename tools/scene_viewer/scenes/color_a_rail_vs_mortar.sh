#!/usr/bin/env bash
# PLAN-night2-color-redesign: the rail slug (`projectileHue(5)`) is now a bright yellow-green,
# clearly lighter than the mortar shell's own darker green -- the two must read apart at a glance
# rather than sharing a hue family. A heavy fires the mortar (switch:4, 100ms) then the arm-slot
# railgun (switch:5, 150ms) 50ms later. side/back, distance 8000, --at 200/700/1800: 200ms, the
# mortar shell 100ms into its own arc, well clear of the muzzle; 700/1800ms, the shell still
# arcing/falling while the rail beam (instant, full bright for 1.3s -- render/visuals.hpp's
# k_beam_hold_ns) is still laid down from its own 150ms fire tick. top, distance 14000, --at
# 250,400 (art-critic fix round 1: this variant looks straight down so the mortar shell's own arc
# and the rail beam's own straight line share one frame at a scale that keeps both on screen at
# once, instead of the side/back framing which loses one or the other past a few hundred ms).
# Wrong: the rail beam reading as cyan or the same green family as the mortar shell; the mortar
# shell reading brighter/lighter than the rail beam. Run `bazel build //tools/scene_viewer` first;
# this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/color_a_rail_vs_mortar}"
V=bazel-bin/tools/scene_viewer/scene_viewer

for cs in "side 1280x720 8000 200,700,1800" "back 1920x1080 8000 200,700,1800" \
    "top 1280x720 14000 250,400"; do
    set -- $cs
    "$V" \
        --out "$out/$1" \
        --suit heavy \
        --weapons melee,pistol,chaingun_s,disc_launcher_m,mortar,railgun \
        --arm-item weapon \
        --camera "$1" \
        --distance "$3" \
        --size "$2" \
        --do "switch:4@0,fire@100,switch:5@110,fire@150" \
        --at "$4"
done
