#!/usr/bin/env bash
# PLAN-night9-shield-flash: same hit as shield_flash_a_t0.sh (agent 1's single chaingun_s round
# lands on the ego around 505ms, chipping the ego's shield below max but not to 0), sampled at
# 3600ms -- comfortably past k_shield_regen_delay's 3s no-damage gate (opens ~3505ms), so
# render::shieldRegenerating(ego) is TRUE and the shield is actively climbing back toward max.
# Before this plan, that used to blink the world-space border/shell; now nothing should draw at
# all -- shieldFlashAlpha is long since 0 (age ~3.1s, far past the 600ms flash), and regeneration
# itself carries no world-space cue any more (only the HUD shield bar's own regen pulse still
# shows it, off-screen in this third-person framing). Wrong: any blue border/shell, blinking or
# solid, visible on the ego's own suit here. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/shield_flash_d_regen_no_shell}"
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
        --at 3600
done
