#!/usr/bin/env bash
# PLAN-night6-hover-mine-model acceptance criterion: "a thrown hover mine in flight and the
# settled mine one second later show the same two-disc figure; only position differs." Same throw
# as hover_mine_a_flight.sh (`--grenade mine:explosive`, `throw_hold:600@0`); scene_trace against
# this exact setup shows the grenade still flying at 900ms (well inside its 660..1600ms flight
# window) and settled into the DeployableKind::k_mine deployable (mine_hovers true) by 1900ms --
# exactly 1000ms later, matching the acceptance criterion's own wording. --at 900,1900: the first
# shot is the flying grenade (drawProjectiles' own is_hover_mine branch), the second the settled
# deployable (the k_mine case's own mine_hovers branch) -- both draw hoverMinePose's two discs at
# the same k_mine_radius_mm/half_thickness and the same body/core colours (k_mine_color, the
# payload hue), so nothing should visibly jump in size or hue between the two shots beyond the
# mine coming to rest. camera side (art-critic fix round 1: `back` put the mine on top of the
# ego's own head/shoulder -- a profile view instead keeps the thrower and the mine separated
# left-to-right) keeps both in frame at either time. Wrong: a size or colour jump between the two
# shots; either shot showing the OLD single-sphere/single-disc-plus-cap look instead of the
# two-disc figure. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hover_mine_b_settled}"
V=bazel-bin/tools/scene_viewer/scene_viewer

"$V" \
    --out "$out" \
    --suit heavy --ego-team 1 \
    --grenade mine:explosive \
    --camera side \
    --distance 7000 \
    --size 1280x720 \
    --do "0:throw_hold:600@0" \
    --at 900,1900
