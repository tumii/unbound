#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 10 point 1 (the four weapon categories): four scene_replay scenes
# in ctf on ubd_stalactite_s and four captures under generated/advent/10/. In each the DEEP heavy
# "Bastion" (shotgun, impaler S, disc launcher M, mortar) on DEEP's bastion kills CORE attackers.
# - s1a (large): the mortar, fired east down the gangway at 760, bursts at 3700 beside two lights
#   coming up the ramp and kills both.
# - s1b (medium): the disc launcher M hits a medium on the serpentine's top strip at 5310; the push
#   throws it off the strip, and at 9000 it falls 57 m under the terrace.
# - s1c (small): a light at 60 % armour jumps, jets and thumps itself up the cliff; two impaler S
#   rounds hit it at 5850 and 6070 and kill it in mid-air in front of the terrace edge.
# - s1d (side arm): a capper at 40 % armour and no shield comes in fast from behind; the Bastion
#   turns and draws the shotgun at 1400 and kills it with one blast at 4 m at 1710.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "cats: scene <name>: expected '<line>'".
#
# The captures: c1a, c1b, c1c, c1d through tracks s1a ... s1d, all 1536x1080 under the default
# bindings with the keys HUD; c1d is slowed to 10 % over the draw. With CATS_CHECKS_ONLY=1 the
# script stops after the checks and captures nothing. SCENES.md lists the scenes, checks, captures
# and their measured lengths. Each capture opens a hidden window and needs a display. Everything is
# written under generated/advent/10/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/10/scene_lib.sh
scene10_setup cats

heavy=(--suit heavy --name Bastion --ego-team 2 --weapons buckler,shotgun,impaler_s,disc_launcher_m,mortar)

scene10_run s1a --mode ctf "${heavy[@]}" --slot 4 --spawn-xy 33000,278000 --until 4500 \
    --do look:3.75,11.25@0 --do fire@750 \
    --agent suit=light,team=1,x=245280,y=273280,yaw=157.5,name=Runner1 \
    --do 1:look:157.5,0@0 --do 1:move:f:20000@0 --do 1:look:180,0@3850 \
    --agent suit=light,team=1,x=248975,y=271750,yaw=157.5,name=Runner2 \
    --do 2:look:157.5,0@0 --do 2:move:f:20000@0 --do 2:look:180,0@4440

scene10_run s1b --mode ctf "${heavy[@]}" --slot 3 --spawn-xy -55000,251000 --until 9000 \
    --do aim_lead:1@0 --do fire@5250 \
    --agent suit=medium,team=1,x=-95000,y=245000,yaw=0,name=Climber \
    --do 1:look:0,0@0 --do 1:move:f:20000@0

scene10_run s1c --mode ctf "${heavy[@]}" --slot 2 --spawn-xy 25000,252000 --until 7000 \
    --do aim_lead:1@0 --do fire@5500 --do fire@5800 \
    --agent "suit=light,team=1,x=199999,y=156107,yaw=152,weapons=speed_lance;thumper;impaler_s,slot=1,armor=60,name=Jumper" \
    --do 1:look:152,0@0 --do 1:move:f:15000@0 --do 1:jump@500 --do 1:jet:4500@500 \
    --do 1:thrust_z:u:800@500 --do 1:look:152,-89@780 --do 1:fire@800 --do 1:look:152,0@820 \
    --do 1:look:175,0@5000

scene10_run s1d --mode ctf "${heavy[@]}" --slot 3 --spawn-xy 3000,257000 --until 2500 \
    --do look:-90,0@0 --do aim_at:1@1400 --do switch:1@1400 --do fire@1700 \
    --agent "suit=light,team=1,x=-3000,y=283000,z=192000,yaw=-86.0,weapons=speed_lance;pistol;disc_launcher_s,slot=2,armor=40,shield=0,name=Capper" \
    --do 1:look:-86.0,0@0 --do 1:move:f:6000@0 --do 1:dash@40 --do 1:jet:1500@0

scene10_expect_trace s1a "event fire 0 0 mortar"
scene10_expect_trace s1a "event explosion 0 0 mortar 218461 283591 184191"
scene10_expect_trace s1a "event death 0 1"
scene10_expect_trace s1a "event death 0 2"
scene10_expect_trace s1b "event fire 0 0 disc"
scene10_expect_trace s1b "event explosion 0 0 disc -54008 245567 182806"
scene10_expect_trace s1b "event damage 0 1 623 explosion"
scene10_expect_trace s1b "agent 1 1 -40293 211738 129601 3412 -8533 -31062 1346 0 2000 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s1c "event fire 0 0 bolt"
scene10_expect_trace s1c "event fire 0 1 bolt"
scene10_expect_trace s1c "event damage 0 1 401 projectile"
scene10_expect_trace s1c "event damage 0 1 211 projectile"
scene10_expect_trace s1c "event death 0 1"
scene10_expect_trace s1d "event fire 0 0 bullet_light"
scene10_expect_trace s1d "event death 0 1"
scene10_expect_trace s1d "agent 0 2 3000 257000 186670 0 0 0 3500 500 4000 1 shotgun 5 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s1d "agent 1 1 -1034 256859 186670 702 -8605 6 200 0 225 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0"
echo "cats: all seventeen checks pass"

if [[ "${CATS_CHECKS_ONLY:-}" == 1 ]]; then
    exit 0
fi

scene10_capture c1a s1a s1a 0 4400 keys 1536x1080 config
scene10_capture c1b s1b s1b 3800 7600 keys 1536x1080 config
scene10_capture c1c s1c s1c 3500 6050 keys 1536x1080 config
scene10_capture c1d s1d s1d 0 2400 keys 1536x1080 config
