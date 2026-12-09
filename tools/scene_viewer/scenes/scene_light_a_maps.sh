#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Terrain and structures under the map's authored sun or moon: one sun map (rabbit_hole, seen from
# above at 60 m so its slopes fill the frame), one moon map (skatepark: a pale blue-white disc, low
# levels) and one map without a sun (ubdev_rolling_hills), the latter two with a medium suit
# seen from the side at 12 m; 1280x720, shot at 300 ms.
# katabatic_t2, drop, arx_novena_ta and raindance_t2 are shot the same way (side, 12 m); the last
# stands at a spawn point (--spawn-xy) where open ground, a slope, a structure and sky are in frame.
# Correct: on rabbit_hole slopes facing the sun are bright and slightly warm, those facing away
# darker; on skatepark (moon at north-west) the floor and pipes are at about 0.6 of rolling_hills'
# brightness, bluish, and in a pipe the wall whose inner face looks toward the moon (the wall on
# the far side of the pipe from the disc) is the brighter, the wall directly under the disc the
# dark one; rolling_hills looks as it did before any scene light; katabatic_t2 shows a pale moon
# twice the sun's width with stars around it and bluish ground at about 0.56 of its day colour;
# drop shows the same moon and stars, its structures dimmed and bluish (its grid terrain is not
# moonlit) under a sky as dark as before; arx_novena_ta a small orange sun just above the
# horizon, long warm light on faces turned to it, dark blue-grey ground, stars visible, flag
# stands still readable; raindance_t2 flat and slightly duller than before, slopes still
# distinguishable, no disc.
# Wrong: the bright side of rabbit_hole's slopes or of skatepark's pipe walls does not face the
# light's azimuth; skatepark as bright as rolling_hills; a disc on raindance_t2; no moon on drop; a
# seam or lighter box in drop's sky; arx_novena_ta too dark between the lit faces; raindance_t2 as
# dark as night; rolling_hills dim; a hard colour step between terrain and a structure standing on
# it; sunlit slopes clipped to white or blooming without any local light near them. The suit is lit
# as before on every map.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/scene_light_a_maps"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for shot in ubd_rabbit_hole:top:60000 ubd_skatepark:side:12000 ubdev_rolling_hills:side:12000 \
    katabatic_t2:side:12000 ubd_drop:side:12000 arx_novena_ta:side:12000 \
    raindance_t2:side:12000:-147512,406480; do
    IFS=: read -r map camera distance spawn_xy <<<"$shot"
    extra=()
    if [[ -n "$spawn_xy" ]]; then extra=(--spawn-xy "$spawn_xy"); fi
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$map" --map "$map" --suit medium \
        --camera "$camera" --distance "$distance" --size 1280x720 --at 300 "${extra[@]}" "$@"
done
