#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/04/feature.mp4, the "Spot an enemy" section (1920x1080, 60 fps): the
# katabatic_ta route light skis toward team 2's flag; once a team-2 medium's wrist laser spots it,
# once a marker turret on its route does. Each time the team-2 heavy at its flag, holding the light
# under its crosshair, sees in first person the knowledge marker and nameplate appear and the spot
# callout arrive in chat.
#
# Per scene: scene_replay records the route bot, the heavy and the medium as a server replay with a
# digest and a trace; the run stops before any capture if a digest line (or, for the turret scene,
# the turret's trace line) that the camera tracks were cut for is missing. The game then captures a
# third-person spotter shot and the heavy's first person (feature_<scene>_<shot>.track), mux.py
# joins frames and audio, and clip_edit cuts the four captures by feature_edit.json. FEATURE.md
# lists the scenes, their numbers and the capture lines.
#
# The captures use a config directory of their own (generated/advent/04/config: the shipped
# defaults with self_view = high, plus spot.hud.cfg: the video HUD without its score and
# announcement elements, with a chat and a crosshair element written into slots 4 and 5 of both
# element sets, which therefore must stay empty in configs/video.hud.cfg). Names say the faction of
# each team (team 1 is drawn as CORE, team 2 as DEEP): "core light", "deep heavy", "deep medium".
# Each capture
# opens a hidden window and needs a display. Everything is written under generated/advent/04/ of
# the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/04
out=generated/advent/04
config="$out/config"
replay=bazel-bin/tools/scene_replay/scene_replay

bazel build //tools/scene_replay:scene_replay //src/unbound/app:main

mkdir -p "$config"
cp configs/default.*.cfg configs/no.hud.cfg configs/pov.hud.cfg configs/video.hud.cfg "$config/"
for file in configs/default.*.cfg; do
    kind="${file#configs/default.}"
    sed 's/^self_view = .*/self_view = high/' "$file" > "$config/player.$kind"
done
chat='type=chat name=chat anchor=top-left offset=52,204 size=344,240'
crosshair='type=crosshair name=crosshair anchor=center offset=0,0 file=default'
sed -E -e 's/^((hud|spectator)_element_[0-9]+ = )type=(score|announce) .*/\1/' \
    -e "s/^((hud|spectator)_element_4 = ).*/\\1$chat/" \
    -e "s/^((hud|spectator)_element_5 = ).*/\\1$crosshair/" \
    configs/video.hud.cfg > "$config/spot.hud.cfg"

# run <scene> <until> <medium args...>: the scene's server replay, digest and trace, with the
# heavy (agent 1) at team 2's flag aiming at the light throughout.
run() {
    local scene="$1" until="$2"
    shift 2
    "$replay" --out "$out/feature_$scene.ubreplay" --map katabatic_ta --mode ctf \
        --route-agent "0=routes/katabatic_ta.json" --viewer 0 --until "$until" --name 'core light' \
        --digest "$out/feature_$scene.digest" --trace "$out/feature_$scene.trace" \
        --agent 'suit=heavy,team=2,x=179083,y=208751,yaw=248.2,slot=2,name=deep heavy' \
        --do '1:aim_at:0@0' "$@"
}

# expect <scene> <line>: exits unless a digest line starts with <line>.
expect() {
    if ! awk -v want="$2" 'index($0, want) == 1 { found = 1 } END { exit !found }' \
        "$out/feature_$1.digest"; then
        echo "feature: $1: expected '$2'" >&2
        exit 1
    fi
}

# expect_trace <scene> <text>: exits unless a trace line contains <text>.
expect_trace() {
    if ! grep -qF -- "$2" "$out/feature_$1.trace"; then
        echo "feature: $1: expected '$2'" >&2
        exit 1
    fi
}

# expect_digest <scene>: the four digest lines both scenes share.
expect_digest() {
    expect "$1" 'hits source="core light" target="core light" count=1 damage=2'
    expect "$1" 'final agent="core light" alive=1 armor=498'
    expect "$1" 'final agent="deep heavy" alive=1 armor=3500'
    expect "$1" 'final agent="deep medium" alive=1 armor=1500'
}

# capture <name> <scene> <from> <to> [view args...]: one capture of feature_<scene> through
# feature_<name>.track, muxed to feature_<name>_raw.mp4.
capture() {
    local name="$1" scene="$2" from="$3" to="$4"
    shift 4
    rm -rf "$out/cap_$name"
    ./play --config-dir "$config" --replay "$out/feature_$scene.ubreplay" \
        --capture "$out/cap_$name" --capture-hud spot "$@" \
        --capture-track "$here/feature_$name.track" --capture-from "$from" --capture-to "$to"
    python3 tools/capture/mux.py "$out/cap_$name" "$out/feature_${name}_raw.mp4"
}

run laser 48000 \
    --agent 'suit=medium,team=2,x=137196,y=-114576,yaw=0,name=deep medium' \
    --do '2:look:0,0@0' --do '2:aim_at:0@44700' --do '2:laser:1500@44700'
expect_digest laser

run turret 20000 \
    --agent 'suit=medium,team=2,x=4820,y=-392837,yaw=0,arm=marker,name=deep medium' \
    --do '2:look:0,0@0' --do '2:throw@500' --do '2:look:-32,0@1100' --do '2:move:f:9000@1200'
expect_digest turret
expect_trace turret 'deployable 1 2 marker 6820 -392837 65720 '

capture laser_spot laser 44300 45500 --capture-view third
capture laser_pov laser 44700 47300
capture turret_spot turret 13900 14900 --capture-view third
capture turret_pov turret 14100 16700

python3 tools/clip_edit/edit.py "$here/feature_edit.json" "$out/feature.mp4"
