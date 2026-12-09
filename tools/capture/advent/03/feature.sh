#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/03/feature.mp4, the "Stop a capper" section (1920x1080, 60 fps): the
# three route bots (dangerous_crossing_t2, raindance_t1, katabatic_ta) run at the enemy flag and a
# defender stops each one.
#
# Per scene: scene_replay records the route bot and its defenders as a server replay and writes a
# digest; the run stops before the capture if a kill or grab line the camera track was cut for is
# missing, or a grab is present where the defence must prevent it. The game then captures the
# scene's window with its camera track (feature_<map>.track.ubd), mux.py joins frames and audio, and
# clip_edit cuts the four captures by feature_edit.json.
#
# - Dangerous crossing: a heavy in the side niche of the flag house, its gun switched to dumb fire
#   (no targeting laser), blasts the grabbing light into the far wall. Two fixed angles, then the
#   heavy's first person with the ego HUD from 1 s before the second angle ends through the death.
# - Raindance: a mortar heavy on the south-west hill bursts its shell on the inner ring's wall
#   beside the door; the blast kills the light before the grab.
# - Katabatic: the tower heavy fires a disc that bursts beside the light, then the chaingun; the
#   light trips a floating shock mine, passes the flag and dies on a ground mine. The heavy aims
#   from a reference run (route bot and shock-mine medium only), traced and measured against a run
#   of the route bot alone for the trace-to-digest clock offset.
# FEATURE.md lists the scenes, their numbers and the capture lines.
#
# The captures use a config directory of their own (generated/advent/03/config, written by
# advent_config in tools/capture/advent/config.sh). Each capture opens a hidden window and needs
# a display.
# Everything is written under generated/advent/03/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/03
out=generated/advent/03
config="$out/config"
replay=bazel-bin/tools/scene_replay/scene_replay
hw="sword;shotgun;chaingun_s;disc_launcher_m"

bazel build //tools/scene_replay:scene_replay //src/unbound/app:main

source tools/capture/advent/config.sh
advent_config "$config"

# run <map> <until> <scene args...>: the scene's server replay and digest.
run() {
    local map="$1" until="$2"
    shift 2
    "$replay" --out "$out/$map.replay.ubd" --map "$map" --mode ctf \
        --route-agent "0=routes/$map.json" --viewer 0 --until "$until" \
        --digest "$out/$map.digest" "$@"
}

# expect <map> <line>: exits unless a digest line starts with <line>.
expect() {
    if ! awk -v want="$2" 'index($0, want) == 1 { found = 1 } END { exit !found }' \
        "$out/$1.digest"; then
        echo "feature: $1: expected '$2'" >&2
        exit 1
    fi
}

# expect_no_grab <map>: exits if the digest records a grab.
expect_no_grab() {
    if grep -q 'kind=grabbed' "$out/$1.digest"; then
        echo "feature: $1: expected 'no kind=grabbed line'" >&2
        exit 1
    fi
}

# capture <map> <name> <from> <to> <hud> [play args...]: <map>'s scene replay through
# feature_<name>.track.ubd with HUD set <hud>, muxed to <name>.mp4.
capture() {
    local map="$1" name="$2"
    rm -rf "$out/cap_$name"
    ./play --config-dir "$config" --replay "$out/$map.replay.ubd" --capture "$out/cap_$name" \
        --capture-hud "$5" --capture-track "$here/feature_$name.track.ubd" \
        --capture-from "$3" --capture-to "$4" "${@:6}"
    python3 tools/capture/mux.py "$out/cap_$name" "$out/$name.mp4"
}

run dangerous_crossing_t2 42000 \
    --agent "suit=heavy,team=2,x=133467,y=224522,z=110800,yaw=-120,slot=4,weapons=$hw;boom_blaster;none" \
    --do "1:laser:20@500" --do "1:aim_lead:0@0" --do "1:fire@39780"
expect dangerous_crossing_t2 'flag t_ms=39780 kind=grabbed agent="bot_light"'
expect dangerous_crossing_t2 \
    'kill t_ms=39950 killer="bot_light" victim="bot_light" weapon=none cause=environment'
capture dangerous_crossing_t2 dangerous_crossing_t2 39000 39840 video --capture-view third
capture dangerous_crossing_t2 dangerous_crossing_t2_pov 38840 40840 ego

run raindance_t1 26000 \
    --agent "suit=heavy,team=2,x=-153152,y=223590,yaw=54.5,slot=4,weapons=$hw;mortar;none" \
    --do "1:look:53.5,-9.0@0" --do "1:fire@22620"
expect raindance_t1 \
    'kill t_ms=23710 killer="bot_heavy" victim="bot_light" weapon=mortar cause=explosion'
expect_no_grab raindance_t1
capture raindance_t1 raindance_t1 22200 24600 video --capture-view third

medium_actions=(--do "@:look:90,0@0" --do "@:throw@10000" --do "@:look:0,0@10700"
    --do "@:move:f:6000@10800")
medium="suit=medium,team=2,x=187311,y=212061,yaw=90,grenade=mine:shock"

"$replay" --out "$out/katabatic_base.replay.ubd" --map katabatic_ta --mode ctf \
    --route-agent "0=routes/katabatic_ta.json" --viewer 0 --until 72000 \
    --trace "$out/katabatic_base.trace"
"$replay" --out "$out/katabatic_ref.replay.ubd" --map katabatic_ta --mode ctf \
    --route-agent "0=routes/katabatic_ta.json" --viewer 0 --until 72000 \
    --trace "$out/katabatic_ref.trace" --agent "$medium" "${medium_actions[@]//@:/1:}"

offset="$(awk '$1 == "tick" { ms = $2 / 1000000 }
    $1 == "event" && $2 == "flag" && $3 == "grabbed" { print ms - 71400; exit }' \
    "$out/katabatic_base.trace")"
if [[ -z "$offset" ]]; then
    echo "feature: katabatic_ta: expected 'event flag grabbed' in the base trace" >&2
    exit 1
fi

# look_keys: the heavy's look keys from the reference trace, one --do argument per line: first
# the disc key, then the chaingun keys.
look_keys() {
    awk -v offset="$offset" '
        function look(x, y, z, at,    dx, dy, dz) {
            dx = x - 185606; dy = y - 247472; dz = z - 39600
            return sprintf("1:look:%.1f,%.1f@%d", atan2(dy, dx) * 180 / pi,
                atan2(dz, sqrt(dx * dx + dy * dy)) * 180 / pi, at)
        }
        BEGIN { pi = atan2(0, -1) }
        $1 == "tick" { ms = $2 / 1000000 - offset }
        $1 == "agent" && $2 == 0 { x[ms] = $4; y[ms] = $5; z[ms] = $6 }
        END {
            if (!(69100 in x)) { print "missing 69100"; exit 1 }
            print look(x[69100], y[69100], z[69100], 68600)
            for (t = 69400; t <= 72000; t += 100) {
                if (!((t - 500) in x)) { print "missing " (t - 500); exit 1 }
                print look(x[t - 500], y[t - 500], z[t - 500] + 900, t)
            }
        }' "$out/katabatic_ref.trace"
}
mapfile -t keys < <(look_keys)
aim=()
for key in "${keys[@]}"; do
    if [[ "$key" == missing* ]]; then
        echo "feature: katabatic_ta: expected a reference trace tick at digest ${key#missing }" >&2
        exit 1
    fi
    aim+=(--do "$key")
done

run katabatic_ta 74000 --armor 25 \
    --agent "suit=heavy,team=2,x=179083,y=208751,yaw=248.2,slot=4,weapons=$hw;chaingun_l;none,grenade=ground_mine:explosive" \
    --agent "$medium" \
    --do "1:look:248.2,0@0" --do "1:throw@1000" --do "1:look:68.2,0@1600" \
    --do "1:move:f:2050@1700" --do "1:look:90,0@3750" --do "1:move:f:2810@3850" \
    --do "1:look:-90,0@6860" \
    "${medium_actions[@]//@:/2:}" \
    --do "1:switch:3@66800" "${aim[@]:0:2}" --do "1:fire@68800" --do "1:switch:4@69200" \
    "${aim[@]:2}" --do "1:fire_hold:2600@69400"
expect katabatic_ta \
    'kill t_ms=71970 killer="bot_heavy" victim="bot_light" weapon=mine_explosive cause=explosion'
expect_no_grab katabatic_ta
capture katabatic_ta katabatic_ta 68300 72700 video --capture-view third

python3 tools/clip_edit/edit.py "$here/feature_edit.json" "$out/feature.mp4"
