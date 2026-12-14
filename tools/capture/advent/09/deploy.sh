#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 09 point 3 (or take a deployable): two scene_replay scenes in
# ctf on dangerous_crossing_t2 and three captures under generated/advent/09/.
# The DEEP heavy "HoF" is the ego, spawned in the v+ corridor of DEEP's flag stand at local (0, 12).
# It taps the arm key at 300 and places its deployable in the doorway (down at 860), then backs off.
# - s3a: a marker. The HoF backs off, strafes right into the side bay behind a corner block and turns
#   to yaw 161 at 3300; the CORE medium "Clear" walks down the hill from 3500 and stays marked
#   through the wall.
# - s3b: a protector. The HoF backs off to the flag; the Clear on the hill fires four
#   grenade-launcher shells at the flag (3500, 4200, 4900, 5600) and the protector shoots each down
#   9 m outside the doorway.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "deploy: scene <name>: expected '<line>'".
#
# The captures: c3a_pov (track s3a_pov, first person), c3b_pov (track s3b_pov, a fixed eye just
# ahead of the HoF, clear of the flag) with the keys HUD and c3b_tp
# (track s3b_tp) without a HUD, all 1536x1080 under the default bindings. With DEPLOY_CHECKS_ONLY=1
# the script stops after the checks and captures nothing. SCENES.md lists the scenes, checks,
# captures and their measured lengths. Each capture opens a hidden window and needs a display.
# Everything is written under generated/advent/09/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/09/scene_lib.sh
scene09_setup deploy

scene09_run s3a --mode ctf \
    --suit heavy --ego-team 2 --arm-item marker --spawn-xy 118783,223192,110772 --until 8500 \
    --do look:150,-30@0 --do throw_hold:150@300 --do look:150,0@900 \
    --do move:b:1500@1000 --do move:r:800@2500 --do look:161,0@3300 \
    --agent "suit=medium,team=1,x=91070,y=239192,yaw=-30,weapons=sword;pistol;disc_launcher_s;grenade_launcher_m,slot=3,name=Clear" \
    --do 1:look:-30,0@0 --do 1:move:f:3000@3500

scene09_run s3b --mode ctf \
    --suit heavy --ego-team 2 --arm-item protector --spawn-xy 118783,223192,110772 --until 8000 \
    --do look:150,-30@0 --do throw_hold:150@300 --do look:150,0@900 --do move:b:1500@1000 \
    --agent "suit=medium,team=1,x=94534,y=237192,yaw=-30,weapons=sword;pistol;disc_launcher_s;grenade_launcher_m,slot=3,name=Clear" \
    --do 1:look:-30,0@0 --do 1:aim_point:129175,217192,112000@3000 \
    --do 1:fire@3500 --do 1:fire@4200 --do 1:fire@4900 --do 1:fire@5600

scene09_expect_trace s3a "deployable 1 0 marker 117051 224192 110872 100 0"
scene09_expect_trace s3a "agent 0 2 133418 222627 110772 0 0 0 3500 500 4000 4 mortar 1 marker 0 0 0 0 0 0 0"
scene09_expect_trace s3a "agent 1 1 108889 228821 99926 37 -31 -41 1500 500 2000 3 grenade_launcher_m 4 grenade 0 0 0 0 0 0 0"
scene09_expect_trace s3b "deployable 1 0 protector 117051 224192 111272 1500 0"
scene09_expect_trace s3b "event explosion 1 4294967296 launcher_grenade 109228 228585 113796"
scene09_expect_trace s3b "event explosion 1 4294967297 launcher_grenade 109228 228585 113796"
scene09_expect_trace s3b "event explosion 1 4294967298 launcher_grenade 109228 228585 113796"
scene09_expect_trace s3b "event explosion 1 4294967299 launcher_grenade 109228 228585 113796"
scene09_expect_trace s3b "agent 0 2 129789 216785 110772 0 0 0 3500 500 4000 4 mortar 0 protector 0 0 0 0 0 0 0"
echo "deploy: all nine checks pass"

if [[ "${DEPLOY_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene09_capture c3a_pov s3a s3a_pov 0 6000 keys 1536x1080 config
scene09_capture c3b_pov s3b s3b_pov 2500 6300 keys 1536x1080 config
scene09_capture c3b_tp s3b s3b_tp 2500 6300 no 1536x1080 config
