#!/usr/bin/env bash
# PLAN-hurt-ring, review round 2's own added case: the same left-side shooter as
# hurt_ring_a_left_chaingun.sh (agent 2 at world +y, fires a single chaingun_s round at 500ms),
# but the ego turns to face it (`look:90,0` -- view_yaw 90 degrees, world +y) at tick 0. 510ms: the
# bright arc is now at the TOP of the ring, not the left -- the only shot in this set that actually
# exercises the view-yaw sign (every other scene leaves the ego's view_yaw at its default 0, so it
# alone cannot tell "the arc follows the damage's world bearing" apart from "the arc follows the
# bearing relative to a fixed, always-zero view"). Wrong: the arc still on the left (view_yaw
# ignored), or on the BOTTOM (view_yaw's sign inverted). Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary (never builds it itself -- see STATUS.md "Scene
# viewer" for why it must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hurt_ring_c_view_turned_top}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default --match \
    --suit light --ego-team 1 \
    --agent "suit=light,team=2,x=0,y=4000,weapons=melee;chaingun_s" \
    --do "0:look:90,0@0,1:aim_at:0@0,1:switch:1@0,1:fire@500" \
    --camera first \
    --size 1280x720 \
    --at 510
