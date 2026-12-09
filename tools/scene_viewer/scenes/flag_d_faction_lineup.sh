#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Each faction's flag: three medium suits on the flat map, all facing +x, each carrying a flag of its
# own team -- MERC style (team 3) at y = 2.5 m, CORE (team 1) at y = 0, DEEP (team 2) at y = -2.5 m;
# the ego stands 60 m away, out of shot. Shots: front and back at 6 m and front at 30 m of the CORE
# suit, front at 5 m of each suit, then a free close-up of a DEEP home flag's T-joint from 1.8 m.
# Output: <out>/<shot>/.
# Correct: MERC's pole and bar are white hexagonal prisms with glowing edge lines and a white ball at
# the T; CORE's is a rough dark tube with six glowing stripes on the pole and three on each arm,
# its two thinner arms leaving the pole's top side by side with a small gap and bending out into the
# bar; DEEP's is a grey rod with
# ringed, narrowing bar arms and a downward chevron plate in front of and behind the joint, glowing
# on its inner side. Every cloth hangs from its bar as before. Wrong: grey cylinders; a mark in
# another team's colour; a model turned against its cloth; plates, ball or rings detached from the
# flag. Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/flag_d_faction_lineup"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

merc=1
core=2
deep=3

lineup() {
    local name="$1" view="$2" distance="$3" orbit_agent="$4"
    shift 4
    "$V" \
        --out "$out/$name" \
        --map flat \
        --spawn-xy 0,-60000 \
        --suit medium \
        --ego-team 1 \
        --agent "suit=medium,team=3,flag=3,x=0,y=2500" \
        --agent "suit=medium,team=1,flag=1,x=0,y=0" \
        --agent "suit=medium,team=2,flag=2,x=0,y=-2500" \
        --camera "$view" \
        --camera-agent "$orbit_agent" \
        --distance "$distance" \
        --size 1280x720 \
        --suit-model mesh \
        --at 100 \
        "$@"
}

lineup front_6000 front 6000 "$core" "$@"
lineup back_6000 back 6000 "$core" "$@"
lineup front_30000 front 30000 "$core" "$@"
lineup merc_5000 front 5000 "$merc" "$@"
lineup core_5000 front 5000 "$core" "$@"
lineup deep_5000 front 5000 "$deep" "$@"

"$V" \
    --out "$out/deep_joint_closeup" \
    --map flat \
    --spawn-xy 0,0 \
    --suit medium \
    --flags \
    --camera free \
    --camera-frame world \
    --camera-at 4000,-4300,3100 \
    --look-at 4000,-2500,2950 \
    --size 1280x720 \
    --suit-model mesh \
    --at 100 \
    "$@"
