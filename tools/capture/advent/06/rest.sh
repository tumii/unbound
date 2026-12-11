#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 06 points 2-4: three scene_replay scenes on the katabatic_t2
# team-1 base and three captures under generated/advent/06/.
# - Scene 3, s3 (ctf): a core heavy jumps off the south roof's inner edge, jets forward and up for
#   960 ms, then holds jet alone and hovers over the flag stand until its energy is empty.
# - Scene 4, s4 (tdm): on the north roof, a core medium on the roof and a deep medium just past the
#   roof's vertical +x edge jet straight up together for 2000 ms from 600 (ground effect).
# - Scene 5, s5 (tdm): on the south roof, two mediums disc-jump side by side 10 m apart; at the apex
#   (2150) the core medium double-taps jet into a dash, the deep medium jets for the same energy.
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
    --effect-color 35B6A4 --spawn-xy -177553,-478000 --until 7960 \
    --do look:90,0@0 --do jump@0 --do jet:960@0 --do move:f:960@0 --do thrust_z:u:960@0 \
    --do jet:7000@960

scene06_run s4 --mode tdm --ego-team 1 --suit medium --slot 3 --name "core medium" \
    --body-color 55CDEB --effect-color 35B6A4 --spawn-xy -172072,-439369 --until 3200 \
    --agent "suit=medium,team=2,x=-163353,y=-439369,yaw=0,slot=3,name=deep medium,body=F0783C,effect=F2C14E" \
    --do look:0,0@0 --do jet:2000@600 --do thrust_z:u:2000@600 \
    --do 1:jump@0 --do 1:move:f:300@0 --do 1:jet:2000@600 --do 1:thrust_z:u:2000@600

scene06_run s5 --mode tdm --ego-team 1 --suit medium --slot 3 --name "core medium" \
    --body-color 55CDEB --effect-color 35B6A4 --spawn-xy -191000,-492377 --until 9150 \
    --agent "suit=medium,team=2,x=-191000,y=-482377,yaw=0,slot=3,name=deep medium,body=F0783C,effect=F2C14E" \
    --do look:0,0@0 --do jump@0 --do look:0,-89@380 --do aim_point:-191000,-492377,113036@380 \
    --do fire@400 --do look:0,0@440 \
    --do move:f:4000@2150 --do jet:60@2150 --do jet:60@2300 --do dash@2300 \
    --do 1:look:0,0@0 --do 1:jump@0 --do 1:look:0,-89@380 \
    --do 1:aim_point:-191000,-482377,113036@380 --do 1:fire@400 --do 1:look:0,0@440 \
    --do 1:move:f:4000@2150 --do 1:jet:1520@2150

scene06_expect_trace s3 'agent 0 1 -177553 -470874 116963 0 10985 3133 3500 500 3030 4 mortar 5 grenade 0 0 0 0 0 0 0'
scene06_expect_trace s3 'agent 0 1 -177553 -463483 119066 0 146 42 3500 500 1395 4 mortar 5 grenade 0 0 0 0 0 0 0'
scene06_expect_trace s3 'agent 0 1 -177553 -463457 119066 0 0 0 3500 500 0 4 mortar 5 grenade 0 0 0 0 0 0 0'
scene06_expect s3 'final agent="core heavy" alive=1 armor=3500'

scene06_expect_trace s4 'agent 0 1 -172072 -439369 126946 0 0 10319 1500 500 7 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0'
scene06_expect_trace s4 'agent 1 2 -153957 -439369 117914 3640 0 5020 1500 500 7 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0'
scene06_expect s4 'final agent="core medium" alive=1 armor=1500'
scene06_expect s4 'final agent="deep medium" alive=1 armor=1500'

scene06_expect_trace s5 'agent 0 1 -148230 -491497 94487 17753 -348 457 1188 0 988 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0'
scene06_expect_trace s5 'agent 1 2 -157219 -481518 97002 18647 207 1223 1191 0 1215 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0'
scene06_expect s5 'hits source="core medium" target="core medium" count=2 damage=812'
scene06_expect s5 'hits source="deep medium" target="deep medium" count=2 damage=809'
scene06_expect s5 'final agent="core medium" alive=1 armor=1188'
scene06_expect s5 'final agent="deep medium" alive=1 armor=1191'

scene06_capture s3_hover s3 s3_orbit 0 5000 keys 1536x1080 config
scene06_capture s4_ground s4 s4_static 0 2600 keys 1536x1080 config
# ISSUE 26-12-11-05 Video 06 dash segment: the note claims more than the shot shows
scene06_capture s5_dash s5 s5_look 0 5110 keys 1536x1080 config
