#!/usr/bin/env bash
# PLAN-hurt-ring's own Test contract smoke scene: agent 2 stands to the ego's left (world +y, the
# ego's default view_yaw 0 facing +x) and fires a single chaingun_s round at 500ms. 510ms: a soft
# red halo well outside the crosshair with a clearly brighter, thicker arc on the LEFT of the ring.
# 700ms: the same arc, clearly fainter (age 190ms of the ring's 400ms flash). 1000ms: no ring at
# all (age 490ms, past the flash). Wrong: a uniform ring with no brighter arc, the arc on the RIGHT
# instead of the left (mirrored), the arc still at full brightness at 700ms, any ring surviving to
# 1000ms, or a coloured pixel inside the central third of the screen. Over-corrected: the arc so
# dim it cannot be told apart from the base ring, or so bright a flanking enemy cannot be seen
# through it. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary (never builds it itself -- see STATUS.md "Scene viewer" for why it must run outside the
# sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hurt_ring_a_left_chaingun}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default --match \
    --suit light --ego-team 1 \
    --agent "suit=light,team=2,x=0,y=4000,weapons=melee;chaingun_s" \
    --do "1:aim_at:0@0,1:switch:1@0,1:fire@500" \
    --camera first \
    --size 1280x720 \
    --at 510,700,1000
