# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Sourced by the advent video-08 capture scripts; defines five functions and runs nothing.
#
# scene08_setup SCRIPT: prepares a video-08 script run.
#   cds to the repo root, sources tools/capture/advent/config.sh, sets scene08_script=SCRIPT (the
#   name in failure messages), scene08_here=tools/capture/advent/08 and
#   scene08_out=generated/advent/08, builds scene_replay and the game, and writes the config dir
#   $scene08_out/config: advent_config alone (the default, "advanced" bindings).
#
# scene08_run NAME ARGS...: runs scene_replay on the map $scene08_map (dangerous_crossing_t1 when
#   unset or empty) with viewer 0 and ARGS, writing $scene08_out/NAME.replay.ubd, NAME.digest and
#   NAME.trace. A script sets scene08_map before the runs that need another map.
#
# scene08_expect_trace NAME LINE: exits 1 unless $scene08_out/NAME.trace has the line LINE.
#   On failure it prints "SCRIPT: scene NAME: expected 'LINE'" to stderr.
#
# scene08_capture NAME SCENE TRACK FROM TO HUD SIZE CONFIG: removes $scene08_out/cap_NAME, captures
#   the replay of scene SCENE through $scene08_here/TRACK.track.ubd from FROM to TO ms with HUD set
#   HUD, frame size SIZE and config dir $scene08_out/CONFIG, and muxes it to
#   $scene08_out/NAME.mp4. Needs a display.
#
# scene08_sweep Y0 P0 Y1 P1 FROM TO [PREFIX]: prints, two lines per look, --do and
#   <PREFIX>look:<yaw>,<pitch>@<t> for every t = FROM, FROM + 10, ..., TO: yaw = Y0 + (Y1 - Y0) w,
#   pitch = P0 + (P1 - P0) w, w = s^2 (3 - 2 s), s = (t - FROM) / (TO - FROM) (s = 1 when
#   FROM == TO), both printed %.2f. FROM and TO are multiples of 10 with FROM <= TO. For mapfile -t.
#   The turn eases in and out; the yaw goes from Y0 to Y1 the way the numbers run (no wrap).

scene08_setup() {
    cd "$(git rev-parse --show-toplevel)"
    source tools/capture/advent/config.sh
    scene08_script="$1"
    scene08_here=tools/capture/advent/08
    scene08_out=generated/advent/08
    bazel build //tools/scene_replay:scene_replay //src/unbound/app:main
    advent_config "$scene08_out/config"
}

scene08_run() {
    local name="$1"
    shift
    bazel-bin/tools/scene_replay/scene_replay --out "$scene08_out/$name.replay.ubd" \
        --digest "$scene08_out/$name.digest" --trace "$scene08_out/$name.trace" \
        --map "${scene08_map:-dangerous_crossing_t1}" --viewer 0 "$@"
}

scene08_expect_trace() {
    if ! grep -qxF -- "$2" "$scene08_out/$1.trace"; then
        echo "$scene08_script: scene $1: expected '$2'" >&2
        exit 1
    fi
}

scene08_capture() {
    rm -rf "$scene08_out/cap_$1"
    ./play --config-dir "$scene08_out/$8" --replay "$scene08_out/$2.replay.ubd" \
        --capture "$scene08_out/cap_$1" --capture-hud "$6" --capture-size "$7" \
        --capture-track "$scene08_here/$3.track.ubd" --capture-from "$4" --capture-to "$5"
    python3 tools/capture/mux.py "$scene08_out/cap_$1" "$scene08_out/$1.mp4"
}

scene08_sweep() {
    awk -v y0="$1" -v p0="$2" -v y1="$3" -v p1="$4" -v t0="$5" -v t1="$6" -v pre="${7:-}" 'BEGIN {
        for (t = t0; t <= t1; t += 10) {
            s = (t1 == t0) ? 1 : (t - t0) / (t1 - t0); w = s * s * (3 - 2 * s)
            printf "--do\n%slook:%.2f,%.2f@%d\n", pre, y0 + (y1 - y0) * w, p0 + (p1 - p0) * w, t
        } }'
}
