#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the two candidate "Protect a friend" sections of advent video 5, generated/advent/05/
# gameplay_scripted.mp4 and gameplay_real.mp4 (1920x1080, 60 fps):
# - scripted: a scene_replay scene on ubd_drop. A core heavy places a protector turret; a deep
#   light 40 m north fires three discs (1500, 2400, 3300) at the core medium 8 m behind the
#   turret, the turret shoots each down, and the medium kills the light with its chaingun at 6050.
#   A fixed eye beside the turret, slowed to quarter speed over the first burst, then the medium's
#   first person (gameplay_scripted.track, gameplay_scripted_edit.json).
# - real: the 12-02 drop replay of 21:24. Tumi's imploder salvo at imot flies past hendrik's
#   turret and one round bursts on it at 631600 (gameplay_real_1.track); imot kills tumi at 642960
#   (gameplay_real_2.track). Hard cut by gameplay_real_edit.json.
#
# The scene's digest and trace are checked before any capture: the script stops when the kill,
# the final armour of the three agents or the turret's position differ from the numbers the track
# was cut for, or when the light hit a team-1 agent. Team 1 is drawn as CORE, team 2 as DEEP.
#
# The replay is not tracked: it is read from replays/ of the main checkout, also when this runs in
# a worktree. The captures use the config directory generated/advent/05/config written by
# advent_config (tools/capture/advent/config.sh) and its killfeed HUD set. Each capture opens a
# hidden window and needs a display. Everything is written under generated/advent/05/ of the
# checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/config.sh

here=tools/capture/advent/05
out=generated/advent/05
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
drop="$replays/20261202-212413-ubd_drop-client-low.ubreplay"
scene="$out/gameplay_scene"

bazel build //tools/scene_replay:scene_replay //src/unbound/app:main

mkdir -p "$out"
advent_config "$config"

bazel-bin/tools/scene_replay/scene_replay --out "$scene.ubreplay" \
    --digest "$scene.digest" --trace "$scene.trace" \
    --mode tdm --map ubd_drop --viewer 0 --suit light --ego-team 2 \
    --weapons "sword,pistol,disc_launcher_s" --slot 2 --armor 20 --name "deep light" --until 12000 \
    --spawn-xy 78494,78781 \
    --agent 'suit=heavy,team=1,x=78494,y=36781,yaw=90,arm=protector,name=core heavy' \
    --agent 'suit=medium,team=1,weapons=sword;pistol;chaingun_s;disc_launcher_m,slot=2,name=core medium,x=81494,y=30781,yaw=90' \
    --do '1:look:90,-20@0,1:throw@500,0:aim_at:2@0,0:fire@1500,0:fire@2400,0:fire@3300,2:aim_at:0@0,2:fire_hold:5000@4500'

# expect <line>: exits unless a digest line starts with <line>.
expect() {
    if ! awk -v want="$1" 'index($0, want) == 1 { found = 1 } END { exit !found }' \
        "$scene.digest"; then
        echo "gameplay: scene: expected '$1'" >&2
        exit 1
    fi
}

expect 'kill t_ms=6050 killer="core medium" victim="deep light" weapon=chaingun_s'
expect 'final agent="deep light" alive=0 armor=0'
expect 'final agent="core heavy" alive=1 armor=3500'
expect 'final agent="core medium" alive=1 armor=1500'
if grep -q '^hits source="deep light"' "$scene.digest"; then
    echo "gameplay: scene: the light hit a team-1 agent" >&2
    exit 1
fi
if ! grep -qF -- 'deployable 1 1 protector 78494 38781 2753 1500 0' "$scene.trace"; then
    echo "gameplay: scene: expected 'deployable 1 1 protector 78494 38781 2753 1500 0'" >&2
    exit 1
fi

# capture <name> <replay> <from> <to>: one capture through gameplay_<name>.track with the
# killfeed HUD set, muxed to gameplay_<name>_raw.mp4.
capture() {
    rm -rf "$out/cap_gameplay_$1"
    ./play --config-dir "$config" --replay "$2" --capture "$out/cap_gameplay_$1" \
        --capture-from "$3" --capture-to "$4" \
        --capture-track "$here/gameplay_$1.track" --capture-hud killfeed
    python3 tools/capture/mux.py "$out/cap_gameplay_$1" "$out/gameplay_$1_raw.mp4"
}

capture scripted "$scene.ubreplay" 1100 6600
capture real_1 "$drop" 630200 632300
capture real_2 "$drop" 641360 643960

python3 tools/clip_edit/edit.py "$here/gameplay_scripted_edit.json" "$out/gameplay_scripted.mp4"
python3 tools/clip_edit/edit.py "$here/gameplay_real_edit.json" "$out/gameplay_real.mp4"
