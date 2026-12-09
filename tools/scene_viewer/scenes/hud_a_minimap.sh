#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# P-HUD-01 Minimap on `ubdev_rolling_hills`: `size=360,360` symbols about double and the map
# fills the box; `size=90,90` symbols shrink to their floor and stay legible; `range=200` 200 m
# across centred on the ego; `range=0` the whole map. Each through a `--hud` file written under the
# output directory that holds only the box under test, then the 2D bird's-eye (`--backend 2d --menu
# map-select`). Wrong: symbols bigger than the box, no scroll at `range=200`.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hud_a_minimap}"
V=bazel-bin/tools/scene_viewer/scene_viewer
mkdir -p "$out"
seeded_hud_elements=$(grep -cE '^hud_element_[0-9]+ = .+' configs/default.hud.cfg)
element="hud_element_14 = type=minimap name=minimap anchor=top-left offset=16,16"
minimap() {
    local name="$1"
    shift
    local hud_file="$out/$name.hud.cfg"
    for i in $(seq 1 "$seeded_hud_elements"); do echo "hud_element_$i ="; done >"$hud_file"
    echo "$element $* bg=#00000080 border=1 team_border=1 team_bg=1" >>"$hud_file"
    "$V" \
        --out "$out/$name" \
        --map ubdev_rolling_hills \
        --hud "$hud_file" \
        --agent suit=heavy,team=2,x=40000 \
        --camera third \
        --size 1280x720 \
        --at 100
}
minimap large size=360,360
minimap small size=90,90
minimap range_200 size=180,180 range=200
minimap range_0 size=180,180 range=0
"$V" \
    --out "$out/birds_eye_2d" \
    --map ubdev_rolling_hills \
    --backend 2d \
    --menu map-select \
    --size 1280x720 \
    --at 100
