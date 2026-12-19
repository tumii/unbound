# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Sourced by the advent video-19 capture scripts; defines six functions and runs nothing.
#
# scene19_setup SCRIPT: prepares a video-19 script run.
#   cds to the repo root, sources tools/capture/advent/config.sh, sets scene19_script=SCRIPT (the
#   name in failure messages), scene19_here=tools/capture/advent/19 and
#   scene19_out=generated/advent/19, builds scene_replay and the game, and writes the config dir
#   $scene19_out/config with advent_config.
#
# scene19_run NAME ARGS...: runs scene_replay with ARGS (the map included), writing
#   $scene19_out/NAME.replay.ubd, NAME.digest and NAME.trace.
#
# scene19_expect_trace NAME LINE: exits 1 unless $scene19_out/NAME.trace has the line LINE.
#   On failure it prints "SCRIPT: scene NAME: expected 'LINE'" to stderr.
#
# scene19_expect_start_z NAME AGENT MIN_MM: exits 1 unless the z (6th field) of the first
#   "agent AGENT " line of $scene19_out/NAME.trace is greater than MIN_MM. On failure it prints
#   "SCRIPT: scene NAME: agent AGENT starts at z <z>, not above MIN_MM" to stderr.
#
# scene19_capture NAME SCENE TRACK FROM TO HUD: removes $scene19_out/cap_NAME, captures the replay of
#   scene SCENE through $scene19_here/TRACK.track.ubd from FROM to TO ms with HUD set HUD, frame
#   size 1536x1080 and config dir $scene19_out/config, and muxes it to $scene19_out/NAME.mp4.
#   Needs a display.
#
# scene19_still NAME MS: writes the frame at MS ms of $scene19_out/NAME.mp4 to
#   $scene19_out/stills/NAME_MS.png.

scene19_setup() {
    cd "$(git rev-parse --show-toplevel)"
    source tools/capture/advent/config.sh
    scene19_script="$1"
    scene19_here=tools/capture/advent/19
    scene19_out=generated/advent/19
    bazel build //tools/scene_replay:scene_replay //src/unbound/app:main
    advent_config "$scene19_out/config"
}

scene19_run() {
    local name="$1"
    shift
    bazel-bin/tools/scene_replay/scene_replay --out "$scene19_out/$name.replay.ubd" \
        --digest "$scene19_out/$name.digest" --trace "$scene19_out/$name.trace" "$@"
}

scene19_expect_trace() {
    if ! grep -qxF -- "$2" "$scene19_out/$1.trace"; then
        echo "$scene19_script: scene $1: expected '$2'" >&2
        exit 1
    fi
}

scene19_expect_start_z() {
    local z
    z=$(awk -v a="$2" '$1 == "agent" && $2 == a { print $6; exit }' "$scene19_out/$1.trace")
    if [[ -z "$z" ]] || ((z <= $3)); then
        echo "$scene19_script: scene $1: agent $2 starts at z $z, not above $3" >&2
        exit 1
    fi
}

scene19_capture() {
    rm -rf "$scene19_out/cap_$1"
    ./play --config-dir "$scene19_out/config" --replay "$scene19_out/$2.replay.ubd" \
        --capture "$scene19_out/cap_$1" --capture-hud "$6" --capture-size 1536x1080 \
        --capture-track "$scene19_here/$3.track.ubd" --capture-from "$4" --capture-to "$5"
    python3 tools/capture/mux.py "$scene19_out/cap_$1" "$scene19_out/$1.mp4"
}

scene19_still() {
    mkdir -p "$scene19_out/stills"
    ffmpeg -y -loglevel error -ss "$(printf '%d.%03d' $(($2 / 1000)) $(($2 % 1000)))" \
        -i "$scene19_out/$1.mp4" -frames:v 1 "$scene19_out/stills/$1_$2.png"
}
