#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the capper footage of advent video 19: seven scene_replay scenes on katabatic_ta (ctf, 7v7
# with roles) seen from the capper's first-person view, their checks and step files, seven captures
# and five stills, all under generated/advent/19/.
# - c_walk, c_fly150, c_fly250: the capper (agent 1, team 2 light) takes the enemy stand flag at
#   30, 150 and 250 km/h (steps +300, +600, +900).
# - c_vr8_call: the capper stands 8 m behind his own stand inside a 6 s spawn hold (the spawn
#   shell drawn) and calls VR8 at 3000 ms, after the lesson's narration of this segment.
# - c_vr8_x3, c_vr8_x2, c_vr8_x15: the capper calls VR8 on tick 0 (zero at 40 s) and is placed
#   into the 250 km/h flight so the grab lands 1, 3 and 5 s before the zero (+2700, +1800, +1350).
#
# All scenes and checks run before the first capture: every scene must start the defenders
# (agents 0, 2, 3) above z 31 m and its trace must show the capper's score step with the listed
# delta in the listed window, which is written to <scene>.step as "<ms> <delta>". A failed check
# stops the script with "capper: scene <name>: ...". With CAPPER_CHECKS_ONLY=1 the script stops
# after the checks.
#
# Writes c_walk, c_fly150, c_fly250, c_vr8_call, c_vr8_x3, c_vr8_x2 and c_vr8_x15 .mp4 (1536x1080,
# HUD set cap), five stills under stills/, plus each scene's replay, digest, trace and step file.
# Each capture opens a hidden window and needs a display. README.md lists the cast, scenes,
# checks, captures and measured lengths.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/19/scene_lib.sh
scene19_setup capper
scene19_cap_hud

CAST=(
    "suit=medium,team=1,x=-321723,y=-539136,name=Warden"
    "suit=medium,team=1,x=-308385,y=-547974,name=Sentry"
    "suit=medium,team=1,x=142741,y=165384,name=Raid"
    "suit=medium,team=1,x=159413,y=154336,name=Breach"
    "suit=light,team=1,x=128981,y=126516,name=Dart"
    "suit=light,team=1,x=120645,y=132040,name=Flint"
    "suit=light,team=2,x=173173,y=193204,name=Wisp"
    "suit=medium,team=2,x=-302700,y=-497757,name=Maul"
    "suit=medium,team=2,x=-277692,y=-514329,name=Cleave"
    "suit=medium,team=2,x=180314,y=218463,name=Keep"
    "suit=medium,team=2,x=193652,y=209625,name=Bulwark"
    "suit=heavy,team=2,x=189223,y=206562,name=Anvil"
)
cast_args=()
for agent in "${CAST[@]}"; do
    cast_args+=(--agent "$agent")
done
roles=(--role 0=on_flag --role 1=capper --role 2=defense --role 3=defense --role 4=offense
    --role 5=offense --role 6=capper --role 7=capper --role 8=capper --role 9=offense
    --role 10=offense --role 11=defense --role 12=defense --role 13=on_flag)

vex_ground="suit=light,team=2,x=-307873,y=-532718,yaw=-123.53,pitch=0,name=Vex"
vex_ridge="suit=light,team=2,x=-273932,y=-481499,yaw=-123.53,pitch=0,name=Vex"
vex_spawn="suit=light,team=2,x=188640,y=216545,yaw=-123.53,pitch=0,hold=6000,name=Vex"

capper_scene() {
    local name="$1" vex="$2" until_ms="$3"
    shift 3
    scene19_run "$name" --map katabatic_ta --mode ctf --until "$until_ms" \
        --spawn-xy -317294,-536073 --suit heavy --ego-team 1 --name Bastion \
        --agent "$vex" "${cast_args[@]}" "${roles[@]}" "$@"
}

vr8_scene() {
    local name="$1" at="$2" until_ms="$3"
    capper_scene "$name" "$vex_ridge" "$until_ms" --voice 1=VR8@0 \
        --place "1=-273932,-481499,38000,-123.53,0,250@$at" --do "1:look:-123.53,-4.94@$at"
}

capper_scene c_walk "$vex_ground" 2000 --speed 1=30 --do 1:move:f:3000@0
capper_scene c_fly150 \
    "suit=light,team=2,x=-289276,y=-504654,z=38000,yaw=-123.53,pitch=0,name=Vex" 2000 \
    --speed 1=150 --do 1:look:-123.53,-8.19@0
capper_scene c_fly250 \
    "suit=light,team=2,x=-273932,y=-481499,z=38000,yaw=-123.53,pitch=0,name=Vex" 2000 \
    --speed 1=250 --do 1:look:-123.53,-4.94@0
capper_scene c_vr8_call "$vex_spawn" 6500 --voice 1=VR8@3000
vr8_scene c_vr8_x3 37970 39700
vr8_scene c_vr8_x2 35970 37700
vr8_scene c_vr8_x15 33970 35700

for scene in c_walk c_fly150 c_fly250 c_vr8_call c_vr8_x3 c_vr8_x2 c_vr8_x15; do
    for i in 0 2 3; do
        scene19_expect_start_z "$scene" "$i" 31000
    done
done
scene19_expect_step c_walk 1 300 680 880
scene19_expect_step c_fly150 1 600 890 1090
scene19_expect_step c_fly250 1 900 930 1130
scene19_expect_trace c_vr8_x3 "voice 1 VR8"
scene19_expect_trace c_vr8_call "voice 1 VR8"
voice_ms=$(awk '$1 == "tick" { t++ } $1 == "voice" { print 10 * (t - 1); exit }' \
    "$scene19_out/c_vr8_call.trace")
if [[ -z "$voice_ms" ]] || ((voice_ms < 2800 || voice_ms > 3200)); then
    echo "capper: scene c_vr8_call: voice at ${voice_ms:-none} ms, expected 2800..3200" >&2
    exit 1
fi
scene19_expect_step c_vr8_x3 1 2700 38900 39100
scene19_expect_step c_vr8_x2 1 1800 36900 37100
scene19_expect_step c_vr8_x15 1 1350 34900 35100

if [[ "${CAPPER_CHECKS_ONLY:-}" == 1 ]]; then
    exit 0
fi

scene19_capture c_walk c_walk c_pov 0 1500 cap
scene19_capture c_fly150 c_fly150 c_pov 0 1600 cap
scene19_capture c_fly250 c_fly250 c_pov 0 1650 cap
scene19_capture c_vr8_call c_vr8_call c_pov 0 6000 cap
scene19_capture c_vr8_x3 c_vr8_x3 c_pov 37970 39620 cap
scene19_capture c_vr8_x2 c_vr8_x2 c_pov 35970 37620 cap
scene19_capture c_vr8_x15 c_vr8_x15 c_pov 33970 35620 cap
scene19_still c_walk 700
scene19_still c_fly150 900
scene19_still c_fly250 900
scene19_still c_vr8_x3 700
scene19_still c_vr8_call 4000
