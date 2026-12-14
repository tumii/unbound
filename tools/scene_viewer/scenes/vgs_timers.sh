#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The offense and defense voice-timer boxes over the shipped HUD on the flat map, team 1 ego, at
# 1280x720 and 1920x1080, each to $out/<name>_<size>:
#   two_one      offense two rows ("tumi" back to front 20, "Larkspur" exit west 35),
#                defense one row
#   one_one      one row per side: one-line boxes
#   fading       offense one bright row at 0 (fading, half alpha)
#   long_name    offense one row with a name longer than its room (clipped before "front to right")
#   alt_two_one  two_one with the boxes left of the right speed bar under the event log
#   alt_one_one  one_one in that alternative place
#   phases       offense "tumi" grab 20 (grey), "Larkspur" back to front 4 (bright, bold white),
#                defense "Mags" incoming 15
#   blink_dim    offense one bright row at 2 on its dim blink half
#   marks        offense "tumi" grab 4 bright with a skull, "Larkspur" exit west 15 with the
#                team-2 (enemy) flag, defense "Mags" incoming 15 (no mark cell)
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary (never
# builds it itself; run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/vgs-timer-boxes}"
mkdir -p "$out"

alt_hud="$out/alt.hud.cfg"
sed \
    -e 's/^hud_element_21 = .*$/hud_element_21 = type=voice_timers name=timers_o anchor=top-right offset=-52,276 size=220,40 timers=offense bg=#00000070 border=1 team_border=1 team_bg=1 font=13/' \
    -e 's/^hud_element_22 = .*$/hud_element_22 = type=voice_timers name=timers_d anchor=top-right offset=-52,332 size=220,40 timers=defense bg=#00000070 border=1 team_border=1 team_bg=1 font=13/' \
    configs/default.hud.cfg >"$alt_hud"

# shoot NAME HUD [extra scene_viewer flags...]
shoot() {
    local name="$1"
    local hud="$2"
    shift 2
    for size in 1280x720 1920x1080; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${name}_$size" \
            --map flat \
            --hud "$hud" \
            --match \
            --ego-team 1 \
            --size "$size" \
            --at 300 \
            "$@"
    done
}

two_one=(
    --voice-timer "offense:tumi:back to front:20"
    --voice-timer "offense:Larkspur:exit west:35"
    --voice-timer "defense:Mags:incoming:15"
)
one_one=(
    --voice-timer "offense:tumi:back to front:20"
    --voice-timer "defense:Mags:incoming:15"
)

shoot two_one configs/default.hud.cfg "${two_one[@]}"
shoot one_one configs/default.hud.cfg "${one_one[@]}"
shoot fading configs/default.hud.cfg --voice-timer "offense:tumi:back to front:0:bright"
shoot long_name configs/default.hud.cfg --voice-timer "offense:Bartholomew_the_Great:front to right:45"
shoot alt_two_one "$alt_hud" "${two_one[@]}"
shoot alt_one_one "$alt_hud" "${one_one[@]}"
shoot phases configs/default.hud.cfg \
    --voice-timer "offense:tumi:grab:20" \
    --voice-timer "offense:Larkspur:back to front:4:bright" \
    --voice-timer "defense:Mags:incoming:15"
shoot blink_dim configs/default.hud.cfg --voice-timer "offense:tumi:grab:2:bright,dim"
shoot marks configs/default.hud.cfg \
    --voice-timer "offense:tumi:grab:4:bright,dead" \
    --voice-timer "offense:Larkspur:exit west:15:flag2" \
    --voice-timer "defense:Mags:incoming:15"
