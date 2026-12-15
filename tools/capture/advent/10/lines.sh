#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 10 points 2 to 4 (the main lines, their alternatives, the main
# lines in every size): 23 scene_replay scenes in ctf on ubd_stalactite_s and 23 captures under
# generated/advent/10/. All stand on DEEP's bastion.
# - s2_<w> (4, w = disc_launcher_m, grenade_launcher_m, chaingun_m, imploder_m): a DEEP medium
#   "Keeper" leading its aim fires w at a full-health CORE light 8 m away. For the disc the Keeper
#   stands at (-60000, 280500) and the light at (-60000, 288500), its back to the terrace's back wall,
#   so the first disc slams it into the wall instead of off the bastion; for the others the Keeper
#   stands at (-32000, 258500) and the light 8 m south at (-32000, 250500). No shot comes after the
#   kill: the taps end before it, and the chaingun's hold ends on the kill's tick (the grenade
#   launcher's light survives; its last shell flies at 1310).
# - s2x_<w> (4, w = disc_launcher_m, shuriken_launcher_m, imploder_m, impaler_m): the same Keeper fires
#   w at a full-health CORE medium from (-32000, 258500) at (-32000, 250500) until it dies.
# - s3_<w> (15, the grid weapons): a DEEP heavy fires w at a full-health CORE medium 15 m south, at
#   (-32000, 243500) on the serpentine's top, 2 m north of a 34 m drop, for 3 s.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines,
# the listed scenes the listed number of direct hits, and no listed scene a shot of the Keeper after
# its kill. A moved scene stops the script with "lines: scene <name>: expected '<line>'",
# "lines: scene <name>: expected <n> hits" or "lines: scene <name>: fire after <ms>".
#
# The captures: c2_<w> (recording 0 to 2900) and c2x_<w> (0 to 3000) at 1536x1080 in the Keeper's
# first person (track pov) with the keys HUD, and c3_<w> at 1024x720 (0 to 3900) through track s2 with
# HUD no. With LINES_CHECKS_ONLY=1 the script stops after the checks and captures nothing. SCENES.md
# lists the scenes, checks, captures and their measured lengths. Each capture opens a hidden window and
# needs a display. Everything is written under generated/advent/10/ of the checkout this runs in.
# ISSUE 26-12-14-18 Decide: tighter framing for the video 10 4x4 grid
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/10/scene_lib.sh
scene10_setup lines

fire_args() {
    local w="$1" len="$2" t
    echo --do
    echo aim_at:1@0
    case "$w" in
        chaingun_s | chaingun_m | chaingun_l | pistol)
            echo --do
            echo "fire_hold:${len}@500"
            ;;
        *)
            for ((t = 500; t <= 500 + len - 100; t += 100)); do
                echo --do
                echo "fire@$t"
            done
            ;;
    esac
}

hits_count() {
    if [[ "$(grep -c -x -- "$2" "$scene10_out/$1.trace")" != "$3" ]]; then
        echo "lines: scene $1: expected $3 hits" >&2
        exit 1
    fi
}

taps() {
    local t
    for ((t = 500; t <= $1; t += 100)); do
        echo --do
        echo "fire@$t"
    done
}

point2=(disc_launcher_m grenade_launcher_m chaingun_m imploder_m)
declare -A point2_last=([disc_launcher_m]=1300 [grenade_launcher_m]=1400 [imploder_m]=1400)
alts=(disc_launcher_m shuriken_launcher_m imploder_m impaler_m)
declare -A alts_last=([disc_launcher_m]=2700 [shuriken_launcher_m]=1900 [imploder_m]=2600 [impaler_m]=1900)
point3=(disc_launcher_s disc_launcher_m disc_launcher_l
    thumper grenade_launcher_s grenade_launcher_m grenade_launcher_l
    pistol chaingun_s chaingun_m chaingun_l
    imploder_xs imploder_s imploder_m imploder_l)
keeper=(--mode ctf --suit medium --name Keeper --ego-team 2 --slot 2 --until 3500 --do aim_lead:1@0)

for w in "${point2[@]}"; do
    if [[ "$w" == chaingun_m ]]; then
        fire=(--do fire_hold:2000@500)
    else
        mapfile -t fire < <(taps "${point2_last[$w]}")
    fi
    if [[ "$w" == disc_launcher_m ]]; then
        spot=(--spawn-xy -60000,280500 --agent suit=light,team=1,x=-60000,y=288500,yaw=-90,name=Runner)
    else
        spot=(--spawn-xy -32000,258500 --agent suit=light,team=1,x=-32000,y=250500,yaw=90,name=Runner)
    fi
    scene10_run "s2_$w" "${keeper[@]}" --weapons "sword,pistol,$w" "${fire[@]}" "${spot[@]}"
done

for w in "${alts[@]}"; do
    mapfile -t fire < <(taps "${alts_last[$w]}")
    scene10_run "s2x_$w" "${keeper[@]}" --spawn-xy -32000,258500 --weapons "sword,pistol,$w" "${fire[@]}" \
        --agent suit=medium,team=1,x=-32000,y=250500,yaw=90,name=Climber
done

for w in "${point3[@]}"; do
    mapfile -t fire < <(fire_args "$w" 3000)
    scene10_run "s3_$w" --mode ctf --suit heavy --name Bastion --ego-team 2 \
        --weapons "buckler,$w" --slot 1 --spawn-xy -32000,258500 --until 4000 "${fire[@]}" \
        --agent suit=medium,team=1,x=-32000,y=243500,yaw=90,name=Climber
done

scene10_expect_trace s2_disc_launcher_m "event damage 0 1 37 projectile"
scene10_expect_trace s2_disc_launcher_m "event damage 0 1 36 projectile"
scene10_expect_trace s2_disc_launcher_m "event damage 1 1 223 environment"
scene10_expect_trace s2_disc_launcher_m "event death 0 1"
hits_count s2_disc_launcher_m "event damage 0 1 [0-9]* projectile" 2
scene10_no_fire_after s2_disc_launcher_m 1260
scene10_expect_trace s2_grenade_launcher_m "event explosion 0 0 launcher_grenade -32009 250755 187596"
scene10_expect_trace s2_grenade_launcher_m "event damage 0 1 155 explosion"
scene10_no_fire_after s2_grenade_launcher_m 1500
scene10_expect_trace s2_chaingun_m "event damage 0 1 33 projectile"
scene10_expect_trace s2_chaingun_m "event death 0 1"
scene10_no_fire_after s2_chaingun_m 2500
scene10_expect_trace s2_imploder_m "event damage 0 1 52 projectile"
scene10_expect_trace s2_imploder_m "event death 0 1"
scene10_no_fire_after s2_imploder_m 1470
scene10_expect_trace s2x_disc_launcher_m "event damage 0 1 623 explosion"
scene10_expect_trace s2x_disc_launcher_m "event death 0 1"
hits_count s2x_disc_launcher_m "event damage 0 1 [0-9]* projectile" 4
scene10_no_fire_after s2x_disc_launcher_m 2730
scene10_expect_trace s2x_shuriken_launcher_m "event damage 0 1 831 projectile"
scene10_expect_trace s2x_shuriken_launcher_m "event death 0 1"
hits_count s2x_shuriken_launcher_m "event damage 0 1 [0-9]* projectile" 3
scene10_no_fire_after s2x_shuriken_launcher_m 1960
scene10_expect_trace s2x_imploder_m "event damage 0 1 102 explosion"
scene10_expect_trace s2x_imploder_m "event death 0 1"
scene10_no_fire_after s2x_imploder_m 2670
scene10_expect_trace s2x_impaler_m "event damage 0 1 398 projectile"
scene10_expect_trace s2x_impaler_m "event death 0 1"
scene10_no_fire_after s2x_impaler_m 1970
scene10_expect_trace s3_thumper "event damage 0 1 188 explosion"
scene10_expect_trace s3_pistol "event damage 0 1 33 projectile"
scene10_expect_trace s3_imploder_xs "event damage 0 1 52 projectile"
scene10_expect_trace s3_disc_launcher_s "event damage 0 1 498 explosion"
scene10_expect_trace s3_grenade_launcher_s "event damage 0 1 125 explosion"
scene10_expect_trace s3_chaingun_s "event damage 0 1 33 projectile"
scene10_expect_trace s3_imploder_s "event damage 0 1 52 projectile"
scene10_expect_trace s3_disc_launcher_m "event damage 0 1 623 explosion"
scene10_expect_trace s3_grenade_launcher_m "event damage 0 1 155 explosion"
scene10_expect_trace s3_chaingun_m "event damage 0 1 33 projectile"
scene10_expect_trace s3_imploder_m "event damage 0 1 52 projectile"
scene10_expect_trace s3_disc_launcher_l "event damage 0 1 748 explosion"
scene10_expect_trace s3_grenade_launcher_l "event damage 0 1 188 explosion"
scene10_expect_trace s3_chaingun_l "event damage 0 1 33 projectile"
scene10_expect_trace s3_imploder_l "event damage 0 1 52 projectile"
echo "lines: all forty-four checks pass"

if [[ "${LINES_CHECKS_ONLY:-}" == 1 ]]; then
    exit 0
fi

for w in "${point2[@]}"; do
    scene10_capture "c2_$w" "s2_$w" pov 0 2900 keys 1536x1080 config
done
for w in "${alts[@]}"; do
    scene10_capture "c2x_$w" "s2x_$w" pov 0 3000 keys 1536x1080 config
done
for w in "${point3[@]}"; do
    scene10_capture "c3_$w" "s3_$w" s2 0 3900 no 1024x720 config
done
