#!/usr/bin/env bash
# PLAN-night4-weapon-pips-pistol-magazine, art-critic scene: the weapons HUD row reading as pips on
# every row that has a discrete round count. A medium suit carries pistol (weapon_1), shotgun
# (weapon_2) and impaler M (weapon_3) together (capacityHolds allows two sidearms plus one medium
# on a medium suit). 0-350ms: three separate pistol presses (150ms apart, over its 100ms cooldown)
# spend 3 of its 12 rounds, leaving it mid-magazine (9/12) once the slot is left alone. 650ms: one
# shotgun shot, then the slot goes off-hand and decays at half rate -- still mid-cooldown at the
# 1800ms snapshot. 800-1300ms: held fire empties the impaler M's 4-round magazine (150ms burst
# interval), so its 2000ms reload is already running, about a quarter done, at the snapshot. Wrong:
# any row still showing a "<rounds>/<capacity>" name suffix, a pip row that isn't left-to-right
# monotone, or the shotgun/impaler rows reading as fully spent/fully ready instead of mid-state. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_pips_a}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default \
    --suit medium \
    --weapons melee,pistol,shotgun,impaler_m \
    --camera first \
    --size 1280x720 \
    --do "switch:1@0,fire@50,fire@200,fire@350,switch:2@600,fire@650,switch:3@750,fire_hold:500@800" \
    --at 1800
