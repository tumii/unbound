#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Suit exposure: every faction-class combination alone on the flat map, mesh model, 1280x720, front
# camera at 3 m. Nine pictures: MERC (team 0), CORE (team 1) and DEEP (team 2), each as light,
# medium and heavy.
# Output: <out>/<faction>_<suit>/.
# Correct: CORE plates read slate blue and DEEP plates and scale mail grey, each close to its art
# colour; DEEP's undersuit a shade darker than its plates; every suit has a lit and a clearly darker
# shaded side; MERC bone white with visible facets. Wrong: CORE or DEEP read black against the
# ground; a suit looks flat, without a shaded side; CORE light blue or DEEP light grey; MERC's lit
# faces one white patch. Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/suit_exposure_a_factions"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

factions=(merc core deep)

for team in 0 1 2; do
    for suit in light medium heavy; do
        "$V" \
            --out "$out/${factions[$team]}_${suit}" \
            --map flat \
            --spawn-xy 0,0 \
            --suit "$suit" \
            --ego-team "$team" \
            --camera front \
            --distance 3000 \
            --size 1280x720 \
            --suit-model mesh \
            --at 100 \
            "$@"
    done
done
