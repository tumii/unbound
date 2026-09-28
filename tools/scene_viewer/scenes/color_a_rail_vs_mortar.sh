#!/usr/bin/env bash
# PLAN-night2-color-redesign, PLAN-hud-findings: the rail slug is a bright mint blue-green
# (Color{90, 255, 190}), clearly apart from the mortar shell's own darker, purer green -- the two
# must read apart at a glance. A heavy fires the mortar (switch:4, 100ms) then the arm-slot
# railgun (switch:5 at 110ms, fire at 300ms: a slot switch takes the suit's slot_switch_duration,
# 150ms, and a fire inside it is dropped -- the old fire@150 never fired). side/back, distance
# 8000, --at 200/700/1800: 200ms, the mortar shell 100ms into its own arc; 700/1800ms, the shell
# still arcing/falling while the rail beam (instant, full bright for 1.3s -- render/visuals.hpp's
# k_beam_hold_ns) is laid down from its own 300ms fire tick. top, distance 14000, --at
# 350,500 (art-critic fix round 1: this variant looks straight down so the mortar shell's own arc
# and the rail beam's own straight line share one frame at a scale that keeps both on screen at
# once, instead of the side/back framing which loses one or the other past a few hundred ms).
# Wrong: the rail beam reading as the same green as the mortar shell (it should read minty,
# blue-leaning) or as a pure cyan/blue; no rail beam in the 700/1800/350/500 frames. Run `bazel build //tools/scene_viewer` first;
# this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/color_a_rail_vs_mortar}"
V=bazel-bin/tools/scene_viewer/scene_viewer

for cs in "side 1280x720 8000 200,700,1800" "back 1920x1080 8000 200,700,1800" \
    "top 1280x720 14000 350,500"; do
    set -- $cs
    "$V" \
        --out "$out/$1" \
        --suit heavy \
        --weapons melee,pistol,chaingun_s,disc_launcher_m,mortar,railgun \
        --arm-item weapon \
        --camera "$1" \
        --distance "$3" \
        --size "$2" \
        --do "switch:4@0,fire@100,switch:5@110,fire@300" \
        --at "$4"
done
