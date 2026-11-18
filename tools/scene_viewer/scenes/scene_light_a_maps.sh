#!/usr/bin/env bash
# Terrain and structures under the map's scene light: one sun map (rabbit_hole), one night map
# (drop, no sun, stars) and one overcast map (rolling_hills, no sun, stars off), a medium suit seen
# from the side at 12 m, 1280x720, shot at 300 ms.
# Correct: on rabbit_hole slopes and walls facing the sun disc are bright and slightly warm, those
# facing away clearly darker and slightly blue; on drop the ground is about half as bright as on
# rolling_hills, bluish, with relief still readable; rolling_hills looks as before.
# Wrong: the bright side does not point at the sun disc; drop as bright as a day map; rolling_hills
# changed; a hard colour step between terrain and a structure standing on it; sunlit slopes clipped
# to white or blooming without any local light near them. The suit is lit as before on every map.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/scene_light_a_maps}"
shift || true
for map in rabbit_hole drop rolling_hills; do
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$map" --map "$map" --suit medium \
        --camera side --distance 12000 --size 1280x720 --at 300 "$@"
done
