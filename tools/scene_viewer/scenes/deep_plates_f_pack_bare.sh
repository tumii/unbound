#!/usr/bin/env bash
# ISSUE 26-10-12-03 Plain-suit pass: tool and scene-script leftovers
# Each suit with nothing stowed on the pack (`--weapons melee,none,none,none,none,none`), standing,
# shot from the back and the side at 2.5 m, 1280x720 and 1920x1080, default suit model (mesh).
# Output: <out>/<suit>_<size>/<camera>/.
# Correct: the spine ridge (a tall hexagonal prism, pointed to the rear) with a lobe on each side,
# one emissive slit on each lobe's rear face, the back-row nozzle rings under the lobes and the
# shoulder nozzle rings on the slanted sides, reading as one piece of equipment. Wrong: a lobe or
# ridge floating off the chest, a nozzle buried inside a lobe, slits missing.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/deep_plates_f_pack_bare}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    for size in 1280x720 1920x1080; do
        for camera in back side; do
            "$V" --out "$out/${suit}_${size}/$camera" --suit "$suit" \
                --weapons "melee,none,none,none,none,none" --camera "$camera" \
                --distance 2500 --size "$size" --at 100 "$@"
        done
    done
done
