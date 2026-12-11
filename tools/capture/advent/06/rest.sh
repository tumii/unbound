#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 06 points 2-4: three scene_replay scenes on the katabatic_t2
# team-1 base and three captures under generated/advent/06/.
# - Scene 3, s3 (ctf): a core heavy runs toward the south roof's inner edge, jumps at 1270 just
#   before it, and at the apex (1730) lets go of forward and holds jet alone: it brakes to a stop over
#   the flag stand and hovers there until its energy is empty.
# - Scene 4, s4 (tdm): on the north roof, a core medium over the roof and a deep medium running past
#   the roof's vertical +x edge jump together at 0 and jet straight up together for 2000 ms from 560,
#   100 ms after their shared apex (ground effect).
# - Scene 5, s5 (tdm): on the south roof, two mediums disc-jump side by side 10 m apart and aim level
#   ahead from 440; at the apex (2150) the core medium double-taps jet into a dash, the deep medium
#   jets from its first tap until the dash's overcharge ends (4170).
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed agent
# lines and its digest the listed hit and final-armour lines. A moved scene stops the script with
# "rest: scene <name>: expected '<line>'".
#
# The captures: s3_hover (s3, s3_orbit track), s4_ground (s4, s4_static track) and s5_dash (s5,
# s5_look track), all 1536x1080 with the keys HUD under the default bindings. SCENES.md lists the
# scenes, checks, captures and their measured lengths. Each capture opens a hidden window and needs
# a display. Everything is written under generated/advent/06/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/06/scene_lib.sh
scene06_setup rest

scene06_run s3 --mode ctf --ego-team 1 --suit heavy --name "core heavy" --body-color 55CDEB \
    --effect-color 35B6A4 --spawn-xy -177553,-486000 --until 6400 \
    --do look:90,0@0 --do move:f:1730@0 --do jump@1270 --do jet:8000@1730

scene06_run s4 --mode tdm --ego-team 1 --suit medium --slot 3 --name "core medium" \
    --body-color 55CDEB --effect-color 35B6A4 --spawn-xy -172072,-439369 --until 3260 \
    --agent "suit=medium,team=2,x=-163353,y=-439369,yaw=0,slot=3,name=deep medium,body=F0783C,effect=F2C14E" \
    --do look:0,0@0 --do jump@0 --do 1:jump@0 --do 1:move:f:300@0 \
    --do jet:2000@560 --do thrust_z:u:2000@560 --do 1:jet:2000@560 --do 1:thrust_z:u:2000@560

scene06_run s5 --mode tdm --ego-team 1 --suit medium --slot 3 --name "core medium" \
    --body-color 55CDEB --effect-color 35B6A4 --spawn-xy -191000,-492377 --until 9150 \
    --agent "suit=medium,team=2,x=-191000,y=-482377,yaw=0,slot=3,name=deep medium,body=F0783C,effect=F2C14E" \
    --do look:0,0@0 --do jump@0 --do look:0,-89@380 --do aim_point:-191000,-492377,113036@380 \
    --do fire@400 --do look:0,0@440 --do aim_point:9809000,-492377,130000@440 \
    --do move:f:4000@2150 --do jet:60@2150 --do jet:60@2300 --do dash@2300 \
    --do 1:look:0,0@0 --do 1:jump@0 --do 1:look:0,-89@380 \
    --do 1:aim_point:-191000,-482377,113036@380 --do 1:fire@400 --do 1:look:0,0@440 \
    --do 1:aim_point:9809000,-482377,130000@440 \
    --do 1:move:f:4000@2150 --do 1:jet:2020@2150

scene06_expect_trace s3 'agent 0 1 -177553 -462357 114174 0 48 12 3500 500 1676 4 mortar 5 grenade 0 0 0 0 0 0 0'
scene06_expect_trace s3 'agent 0 1 -177553 -462357 114174 0 0 0 3500 500 0 4 mortar 5 grenade 0 0 0 0 0 0 0'
scene06_expect s3 'final agent="core heavy" alive=1 armor=3500'

scene06_expect_trace s4 'agent 0 1 -172072 -439369 123158 0 0 7876 1500 500 7 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0'
scene06_expect_trace s4 'agent 1 2 -154101 -439369 118748 3640 0 5412 1500 500 7 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0'
scene06_expect s4 'final agent="core medium" alive=1 armor=1500'
scene06_expect s4 'final agent="deep medium" alive=1 armor=1500'

scene06_expect_trace s5 'agent 0 1 -148230 -491497 94487 17753 -348 457 1188 0 988 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0'
scene06_expect_trace s5 'agent 1 2 -136932 -478135 92351 23431 6171 -6414 1209 0 847 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0'
scene06_expect s5 'hits source="core medium" target="core medium" count=2 damage=812'
scene06_expect s5 'hits source="deep medium" target="deep medium" count=2 damage=791'
scene06_expect s5 'final agent="core medium" alive=1 armor=1188'
scene06_expect s5 'final agent="deep medium" alive=1 armor=1209'

scene06_capture s3_hover s3 s3_orbit 1170 6020 keys 1536x1080 config
scene06_capture s4_ground s4 s4_static 0 2600 keys 1536x1080 config
scene06_capture s5_dash s5 s5_look 0 5350 keys 1536x1080 config
