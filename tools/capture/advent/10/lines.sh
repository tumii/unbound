#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 10 points 2 and 3 (the main lines in every size): 21 scene_replay
# scenes in ctf on ubd_stalactite_s and 21 captures under generated/advent/10/. All stand on DEEP's
# bastion; the shooter is at (-32000, 258500), 15 m north of the target at (-32000, 243500) on the
# serpentine's top, 2 m north of a 34 m drop.
# - s2_<w> (6, w = disc_launcher_m, grenade_launcher_m, chaingun_m, imploder_m, shuriken_launcher_m,
#   impaler_m): a DEEP medium fires w at a CORE light with no shield for 5 s.
# - s3_<w> (15, the grid weapons): a DEEP heavy fires w at a full-health CORE medium for 3 s.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "lines: scene <name>: expected '<line>'".
#
# The captures: c2_<w> at 1536x1080 (recording 0 to 2400) and c3_<w> at 1024x720 (0 to 3900), all
# through track s2 with HUD no. With LINES_CHECKS_ONLY=1 the script stops after the checks and
# captures nothing. SCENES.md lists the scenes, checks, captures and their measured lengths. Each
# capture opens a hidden window and needs a display. Everything is written under generated/advent/10/
# of the checkout this runs in.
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

point2=(disc_launcher_m grenade_launcher_m chaingun_m imploder_m shuriken_launcher_m impaler_m)
point3=(disc_launcher_s disc_launcher_m disc_launcher_l
    thumper grenade_launcher_s grenade_launcher_m grenade_launcher_l
    pistol chaingun_s chaingun_m chaingun_l
    imploder_xs imploder_s imploder_m imploder_l)

for w in "${point2[@]}"; do
    mapfile -t fire < <(fire_args "$w" 5000)
    scene10_run "s2_$w" --mode ctf --suit medium --name Keeper --ego-team 2 \
        --weapons "sword,pistol,$w" --slot 2 --spawn-xy -32000,258500 --until 6500 "${fire[@]}" \
        --agent suit=light,team=1,x=-32000,y=243500,yaw=90,shield=0,name=Runner
done

for w in "${point3[@]}"; do
    mapfile -t fire < <(fire_args "$w" 3000)
    scene10_run "s3_$w" --mode ctf --suit heavy --name Bastion --ego-team 2 \
        --weapons "buckler,$w" --slot 1 --spawn-xy -32000,258500 --until 4000 "${fire[@]}" \
        --agent suit=medium,team=1,x=-32000,y=243500,yaw=90,name=Climber
done

scene10_expect_trace s2_disc_launcher_m "event damage 0 1 464 explosion"
scene10_expect_trace s2_disc_launcher_m "event death 0 1"
scene10_expect_trace s2_grenade_launcher_m "event explosion 0 0 launcher_grenade -32010 243747 187366"
scene10_expect_trace s2_grenade_launcher_m "event damage 0 1 154 explosion"
scene10_expect_trace s2_chaingun_m "event damage 0 1 32 projectile"
scene10_expect_trace s2_chaingun_m "event death 0 1"
scene10_expect_trace s2_imploder_m "event explosion 0 0 bolt -31999 243791 187489"
scene10_expect_trace s2_imploder_m "event death 0 1"
scene10_expect_trace s2_shuriken_launcher_m "event damage 0 1 500 projectile"
scene10_expect_trace s2_shuriken_launcher_m "event death 0 1"
scene10_expect_trace s2_impaler_m "event damage 0 1 401 projectile"
scene10_expect_trace s2_impaler_m "event death 0 1"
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
echo "lines: all twenty-seven checks pass"

if [[ "${LINES_CHECKS_ONLY:-}" == 1 ]]; then
    exit 0
fi

for w in "${point2[@]}"; do
    scene10_capture "c2_$w" "s2_$w" s2 0 2400 no 1536x1080 config
done
for w in "${point3[@]}"; do
    scene10_capture "c3_$w" "s3_$w" s2 0 3900 no 1024x720 config
done
