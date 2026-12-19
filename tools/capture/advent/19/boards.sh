#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the scoreboard footage of advent video 19: two scene_replay scenes with staged scoreboard
# rows, their checks, two captures with the Tab scoreboard held open and one still each, all under
# generated/advent/19/.
# - b_ftdm: ftdm 5v5 on ubd_drop, two lines facing across the crest ring, team scores 18 : 16 and
#   4:00 left; every row staged with kills, deaths, damage dealt, damage taken and top speed.
# - b_rabbit: rabbit on ubd_rabbit_hole, the MERC carrier (agent 0) on the hill chased by two;
#   every row staged with a banked score.
#
# All scenes and checks run before the first capture: each trace must hold the listed score lines
# and every b_rabbit agent must start above z 8 m. A failed check stops the script with
# "boards: scene <name>: ...". With BOARDS_CHECKS_ONLY=1 the script stops after the checks.
#
# Writes b_ftdm.mp4, b_rabbit.mp4 (1536x1080, HUD set video), stills/b_ftdm_1500.png and
# stills/b_rabbit_1000.png, plus each scene's replay, digest and trace. Each capture opens a hidden
# window and needs a display. README.md lists the scenes, checks, captures and measured lengths.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/19/scene_lib.sh
scene19_setup boards

ftdm_do=()
for i in 0 1 2 3 4; do
    j=$((i + 5))
    ftdm_do+=(--do "$i:aim_lead:$j@0" --do "$i:fire_hold:4000@0")
    ftdm_do+=(--do "$j:aim_lead:$i@0" --do "$j:fire_hold:4000@0")
done
for i in 0 1 2 3 4 5 6 7 8 9; do
    if ((i % 2 == 0)); then
        ftdm_do+=(--do "$i:move:l:1500@0" --do "$i:move:r:1500@1500")
    else
        ftdm_do+=(--do "$i:move:r:1500@0" --do "$i:move:l:1500@1500")
    fi
done

scene19_run b_ftdm --map ubd_drop --mode ftdm --until 4000 \
    --spawn-xy 135000,-22000 --suit light --ego-team 1 --name Ash \
    --agent "suit=medium,team=1,x=142000,y=-22000,name=Brick" \
    --agent "suit=heavy,team=1,x=150000,y=-22000,name=Cinder" \
    --agent "suit=medium,team=1,x=158000,y=-22000,name=Dune" \
    --agent "suit=light,team=1,x=165000,y=-22000,name=Ember" \
    --agent "suit=light,team=2,x=135000,y=22000,name=Fjord" \
    --agent "suit=medium,team=2,x=142000,y=22000,name=Gale" \
    --agent "suit=heavy,team=2,x=150000,y=22000,name=Haze" \
    --agent "suit=medium,team=2,x=158000,y=22000,name=Isle" \
    --agent "suit=light,team=2,x=165000,y=22000,name=Jade" \
    --team-score 1=18 --team-score 2=16 --clock-left 240 \
    --stats 0=10:5:31200:14800:61300 --stats 1=8:6:26400:19900:44700 \
    --stats 2=7:7:24800:31200:33900 --stats 3=5:7:17300:22600:41200 \
    --stats 4=3:7:11900:15700:57800 --stats 5=9:6:28700:17900:63600 \
    --stats 6=8:6:25100:18800:46100 --stats 7=6:7:21900:30500:31800 \
    --stats 8=5:7:16200:23400:42900 --stats 9=4:7:13800:16100:55400 \
    "${ftdm_do[@]}"

scene19_run b_rabbit --map ubd_rabbit_hole --mode rabbit --until 4000 --clock-left 300 --viewer 0 \
    --spawn-xy -30000,8000 --suit light --ego-team 0 --name Rabbit \
    --agent "suit=medium,team=0,x=-44000,y=16000,name=Fox" \
    --agent "suit=light,team=0,x=-42000,y=12000,name=Hound" \
    --merc-flag 0 \
    --stats 0=7:2:11200:3900:67400:164 --stats 1=5:4:8400:9100:48200:92 \
    --stats 2=3:5:6100:6800:59100:57 \
    --do 0:look:0,0@0 --do 0:move:f:4000@0 --do 0:jet:600@800 --do 0:jet:600@2400 \
    --do 1:aim_lead:0@0 --do 1:fire_hold:4000@0 --do 1:move:f:4000@0 \
    --do 2:aim_lead:0@0 --do 2:fire_hold:4000@0 --do 2:move:f:4000@0

for line in "score 0 1312" "score 1 1064" "score 2 948" "score 3 673" "score 4 419" \
    "score 5 1187" "score 6 1051" "score 7 819" "score 8 662" "score 9 538"; do
    scene19_expect_trace b_ftdm "$line"
done
for line in "score 0 164" "score 1 92" "score 2 57"; do
    scene19_expect_trace b_rabbit "$line"
done
for i in 0 1 2; do
    scene19_expect_start_z b_rabbit "$i" 8000
done

if [[ "${BOARDS_CHECKS_ONLY:-}" == 1 ]]; then
    exit 0
fi

scene19_capture b_ftdm b_ftdm b_ftdm 500 3500 video
scene19_capture b_rabbit b_rabbit b_rabbit 200 2700 video
scene19_still b_ftdm 1500
scene19_still b_rabbit 1000
