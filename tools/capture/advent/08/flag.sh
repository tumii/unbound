#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 08 point 2 (the arm grabs and returns flags) and scene 3c (a
# unique weapon on the arm): four scene_replay scenes in ctf on dangerous_crossing_t1 and six
# captures under generated/advent/08/.
# Every scene starts as s1d: a team-2 light throws the team-1 flag onto the slope at 860. Agent 0 is a
# team-2 medium on its default loadout with low health (armour 20 % or 30 %, shield 0 with the regen
# gate closed); it walks onto the flag from 4300.
# - s2a: the medium looks 9 degrees right of the flag and 30 degrees down from 4000 and grabs the flag
#   with the arm at 5230.
# - s2b: a team-1 light kills the medium with one disc at 5600 and walks onto the dropped flag,
#   which returns home at 8430.
# - s2c: team 1's own flag runner kills the medium with five revolver rounds at 6660 and stands on
#   the dropped flag without returning it; it throws the team-2 flag it carries at 8220, which
#   returns its own flag, and grabs the thrown flag again at 9680.
# - s3c: a team-1 light with the railgun on its arm shoots the medium from the slope by the pagoda,
#   skis down, kills it with its second slug at 7130, and skis through the dropped flag at 12440
#   without taking it.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines,
# and s3c's light must never grab. A moved scene stops the script with
# "flag: scene <name>: expected '<line>'".
#
# The captures: c2a_pov, c2a_tp, c2b, c2c, c3c_pov and c3c, all 1536x1080 under the default bindings,
# with the keys HUD or none. With FLAG_CHECKS_ONLY=1 the script stops after the checks and captures
# nothing. SCENES.md lists the scenes, checks, captures and their measured lengths. Each capture opens
# a hidden window and needs a display. Everything is written under generated/advent/08/ of the
# checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/08/scene_lib.sh
scene08_setup flag

med=(--mode ctf --suit medium --ego-team 2 --spawn-xy -195620,-128470
    --do look:21.74,0@0 --do move:f:2500@4300
    --agent suit=light,team=2,x=-174488,y=-159866,z=140486,flag=1,name=thr
    --do 1:look:110.84,20@0 --do 1:throw_hold:150@300)

scene08_run s2a "${med[@]}" --do look:12.74,-30@4000 --armor 20 --shield 0 --until 8000

scene08_run s2b "${med[@]}" --armor 20 --shield 0 --until 9500 \
    --agent loadout=1,team=1,slot=2,x=-190967,y=-145313,name=def \
    --do 2:aim_lead:0@5250 --do 2:fire@5450 --do 2:look:85.77,0@5800 --do 2:move:f:3000@5800

scene08_run s2c "${med[@]}" --armor 20 --shield 0 --until 10500 \
    --agent suit=light,team=1,x=-185412,y=-105700,yaw=-97.98,weapons=speed_lance\;revolver\;disc_launcher_s\;none\;none\;none,slot=1,arm=grenade,flag=2,name=run \
    --do 2:look:-97.98,0@0 --do 2:move:f:3110@3750 --do 2:aim_lead:0@5250 \
    --do 2:fire@5450 --do 2:fire@5750 --do 2:fire@6050 --do 2:fire@6350 --do 2:fire@6650 \
    --do 2:look:58.99,0@6860 --do 2:move:f:500@6860 \
    --do 2:look:-31.01,-30@7660 --do 2:throw_hold:150@7660 \
    --do 2:look:-33.14,0@9320 --do 2:move:f:4000@9320

scene08_run s3c "${med[@]}" --armor 30 --shield 0 --until 13500 \
    --agent suit=light,team=1,x=-205000,y=-235000,yaw=80,weapons=speed_lance\;pistol\;disc_launcher_s\;none\;none\;railgun,arm=weapon,slot=5,name=rail \
    --do 2:aim_lead:0@4500 --do 2:fire@5450 \
    --do 2:jump@5700 --do 2:ski:7000@5700 --do 2:move:f:10000@5700 --do 2:jet:800@5700 \
    --do 2:fire@7100 --do 2:look:69,0@7300 --do 2:jet:1000@10500

scene08_expect_trace s2a "agent 0 2 -195620 -128470 110455 38 -31 -46 300 0 2000 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0"
scene08_expect_trace s2a "event flag grabbed 0 1 2 -1"
scene08_expect_trace s2b "event damage 2 0 292 explosion"
scene08_expect_trace s2b "event death 2 0"
scene08_expect_trace s2b "flag 0 1 dropped 0 -187109 -123944 107131"
scene08_expect_trace s2b "event flag returned 2 1 1 -1"
scene08_expect_trace s2c "agent 0 2 -179877 -122395 107420 8104 1121 1138 49 0 2000 3 disc_launcher_m 1 flag 0 0 0 0 0 0 0"
scene08_expect_trace s2c "event damage 2 0 49 projectile"
scene08_expect_trace s2c "flag 0 1 dropped 0 -178581 -122199 107606"
scene08_expect_trace s2c "event flag thrown 2 2 1 -1"
scene08_expect_trace s2c "flag 1 2 dropped 0 -175283 -124536 106775"
scene08_expect_trace s2c "event flag grabbed 2 2 1 -1"
scene08_expect_trace s3c "event damage 2 0 275 projectile"
scene08_expect_trace s3c "event damage 2 0 182 projectile"
scene08_expect_trace s3c "event death 2 0"
scene08_expect_trace s3c "flag 0 1 dropped 0 -176239 -121685 107959"
scene08_expect_trace s3c "agent 2 1 -177142 -121354 108396 6407 17516 8824 420 500 470 5 railgun 1 weapon 1 0 0 0 311 855 416"
if grep -q '^event flag grabbed 2 ' "$scene08_out/s3c.trace"; then
    echo "flag: scene s3c: unexpected grab" >&2
    exit 1
fi
echo "flag: all seventeen checks and the no-grab check pass"

if [[ "${FLAG_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene08_capture c2a_pov s2a s2a_pov 4000 6200 keys 1536x1080 config
scene08_capture c2a_tp s2a s2a_tp 4000 6200 keys 1536x1080 config
scene08_capture c2b s2b s2b 5300 8700 no 1536x1080 config
scene08_capture c2c s2c s2c 5300 9900 no 1536x1080 config
scene08_capture c3c_pov s3c s3c_pov 5300 12700 keys 1536x1080 config
scene08_capture c3c s3c s3c 11600 13000 no 1536x1080 config
