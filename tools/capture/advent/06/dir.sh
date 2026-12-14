#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.
# ISSUE 26-12-14-13 Advent video 06 disc jumps were tuned under the feet blast rule

# Builds the footage of advent video 06 point 1, directional jetting: 28 scene_replay scenes on the
# katabatic_t2 team-1 base and 29 captures under generated/advent/06/.
#
# Every scene opens with an aimed disc jump (F = 400) from the south roof centre, facing yaw 90,
# then aims level ahead (a point 10 km along yaw 90) from 440 and holds jet for 1000 ms plus the
# keys of its tile; the big scenes s1_big (s1_fu's keys) and s2_big (s2_rd's keys) hold them
# 1500 ms. A tile name is built from f/b (move:f, move:b), l/r (move:l, move:r) and u/d
# (thrust_z:u, thrust_z:d).
# - Scene 1, s1_<tile>: a merc light (roam, team 0) jets at 4240 in the nine up directions.
# - Scene 2, s2_<tile>: a deep medium (tdm, team 2) jets at 2150 in the eight horizontal and the
#   nine down directions.
#
# All scenes and checks run before the first capture: each scene's trace must hold the agent's
# line at the end of its jet (s2_big: its slide on the roof at 3650), and s1_fu and s2_rd also
# check their self-hit and final-armour digest lines. A moved scene stops the script with
# "dir: scene <name>: expected '<line>'".
#
# The captures: s1_big (scene s1_big, s1_big track, keys HUD under the simplified key scheme),
# s1_static (s1_fu from the grid camera, same HUD), the nine s1_<tile> grid tiles, s2_big
# (scene s2_big, s2_big track, keys HUD under the default bindings) and the 17 s2_<tile> grid
# tiles. SCENES.md lists the scenes, checks, captures and their measured lengths. Each capture
# opens a hidden window and needs a display. Everything is written under generated/advent/06/ of
# the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/06/scene_lib.sh
scene06_setup dir

s1_tiles=(flu fu fru lu u ru blu bu bru)
s2_tiles=(fl f fr l r bl b br fld fd frd ld d rd bld bd brd)
opener=(--do look:90,0@0 --do jump@0 --do look:90,-89@380
    --do aim_point:-183034,-487377,113036@380 --do fire@400 --do look:90,0@440
    --do aim_point:-183034,9512623,150000@440)

# tile_keys <tile> <ms> [<hold>]: prints the --do actions of tile <tile> starting at <ms>, each held
# <hold> ms (default 1000): jet, then forward/back, then left/right, then thrust_z.
tile_keys() {
    local tile="$1" at="$2" hold="${3:-1000}"
    printf '%s\n' --do "jet:$hold@$at"
    case "$tile" in
        f*) printf '%s\n' --do "move:f:$hold@$at" ;;
        b*) printf '%s\n' --do "move:b:$hold@$at" ;;
    esac
    case "$tile" in
        *l*) printf '%s\n' --do "move:l:$hold@$at" ;;
        *r*) printf '%s\n' --do "move:r:$hold@$at" ;;
    esac
    case "$tile" in
        *u) printf '%s\n' --do "thrust_z:u:$hold@$at" ;;
        *d) printf '%s\n' --do "thrust_z:d:$hold@$at" ;;
    esac
}

for tile in "${s1_tiles[@]}"; do
    mapfile -t keys < <(tile_keys "$tile" 4240)
    scene06_run "s1_$tile" --mode roam --ego-team 0 --suit light --slot 2 --name "merc light" \
        --body-color F05252 --effect-color B82132 --spawn-xy -183034,-487377 --until 5400 \
        "${opener[@]}" "${keys[@]}"
done
for tile in "${s2_tiles[@]}"; do
    mapfile -t keys < <(tile_keys "$tile" 2150)
    scene06_run "s2_$tile" --mode tdm --ego-team 2 --suit medium --slot 3 --name "deep medium" \
        --body-color F0783C --effect-color F2C14E --spawn-xy -183034,-487377 --until 3300 \
        "${opener[@]}" "${keys[@]}"
done
mapfile -t keys < <(tile_keys fu 4240 1500)
scene06_run s1_big --mode roam --ego-team 0 --suit light --slot 2 --name "merc light" \
    --body-color F05252 --effect-color B82132 --spawn-xy -183034,-487377 --until 5900 \
    "${opener[@]}" "${keys[@]}"
mapfile -t keys < <(tile_keys rd 2150 1500)
scene06_run s2_big --mode tdm --ego-team 2 --suit medium --slot 3 --name "deep medium" \
    --body-color F0783C --effect-color F2C14E --spawn-xy -183034,-487377 --until 4300 \
    "${opener[@]}" "${keys[@]}"

s1_tail='500 0 5 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0'
scene06_expect_trace s1_flu "agent 0 0 -193244 -484530 189078 -12101 10542 1341 $s1_tail"
scene06_expect_trace s1_fu "agent 0 0 -187425 -483224 190410 -949 13074 3900 $s1_tail"
scene06_expect_trace s1_fru "agent 0 0 -181690 -484523 189078 10244 10555 1341 $s1_tail"
scene06_expect_trace s1_lu "agent 0 0 -194546 -490275 190408 -14622 -632 3894 $s1_tail"
scene06_expect_trace s1_u "agent 0 0 -187425 -490275 193339 -949 -632 9592 $s1_tail"
scene06_expect_trace s1_ru "agent 0 0 -180388 -490275 190410 12763 -632 3901 $s1_tail"
scene06_expect_trace s1_blu "agent 0 0 -193242 -496076 189078 -12093 -11782 1341 $s1_tail"
scene06_expect_trace s1_bu "agent 0 0 -187425 -497381 190408 -949 -14311 3895 $s1_tail"
scene06_expect_trace s1_bru "agent 0 0 -181692 -496081 189078 10235 -11793 1341 $s1_tail"
s1_tail_big='500 0 105 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0'
scene06_expect_trace s1_big "agent 0 0 -187875 -476633 191188 -949 14304 361 $s1_tail_big"

s2_tail='1377 0 1007 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0'
scene06_expect_trace s2_fl "agent 0 2 -188316 -483511 123707 -9356 8816 -9848 $s2_tail"
scene06_expect_trace s2_f "agent 0 2 -183582 -481556 123707 -207 12597 -9849 $s2_tail"
scene06_expect_trace s2_fr "agent 0 2 -178862 -483511 123707 8948 8816 -9849 $s2_tail"
scene06_expect_trace s2_l "agent 0 2 -190267 -488199 123709 -13137 -339 -9847 $s2_tail"
scene06_expect_trace s2_r "agent 0 2 -176909 -488199 123707 12727 -339 -9848 $s2_tail"
scene06_expect_trace s2_bl "agent 0 2 -188316 -492965 123709 -9353 -9484 -9846 $s2_tail"
scene06_expect_trace s2_b "agent 0 2 -183582 -494915 123709 -207 -13267 -9846 $s2_tail"
scene06_expect_trace s2_br "agent 0 2 -178862 -492965 123707 8946 -9485 -9848 $s2_tail"
scene06_expect_trace s2_fld "agent 0 2 -187447 -484383 119865 -7665 7123 -17285 $s2_tail"
scene06_expect_trace s2_fd "agent 0 2 -183582 -483516 118997 -207 8797 -18959 $s2_tail"
scene06_expect_trace s2_frd "agent 0 2 -179736 -484382 119863 7255 7124 -17286 $s2_tail"
scene06_expect_trace s2_ld "agent 0 2 -188311 -488199 118998 -9336 -339 -18956 $s2_tail"
scene06_expect_trace s2_d "agent 0 2 -183582 -488199 117051 -207 -339 -22722 $s2_tail"
scene06_expect_trace s2_rd "agent 0 2 -178867 -488199 118997 8928 -339 -18958 $s2_tail"
scene06_expect_trace s2_bld "agent 0 2 -187447 -492091 119865 -7664 -7794 -17283 $s2_tail"
scene06_expect_trace s2_bd "agent 0 2 -183582 -492960 118998 -207 -9466 -18955 $s2_tail"
scene06_expect_trace s2_brd "agent 0 2 -179737 -492091 119865 7254 -7796 -17285 $s2_tail"
scene06_expect_trace s2_big "agent 0 2 -173270 -488348 113031 13419 -339 -279 1195 0 507 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0"

scene06_expect s1_fu 'hits source="merc light" target="merc light" count=1 damage=500'
scene06_expect s1_fu 'final agent="merc light" alive=1 armor=500'
scene06_expect s2_rd 'hits source="deep medium" target="deep medium" count=1 damage=623'
scene06_expect s2_rd 'final agent="deep medium" alive=1 armor=1377'

scene06_capture s1_big s1_big s1_big 0 5840 keys 1536x1080 config_simple
scene06_capture s1_static s1_fu s1_grid 4040 5300 keys 1536x1080 config_simple
for tile in "${s1_tiles[@]}"; do
    scene06_capture "s1_$tile" "s1_$tile" s1_grid 4140 5340 no 1024x720 config
done
scene06_capture s2_big s2_big s2_big 1850 3650 keys 1536x1080 config
for tile in "${s2_tiles[@]}"; do
    scene06_capture "s2_$tile" "s2_$tile" s2_grid 2050 3250 no 1024x720 config
done
