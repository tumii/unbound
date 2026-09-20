#!/usr/bin/env bash
# PLAN-night6-hover-mine-model acceptance criterion: "the red arm flash and 4Hz alert blink are
# visible on the horizontal disc" of a settled, ARMED hover mine -- the two-disc model must keep
# showing mineDisplayColor's own existing arm/alert cues on the horizontal disc, not just a static
# figure. Same throw as hover_mine_a_flight.sh/hover_mine_b_settled.sh (`--grenade mine:explosive`,
# `throw_hold:600@0`), landing mid-air ~2.6m ahead of (and reachable by) the still-standing ego
# (PLAN-night5-mines-neutral: a mine is team-less, so its own placer/owner counts as "any agent"
# for the capture-radius/alert rule same as everyone else) -- close enough (well under the 4800mm
# capture radius, 80% of the grenade's 6000mm blast radius) to hold the mine in `mine_alert` once
# armed, but the ego never moves again after throwing, so its own distance to the mine neither
# closes to the ~600mm contact threshold nor ever RISES once alerted -- the one thing that would
# detonate it (`stepMine`'s retreat rule) -- so it stays armed and alerted, never destroyed, for
# the rest of the scene. Measured against scene_trace with this exact setup: the mine settles at
# 1600ms and arms somewhere in (4580, 4590]ms (1600 + k_mine_arm_delay_ns's own 3000ms). --at
# 4650,5200: 4650ms sits inside the post-arm flash window (k_mine_arm_flash_ns, 200ms after
# arming) -- the horizontal disc should show k_mine_alert_color (red); 5200ms is well past the
# flash, deep into the steady 4Hz alert blink (k_mine_alert_blink_period_ns, 250ms period) -- the
# horizontal disc should show red for roughly the first half of every such period. Both shots keep
# the vertical disc's own payload-hue core (mineCoreColor) unaffected by either cue. camera side (a
# profile view, matching this plan's own Playtest steps' "across a corridor" framing) at a distance
# that keeps both the still-standing ego and the mine ~2.6m ahead of it in frame. Wrong: neither
# shot ever showing red on the horizontal disc; the vertical disc's own payload hue changing with
# the arm/alert cue; an `event explosion`/`event deployable_destroyed` firing before either shot
# (this script's own timing is chosen so neither ever should). Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hover_mine_c_alert}"
V=bazel-bin/tools/scene_viewer/scene_viewer

"$V" \
    --out "$out" \
    --suit heavy --ego-team 1 \
    --grenade mine:explosive \
    --camera side \
    --distance 7000 \
    --size 1280x720 \
    --do "0:throw_hold:600@0" \
    --at 4650,5200
