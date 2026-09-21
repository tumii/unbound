#!/usr/bin/env bash
# PLAN-night9-shield-flash's own Test contract smoke scene: agent 1 (light, team 2, ~4240mm off to
# the ego's -x/+y) aims at the ego (light, team 1) and fires a single chaingun_s round at 500ms --
# the round covers ~4240mm in ~5ms at 833.33 m/s, so it lands right around 505ms. 510ms (this scene):
# age ~5-10ms into the 600ms flash, essentially the instant of the block -- a bright, near-peak
# blue border/shell around the ego's own suit. Companions: shield_flash_b_t200ms.sh (faded),
# shield_flash_c_t700ms.sh (gone, past the 600ms cutoff), shield_flash_d_regen_no_shell.sh (later
# still, actively regenerating, still nothing shown). Wrong: no border at all at 510ms, or a
# border on the ENEMY (agent 1) instead of the ego. Run `bazel build //tools/scene_viewer` first;
# this only runs the already-built binary (never builds it itself -- see STATUS.md "Scene viewer"
# for why it must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/shield_flash_a_t0}"
V=bazel-bin/tools/scene_viewer/scene_viewer

for cam in front side; do
    "$V" \
        --out "$out/$cam" \
        --hud default --match \
        --suit light --ego-team 1 \
        --agent "suit=light,team=2,x=-3000,y=3000,weapons=melee;chaingun_s" \
        --do "1:aim_at:0@0,1:switch:1@0,1:fire@500" \
        --camera "$cam" \
        --distance 3000 \
        --size 1280x720 \
        --at 510
done
