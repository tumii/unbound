#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Map select and a high free camera without distance fog: katabatic_t2 map select at 1280x720 and
# 1920x1080, katabatic_ta and drop map select at 1280x720, raindance_t1 map select at 1920x1080,
# and raindance_t1 from a free camera 400 m up and 200 m south of the centre looking at it, at
# 1280x720; every shot at 300 ms.
# Correct: no white dots (stars) inside any panel, button or the scoreboard of the map-select
# screens, a plain background around the map; a steady purple field outline about 2 px wide all
# round (katabatic_t2 along the map edge, katabatic_ta inside the terrain, drop a circle) at both
# resolutions; the far raindance_t1 view as bright as its map-select overview, far terrain not
# veiled in dark fog.
# Wrong: dots in the panels; the outline on one edge only, with gaps or broken into dashes; the
# free-camera view darkening toward near-black with distance.
# Over-corrected: an outline band wider than about 4 px at the whole-map zoom.
# Run `bazel build //tools/scene_viewer //maps/...` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/far_view_a_overview"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for shot in katabatic_t2:1280x720 katabatic_t2:1920x1080 katabatic_ta:1280x720 ubd_drop:1280x720 \
    raindance_t1:1920x1080; do
    IFS=: read -r map size <<<"$shot"
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/${map}_mapselect_${size}" \
        --map "bazel-bin/maps/$map.map.ubd" --menu map-select --size "$size" --at 300 "$@"
done
bazel-bin/tools/scene_viewer/scene_viewer --out "$out/raindance_t1_free_high" \
    --map raindance_t1 --camera free --camera-frame world --camera-at 0,-200000,400000 \
    --look-at 0,0,0 --size 1280x720 --at 300 "$@"
