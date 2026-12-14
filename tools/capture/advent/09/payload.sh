#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 09 point 2 (choose your payload): four scene_replay scenes in
# ctf on dangerous_crossing_t2 and eight captures under generated/advent/09/.
# - s2a, s2b, s2c: a CORE light capper without shield jets in from the hill at 1000 through DEEP's
#   v+ doorway and skis toward the flag; the DEEP heavy "HoF" (ego) stands in the stand's centre
#   and taps the arm key at 2880, and the impact grenade bursts behind the capper at 3750. Only the
#   payload (and the capper's armour) differs: explosive at 20 % kills it in the corridor, impulse
#   at 40 % shoves it past the flag and out of the far doorway, shock at 40 % overcharges it so it
#   skis through the flag without grabbing it.
# - s2d: the CORE medium "Clear" (ego) on the hill throws a rubber impact grenade onto the slope at
#   300, jumps and jets straight up at 1300, falls onto the patch at 5160 and bounces through the
#   doorway into the corridor.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "payload: scene <name>: expected '<line>'".
#
# The captures: c2a_pov, c2b_pov, c2c_pov (track pov, keys HUD), c2a_in, c2b_in, c2c_in (track
# s2_in, no HUD), c2d_pov (track s2d_pov, keys HUD) and c2d_tp (track s2d_tp, no HUD), all 1536x1080
# under the default bindings. With PAYLOAD_CHECKS_ONLY=1 the script stops after the checks and
# captures nothing. SCENES.md lists the scenes, checks, captures and their measured lengths.
# Each capture opens a hidden window and needs a display. Everything is written under
# generated/advent/09/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/09/scene_lib.sh
scene09_setup payload

capper_scene() {
    scene09_run "$1" --mode ctf --suit heavy --ego-team 2 --grenade "impact:$2" \
        --spawn-xy 130273,213094,110772 --until 7000 \
        --do look:137.0,-6@0 --do throw_hold:150@2880 \
        --agent suit=light,team=1,x=91070,y=239192,yaw=-30,armor="$3",shield=0,name=capper \
        --do 1:look:-30,0@0 --do 1:jump@1000 --do 1:jet:700@1000 --do 1:thrust_z:u:350@1000 \
        --do 1:move:f:3000@1000 --do 1:ski:4000@1700
}

capper_scene s2a explosive 20
capper_scene s2b impulse 40
capper_scene s2c shock 40
scene09_run s2d --mode ctf --suit medium --ego-team 1 --grenade impact:rubber \
    --weapons sword,pistol,disc_launcher_s,grenade_launcher_m --slot 3 \
    --spawn-xy 95534,238924 --until 7500 \
    --do look:-58,-34@0 --do throw_hold:150@300 --do look:-30,0@1100 \
    --do jump@1300 --do jet:1100@1300 --do thrust_z:u:1100@1300

scene09_expect_trace s2a "event fire 0 0 grenade"
scene09_expect_trace s2a "event explosion 0 0 grenade 120444 222149 110842"
scene09_expect_trace s2a "event damage 0 1 100 explosion"
scene09_expect_trace s2a "event death 0 1"
scene09_expect_trace s2b "event damage 0 1 61 explosion"
scene09_expect_trace s2b "event damage 1 1 15 environment"
scene09_expect_trace s2b "agent 1 1 173303 192238 95360 14512 -13370 295 124 0 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0"
scene09_expect_trace s2c "event damage 0 1 140 explosion"
scene09_expect_trace s2c "event damage 1 1 21 environment"
scene09_expect_trace s2c "agent 1 1 163848 197574 94645 7965 -10008 795 39 0 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0"
scene09_expect_trace s2d "event explosion 0 0 grenade 98798 233598 111947"
scene09_expect_trace s2d "agent 0 1 121488 218940 110772 0 0 19 1500 500 2000 3 grenade_launcher_m 3 grenade 0 0 0 0 0 0 0"
echo "payload: all twelve checks pass"

if [[ "${PAYLOAD_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene09_capture c2a_pov s2a pov 2300 4300 keys 1536x1080 config
scene09_capture c2a_in s2a s2_in 2800 4500 no 1536x1080 config
scene09_capture c2b_pov s2b pov 2300 4300 keys 1536x1080 config
scene09_capture c2b_in s2b s2_in 2800 4500 no 1536x1080 config
scene09_capture c2c_pov s2c pov 2300 4300 keys 1536x1080 config
scene09_capture c2c_in s2c s2_in 2800 4500 no 1536x1080 config
scene09_capture c2d_pov s2d s2d_pov 0 7000 keys 1536x1080 config
scene09_capture c2d_tp s2d s2d_tp 0 7000 no 1536x1080 config
