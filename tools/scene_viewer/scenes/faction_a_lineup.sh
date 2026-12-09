#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The faction lineup: every faction-class combination on the flat map, all facing +x, mesh model,
# 1280x720. Three rows 3 m apart front to back: MERC (team 0) in front at x = 3 m, CORE (team 1, the
# ego's row) at x = 0, DEEP (team 2) behind at x = -3 m. Each row holds light, medium and heavy,
# 2.5 m apart. Four shots: front at 5 m from the MERC medium, side at 5 m from the CORE medium, back
# at 5 m from the DEEP medium, and front at 50 m from the CORE medium.
# Output: <out>/<view>_<distance>/.
# Correct: nine suits stand visible; each row's faction reads as that faction's style row says, and
# factions whose row is equal look alike but for their colours. Wrong: a suit missing; a row drawn
# in another faction's style; a body or armour part of one suit on another. Extra arguments after
# the output directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/faction_a_lineup"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

merc_medium=2
core_medium=0
deep_medium=7

shot() {
    local view="$1" distance="$2" orbit_agent="$3"
    shift 3
    "$V" \
        --out "$out/${view}_${distance}" \
        --map flat \
        --spawn-xy 0,0 \
        --suit medium \
        --ego-team 1 \
        --agent "suit=light,team=0,x=3000,y=2500" \
        --agent "suit=medium,team=0,x=3000,y=0" \
        --agent "suit=heavy,team=0,x=3000,y=-2500" \
        --agent "suit=light,team=1,x=0,y=2500" \
        --agent "suit=heavy,team=1,x=0,y=-2500" \
        --agent "suit=light,team=2,x=-3000,y=2500" \
        --agent "suit=medium,team=2,x=-3000,y=0" \
        --agent "suit=heavy,team=2,x=-3000,y=-2500" \
        --camera "$view" \
        --camera-agent "$orbit_agent" \
        --distance "$distance" \
        --size 1280x720 \
        --suit-model mesh \
        --at 100 \
        "$@"
}

shot front 5000 "$merc_medium" "$@"
shot side 5000 "$core_medium" "$@"
shot back 5000 "$deep_medium" "$@"
shot front 50000 "$core_medium" "$@"
