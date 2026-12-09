#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/05/feature.mp4, the "Protect yourself" section of advent video 5
# (1920x1080, 60 fps), a scene_replay scene on the arx_novena_ta team-1 flag stand: a deep light
# on the +x side-house roof fires two pistol magazines at a core medium on the -x roof 32 m away.
# The medium starts with no energy; the first magazine lands in full (shield 0, armour 6 %). It
# then raises its buckler (melee key, impaler M in hand) against the second magazine, the buckler
# breaks on round 14, and while the light reloads the medium kills it with two impaler bolts.
#
# The scene's digest and trace are checked before any capture: the script stops with
# "feature: scene: expected '<line>'" when the kill, the hit totals, the final armour or the
# buckler break differ from the numbers the tracks were cut for. The game then makes six
# captures (feature_<name>.track.ubd): side (both facing off), light (its first person), medium (its
# first person, the buckler going up), behind (over the medium's shoulder at the dome), fire (the
# medium's first person: the buckler held, its break and the first bolt) and kill (the side view
# again). mux.py joins frames and audio, and clip_edit cuts them by feature_edit.json. FEATURE.md
# lists the scene, its timeline and the capture lines.
#
# The captures use the config directory generated/advent/05/config written by advent_config
# (tools/capture/advent/config.sh) and its no, ego and killfeed HUD sets. Team 1 is drawn as CORE,
# team 2 as DEEP. Each capture opens a hidden window and needs a display. Everything is written
# under generated/advent/05/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/config.sh

here=tools/capture/advent/05
out=generated/advent/05
config="$out/config"
scene="$out/feature_scene"

bazel build //tools/scene_replay:scene_replay //src/unbound/app:main

advent_config "$config"

bazel-bin/tools/scene_replay/scene_replay --out "$scene.replay.ubd" \
    --digest "$scene.digest" --trace "$scene.trace" \
    --mode tdm --map arx_novena_ta --viewer 0 --spawn-xy 184957,-311091 --suit light --ego-team 2 \
    --weapons "sword,pistol,disc_launcher_s" --slot 1 --armor 10 --name "deep light" --until 5500 \
    --agent 'suit=medium,team=1,x=152957,y=-311091,yaw=0,weapons=buckler;impaler_m,slot=1,armor=8,energy=0,name=core medium' \
    --do '0:aim_at:1@0,0:fire_hold:1100@200,0:reload@1300,0:fire_hold:1100@2000,0:reload@3100,1:aim_at:0@0,1:melee_hold:1750@1350,1:fire_hold:500@3100'

# expect <line>: exits unless a digest line starts with <line>.
expect() {
    if ! awk -v want="$1" 'index($0, want) == 1 { found = 1 } END { exit !found }' \
        "$scene.digest"; then
        echo "feature: scene: expected '$1'" >&2
        exit 1
    fi
}

# expect_trace <line>: exits unless the trace has the line <line>.
expect_trace() {
    if ! grep -qxF -- "$1" "$scene.trace"; then
        echo "feature: scene: expected '$1'" >&2
        exit 1
    fi
}

expect 'kill t_ms=3540 killer="core medium" victim="deep light" weapon=impaler_m'
expect 'hits source="deep light" target="core medium" count=18 damage=588'
expect 'hits source="core medium" target="deep light" count=2 damage=550'
expect 'final agent="deep light" alive=0 armor=0'
expect 'final agent="core medium" alive=1 armor=32'
expect_trace 'event buckler_block 0 1 31 pistol 152957 -311091 60600 1'

# capture <name> <from> <to> <hud>: one capture of the scene through feature_<name>.track.ubd with
# HUD set <hud>, muxed to feature_<name>_raw.mp4.
capture() {
    rm -rf "$out/cap_$1"
    ./play --config-dir "$config" --replay "$scene.replay.ubd" \
        --capture "$out/cap_$1" --capture-hud "$4" \
        --capture-track "$here/feature_$1.track.ubd" --capture-from "$2" --capture-to "$3"
    python3 tools/capture/mux.py "$out/cap_$1" "$out/feature_$1_raw.mp4"
}

capture side 0 300 no
capture light 250 1350 ego
capture medium 1200 2300 ego
capture behind 2250 2550 no
capture fire 2550 3150 ego
capture kill 3050 5300 killfeed

python3 tools/clip_edit/edit.py "$here/feature_edit.json" "$out/feature.mp4"
