#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 08 point 1 (the arm key: wind up, throw on release): four
# scene_replay scenes in ctf on dangerous_crossing_t1 and seven captures under generated/advent/08/.
# The Clear is a team-2 medium with the sword, pistol, disc launcher and grenade launcher, sticky
# explosive grenades, the grenade launcher in hand.
# - s1a: the Clear banks four grenade-launcher shots through the -axis lower door into the team-1 flag
#   stand; the heavy "HoF" on the stand backs out of the bursts. A tap of the arm key at 500 launches a
#   sticky at 1060 while the launcher stays in hand; it bursts at 3500 beside the -axis lower door.
# - s1b: the Clear at the +axis side, out of sight of the stand, holds the arm key from 200 to 3000
#   while a team-2 spammer fires 1a's salvo at the heavy "HoF" on the stand (armour 4 %); the HoF
#   backs into view at 1a's retreat point, the sticky leaves at 3070, hits it at 3750 and bursts at
#   5750, killing it.
# - s1c: on the team-1 bridge a light, a medium and a heavy tap the arm key at 300, 800 and 1300 and
#   place a mine, a marker and a protector 2 m ahead of them on the deck.
# - s1d: a team-2 light carrying the team-1 flag inside the +axis upper door taps the arm key at 300;
#   the flag leaves at 860 and comes to rest on the slope.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "throw: scene <name>: expected '<line>'".
#
# The captures: c1a_pov, c1a_tp, c1a_in, c1b_pov, c1c, c1d_pov and c1d_tp, all 1536x1080 under
# the default bindings, with the keys HUD or none. With THROW_CHECKS_ONLY=1 the script stops after the
# checks and captures nothing. SCENES.md lists the scenes, checks, captures and their measured
# lengths. Each capture opens a hidden window and needs a display. Everything is written under
# generated/advent/08/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/08/scene_lib.sh
scene08_setup throw

loadout=(--suit medium --weapons sword,pistol,disc_launcher_s,grenade_launcher_m
    --grenade sticky:explosive --slot 3)

scene08_run s1a --mode ctf "${loadout[@]}" --ego-team 2 --spawn-xy -150545,-184680 --until 6500 \
    --do look:107.13,8.89@0 --do aim_point:-156085,-166700,121986@480 \
    --do fire@500 --do fire@1000 --do fire@1500 --do fire@2000 --do throw_hold:150@500 \
    --agent suit=heavy,team=1,x=-168800,y=-163656,z=119486,yaw=-29.16,armor=10,name=HoF \
    --do 1:move:b:700@2400

scene08_run s1b --mode ctf "${loadout[@]}" --ego-team 2 --spawn-xy -202874,-154947 --until 7000 \
    --do look:-9.90,2@0 --do throw_hold:2800@200 \
    --agent suit=heavy,team=1,x=-168800,y=-163656,z=119486,yaw=-29.16,armor=4,name=HoF \
    --do 1:move:b:700@2400 \
    --agent suit=medium,team=2,x=-150545,y=-184680,weapons=sword\;pistol\;disc_launcher_s\;grenade_launcher_m,grenade=sticky:explosive,slot=3,name=spam \
    --do 2:look:107.13,8.89@0 --do 2:aim_point:-156085,-166700,121986@480 \
    --do 2:fire@500 --do 2:fire@1000 --do 2:fire@1500 --do 2:fire@2000

scene08_run s1c --mode ctf --suit light --ego-team 1 --arm-item grenade \
    --grenade ground_mine:explosive --spawn-xy -117370,-106476 --until 4000 \
    --do look:54.64,-30@0 --do throw_hold:150@300 \
    --agent suit=medium,team=1,x=-115055,y=-103214,yaw=54.64,arm=marker,name=mark \
    --do 1:look:54.64,-30@0 --do 1:throw_hold:150@800 \
    --agent suit=heavy,team=1,x=-112740,y=-99952,yaw=54.64,arm=protector,name=prot \
    --do 2:look:54.64,-30@0 --do 2:throw_hold:150@1300

scene08_run s1d --mode ctf --suit light --ego-team 2 --ego-flag 1 \
    --spawn-xy -174488,-159866,140486 --until 5000 \
    --do look:110.84,20@0 --do throw_hold:150@300

scene08_expect_trace s1a "event damage 0 1 141 explosion"
scene08_expect_trace s1a "event explosion 0 3 launcher_grenade -168718 -163770 119526"
scene08_expect_trace s1a "event explosion 0 2 grenade -156063 -166793 120942"
scene08_expect_trace s1a "agent 0 2 -150545 -184680 117442 -7 48 -38 1500 500 2000 3 grenade_launcher_m 3 grenade 0 0 0 0 0 0 0"
scene08_expect_trace s1a "agent 1 1 -174356 -159926 119486 0 0 -32 350 49 4000 4 mortar 5 grenade 0 0 0 0 0 0 0"
scene08_expect_trace s1b "event fire 0 0 grenade"
scene08_expect_trace s1b "agent 1 1 -174356 -159926 119486 0 0 -32 140 49 4000 4 mortar 5 grenade 0 0 0 0 0 0 0"
scene08_expect_trace s1b "event damage 0 1 1 projectile"
scene08_expect_trace s1b "event damage 0 1 188 explosion"
scene08_expect_trace s1b "event death 0 1"
scene08_expect_trace s1b "event explosion 0 0 grenade -174758 -159444 120677"
scene08_expect_trace s1c "deployable 1 0 mine -116213 -104845 100013 1 1"
scene08_expect_trace s1c "deployable 2 1 marker -113898 -101583 100063 100 0"
scene08_expect_trace s1c "deployable 3 2 protector -111583 -98321 100463 1500 0"
scene08_expect_trace s1d "event flag thrown 0 1 2 -1"
scene08_expect_trace s1d "flag 0 1 dropped 0 -188190 -125507 106810"
echo "throw: all sixteen checks pass"

if [[ "${THROW_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene08_capture c1a_pov s1a pov 300 2400 keys 1536x1080 config
scene08_capture c1a_tp s1a s1a_tp 300 2400 keys 1536x1080 config
scene08_capture c1a_in s1a s1a_in 0 3800 no 1536x1080 config
scene08_capture c1b_pov s1b s1b_pov 0 6400 keys 1536x1080 config
scene08_capture c1c s1c s1c 0 2600 no 1536x1080 config
scene08_capture c1d_pov s1d pov 0 1800 keys 1536x1080 config
scene08_capture c1d_tp s1d s1d_tp 0 4500 no 1536x1080 config
