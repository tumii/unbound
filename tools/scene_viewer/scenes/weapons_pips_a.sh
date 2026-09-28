#!/usr/bin/env bash
# PLAN-night4-weapon-pips-pistol-magazine, art-critic scene: the weapons HUD row reading as pips on
# every row that has a discrete round count. A medium suit carries impaler M (weapon_3), shotgun
# (weapon_2) and pistol (weapon_1) together (capacityHolds allows two sidearms plus one medium on a
# medium suit). Order matters: an off-hand magazine slot short of a full magazine auto-starts a
# reload with no press at all (physics/physics_world.hpp's stepMagazine, PLAN-impaler's own rule),
# so the pistol is fired LAST and never switched away from again -- otherwise it would start
# quietly reloading itself back to full instead of sitting still at a spent count. The body spawns
# on impaler M already (switch:3 is a no-op); every later slot switch gates the new slot for 150ms,
# so each first fire there sits 150ms after its switch. 0-550ms: impaler M equipped, held fire
# empties its 4-round magazine (150ms burst interval), so its 2000ms reload is already running
# before the slot is ever left off-hand. 700-850ms: switch to the shotgun, one shot. 900-1350ms:
# switch to the pistol, three separate presses from 1050ms (150ms apart, over its 100ms cooldown)
# spend 3 of its 12 rounds, then the slot stays equipped and current through the 1800ms snapshot --
# static at 9/12, not reloading. By the snapshot: shotgun mid-cooldown (fired once, now recovering
# off-hand at half rate), impaler M's reload a third or so done (also decaying off-hand since
# 700ms). Wrong: any row still showing a "<rounds>/<capacity>" name suffix, a pip row that isn't
# left-to-right monotone, the pistol row itself reloading, or the shotgun/impaler rows reading as
# fully spent/fully ready instead of mid-state. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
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
    --do "switch:3@0,fire_hold:500@50,switch:2@700,fire@850,switch:1@900,fire@1050,fire@1200,fire@1350" \
    --at 1800
