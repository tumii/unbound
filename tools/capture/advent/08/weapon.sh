#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 08 point 3 (the arm key selects a light weapon, with ballistic
# guidance): two scene_replay scenes in ctf on dangerous_crossing_t1 and three captures under
# generated/advent/08/.
# - s3a: six suits stand 4 m apart along the team-1 bridge deck, three CORE (team 1) and three DEEP
#   (team 2), each with a different small weapon on its arm, and fire over the right side of the deck.
#   The ego light taps the arm key at 300 and fires the arm's chaingun from 900.
# - s3b: the team-2 medium on the deck selects the arm's grenade launcher S, switches the laser on and
#   fires four shots: a low, a mid and a high shot land on their laser marks, then an aim beyond the
#   reach shows the X and the grenade bursts in the air short of the mark.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "weapon: scene <name>: expected '<line>'", a missing fire event
# with "weapon: scene s3a: no <body> fire by agent <i>", a damage event with
# "weapon: scene s3a: unexpected damage".
#
# The captures: c3a_pov, c3a and c3b_pov, all 1536x1080 under the default bindings, with the keys HUD
# or none. With WEAPON_CHECKS_ONLY=1 the script stops after the checks and captures nothing.
# SCENES.md lists the scenes, checks, captures and their measured lengths. Each capture opens a hidden
# window and needs a display. Everything is written under generated/advent/08/ of the checkout this
# runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/08/scene_lib.sh
scene08_setup weapon

scene08_run s3a --mode ctf --suit light --ego-team 1 \
    --weapons speed_lance,pistol,disc_launcher_s,none,none,chaingun_s --arm-item weapon --slot 1 \
    --spawn-xy -104642,-88532 --until 6000 \
    --do look:-35.36,3@0 --do throw_hold:150@300 --do switch:5@300 --do fire_hold:4000@900 \
    --agent suit=medium,team=2,x=-102328,y=-85270,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;disc_launcher_s,arm=weapon,slot=5,name=a1 \
    --do 1:look:-35.36,3@0 --do 1:fire@750 --do 1:fire@1450 --do 1:fire@2150 --do 1:fire@2850 --do 1:fire@3550 --do 1:fire@4250 \
    --agent suit=heavy,team=1,x=-100013,y=-82007,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;shuriken_launcher_s,arm=weapon,slot=5,name=a2 \
    --do 2:look:-35.36,3@0 --do 2:fire@900 --do 2:fire@1600 --do 2:fire@2300 --do 2:fire@3000 --do 2:fire@3700 --do 2:fire@4400 \
    --agent suit=light,team=2,x=-97699,y=-78745,yaw=-35.36,weapons=speed_lance\;pistol\;disc_launcher_s\;none\;none\;impaler_s,arm=weapon,slot=5,name=a3 \
    --do 3:look:-35.36,3@0 --do 3:fire_hold:4000@1050 \
    --agent suit=medium,team=1,x=-95384,y=-75482,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;imploder_s,arm=weapon,slot=5,name=a4 \
    --do 4:look:-35.36,3@0 --do 4:fire_hold:4000@1200 \
    --agent suit=heavy,team=2,x=-93070,y=-72220,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;grenade_launcher_s,arm=weapon,slot=5,name=a5 \
    --do 5:look:-35.36,3@0 --do 5:fire@1350 --do 5:fire@2050 --do 5:fire@2750 --do 5:fire@3450 --do 5:fire@4150

scene08_run s3b --mode ctf --suit medium --ego-team 2 \
    --weapons sword,pistol,disc_launcher_s,grenade_launcher_m,none,grenade_launcher_s --arm-item weapon \
    --spawn-xy -57180,-21663 --until 11000 \
    --do switch:5@0 --do throw_hold:150@0 --do laser:100@300 \
    --do look:-125.36,-3.57@500 --do fire@1700 --do look:-125.36,-2.14@2700 --do fire@3900 \
    --do look:-125.36,-1.79@4900 --do fire@6100 --do look:-125.36,1.40@7100 --do fire@8300

scene08_expect_trace s3a "agent 0 1 -104642 -88532 99963 0 0 0 500 500 1000 5 chaingun_s 3 weapon 0 0 0 0 0 0 0"
scene08_expect_trace s3b "event explosion 0 0 launcher_grenade -98239 -80091 100003"
scene08_expect_trace s3b "event explosion 0 1 launcher_grenade -108194 -93871 100003"
scene08_expect_trace s3b "event explosion 0 2 launcher_grenade -114744 -103059 100003"
scene08_expect_trace s3b "event explosion 0 3 launcher_grenade -131265 -125994 110044"

fire_bodies=(bullet_light disc disc bolt bolt launcher_grenade)
for i in "${!fire_bodies[@]}"; do
    if ! grep -qE "^event fire $i [0-9]+ ${fire_bodies[$i]}\$" "$scene08_out/s3a.trace"; then
        echo "weapon: scene s3a: no ${fire_bodies[$i]} fire by agent $i" >&2
        exit 1
    fi
done
if grep -q '^event damage ' "$scene08_out/s3a.trace"; then
    echo "weapon: scene s3a: unexpected damage" >&2
    exit 1
fi
echo "weapon: all five exact checks, six fire checks and the no-damage check pass"

if [[ "${WEAPON_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene08_capture c3a_pov s3a pov 0 2500 keys 1536x1080 config
scene08_capture c3a s3a s3a 500 4500 no 1536x1080 config
scene08_capture c3b_pov s3b s3b_pov 400 11000 keys 1536x1080 config
