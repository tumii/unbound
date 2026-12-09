#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Disc S/M/L and shuriken L rounds in flight, seen side-on (the disc edge-on when flying level) and
# from above (face-on), at 1280x720 and 1920x1080, glow_percent 100 and 200. Fired at 1000 ms, well
# after the 0 ms switch has finished; shots at 990 (before the shot), 1010, 1020, 1030, 1040 and
# 1060 (the round 10-60 ms out), all on the viewer's 10 ms tick.
# Correct: edge-on a glow wider than it is thick (a bright line); face-on a ring of glow reaching
# past the disc's rim, the disc body itself readable inside it; the trailing streak faint.
# Wrong: a round glowing ball; the halo hiding the disc or reading as a separate object. Other
# projectiles carry no glow; see color_a_rail_vs_mortar.sh. Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/disc_glow_a_flight"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for shot in 2:disc_s:disc_launcher_l 3:disc_m:disc_launcher_l 4:disc_l:disc_launcher_l \
    4:shuriken_l:shuriken_launcher_l; do
    IFS=: read -r slot name large <<<"$shot"
    weapons="sword,pistol,disc_launcher_s,disc_launcher_m,${large}"
    for camera in side top; do
        for size in 1280x720 1920x1080; do
            for glow in 100 200; do
                bazel-bin/tools/scene_viewer/scene_viewer \
                    --out "$out/${name}_${camera}_${size}_glow${glow}" \
                    --suit heavy \
                    --weapons "$weapons" \
                    --camera "$camera" \
                    --distance 6000 \
                    --size "$size" \
                    --glow-percent "$glow" \
                    --do "switch:${slot}@0,fire@1000" \
                    --at 990,1010,1020,1030,1040,1060 \
                    "$@"
            done
        done
    done
done
