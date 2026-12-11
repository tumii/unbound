#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 07 points 1-3 (omni ski, carving, boosting): nine scene_replay
# scenes on ubdev_ski_school, eight captures and two path overlays under generated/advent/07/. Every
# solo scene is a core medium on team 1 in tdm that spawns at the valley head (-220 m, 0), skis down
# toward +x and at 4450 turns its view 35 degrees left with a 400 ms forward kick.
# - v_omni: ski alone; the slope swings the path into a weave across the valley axis.
# - v_fwd, v_left, v_right: from 4850 the view snaps back along the axis and ski + forward, left or
#   right carves.
# - v_curve: ski + forward with the view set every 50 ms to v_omni's velocity yaw.
# - v_boost0, v_boost1, v_boost: v_curve plus a 500 ms jet at 4850, its looks iterated twice on its own
#   velocity; only v_boost is captured.
# - v_three: omni (core, y +40 m), curve carve (deep, y 0) and boost (merc, y -40 m) at once.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed agent
# lines. A moved scene stops the script with "valley: scene <name>: expected '<line>'". With
# VALLEY_CHECKS_ONLY=1 the script stops after the checks and captures nothing.
#
# The captures are 1536x1080 under the default bindings; s1_top and s3_top are path shots without HUD,
# overlaid with each rider's path in its faction colour (s1_top_path.mp4, s3_top_path.mp4). SCENES.md
# lists the scenes, checks, captures and their measured lengths. Each capture opens a hidden window and
# needs a display. Everything is written under generated/advent/07/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/07/scene_lib.sh
scene07_setup valley
bazel build //tools/path_project:path_project

core=(--mode tdm --ego-team 1 --suit medium --name "core medium" --body-color 55CDEB
    --effect-color 35B6A4)
kick=(--do look:0,0@0 --do ski:14000@0 --do look:35,0@4450 --do move:f:400@4450)
sp=(--spawn-xy -220000,0 --until 14000)

scene07_run v_omni "${core[@]}" "${sp[@]}" "${kick[@]}"
scene07_run v_fwd "${core[@]}" "${sp[@]}" "${kick[@]}" --do look:0,0@4850 --do move:f:9000@4850
scene07_run v_left "${core[@]}" "${sp[@]}" "${kick[@]}" --do look:0,0@4850 --do move:l:9000@4850
scene07_run v_right "${core[@]}" "${sp[@]}" "${kick[@]}" --do look:0,0@4850 --do move:r:9000@4850
mapfile -t la < <(scene07_looks v_omni 4850 13950)
scene07_run v_curve "${core[@]}" "${sp[@]}" "${kick[@]}" "${la[@]}" --do move:f:9000@4850
scene07_run v_boost0 "${core[@]}" "${sp[@]}" "${kick[@]}" "${la[@]}" --do move:f:9000@4850 --do jet:500@4850
mapfile -t lb0 < <(scene07_looks v_boost0 4850 13950)
scene07_run v_boost1 "${core[@]}" "${sp[@]}" "${kick[@]}" "${lb0[@]}" --do move:f:9000@4850 --do jet:500@4850
mapfile -t lb1 < <(scene07_looks v_boost1 4850 13950)
scene07_run v_boost "${core[@]}" "${sp[@]}" "${kick[@]}" "${lb1[@]}" --do move:f:9000@4850 --do jet:500@4850
mapfile -t la1 < <(scene07_looks v_omni 4850 13950 1:)
mapfile -t lb2 < <(scene07_looks v_boost1 4850 13950 2:)
scene07_run v_three "${core[@]}" --spawn-xy -220000,40000 --until 14000 \
    --agent "suit=medium,team=2,x=-220000,y=0,yaw=0,name=deep medium,body=F0783C,effect=F2C14E" \
    --agent "suit=medium,team=0,x=-220000,y=-40000,yaw=0,name=merc medium,body=F05252,effect=B82132" \
    "${kick[@]}" \
    --do 1:look:0,0@0 --do 1:ski:14000@0 --do 1:look:35,0@4450 --do 1:move:f:400@4450 "${la1[@]}" \
    --do 1:move:f:9000@4850 \
    --do 2:look:0,0@0 --do 2:ski:14000@0 --do 2:look:35,0@4450 --do 2:move:f:400@4450 "${lb2[@]}" \
    --do 2:move:f:9000@4850 --do 2:jet:500@4850

scene07_expect_trace v_omni "agent 0 1 -93959 30 -4458 14392 4229 -749 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 0 0 0"
scene07_expect_trace v_omni "agent 0 1 -72169 3889 -4640 14606 174 -662 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 0 0 0"
scene07_expect_trace v_fwd "agent 0 1 -67648 4758 -4442 15413 311 -646 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 999 19 -40"
scene07_expect_trace v_left "agent 0 1 -170156 5916 1303 5905 4659 2539 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 116 857 501"
scene07_expect_trace v_right "agent 0 1 -164795 -1061 -855 6325 -4853 260 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 112 -987 115"
scene07_expect_trace v_curve "agent 0 1 -70217 6474 -3329 14559 1303 121 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 996 90 7"
scene07_expect_trace v_boost0 "agent 0 1 -29443 8104 -4283 19383 1699 207 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 996 88 10"
scene07_expect_trace v_boost1 "agent 0 1 -33798 11206 -1942 18417 2220 516 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 992 120 27"
scene07_expect_trace v_boost "agent 0 1 -38474 13516 -386 17849 2462 267 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 991 136 17"
scene07_expect_trace v_three "agent 0 1 -72169 43889 -4640 14606 174 -662 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 0 0 0"
scene07_expect_trace v_three "agent 1 2 -70217 6474 -3329 14559 1303 121 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 996 90 7"
scene07_expect_trace v_three "agent 2 0 -38474 -26484 -386 17849 2462 267 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 991 136 17"
echo "valley: all twelve checks pass"

if [[ "${VALLEY_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene07_capture s1_ride v_omni s1_ride 4450 11440 keys 1536x1080 config
scene07_capture s1_top v_omni s1_top 4440 11440 no 1536x1080 config
scene07_capture s2_fwd v_fwd s2_follow 4860 7860 keys 1536x1080 config
scene07_capture s2_left v_left s2_follow 4860 6000 keys 1536x1080 config
scene07_capture s2_right v_right s2_follow 4860 6250 keys 1536x1080 config
scene07_capture s2_curve v_curve s2_side 4860 8860 keys 1536x1080 config
scene07_capture s3_boost v_boost s2_side 4860 8860 keys 1536x1080 config
scene07_capture s3_top v_three s3_top 4440 10440 no 1536x1080 config

bazel-bin/tools/path_project/path_project --trace "$scene07_out/v_omni.trace" \
    --track "$scene07_here/s1_top.track.ubd" --size 1536x1080 > "$scene07_out/s1_top.points"
python3 tools/capture/advent/path_overlay.py "$scene07_out/s1_top.mp4" "$scene07_out/s1_top.points" \
    "$scene07_out/s1_top_path.mp4" --from 4440 --line 0:#55cdeb --width 8
bazel-bin/tools/path_project/path_project --trace "$scene07_out/v_three.trace" \
    --track "$scene07_here/s3_top.track.ubd" --size 1536x1080 > "$scene07_out/s3_top.points"
python3 tools/capture/advent/path_overlay.py "$scene07_out/s3_top.mp4" "$scene07_out/s3_top.points" \
    "$scene07_out/s3_top_path.mp4" --from 4440 --line 0:#55cdeb --line 1:#f0783c --line 2:#f05252 \
    --width 8
