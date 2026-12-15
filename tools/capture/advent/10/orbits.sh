#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 10 points 5 and 6 (unique weapons, slots per suit): six
# scene_replay scenes in ctf on ubd_stalactite_s and six orbit captures under generated/advent/10/.
# The suits stand round (-82000, 256000) on DEEP's north terrace facing south over the drop.
# - s4a: a DEEP light draws the railgun from its arm and fires once.
# - s4b: a MERC medium (agent 1) fires the revolver, then the CORE medium (the ego) the shotgun.
# - s4c: a DEEP heavy fires the mortar, then a second DEEP heavy (agent 1) the boom blaster.
# - s5_merc, s5_core, s5_deep: one faction's row of a light (x -80000), a medium (-82000) and a heavy
#   (-84000) at y 256000, each with a saved loadout of configs/default.loadouts.cfg (MERC 1-3, CORE
#   4-6, DEEP 7-9) and its melee in hand, so their mounted weapons show. In s5_merc the row is agents
#   1-3 and the ego is parked on the gangway; in s5_core and s5_deep the ego is the medium.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "orbits: scene <name>: expected '<line>'".
#
# The captures: c4a (track s4a, keys HUD), c4b (track s4bc), c4c (track s4c), c5_merc (track s5_merc),
# c5_core and c5_deep (track s5_row), all 1536x1080, c4a with the keys HUD and the rest without a HUD. With
# ORBITS_CHECKS_ONLY=1 the script stops after the checks and captures nothing. SCENES.md lists the
# scenes, checks, captures and their measured lengths. Each capture opens a hidden window and needs
# a display. Everything is written under generated/advent/10/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/10/scene_lib.sh
scene10_setup orbits

scene10_run s4a --mode ctf \
    --suit light --ego-team 2 --name Rail --weapons sword,pistol,disc_launcher_s,none,none,railgun --slot 0 \
    --spawn-xy -82000,256000 --arm-item weapon --do look:-90,10@0 --do switch:5@800 --do fire@1800 --until 3700

scene10_run s4b --mode ctf \
    --suit medium --ego-team 1 --name Core --weapons sword,shotgun,disc_launcher_s --slot 0 --spawn-xy -82000,256000 \
    --do look:-90,10@0 \
    --agent "suit=medium,team=0,x=-83600,y=256000,yaw=-90,weapons=sword;revolver;disc_launcher_s,slot=0,name=Merc" \
    --do 1:look:-90,10@0 --do 1:switch:1@500 --do 1:fire@1300 --do switch:1@2000 --do fire@2800 --until 4600

scene10_run s4c --mode ctf \
    --suit heavy --ego-team 2 --name Mortar --weapons sword,shotgun,chaingun_s,disc_launcher_m,mortar --slot 0 \
    --spawn-xy -82000,256000 --do look:-90,10@0 \
    --agent "suit=heavy,team=2,x=-83600,y=256000,yaw=-90,weapons=sword;shotgun;chaingun_s;disc_launcher_m;boom_blaster,slot=0,name=Boom" \
    --do 1:look:-90,10@0 --do switch:4@500 --do fire@1300 --do 1:switch:4@2000 --do 1:fire@2800 --until 4600

row() {
    local team="$1" suit="$2" x="$3" loadout="$4"
    echo --agent
    echo "suit=$suit,team=$team,x=$x,y=256000,yaw=-90,loadout=$loadout,slot=0"
}

look_all=(--do look:-90,10@0 --do 1:look:-90,10@0 --do 2:look:-90,10@0)

mapfile -t merc < <(row 0 light -80000 1; row 0 medium -82000 2; row 0 heavy -84000 3)
scene10_run s5_merc --mode ctf --suit light --ego-team 1 --name Core --spawn-xy 40000,285000 \
    --do look:180,0@0 "${merc[@]}" --do 1:look:-90,10@0 --do 2:look:-90,10@0 --do 3:look:-90,10@0 \
    --until 3100

mapfile -t core < <(row 1 light -80000 4; row 1 heavy -84000 6)
scene10_run s5_core --mode ctf --suit medium --loadout 5 --ego-team 1 --slot 0 --spawn-xy -82000,256000 \
    "${core[@]}" "${look_all[@]}" --until 3100

mapfile -t deep < <(row 2 light -80000 7; row 2 heavy -84000 9)
scene10_run s5_deep --mode ctf --suit medium --loadout 8 --ego-team 2 --slot 0 --spawn-xy -82000,256000 \
    "${deep[@]}" "${look_all[@]}" --until 3100

scene10_expect_trace s4a "event fire 0 0 rail_slug"
scene10_expect_trace s4a "agent 0 2 -82000 256000 186670 0 0 0 500 500 1000 5 railgun 2 weapon 0 0 0 0 0 0 0"
scene10_expect_trace s4b "event fire 1 4294967296 bullet_heavy"
scene10_expect_trace s4b "event fire 0 0 bullet_light"
scene10_expect_trace s4b "agent 0 1 -82000 256000 186670 0 0 0 1500 500 2000 1 shotgun 4 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s4b "agent 1 0 -83600 256000 186670 0 0 0 1500 500 2000 1 revolver 4 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s4c "event fire 0 0 mortar"
scene10_expect_trace s4c "event fire 1 4294967296 shockwave"
scene10_expect_trace s4c "agent 0 2 -82000 256000 186670 0 0 0 3500 500 4000 4 mortar 5 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s4c "agent 1 2 -83578 256603 186670 0 0 45 3500 500 4000 4 boom_blaster 5 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s5_merc "agent 1 0 -80000 256000 186670 0 0 0 500 500 1000 0 speed_lance 3 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s5_merc "agent 2 0 -82000 256000 186670 0 0 0 1500 500 2000 0 shock_baton 4 weapon 0 0 0 0 0 0 0"
scene10_expect_trace s5_merc "agent 3 0 -84000 256000 186670 0 0 0 3500 500 4000 0 buckler 5 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s5_core "agent 0 1 -82000 256000 186670 0 0 0 1500 500 2000 0 speed_lance 4 grapple 0 0 0 0 0 0 0"
scene10_expect_trace s5_core "agent 1 1 -80000 256000 186670 0 0 0 500 500 1000 0 speed_lance 3 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s5_core "agent 2 1 -84000 256000 186670 0 0 0 3500 500 4000 0 buckler 1 protector 0 0 0 0 0 0 0"
scene10_expect_trace s5_deep "agent 0 2 -82000 256000 186670 0 0 0 1500 500 2000 0 sword 4 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s5_deep "agent 1 2 -80000 256000 186670 0 0 0 500 500 1000 0 speed_lance 3 grenade 0 0 0 0 0 0 0"
scene10_expect_trace s5_deep "agent 2 2 -84000 256000 186670 0 0 0 3500 500 4000 0 buckler 5 grenade 0 0 0 0 0 0 0"
echo "orbits: all nineteen checks pass"

if [[ "${ORBITS_CHECKS_ONLY:-}" == 1 ]]; then
    exit 0
fi

scene10_capture c4a s4a s4a 0 3600 keys 1536x1080 config
scene10_capture c4b s4b s4bc 0 4500 no 1536x1080 config
scene10_capture c4c s4c s4c 0 4500 no 1536x1080 config
scene10_capture c5_merc s5_merc s5_merc 0 3000 no 1536x1080 config
scene10_capture c5_core s5_core s5_row 0 3000 no 1536x1080 config
scene10_capture c5_deep s5_deep s5_row 0 3000 no 1536x1080 config
