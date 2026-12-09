#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Local lights on terrain and structures, at 1280x720, on the default map and on `flat`.
# disc_side: a disc L round fired at 1000 ms, seen side-on; shots at 990 (before the shot), 1010,
# 1030 and 1060 (the round 10-60 ms out), all on the viewer's 10 ms tick.
# grid_top: UNBOUND_TEST_LIGHTS=32 adds a 12-wide grid of red, green and blue test lights 4 m apart
# around the agent, seen from 20 m above at 300 ms.
# Correct: the ground under the flying disc takes a soft coloured pool in the disc's colour that
# fades out without a hard edge; the grid shows round red, green and blue pools on terrain and on
# any structure inside it; with no light nearby the ground looks as it always did.
# Wrong: nothing changes on the ground; the light sits at a different place than the round; a
# hard-edged disc of light; a pool clipped to white that blooms into a ball. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/local_lights_a_world"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for map in default flat; do
    map_args=()
    if [ "$map" != default ]; then
        map_args=(--map "$map")
    fi
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/${map}_disc_side" --suit heavy \
        --weapons "sword,pistol,disc_launcher_s,disc_launcher_m,disc_launcher_l" \
        --camera side --distance 6000 --size 1280x720 \
        --do "switch:4@0,fire@1000" --at 990,1010,1030,1060 \
        "${map_args[@]}" "$@"
    UNBOUND_TEST_LIGHTS=32 bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${map}_grid_top" \
        --suit light --camera top --distance 20000 --size 1280x720 --do "jet:800@0" --at 300 \
        "${map_args[@]}" "$@"
done
