#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the two bottom clips of advent video 08's design note (tutorial legs B and D, each opening
# on a close-up of the throw): two scene_replay scenes in ctf on ubd_tutorial and two captures under generated/advent/08/.
# - sn_b: a light on pillar A throws an impulse grenade under its feet and jets west for 3.3 s; the burst
#   lifts it high above B and it is caught by B's ring and rests on pillar B.
# - sn_d: a light on pillar C's east edge throws a rubber grenade onto pad 1, drops onto it, bounces and lands on
#   pillar D.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "notes: scene <name>: expected '<line>'".
#
# The captures: cn_b and cn_d, both 1920x1080 with no HUD under the default bindings. With
# NOTES_CHECKS_ONLY=1 the script stops after the checks and captures nothing.
# SCENES.md lists the scenes, checks, captures and their measured lengths. Each capture opens a hidden
# window and needs a display. Everything is written under generated/advent/08/ of the checkout this
# runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/08/scene_lib.sh
scene08_setup notes
scene08_map=ubd_tutorial

scene08_run sn_b --mode ctf --suit light --arm-item grenade --grenade impact:impulse \
    --spawn-xy 158000,70000 --until 12000 \
    --do look:176,-89@0 --do throw_hold:150@0 --do jump@350 --do jet:3300@350 \
    --do thrust_z:u:3300@350 --do move:f:6000@700 --do look:176,0@700

scene08_run sn_d --mode ctf --suit light --arm-item grenade --grenade impact:rubber \
    --spawn-xy 48000,-70000 --until 11000 \
    --do look:0,-41.0@0 --do throw_hold:150@0 --do look:0,0@700 --do jump@700 \
    --do move:f:5000@700 --do jet:400@700 --do jet:1200@3500 --do thrust_z:u:1200@3500

scene08_expect_trace sn_b "event explosion 0 0 grenade 157734 70157 36070"
scene08_expect_trace sn_b "agent 0 1 42162 67331 36000 0 0 0 339 500 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0"
scene08_expect_trace sn_d "event explosion 0 0 grenade 81604 -69218 2220"
scene08_expect_trace sn_d "agent 0 1 160915 -70000 36000 0 0 13 500 500 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0"
echo "notes: all checks pass"

if [[ "${NOTES_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene08_capture cn_b sn_b sn_b 0 10200 no 1920x1080 config
scene08_capture cn_d sn_d sn_d 0 10200 no 1920x1080 config
