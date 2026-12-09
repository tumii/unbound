#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the "protect a friend" section of advent video 5, generated/advent/05/
# gameplay_scripted.mp4 (1920x1080, 60 fps), from a scene_replay scene on arx_novena_ta: the
# feature's duel of a deep light on its roof against a core medium with buckler and impaler M,
# plus a deep heavy (disc launcher M in hand) that walks up beside the light, plants a protector
# on the roof at 1300 and backs away off the roof's back edge. The turret shoots down all four of
# the medium's impaler bolts (3320 to 3830); the light switches to its disc launcher S at 3100
# instead of reloading, and its second disc kills the medium at 4320.
# Four captures with hard cuts (gameplay_scripted_edit.json): the side view (heavy and protector),
# a fixed eye beside the protector (the interceptions), the light's first person (the second disc
# leaving) and the side view again (the blast and the kill feed).
#
# The scene's digest and trace are checked before any capture: the script stops when the kill,
# the hits on the medium, the final armour of the three agents, the protector's position or the
# buckler block differ from the numbers the tracks were cut for, or when the medium hit the light.
# Team 1 is drawn as CORE, team 2 as DEEP.
#
# The captures use the config directory generated/advent/05/config written by advent_config
# (tools/capture/advent/config.sh). Each capture opens a hidden window and needs a display.
# Everything is written under generated/advent/05/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/config.sh

here=tools/capture/advent/05
out=generated/advent/05
config="$out/config"
scene="$out/gameplay_scene"

bazel build //tools/scene_replay:scene_replay //src/unbound/app:main

mkdir -p "$out"
advent_config "$config"

bazel-bin/tools/scene_replay/scene_replay --out "$scene.replay.ubd" \
    --digest "$scene.digest" --trace "$scene.trace" \
    --mode tdm --map arx_novena_ta --viewer 0 --spawn-xy 184957,-311091 --suit light --ego-team 2 \
    --weapons "sword,pistol,disc_launcher_s" --slot 1 --armor 10 --name "deep light" --until 6000 \
    --agent 'suit=medium,team=1,x=152957,y=-311091,yaw=0,weapons=buckler;impaler_m,slot=1,armor=8,energy=0,name=core medium' \
    --agent 'suit=heavy,team=2,x=196957,y=-309091,yaw=180,weapons=sword;pistol;disc_launcher_m,slot=2,arm=protector,name=deep heavy' \
    --do '0:aim_at:1@0,0:fire_hold:1100@200,0:reload@1300,0:fire_hold:1100@2000,0:switch:2@3100,0:fire@3300,0:fire@3500,0:fire@3700,0:fire@3900,0:fire@4100,0:fire@4300,1:aim_at:0@0,1:melee_hold:1750@1350,1:fire_hold:500@3100,2:move:f:1200@0,2:throw@1300,2:move:b:2000@1700'

# fail <line>: prints the expected line and exits.
fail() {
    echo "gameplay: scene: expected '$1'" >&2
    exit 1
}

# expect <line>: exits unless a digest line starts with <line>.
expect() {
    awk -v want="$1" 'index($0, want) == 1 { found = 1 } END { exit !found }' "$scene.digest" ||
        fail "$1"
}

expect 'kill t_ms=4320 killer="deep light" victim="core medium" weapon=disc_launcher_s'
expect 'hits source="deep light" target="core medium" count=20 damage=620'
expect 'final agent="deep light" alive=1 armor=50'
expect 'final agent="core medium" alive=0 armor=0'
expect 'final agent="deep heavy" alive=1 armor=3500'
if grep -q '^hits source="core medium"' "$scene.digest"; then
    echo "gameplay: scene: the medium hit the light" >&2
    exit 1
fi
protector='deployable 1 2 protector 185405 -309091 60100 1500 0'
grep -qF -- "$protector" "$scene.trace" || fail "$protector"
block='event buckler_block 0 1 31 pistol 152957 -311091 60600 1'
grep -qxF -- "$block" "$scene.trace" || fail "$block"

# capture <name> <from> <to> <hud>: one capture of the scene through gameplay_<name>.track.ubd with
# the given HUD set, muxed to gameplay_<name>_raw.mp4.
capture() {
    rm -rf "$out/cap_gameplay_$1"
    ./play --config-dir "$config" --replay "$scene.replay.ubd" --capture "$out/cap_gameplay_$1" \
        --capture-from "$2" --capture-to "$3" \
        --capture-track "$here/gameplay_$1.track.ubd" --capture-hud "$4"
    python3 tools/capture/mux.py "$out/cap_gameplay_$1" "$out/gameplay_$1_raw.mp4"
}

capture scripted_side 0 2200 killfeed
capture scripted_turret 3150 3900 killfeed
capture scripted_light 3950 4250 ego
capture scripted_blast 4150 5800 killfeed

python3 tools/clip_edit/edit.py "$here/gameplay_scripted_edit.json" "$out/gameplay_scripted.mp4"
