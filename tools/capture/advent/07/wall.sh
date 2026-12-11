#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 07 point 4 (wall skiing): three scene_replay scenes on
# ubdev_ski_school and three captures under generated/advent/07/. Every scene is a core medium on team 1 in tdm.
# - s4_fast: from the valley head it skis down toward +x, jets up into the floating wall's run-in at a
#   shallow angle, locks at 9840 at 37.5 m/s and rides level; at 12840 it jumps off and jets away.
# - s4_steer: the same approach with attach held and no jump; RIGHT from 10840 climbs the face, LEFT
#   from 12040 brings it back down, locked throughout.
# - s4_slow: a slow rider at 40 % energy lifts onto the face and locks at 2910 at 8.3 m/s; the lock's
#   jets drain its energy while it holds level, empty at 10680, then it slides down the face and leaves
#   it at 14330.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed agent
# lines. A moved scene stops the script with "wall: scene <name>: expected '<line>'".
#
# The captures: s4_fast, s4_steer and s4_slow, each through its own track, all 1536x1080 with the keys
# HUD under the default bindings. With WALL_CHECKS_ONLY=1 the script stops after the checks and
# captures nothing. SCENES.md lists the scenes, checks, captures and their measured lengths. Each
# capture opens a hidden window and needs a display. Everything is written under generated/advent/07/
# of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/07/scene_lib.sh
scene07_setup wall

core=(--mode tdm --ego-team 1 --suit medium --name "core medium" --body-color 55CDEB
    --effect-color 35B6A4)

scene07_run s4_fast "${core[@]}" --spawn-xy -232000,-100000 --until 14500 \
    --do look:0,0@0 --do ski:22000@0 --do move:f:22000@0 --do jet:500@3610 --do look:-20,0@7220 \
    --do jump@8000 --do jet:1500@8000 --do thrust_z:u:1500@8000 --do look:0,0@9840 \
    --do attach:12840@0 --do jump@12840 --do look:40,0@12840 --do jet:1500@12840 \
    --do thrust_z:u:1500@12840

scene07_run s4_steer "${core[@]}" --spawn-xy -232000,-100000 --until 13400 \
    --do look:0,0@0 --do ski:22000@0 --do move:f:22000@0 --do jet:500@3610 --do look:-20,0@7220 \
    --do jump@8000 --do jet:1500@8000 --do thrust_z:u:1500@8000 --do look:0,0@9840 \
    --do attach:22000@0 --do move:r:300@10840 --do move:l:300@12040

scene07_run s4_slow "${core[@]}" --spawn-xy -40000,-112000 --energy 40 --until 15400 \
    --do look:-30,0@0 --do move:f:830@0 --do jump@830 --do jet:1200@830 --do thrust_z:u:1200@830 \
    --do ski:22000@830 --do attach:22000@830 --do move:f:20000@2030 --do look:0,0@2910

scene07_expect_trace s4_fast "agent 0 1 -18277 -123689 7434 35478 -12154 -706 1500 500 738 3 disc_launcher_m 4 grenade 1 1 0 0 1000 0 -20"
scene07_expect_trace s4_fast "agent 0 1 138282 -110837 6481 40975 12814 -790 1500 500 500 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0"
scene07_expect_trace s4_steer "agent 0 1 56331 -123905 10494 31981 26 139 1500 500 1847 3 disc_launcher_m 4 grenade 1 1 1 0 1000 0 4"
scene07_expect_trace s4_slow "agent 0 1 -19432 -123564 14089 7217 -4049 961 1500 500 797 3 disc_launcher_m 4 grenade 1 1 1 0 991 0 132"
scene07_expect_trace s4_slow "agent 0 1 31499 -123905 14378 6157 27 10 1500 500 0 3 disc_launcher_m 4 grenade 1 1 1 0 1000 0 2"
scene07_expect_trace s4_slow "agent 0 1 53300 -123905 3238 5793 27 -5450 1500 500 0 3 disc_launcher_m 4 grenade 1 1 0 0 1000 0 2"
echo "wall: all six checks pass"

if [[ "${WALL_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene07_capture s4_fast s4_fast s4_fast 7990 14240 keys 1536x1080 config
scene07_capture s4_steer s4_steer s4_steer 10700 13300 keys 1536x1080 config
scene07_capture s4_slow s4_slow s4_slow 2000 15300 keys 1536x1080 config
