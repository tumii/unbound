#!/usr/bin/env bash
# Terrain and structures under the map's authored sun or moon: one sun map (rabbit_hole, seen from
# above at 60 m so its slopes fill the frame), one moon map (skatepark: a pale blue-white disc, low
# levels) and one map without a sun (rolling_hills_1600x1600), the latter two with a medium suit
# seen from the side at 12 m; 1280x720, shot at 300 ms.
# Correct: on rabbit_hole slopes facing the sun are bright and slightly warm, those facing away
# darker; on skatepark (moon at north-west) the floor and pipes are at about 0.6 of rolling_hills'
# brightness, bluish, and in a pipe the wall whose inner face looks toward the moon (the wall on
# the far side of the pipe from the disc) is the brighter, the wall directly under the disc the
# dark one; rolling_hills looks as it did before any scene light.
# Wrong: the bright side of rabbit_hole's slopes or of skatepark's pipe walls does not face the
# light's azimuth; skatepark as bright as rolling_hills; rolling_hills dim; a hard colour step
# between terrain and a structure standing on it; sunlit slopes clipped to white or blooming
# without any local light near them. The suit is lit as before on every map.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/scene_light_a_maps}"
shift || true
for shot in rabbit_hole:top:60000 skatepark:side:12000 rolling_hills_1600x1600:side:12000; do
    IFS=: read -r map camera distance <<<"$shot"
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$map" --map "$map" --suit medium \
        --camera "$camera" --distance "$distance" --size 1280x720 --at 300 "$@"
done
