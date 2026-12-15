# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Sourced by the advent video-10 capture scripts; defines six functions and runs nothing.
#
# scene10_setup SCRIPT: prepares a video-10 script run.
#   cds to the repo root, sources tools/capture/advent/config.sh, sets scene10_script=SCRIPT (the
#   name in failure messages), scene10_here=tools/capture/advent/10 and
#   scene10_out=generated/advent/10, builds scene_replay and the game, and writes the config dir
#   $scene10_out/config: advent_config alone (the default, "advanced" bindings).
#
# scene10_run NAME ARGS...: runs scene_replay on the map $scene10_map (ubd_stalactite_s when
#   unset or empty) with viewer 0 and ARGS, writing $scene10_out/NAME.replay.ubd, NAME.digest and
#   NAME.trace. A script sets scene10_map before the runs that need another map.
#
# scene10_expect_trace NAME LINE: exits 1 unless $scene10_out/NAME.trace has the line LINE.
#   On failure it prints "SCRIPT: scene NAME: expected 'LINE'" to stderr.
#
# scene10_no_fire_after NAME MS: exits 1 unless no "event fire 0 ..." line of
#   $scene10_out/NAME.trace comes after a "tick" line with scene ms (ns / 1e6 - 3010) above MS.
#   On failure it prints "SCRIPT: scene NAME: fire after MS" to stderr.
#
# scene10_capture NAME SCENE TRACK FROM TO HUD SIZE CONFIG: removes $scene10_out/cap_NAME, captures
#   the replay of scene SCENE through $scene10_here/TRACK.track.ubd from FROM to TO ms with HUD set
#   HUD, frame size SIZE and config dir $scene10_out/CONFIG, and muxes it to
#   $scene10_out/NAME.mp4. Needs a display.
#
# scene10_sweep Y0 P0 Y1 P1 FROM TO [PREFIX]: prints, two lines per look, --do and
#   <PREFIX>look:<yaw>,<pitch>@<t> for every t = FROM, FROM + 10, ..., TO: yaw = Y0 + (Y1 - Y0) w,
#   pitch = P0 + (P1 - P0) w, w = s^2 (3 - 2 s), s = (t - FROM) / (TO - FROM) (s = 1 when
#   FROM == TO), both printed %.2f. FROM and TO are multiples of 10 with FROM <= TO. For mapfile -t.
#   The turn eases in and out; the yaw goes from Y0 to Y1 the way the numbers run (no wrap).

scene10_setup() {
    cd "$(git rev-parse --show-toplevel)"
    source tools/capture/advent/config.sh
    scene10_script="$1"
    scene10_here=tools/capture/advent/10
    scene10_out=generated/advent/10
    bazel build //tools/scene_replay:scene_replay //src/unbound/app:main
    advent_config "$scene10_out/config"
}

scene10_run() {
    local name="$1"
    shift
    bazel-bin/tools/scene_replay/scene_replay --out "$scene10_out/$name.replay.ubd" \
        --digest "$scene10_out/$name.digest" --trace "$scene10_out/$name.trace" \
        --map "${scene10_map:-ubd_stalactite_s}" --viewer 0 "$@"
}

scene10_expect_trace() {
    if ! grep -qxF -- "$2" "$scene10_out/$1.trace"; then
        echo "$scene10_script: scene $1: expected '$2'" >&2
        exit 1
    fi
}

scene10_no_fire_after() {
    if ! awk -v ms="$2" '$1 == "tick" { late = ($2 / 1e6 - 3010 > ms) }
        late && $1 == "event" && $2 == "fire" && $3 == "0" { bad = 1 }
        END { exit bad }' "$scene10_out/$1.trace"; then
        echo "$scene10_script: scene $1: fire after $2" >&2
        exit 1
    fi
}

scene10_capture() {
    rm -rf "$scene10_out/cap_$1"
    ./play --config-dir "$scene10_out/$8" --replay "$scene10_out/$2.replay.ubd" \
        --capture "$scene10_out/cap_$1" --capture-hud "$6" --capture-size "$7" \
        --capture-track "$scene10_here/$3.track.ubd" --capture-from "$4" --capture-to "$5"
    python3 tools/capture/mux.py "$scene10_out/cap_$1" "$scene10_out/$1.mp4"
}

scene10_sweep() {
    awk -v y0="$1" -v p0="$2" -v y1="$3" -v p1="$4" -v t0="$5" -v t1="$6" -v pre="${7:-}" 'BEGIN {
        for (t = t0; t <= t1; t += 10) {
            s = (t1 == t0) ? 1 : (t - t0) / (t1 - t0); w = s * s * (3 - 2 * s)
            printf "--do\n%slook:%.2f,%.2f@%d\n", pre, y0 + (y1 - y0) * w, p0 + (p1 - p0) * w, t
        } }'
}
