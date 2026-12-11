# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Sourced by the advent video-07 capture scripts; defines five functions and runs nothing.
#
# scene07_setup SCRIPT: prepares a video-07 script run.
#   cds to the repo root, sources tools/capture/advent/config.sh, sets scene07_script=SCRIPT (the
#   name in failure messages), scene07_here=tools/capture/advent/07 and
#   scene07_out=generated/advent/07, builds scene_replay and the game, and writes the config dir
#   $scene07_out/config: advent_config alone (the default, "advanced" bindings).
#
# scene07_run NAME ARGS...: runs scene_replay on ubdev_ski_school with viewer 0 and ARGS, writing
#   $scene07_out/NAME.replay.ubd, NAME.digest and NAME.trace.
#
# scene07_expect_trace NAME LINE: exits 1 unless $scene07_out/NAME.trace has the line LINE.
#   On failure it prints "SCRIPT: scene NAME: expected 'LINE'" to stderr.
#
# scene07_capture NAME SCENE TRACK FROM TO HUD SIZE CONFIG: removes $scene07_out/cap_NAME, captures
#   the replay of scene SCENE through $scene07_here/TRACK.track.ubd from FROM to TO ms with HUD set
#   HUD, frame size SIZE and config dir $scene07_out/CONFIG, and muxes it to
#   $scene07_out/NAME.mp4. Needs a display.
#
# scene07_looks NAME FROM TO [PREFIX]: prints, two lines per look, --do and
#   <PREFIX>look:<yaw>,0@<t>. There is one look for each block k of $scene07_out/NAME.trace whose
#   scene time t = 10*(k+1) is a multiple of 50 within [FROM, TO]. yaw = atan2(vy, vx) of agent 0's
#   line in that block, in degrees, printed %.1f. For mapfile -t.

scene07_setup() {
    cd "$(git rev-parse --show-toplevel)"
    source tools/capture/advent/config.sh
    scene07_script="$1"
    scene07_here=tools/capture/advent/07
    scene07_out=generated/advent/07
    bazel build //tools/scene_replay:scene_replay //src/unbound/app:main
    advent_config "$scene07_out/config"
}

scene07_run() {
    local name="$1"
    shift
    bazel-bin/tools/scene_replay/scene_replay --out "$scene07_out/$name.replay.ubd" \
        --digest "$scene07_out/$name.digest" --trace "$scene07_out/$name.trace" \
        --map ubdev_ski_school --viewer 0 "$@"
}

scene07_expect_trace() {
    if ! grep -qxF -- "$2" "$scene07_out/$1.trace"; then
        echo "$scene07_script: scene $1: expected '$2'" >&2
        exit 1
    fi
}

scene07_capture() {
    rm -rf "$scene07_out/cap_$1"
    ./play --config-dir "$scene07_out/$8" --replay "$scene07_out/$2.replay.ubd" \
        --capture "$scene07_out/cap_$1" --capture-hud "$6" --capture-size "$7" \
        --capture-track "$scene07_here/$3.track.ubd" --capture-from "$4" --capture-to "$5"
    python3 tools/capture/mux.py "$scene07_out/cap_$1" "$scene07_out/$1.mp4"
}

scene07_looks() {
    awk -v from="$2" -v to="$3" -v prefix="${4:-}" '
        BEGIN { r = 180 / 3.141592653589793; k = -1 }
        $1 == "tick" { k++; t = (k + 1) * 10 }
        $1 == "agent" && $2 == 0 && t % 50 == 0 && t >= from && t <= to {
            printf "--do\n%slook:%.1f,0@%d\n", prefix, atan2($8, $7) * r, t
        }' "$scene07_out/$1.trace"
}
