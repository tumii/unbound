#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/04/feature.mp4, the "Spot an enemy" section (1920x1080, 60 fps): the
# katabatic_ta route light skis toward team 2's flag; once a team-2 medium's wrist laser spots it,
# once a marker turret on its route does. Each time the team-2 heavy at its flag looks down the
# valley, sees in first person the minimap ping, the spot callout in chat and the knowledge marker
# appear, and 300 ms after the mark turns its crosshair onto the light.
#
# Per scene: a reference scene_replay run (the heavy aiming at the light throughout) gives V, the
# light's position 2000 ms before the mark, read from its trace (trace ms = digest ms + 3020; the
# light's position at the laser mark must lie within 2000 mm of the laser spotter eye's look-at
# point minus 900 mm, or the run stops). The recorded run gives the heavy a look key toward V at 0
# and an aim_lead key on the light (300 ms lag) at mark + 300. The heavy's look moves nothing the
# light does. The run stops before any capture if a digest line (or, for the turret scene, the
# turret's trace line) that the camera tracks were cut for is missing, or if V has no trace row.
# The game then captures a third-person spotter shot and the heavy's first person
# (feature_<scene>_<shot>.track.ubd), mux.py joins frames and audio, and clip_edit cuts the four
# captures by feature_edit.json. FEATURE.md lists the scenes, their numbers and the capture lines.
#
# The captures use the config directory generated/advent/04/config written by advent_config
# (tools/capture/advent/config.sh) and its spot HUD set. Names say the faction of each team (team 1
# is drawn as CORE, team 2 as DEEP): "core light", "deep heavy", "deep medium". Each capture opens a
# hidden window and needs a display. Everything is written under generated/advent/04/ of the
# checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/config.sh

here=tools/capture/advent/04
out=generated/advent/04
config="$out/config"
replay=bazel-bin/tools/scene_replay/scene_replay

bazel build //tools/scene_replay:scene_replay //src/unbound/app:main

advent_config "$config"

# run <name> <until> <heavy keys> <medium args...>: a server replay, digest and trace of the scene
# to feature_<name>.*, with the heavy (agent 1) at team 2's flag given <heavy keys> (space-separated
# --do actions).
run() {
    local name="$1" until="$2" heavy="$3" key
    local keys=()
    shift 3
    for key in $heavy; do
        keys+=(--do "$key")
    done
    "$replay" --out "$out/feature_$name.replay.ubd" --map katabatic_ta --mode ctf \
        --route-agent "0=routes/katabatic_ta.json" --viewer 0 --until "$until" --name 'core light' \
        --digest "$out/feature_$name.digest" --trace "$out/feature_$name.trace" \
        --agent 'suit=heavy,team=2,x=179083,y=208751,yaw=248.2,slot=2,name=deep heavy' \
        "${keys[@]}" "$@"
}

# agent_at <name> <agent> <t>: the agent's x y z at digest ms <t> in feature_<name>.trace (trace
# ms = digest ms + 3020); empty when the trace has no such row.
agent_at() {
    awk -v a="$2" -v t="$3" '$1 == "tick" { ms = $2 / 1000000 - 3020 }
        $1 == "agent" && $2 == a && ms == t { print $4, $5, $6; exit }' "$out/feature_$1.trace"
}

# light_at <name> <t>: the light's (agent 0) x y z at digest ms <t>; exits when there is no row.
light_at() {
    local row
    row="$(agent_at "$1" 0 "$2")"
    if [ -z "$row" ]; then
        echo "feature: $1: expected the light's position at digest $2" >&2
        exit 1
    fi
    echo "$row"
}

# valley_look <name> <mark>: the heavy's look key at 0 toward V, the light's position 2000 ms
# before <mark>, from the heavy's eye (179083, 208751, its trace z then + 1700).
valley_look() {
    local t=$(($2 - 2000)) light heavy
    light="$(light_at "$1" "$t")" || exit 1
    heavy="$(agent_at "$1" 1 "$t")"
    if [ -z "$heavy" ]; then
        echo "feature: $1: expected the heavy's position at digest $t" >&2
        exit 1
    fi
    echo "$light $heavy" | awk '{
        pi = atan2(0, -1); dx = $1 - 179083; dy = $2 - 208751; dz = $3 - ($6 + 1700)
        printf "1:look:%.1f,%.1f@0\n", atan2(dy, dx) * 180 / pi,
            atan2(dz, sqrt(dx * dx + dy * dy)) * 180 / pi
    }'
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
# feature_<name>.track.ubd, muxed to feature_<name>_raw.mp4.
capture() {
    local name="$1" scene="$2" from="$3" to="$4"
    shift 4
    rm -rf "$out/cap_$name"
    ./play --config-dir "$config" --replay "$out/feature_$scene.replay.ubd" \
        --capture "$out/cap_$name" --capture-hud spot "$@" \
        --capture-track "$here/feature_$name.track.ubd" --capture-from "$from" --capture-to "$to"
    python3 tools/capture/mux.py "$out/cap_$name" "$out/feature_${name}_raw.mp4"
}

laser_medium=(--agent 'suit=medium,team=2,x=137196,y=-114576,yaw=0,name=deep medium'
    --do '2:look:0,0@0' --do '2:aim_at:0@44700' --do '2:laser:1500@44700')
turret_medium=(--agent 'suit=medium,team=2,x=4820,y=-392837,yaw=0,arm=marker,name=deep medium'
    --do '2:look:0,0@0' --do '2:throw@500' --do '2:look:-32,0@1100' --do '2:move:f:9000@1200')

run laser_ref 48000 '1:aim_at:0@0' "${laser_medium[@]}"
run turret_ref 20000 '1:aim_at:0@0' "${turret_medium[@]}"
if ! light_at laser_ref 45030 | awk '{
        dx = $1 - 116681; dy = $2 + 62925; dz = $3 - 10201
        exit (dx * dx + dy * dy + dz * dz > 2000 * 2000) }'; then
    echo "feature: laser: trace offset check failed" >&2
    exit 1
fi
laser_look="$(valley_look laser_ref 45030)" || exit 1
turret_look="$(valley_look turret_ref 14430)" || exit 1

run laser 48000 "$laser_look 1:aim_lead:0:300@45330" "${laser_medium[@]}"
expect_digest laser

run turret 20000 "$turret_look 1:aim_lead:0:300@14730" "${turret_medium[@]}"
expect_digest turret
expect_trace turret 'deployable 1 2 marker 6820 -392837 65720 '

capture laser_spot laser 44300 45500 --capture-view third
capture laser_pov laser 44700 47300
capture turret_spot turret 13900 14900 --capture-view third
capture turret_pov turret 14100 16700

python3 tools/clip_edit/edit.py "$here/feature_edit.json" "$out/feature.mp4"
