#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 08 point 3 (the arm key selects a light weapon, with ballistic
# guidance): two scene_replay scenes in ctf on dangerous_crossing_t1 and two captures under
# generated/advent/08/.
# - s3a: six suits stand 4 m apart along the team-1 bridge deck, three CORE (team 1) and three DEEP
#   (team 2), each with a different small weapon on its arm, and fire over the right side of the deck.
#   The ego light taps the arm key at 300 and fires the arm's chaingun from 900.
# - s3b: the team-2 medium at the bridge's centre selects the arm's grenade launcher S, switches the
#   laser on, turns its view slowly from yaw -75 to -35 at pitch -8 and fires every 700 ms from 1700:
#   shots 0 to 8 land on their laser marks, shots 9 to 11 are out of reach and burst in the air 2000 ms
#   after their fire.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "weapon: scene <name>: expected '<line>'", a missing fire event
# with "weapon: scene s3a: no <body> fire by agent <i>", a damage event with
# "weapon: scene s3a: unexpected damage".
#
# The captures: c3a and c3b_pov, both 1536x1080 under the default bindings, with the keys HUD
# or none. With WEAPON_CHECKS_ONLY=1 the script stops after the checks and captures nothing.
# SCENES.md lists the scenes, checks, captures and their measured lengths. Each capture opens a hidden
# window and needs a display. Everything is written under generated/advent/08/ of the checkout this
# runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/08/scene_lib.sh
scene08_setup weapon

scene08_run s3a --mode ctf --suit light --ego-team 1 \
    --weapons speed_lance,pistol,disc_launcher_s,none,none,chaingun_s --arm-item weapon --slot 1 \
    --spawn-xy -104642,-88532 --until 6000 \
    --do look:-35.36,3@0 --do throw_hold:150@300 --do switch:5@300 --do fire_hold:4000@900 \
    --agent suit=medium,team=2,x=-102328,y=-85270,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;disc_launcher_s,arm=weapon,slot=5,name=a1 \
    --do 1:look:-35.36,3@0 --do 1:fire@750 --do 1:fire@1450 --do 1:fire@2150 --do 1:fire@2850 --do 1:fire@3550 --do 1:fire@4250 \
    --agent suit=heavy,team=1,x=-100013,y=-82007,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;shuriken_launcher_s,arm=weapon,slot=5,name=a2 \
    --do 2:look:-35.36,3@0 --do 2:fire@900 --do 2:fire@1600 --do 2:fire@2300 --do 2:fire@3000 --do 2:fire@3700 --do 2:fire@4400 \
    --agent suit=light,team=2,x=-97699,y=-78745,yaw=-35.36,weapons=speed_lance\;pistol\;disc_launcher_s\;none\;none\;impaler_s,arm=weapon,slot=5,name=a3 \
    --do 3:look:-35.36,3@0 --do 3:fire_hold:4000@1050 \
    --agent suit=medium,team=1,x=-95384,y=-75482,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;imploder_s,arm=weapon,slot=5,name=a4 \
    --do 4:look:-35.36,3@0 --do 4:fire_hold:4000@1200 \
    --agent suit=heavy,team=2,x=-93070,y=-72220,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;grenade_launcher_s,arm=weapon,slot=5,name=a5 \
    --do 5:look:-35.36,3@0 --do 5:fire@1350 --do 5:fire@2050 --do 5:fire@2750 --do 5:fire@3450 --do 5:fire@4150

mapfile -t s3b_sweep < <(scene08_sweep -75 -8 -35 -8 1500 9500)
s3b_fire=()
for t in $(seq 1700 700 9400); do s3b_fire+=(--do "fire@$t"); done
scene08_run s3b --mode ctf --suit medium --ego-team 2 \
    --weapons sword,pistol,disc_launcher_s,grenade_launcher_m,none,grenade_launcher_s --arm-item weapon \
    --spawn-xy -88870,-66679 --until 12500 \
    --do switch:5@0 --do throw_hold:150@0 --do laser:100@300 --do look:-75,-8@0 \
    "${s3b_sweep[@]}" "${s3b_fire[@]}"

scene08_expect_trace s3a "agent 0 1 -104642 -88532 99963 0 0 0 500 500 1000 5 chaingun_s 3 weapon 0 0 0 0 0 0 0"
scene08_expect_trace s3b "event explosion 0 0 launcher_grenade -65434 -153719 89187"
scene08_expect_trace s3b "event explosion 0 8 launcher_grenade -5366 -142964 85971"
scene08_expect_trace s3b "event explosion 0 9 launcher_grenade 13111 -148339 87385"
scene08_expect_trace s3b "agent 0 2 -88870 -66679 99963 0 0 0 1500 500 2000 5 grenade_launcher_s 4 weapon 0 0 0 0 0 0 0"

for k in $(seq 0 11); do
    dt=$(awk -v k="$k" '
        /^tick / { n++ }
        $1 == "event" && $2 == "fire" && $3 == 0 && $4 == k && $5 == "launcher_grenade" { f = n }
        $1 == "event" && $2 == "explosion" && $3 == 0 && $4 == k && $5 == "launcher_grenade" { e = n }
        END { if (f == "" || e == "") print -1; else print 10 * (e - f) }' "$scene08_out/s3b.trace")
    if { (( k <= 8 )) && (( dt < 0 || dt >= 2000 )); } || { (( k >= 9 )) && (( dt != 2000 )); }; then
        echo "weapon: scene s3b: shot $k burst at $dt ms" >&2
        exit 1
    fi
done

fire_bodies=(bullet_light disc disc bolt bolt launcher_grenade)
for i in "${!fire_bodies[@]}"; do
    if ! grep -qE "^event fire $i [0-9]+ ${fire_bodies[$i]}\$" "$scene08_out/s3a.trace"; then
        echo "weapon: scene s3a: no ${fire_bodies[$i]} fire by agent $i" >&2
        exit 1
    fi
done
if grep -q '^event damage ' "$scene08_out/s3a.trace"; then
    echo "weapon: scene s3a: unexpected damage" >&2
    exit 1
fi
echo "weapon: all five exact checks, the twelve s3b burst timings, six fire checks and the no-damage check pass"

if [[ "${WEAPON_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene08_capture c3a s3a s3a 500 4500 no 1536x1080 config
scene08_capture c3b_pov s3b s3b_pov 1000 10800 keys 1536x1080 config
