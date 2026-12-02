#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The rail slug is a bright mint blue-green (Color{90, 255, 190}), clearly apart from the mortar
# shell's own darker, purer green: the two must read apart at a glance. A heavy fires the mortar
# (switch:4, 100ms) then the arm-slot railgun (switch:5 at 110ms, fire at 710ms, 600ms after the
# switch: an earlier fire finds the arm not ready and nothing fires). side/back, distance 8000,
# --at 200/800/1900: 200ms, the mortar shell 100ms into its own arc; 800/1900ms, the rail beam (instant,
# full bright for 1.3s, render/visuals.hpp's k_beam_hold_ns) laid down at 710ms. top, distance 14000,
# --at 750,900: looks straight down so the mortar shell's own arc and the rail beam's own straight
# line share one frame.
# Wrong: the rail beam reading as the same green as the mortar shell (it should read minty,
# blue-leaning) or as a pure cyan/blue; no rail beam in the 800/1900/750/900 frames.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/color_a_rail_vs_mortar}"
V=bazel-bin/tools/scene_viewer/scene_viewer

for cs in "side 1280x720 8000 200,800,1900" "back 1920x1080 8000 200,800,1900" \
    "top 1280x720 14000 750,900"; do
    set -- $cs
    "$V" \
        --out "$out/$1" \
        --suit heavy \
        --weapons sword,pistol,chaingun_s,disc_launcher_m,mortar,railgun \
        --arm-item weapon \
        --camera "$1" \
        --distance "$3" \
        --size "$2" \
        --do "switch:4@0,fire@100,switch:5@110,fire@710" \
        --at "$4"
done
