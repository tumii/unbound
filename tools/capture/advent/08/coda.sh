#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of the advent video 08 coda (the grapple tows the thrown flag): one scene_replay
# scene in ctf on dangerous_crossing_t1 and two captures under generated/advent/08/.
# - s_coda: a team-2 light stands on top of the team-1 flag building. Under it, a team-2 teammate in
#   the +axis upper door throws the team-1 flag at 860. The light jumps off the top at 500, turns its
#   view down at the flag at 1150, casts the grapple at 1240 and hooks the flag in the air at 1410.
#   The rope tows the flag about 36 m away from where it would have landed; the light lands on the
#   slope at 4260 and both are nearly still from about 5250.
#
# The scene's checks run before the first capture: the trace must hold the listed lines. A moved
# scene stops the script with "coda: scene s_coda: expected '<line>'".
#
# The captures: c_coda_pov (the light's own view) and c_coda_tp (a fixed eye beside the flight line),
# both 1920x1080 with no HUD. With CODA_CHECKS_ONLY=1 the script stops after the checks and captures
# nothing. SCENES.md lists the scene, checks, captures and their measured lengths. Each capture opens
# a hidden window and needs a display. Everything is written under generated/advent/08/ of the
# checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/08/scene_lib.sh
scene08_setup coda

mapfile -t coda_down < <(scene08_sweep 125 0 138.08 -74.16 850 1150)
mapfile -t coda_up < <(scene08_sweep 138.08 -74.16 125 -15 1500 2300)
scene08_run s_coda --mode ctf --suit light --ego-team 2 --arm-item grapple \
    --spawn-xy -168375,-163277,151500 --until 7000 \
    --do look:125,0@0 --do jump@500 --do move:f:4000@500 --do jet:1500@500 \
    --do thrust_z:u:600@500 --do throw_hold:150@740 "${coda_down[@]}" "${coda_up[@]}" \
    --do jet:2000@1700 --do thrust_z:u:2000@1700 \
    --agent suit=light,team=2,x=-174488,y=-159866,z=140486,flag=1,name=thrower \
    --do 1:look:110.84,20@0 --do 1:throw_hold:150@300

scene08_expect_trace s_coda "event flag thrown 1 1 2 -1"
scene08_expect_trace s_coda "event damage 0 0 30 environment"
scene08_expect_trace s_coda "agent 0 2 -216224 -88733 134818 48 4 14 470 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0"
scene08_expect_trace s_coda "flag 0 1 dropped 0 -217965 -103967 140334"
echo "coda: all checks pass"

if [[ "${CODA_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene08_capture c_coda_pov s_coda pov 300 5300 no 1920x1080 config
scene08_capture c_coda_tp s_coda s_coda_tp 300 5300 no 1920x1080 config
