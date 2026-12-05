#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Rubber patches (`--rubber-patch`, seeded at tick 0 with the impact/rubber grenade's radius, 2 m)
# painted on every surface the burst sphere covers and faces, with the glowing rim's blink schedule.
# Four variants, one patch each so their paint never overlaps:
# - hills: 0.5 m above the viewer stage's open hills at (5000, 0);
# - beside: 0.5 m above the ground beside the stage pillar (1 m from its axis), so the paint
#   covers the ground and the pillar side facing it;
# - top: 0.3 m above the pillar's top;
# - pipe: 0.5 m above the floor (z = 300) of the level half-pipe along y at x = 0, y = -75 m of
#   `--map ubdev_pipe_park`.
# Cameras side and back, distance 9000, 1280x720, frames --at 1000 (steady rim, strong bloom),
# 2100 (on, half), 2350 (off: pink rim, no glow), 3050 (on, a quarter), 4030 (on, an eighth),
# 5100 (patch gone) ms. Correct: pink paint following the hills and the pipe's curve; the pillar
# side facing the beside-patch painted, its far side not; the pillar top painted (and the ground
# around the pillar foot within 1.5 m, which faces the burst). Wrong: a flat disc; paint on the
# pillar's far side; a constant rim; any paint at 5100.
# Over: paint hiding the terrain shading; a halo bigger than the patch. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rubber_a_patch}"
V=bazel-bin/tools/scene_viewer/scene_viewer

run() {
    local name="$1" camera="$2"
    shift 2
    "$V" \
        --out "$out/${name}_${camera}" \
        --camera "$camera" \
        --distance 9000 \
        --size 1280x720 \
        --at 1000,2100,2350,3050,4030,5100 \
        "$@"
}

for camera in side back; do
    run hills "$camera" --spawn-xy 1000,-4000 --rubber-patch 5000,0,386
    run beside "$camera" --spawn-xy -4000,0 --rubber-patch 1000,0,495
    run top "$camera" --spawn-xy -4000,0 --rubber-patch 0,0,1300
    run pipe "$camera" --map ubdev_pipe_park --spawn-xy -3000,-75000 --rubber-patch 0,-75000,800
done
