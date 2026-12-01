#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Pipe bends on `--map ubdev_pipe_park`, seen from world cameras at 10, 20 and 40 m: the U corner's outer
# wall and rim (outer rim at (-20000, 46300, 6300) mm, from the south), and the north bowl at
# y = 30000 on the bowl straight (arc centre (75000, 0, 6300) mm) from above and behind. The suit is
# spawned out of every frame.
# Correct: the U's outer wall and rim curve smoothly at every distance and the bowl's outside shows
# no stair-steps near its lowest point; faint shading steps at 10 m are no larger than the
# straights' cross-section facets. Wrong: flat bands about 9.5 m wide on the U, kinked rims, a gap or
# crack at a join. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/bend_a_facets}"

shoot() {
    local name="$1" camera_at="$2" look_at="$3"
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$name" \
        --map ubdev_pipe_park \
        --suit medium \
        --spawn-xy 0,-90000,300 \
        --camera free \
        --camera-frame world \
        --camera-at "$camera_at" \
        --look-at "$look_at" \
        --size 1280x720 \
        --at 500
}

for d in 10 20 40; do
    shoot "u_outer_$d" "-20000,$((46300 - d * 1000)),8000" "-20000,46300,6300"
    shoot "bowl_behind_$d" "75000,$((30000 + d * 1000)),9000" "75000,30000,3000"
done
