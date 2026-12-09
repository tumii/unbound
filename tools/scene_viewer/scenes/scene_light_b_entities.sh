#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Entities in the map's sun or moon: a medium suit seen from the side at 4 m on a moon map
# (skatepark) and on a map without a sun (ubdev_rolling_hills); 1280x720, shot at 300 ms.
# Correct: on skatepark the suit is lit by the map: dim and bluish like the floor it stands on, its
# lit side toward the moon, its glow lines as bright as on a day map; on rolling_hills the suit is
# unchanged.
# Wrong: the suit at day brightness on skatepark; its lit side away from the moon; its glow lines
# dimmed; the armour's glint white and strong under the moon; rolling_hills' suit dimmer or tinted.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/scene_light_b_entities"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for shot in ubd_skatepark:side:4000 ubdev_rolling_hills:side:4000; do
    IFS=: read -r map camera distance <<<"$shot"
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$map" --map "$map" --suit medium \
        --camera "$camera" --distance "$distance" --size 1280x720 --at 300 "$@"
done
