#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the role footage of advent video 19: three scene_replay scenes on katabatic_ta (ctf, 7v7
# with roles, the capper cast), each seen from its scorer's first-person view, their checks and
# step files, three captures and seven stills, all under generated/advent/19/.
# - r_offense: Vex (agent 1) calls VR1 at 0, stands until 3400, then walks over the team-1 stand
#   and grabs on his clock's zero (+900); the Clear Maul (agent 9) holds a Disc Launcher M and
#   kills the HoF Bastion (agent 0, 5 % armor) on the stand right after the grab (+81), so Maul's
#   timer box shows "Vex grab 1s" counting to 0 before it.
# - r_defense: Warden (agent 2) spots Vex with his laser (+10), kills Maul with the Impaler M
#   (+32), is paid for that kill at Vex's grab (+50), switches to the pistol and kills Vex after
#   the grab (+272) and returns the flag (+100).
# - r_onflag: Bastion kills the outbound Vex after the grab (+220), Warden returns the flag (+100).
#
# All scenes and checks run before the first capture: each check names a scorer's score step on
# the tick of an event and its time window, and writes "<ms> <delta>" to <scene>.<tag>.step (the
# spot step to <scene>.step). A failed check stops the script with "roles: scene <name>: ...".
# With ROLES_CHECKS_ONLY=1 the script stops after the checks.
#
# Writes r_offense, r_defense and r_onflag .mp4 (1536x1080, HUD set cap), seven stills under
# stills/, plus each scene's replay, digest, trace and step files. Each capture opens a hidden
# window and needs a display. README.md lists the cast, scenes, checks, captures and stills.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/19/scene_lib.sh
scene19_setup roles
scene19_cap_hud

WARDEN="suit=medium,team=1,x=-321723,y=-539136,name=Warden"
WARDEN_GUN="suit=medium,team=1,x=-321723,y=-539136,slot=2,name=Warden"
WARDEN_OFF="suit=medium,team=1,x=-322222,y=-529777,name=Warden"
WARDEN_DEF="suit=medium,team=1,x=-321723,y=-539136,weapons=sword;pistol;impaler_m,slot=2,name=Warden"
MAUL="suit=medium,team=2,x=-302700,y=-497757,name=Maul"
VEX15="suit=light,team=2,x=-304006,y=-526883,yaw=-123.53,pitch=0,armor=10,shield=0,name=Vex"
VEXSTILL="suit=light,team=2,x=-304006,y=-526883,yaw=-123.53,pitch=0,armor=10,shield=0,name=Vex"

# roles_scene NAME UNTIL VEX WARDEN MAUL [extra args...]; the ego's spawn is $EGO_XY, default
# Bastion's post F1 + 6 m p.
roles_scene() {
    local name=$1 until=$2 vex=$3 warden=$4 maul=$5
    shift 5
    scene19_run "$name" --map katabatic_ta --mode ctf --until "$until" \
        --spawn-xy "${EGO_XY:--317294,-536073}" --suit heavy --ego-team 1 --name Bastion \
        --agent "$vex" --agent "$warden" \
        --agent "suit=medium,team=1,x=-308385,y=-547974,name=Sentry" \
        --agent "suit=medium,team=1,x=142741,y=165384,name=Raid" \
        --agent "suit=medium,team=1,x=159413,y=154336,name=Breach" \
        --agent "suit=light,team=1,x=128981,y=126516,name=Dart" \
        --agent "suit=light,team=1,x=120645,y=132040,name=Flint" \
        --agent "suit=light,team=2,x=173173,y=193204,name=Wisp" \
        --agent "$maul" \
        --agent "suit=medium,team=2,x=-277692,y=-514329,name=Cleave" \
        --agent "suit=medium,team=2,x=180314,y=218463,name=Keep" \
        --agent "suit=medium,team=2,x=193652,y=209625,name=Bulwark" \
        --agent "suit=heavy,team=2,x=189223,y=206562,name=Anvil" \
        --role 0=on_flag --role 1=capper --role 2=defense --role 3=defense --role 4=offense \
        --role 5=offense --role 6=capper --role 7=capper --role 8=capper --role 9=offense \
        --role 10=offense --role 11=defense --role 12=defense --role 13=on_flag "$@"
}

roles_scene r_offense 7000 "$VEXSTILL" "$WARDEN_OFF" \
    "suit=medium,team=2,x=-309821,y=-530227,weapons=sword;disc_launcher_m,slot=1,name=Maul" \
    --armor 5 --shield 0 --voice 1=VR1@0 \
    --place 1=-304006,-526883,32000,-123.53,0,30@3400 --do 1:look:-123.53,0@3400 \
    --do 1:move:f:4000@3400 --do 9:aim_at:0@0 --do 9:fire_hold:1000@5100

DEF=(--speed 1=30 --do 1:move:f:4000@0 --do 2:aim_at:1@0 --do 2:laser:300@100
    --do 2:aim_at:9@500 --do 2:fire_hold:600@600 --do 2:aim_at:1@1300 --do 2:switch:1@1300
    --do 2:fire_hold:600@1750 --do 2:move:f:2500@2500)
EGO_XY=-307290,-542701 roles_scene r_defense 5000 "$VEX15" "$WARDEN_DEF" \
    "suit=medium,team=2,x=-313979,y=-531071,armor=5,shield=0,name=Maul" "${DEF[@]}"

roles_scene r_onflag 5000 "$VEX15" "$WARDEN_GUN" "$MAUL" --slot 2 --speed 1=30 \
    --do 1:move:f:4000@0 --do 0:aim_at:1@1500 --do 0:fire_hold:800@1750 --do 2:aim_at:1@1500 \
    --do 2:move:f:2500@2500

scene19_expect_trace r_offense "voice 1 VR1"
scene19_expect_event_step r_offense 1 "event flag grabbed 1 1 2 -1" grab 900 4920 5120
scene19_expect_event_step r_offense 9 "event death 9 0" kill 81 5050 5250
scene19_expect_step r_defense 2 10 90 290
scene19_expect_event_step r_defense 2 "event death 2 9" clear 32 590 790
scene19_expect_event_step r_defense 2 "event flag grabbed 1 1 2 -1" grab 50 1520 1720
scene19_expect_event_step r_defense 2 "event death 2 1" capper 272 1720 1920
scene19_expect_event_step r_defense 2 "event flag returned 2 1 1 -1" return 100 3430 3630
scene19_expect_event_step r_onflag 0 "event death 0 1" capper 220 1960 2160
scene19_expect_event_step r_onflag 2 "event flag returned 2 1 1 -1" return 100 3320 3520

if [[ "${ROLES_CHECKS_ONLY:-}" == 1 ]]; then
    exit 0
fi

scene19_capture r_offense r_offense r_pov9 4300 6100 cap
# ISSUE 26-12-20-01 A tan translucent tube crosses the advent 19 defense scene
scene19_capture r_defense r_defense r_pov2 0 3150 cap
# ISSUE 26-12-20-02 No visible fire before the kill in the advent 19 on-flag scene
scene19_capture r_onflag r_onflag r_pov0 1300 4200 cap
scene19_still r_offense 600
scene19_still r_offense 1000
scene19_still r_defense 300
scene19_still r_defense 700
scene19_still r_defense 2000
scene19_still r_onflag 950
scene19_still r_onflag 2200
