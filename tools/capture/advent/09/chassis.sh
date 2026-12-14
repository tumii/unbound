#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 09 point 1 (choose your chassis): five scene_replay scenes in
# ctf on dangerous_crossing_t2 and five captures under generated/advent/09/.
# - s1a, s1b, s1c: the CORE medium "Clear" (sword, pistol, disc launcher, grenade launcher in hand)
#   on the ground off the v+ face of DEEP's flag stand taps the arm key at 300 and throws an
#   explosive grenade through the doorway; the DEEP heavy "HoF" stands in the corridor behind it.
#   Only the chassis differs: impact bursts on the corridor wall at 1580, bouncy ricochets through
#   the stand and bursts at 2230 in the opposite corridor, sticky stays on the wall and bursts at 3580.
# - s1d, s1e: the HoF is the ego. It taps the arm key at 300 and places a hovering mine (s1d) or a
#   ground mine (s1e) in the doorway, then steps 3 m to its left at 1000 and backs out 2 s from
#   1400, passing the flag 3 m to its side; the Clear jumps
#   and jets in from the hill at 3500 and sets the armed mine off (5390, 5400).
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "chassis: scene <name>: expected '<line>'".
#
# The captures: c1a, c1c (track s1_tp), c1b (track s1b) and c1d, c1e (track pov), all 1536x1080 under the
# default bindings with the keys HUD. With CHASSIS_CHECKS_ONLY=1 the script stops after the checks
# and captures nothing. SCENES.md lists the scenes, checks, captures and their measured lengths.
# Each capture opens a hidden window and needs a display. Everything is written under
# generated/advent/09/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/09/scene_lib.sh
scene09_setup chassis

clear=(--suit medium --name Clear --ego-team 1 --weapons sword,pistol,disc_launcher_s,grenade_launcher_m --slot 3)

throw_scene() {
    scene09_run "$1" --mode ctf "${clear[@]}" --grenade "$2" --spawn-xy 97060,219476 --until "$3" \
        --do look:11.2,26.0@0 --do throw_hold:150@300 \
        --agent suit=heavy,team=2,x=123979,y=220192,z=110772,yaw=-30,name=HoF
}

mine_scene() {
    scene09_run "$1" --mode ctf --suit heavy --ego-team 2 --grenade "$2" --spawn-xy "$3" --until 7500 \
        --do look:150,"$4"@0 --do throw_hold:150@300 --do look:150,0@900 --do move:l:400@1000 \
        --do move:b:2000@1400 \
        --agent suit=medium,team=1,x=97998,y=235192,yaw=-30,name=Clear \
        --do 1:look:-30,0@0 --do 1:jump@3500 --do 1:jet:900@3500 --do 1:thrust_z:u:450@3500 \
        --do 1:move:f:3000@3500
}

throw_scene s1a impact:explosive 4000
throw_scene s1b bouncy:explosive 4000
throw_scene s1c sticky:explosive 5000
mine_scene s1d mine:explosive 122247,221192,110772 -15
mine_scene s1e ground_mine:explosive 120515,222192,110772 -30

scene09_expect_trace s1a "event fire 0 0 grenade"
scene09_expect_trace s1a "event explosion 0 0 grenade 123384 225074 113290"
scene09_expect_trace s1a "event damage 0 1 47 explosion"
scene09_expect_trace s1b "event explosion 0 0 grenade 134350 209666 117952"
scene09_expect_trace s1c "event explosion 0 0 grenade 123384 225074 113290"
scene09_expect_trace s1c "event damage 0 1 47 explosion"
scene09_expect_trace s1d "deployable 1 0 mine 119359 223051 111971 1 1"
scene09_expect_trace s1d "event explosion 0 9223372041149743104 mine 119359 223051 111971"
scene09_expect_trace s1d "event damage 0 1 300 explosion"
scene09_expect_trace s1d "agent 0 2 135308 210084 110772 0 0 0 3500 500 4000 4 mortar 4 grenade 0 0 0 0 0 0 0"
scene09_expect_trace s1e "deployable 1 0 mine 118783 223192 110822 1 1"
scene09_expect_trace s1e "event explosion 0 9223372041149743104 mine 118783 223192 110822"
scene09_expect_trace s1e "event damage 0 1 300 explosion"
scene09_expect_trace s1e "agent 0 2 133566 211083 110772 0 0 0 3500 500 4000 4 mortar 4 grenade 0 0 0 0 0 0 0"
echo "chassis: all fourteen checks pass"

if [[ "${CHASSIS_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene09_capture c1a s1a s1_tp 0 2300 keys 1536x1080 config
scene09_capture c1b s1b s1b 0 2900 keys 1536x1080 config
scene09_capture c1c s1c s1_tp 0 4300 keys 1536x1080 config
scene09_capture c1d s1d pov 0 6100 keys 1536x1080 config
scene09_capture c1e s1e pov 0 6100 keys 1536x1080 config
