#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The guided crosshair marks, first person, a heavy suit on the 400 m flat floor, standing near its
# west edge and looking east along +x. Two weapons on the large carrier (mortar, grenade launcher
# L), three shots each, at 1280x720 and 1920x1080 (12 PNGs):
# - unguided (level view, 300 ms): the grenade launcher's shaft hangs a short way below the centre,
#   its bottom at the level max-range elevation below the view; the mortar's would reach past the
#   frame, so it stops a quarter of the height below the crosshair with a small downward chevron
#   (above the key caps and the compass); no link, no centre mark.
# - near (guided by a laser tap at 400 ms, shot at 800 ms; mark ~150 m out for the mortar, ~80 m
#   for the grenade launcher): the crosshair above the centre, a thin line from it down to the
#   centre, a short horizontal tick on the centre, the shaft's bottom below the centre.
# - far (guided likewise; mark ~350 m out for the mortar, ~200 m for the grenade launcher, out of
#   reach; the mortar's is ~350 m rather than 400 m because the flat floor ends 390 m east of the
#   spawn, and 350 m is already past its reach): an X on the centre instead of the tick, the shaft's bottom near the centre.
# Correct: tick and X on the viewport centre; every mark inside the viewport; the link vertical.
# Wrong: a tick at the far mark or an X at the near one; the link missing while the crosshair is
# raised; a mark off the centre. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/guided_crosshair}"

shot() {
    local size=$1 weapon=$2 name=$3 pitch=$4 actions=$5 at=$6
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$size/$weapon/$name" \
        --map flat \
        --suit heavy \
        --weapons "sword,shotgun,chaingun_s,disc_launcher_m,$weapon,none" \
        --spawn-xy -190000,0 \
        --camera first \
        --size "$size" \
        --hud default \
        --do "switch:4@0,look:0,$pitch@0$actions" \
        --at "$at"
}

for size in 1280x720 1920x1080; do
    shot "$size" mortar unguided 0 "" 300
    shot "$size" mortar near -0.65 ",laser:50@400" 800
    shot "$size" mortar far -0.28 ",laser:50@400" 800
    shot "$size" grenade_launcher_l unguided 0 "" 300
    shot "$size" grenade_launcher_l near -1.2 ",laser:50@400" 800
    shot "$size" grenade_launcher_l far -0.49 ",laser:50@400" 800
done
