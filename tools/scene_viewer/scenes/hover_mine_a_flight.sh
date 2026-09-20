#!/usr/bin/env bash
# PLAN-night6-hover-mine-model: a thrown hover mine (chassis "mine", the hovering one -- not
# "ground_mine") reads as the SAME spinning two-disc object at two different moments while still
# in flight, before it ever settles. The ego (heavy, team 1) throws its arm's hover mine at tick 0
# (`--grenade mine:explosive`, `throw_hold:600` -- past the arm's own spinup, releasing at 600ms).
# Measured against scene_trace with this exact script (`--do "0:throw_hold:600@0"`,
# `--suit heavy --ego-team 1 --grenade mine:explosive`): the grenade is first live around 660-670ms
# and settles into the DeployableKind::k_mine deployable at 1600ms (a ~930ms flight, inside the
# ~940ms PLAN-mine-behaviour's own k_mine_air_drag_coeff doc measures for a level throw), landing
# mid-air at roughly (2560, -1002, 1919)mm -- "also mid-air" (CSV, quoted in physics/grenade.hpp).
# --at 750,1300: both comfortably inside the flight window (660..1600ms), one early (close to the
# thrower, near the top of its arc) and one late (near where it is about to settle) -- the same
# two-disc figure (hoverMinePose's own horizontal tilt + vertical spin) should read at both, only
# its position along the arc differing. camera side (art-critic fix round 1: `back` put the mine
# on top of the ego's own head/shoulder -- a profile view instead keeps the thrower and the
# forward-flying mine separated left-to-right in frame) at a distance wide enough to keep both in
# frame across the whole flight. Wrong: the flying mine reads as a single sphere/ball
# (colorForProjectile's payload hue, the OLD behaviour this plan replaces) instead of the two-disc
# figure; the figure differs meaningfully between the two shots beyond its position. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hover_mine_a_flight}"
V=bazel-bin/tools/scene_viewer/scene_viewer

"$V" \
    --out "$out" \
    --suit heavy --ego-team 1 \
    --grenade mine:explosive \
    --camera side \
    --distance 7000 \
    --size 1280x720 \
    --do "0:throw_hold:600@0" \
    --at 750,1300
