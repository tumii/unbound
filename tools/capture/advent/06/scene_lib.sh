# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Sourced by the advent video-06 capture scripts; defines four functions and runs nothing.
#
# scene06_setup SCRIPT: prepares a video-06 script run.
#   cds to the repo root, sources tools/capture/advent/config.sh, sets scene06_script=SCRIPT (the
#   name in failure messages), scene06_here=tools/capture/advent/06 and
#   scene06_out=generated/advent/06, builds scene_replay and the game, and writes two config dirs:
#   - $scene06_out/config: advent_config alone (the default, "advanced" bindings);
#   - $scene06_out/config_simple: advent_config, then the "simplified" key scheme in its
#     default.input.cfg and player.input.cfg (bind_up_jump_jet = Mouse Right; bind_jet,
#     bind_up_jump, bind_ski_down, bind_up and bind_down empty; bind_ski = Space;
#     jet_down_enabled = false, attach_mode = hold, attach_with_ski = true).
#
# scene06_run NAME ARGS...: runs scene_replay on katabatic_t2 with viewer 0 and ARGS, writing
#   $scene06_out/NAME.replay.ubd, NAME.digest and NAME.trace.
#
# scene06_expect NAME LINE: exits 1 unless a line of $scene06_out/NAME.digest starts with LINE.
# scene06_expect_trace NAME LINE: exits 1 unless $scene06_out/NAME.trace has the line LINE.
#   On failure both print "SCRIPT: scene NAME: expected 'LINE'" to stderr.
#
# scene06_capture NAME SCENE TRACK FROM TO HUD SIZE CONFIG: removes $scene06_out/cap_NAME, captures
#   the replay of scene SCENE through $scene06_here/TRACK.track.ubd from FROM to TO ms with HUD set
#   HUD, frame size SIZE and config dir $scene06_out/CONFIG, and muxes it to
#   $scene06_out/NAME.mp4. Needs a display.

scene06_setup() {
    local file
    cd "$(git rev-parse --show-toplevel)"
    source tools/capture/advent/config.sh
    scene06_script="$1"
    scene06_here=tools/capture/advent/06
    scene06_out=generated/advent/06
    bazel build //tools/scene_replay:scene_replay //src/unbound/app:main
    advent_config "$scene06_out/config"
    advent_config "$scene06_out/config_simple"
    for file in "$scene06_out/config_simple/default.input.cfg" \
        "$scene06_out/config_simple/player.input.cfg"; do
        sed -E -i \
            -e 's/^bind_up_jump_jet = .*/bind_up_jump_jet = Mouse Right/' \
            -e 's/^bind_(jet|up_jump|ski_down|up|down) = .*/bind_\1 = /' \
            -e 's/^bind_ski = .*/bind_ski = Space/' \
            -e 's/^jet_down_enabled = .*/jet_down_enabled = false/' \
            -e 's/^attach_mode = .*/attach_mode = hold/' \
            -e 's/^attach_with_ski = .*/attach_with_ski = true/' \
            "$file"
    done
}

scene06_run() {
    local name="$1"
    shift
    bazel-bin/tools/scene_replay/scene_replay --out "$scene06_out/$name.replay.ubd" \
        --digest "$scene06_out/$name.digest" --trace "$scene06_out/$name.trace" \
        --map katabatic_t2 --viewer 0 "$@"
}

scene06_expect() {
    if ! awk -v want="$2" 'index($0, want) == 1 { found = 1 } END { exit !found }' \
        "$scene06_out/$1.digest"; then
        echo "$scene06_script: scene $1: expected '$2'" >&2
        exit 1
    fi
}

scene06_expect_trace() {
    if ! grep -qxF -- "$2" "$scene06_out/$1.trace"; then
        echo "$scene06_script: scene $1: expected '$2'" >&2
        exit 1
    fi
}

scene06_capture() {
    rm -rf "$scene06_out/cap_$1"
    ./play --config-dir "$scene06_out/$8" --replay "$scene06_out/$2.replay.ubd" \
        --capture "$scene06_out/cap_$1" --capture-hud "$6" --capture-size "$7" \
        --capture-track "$scene06_here/$3.track.ubd" --capture-from "$4" --capture-to "$5"
    python3 tools/capture/mux.py "$scene06_out/cap_$1" "$scene06_out/$1.mp4"
}
