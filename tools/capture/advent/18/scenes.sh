#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Captures the two live scenes of advent video 18 ("spawning"):
# - s12: scenes 1 and 2, TDM on ubd_drop; the POV (listen host) and Ann (joiner);
# - s3: scene 3, CTF on arx_novena_ta; the POV and Bob and Cid (joiners).
#
# Usage, from the repo root, with a display and the client built (`bazel build //...`):
#   tools/capture/advent/18/scenes.sh [s12|s3|all]    (default all)
#
# Per scene: writes the config dirs generated/advent/18/config/<scene>_<client>/, starts the POV
# with --host, --ui-script <scene>_pov.uis and --ui-capture generated/advent/18/cap_<scene>,
# starts each helper with --connect after its delay, waits for the POV (helpers still running
# 10 s later are killed), checks cap_<scene>/capture.json (1536x1080, audio, repeated + dropped +
# unread at most 1 % of frames) and copies capture.mp4 to generated/advent/18/<scene>.mp4.
# Prints each mark's video_ms. Exits 1 on the first failure, naming the scene.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/18
out=generated/advent/18
helper_fps=30

source tools/capture/advent/config.sh

# set_key FILE KEY VALUE: replaces the line "KEY = ..." of FILE.
set_key() {
    grep -q "^$2 = " "$1" || { echo "scenes: $1 has no key $2" >&2; exit 1; }
    sed -i "s|^$2 = .*|$2 = $3|" "$1"
}

# client_config DIR NAME WIDTH HEIGHT: a config dir for one client; every domain is the player.*
# set advent_config writes, the HUD set is voice (voice_hud).
client_config() {
    local dir="$1"
    advent_config "$dir"
    voice_hud "$dir"
    printf '%s\n' "player = player" "game = player" "graphics = player" "sound = player" \
        "hud = voice" "input = player" "loadouts = player" "recording = player" \
        "server = player" > "$dir/active.cfg"
    set_key "$dir/player.player.cfg" player_name "$2"
    set_key "$dir/player.player.cfg" tutorial_completed true
    set_key "$dir/player.graphics.cfg" window_mode windowed
    set_key "$dir/player.graphics.cfg" window_width "$3"
    set_key "$dir/player.graphics.cfg" window_height "$4"
    set_key "$dir/player.graphics.cfg" ui_scale_percent 100
    set_key "$dir/player.graphics.cfg" render_mode 3d
    set_key "$dir/player.server.cfg" upnp false
    set_key "$dir/player.server.cfg" record_replays false
    set_key "$dir/player.game.cfg" third_3_enabled false
}

# helper_config DIR NAME: a helper joiner's config dir (1280x720, light rendering).
helper_config() {
    client_config "$1" "$2" 1280 720
    set_key "$1/player.graphics.cfg" max_render_fps "$helper_fps"
    set_key "$1/player.graphics.cfg" vsync false
    set_key "$1/player.graphics.cfg" mesh_quality low
}

# pov_config DIR KEY=VALUE...: the POV's config dir (1536x1080), server keys as given.
pov_config() {
    local dir="$1" pair
    shift
    client_config "$dir" tumi 1536 1080
    for pair in "$@"; do
        set_key "$dir/player.server.cfg" "${pair%%=*}" "${pair#*=}"
    done
}

# voice_hud DIR: writes DIR/voice.hud.cfg, ego with the chat and the voice menu kept. The chat
# element also draws the chat field, so without it typed lines (/bot, /ready) are never sent.
voice_hud() {
    sed -E -e 's/^(hud_element_[0-9]+ = )type=(ping|fps|debug_vectors|keymap|score|announce) .*/\1/' \
        -e 's/^(spectator_element_[0-9]+ = )type=(panel|bar|weapons|chat|crosshair|minimap|score|compass|announce|banner|match_strip) .*/\1/' \
        configs/pov.hud.cfg > "$1/voice.hud.cfg"
}

# run_scene SCENE PORT HELPER:DELAY_S...: launches the POV and the helpers, waits, checks, copies.
run_scene() {
    local scene="$1" port="$2"
    shift 2
    local cap="$out/cap_$scene" pov_status=0 spec name delay pid
    local -a pids=()
    rm -rf "$cap"
    ./play --config-dir "$out/config/${scene}_pov" --host \
        --ui-script "$here/${scene}_pov.uis" --ui-capture "$cap" > "$out/${scene}_pov.log" 2>&1 &
    local pov_pid=$!
    local started=0
    for spec in "$@"; do
        name="${spec%%:*}"
        delay="${spec#*:}"
        sleep $((delay - started))
        started=$delay
        ./play --config-dir "$out/config/${scene}_$name" --connect 127.0.0.1 --port "$port" \
            --ui-script "$here/${scene}_$name.uis" > "$out/${scene}_$name.log" 2>&1 &
        pids+=($!)
    done
    wait "$pov_pid" || pov_status=$?
    sleep 10
    for pid in "${pids[@]}"; do
        kill "$pid" 2> /dev/null || true
        wait "$pid" 2> /dev/null || true
    done
    if [[ $pov_status -ne 0 ]]; then
        echo "scenes: $scene: capture failed (exit $pov_status)"
        exit 1
    fi
    python3 - "$scene" "$cap/capture.json" <<'EOF'
import json
import sys

scene, path = sys.argv[1], sys.argv[2]
info = json.load(open(path))
checks = [("width", info["width"] == 1536), ("height", info["height"] == 1080),
          ("audio", info["audio"] is True)]
for key, ok in checks:
    if not ok:
        print(f"scenes: {scene}: {key} {info[key]}")
        sys.exit(1)
lost = info["repeated"] + info["dropped"] + info["unread"]
if lost * 100 > info["frames"]:
    print(f"scenes: {scene}: repeated+dropped+unread {lost} of {info['frames']} frames")
    sys.exit(1)
print(f"scenes: {scene}: frames {info['frames']} repeated {info['repeated']} "
      f"dropped {info['dropped']} unread {info['unread']} video_ms {info['video_ms']}")
for mark in info["marks"]:
    print(f"scenes: {scene}: mark {mark['text']} video_ms {mark['video_ms']}")
EOF
    cp "$cap/capture.mp4" "$out/$scene.mp4"
}

scene_s12() {
    pov_config "$out/config/s12_pov" map_path=ubd_drop game_mode=tdm team_count=2 \
        warmup_s=30 score_limit=50 bots=3 bot_team=1 net_port=7781
    helper_config "$out/config/s12_a" Ann
    run_scene s12 7781 a:2
}

scene_s3() {
    pov_config "$out/config/s3_pov" map_path=arx_novena_ta game_mode=ctf team_count=2 \
        warmup_s=600 bots=0 net_port=7782
    helper_config "$out/config/s3_b" Bob
    helper_config "$out/config/s3_c" Cid
    run_scene s3 7782 b:2 c:4
}

mkdir -p "$out"
case "${1:-all}" in
    s12) scene_s12 ;;
    s3) scene_s3 ;;
    all)
        scene_s12
        scene_s3
        ;;
    *)
        echo "usage: $0 [s12|s3|all]" >&2
        exit 2
        ;;
esac
