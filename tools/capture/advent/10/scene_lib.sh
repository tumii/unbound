# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Sourced by the advent video-10 capture scripts; defines seven functions and runs nothing.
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
#
# scene10_frag_looks NAME VICTIM HALF_MM YAW0 PITCH0 EYE_X EYE_Y EYE_Z DUR_MS BLEND_MS: prints, two
#   lines per action for mapfile -t, the actions that make the viewer's first-person view follow
#   VICTIM's falling pieces after its death in $scene10_out/NAME.trace.
#   K = the scene ms (tick ns / 1e6 - 3010) of the first tick holding "event death <any> VICTIM";
#   the last "agent VICTIM" line at or before K gives tl (its tick's scene ms), x y z (fields 4-6)
#   and vx vy vz (fields 7-9, mm/s). Without such a death or line it prints
#   "SCRIPT: scene NAME: no death of VICTIM" to stderr and exits 1.
#   c(t) = (x + vx u, y + vy u, z + HALF_MM + vz u - 4905 u^2), u = (t + 10 - tl) / 1000 (one tick
#   ahead: a look key shows one tick later; 4905 = k_gravity / 2 in mm/s^2).
#   First "--do" "aim_point:<cx>,<cy>,<cz>@<K+10>" with c(K + 10) truncated to integer mm (it
#   releases the post-kill aim hold); then for t = K+10, K+20, ..., K+DUR_MS: "--do"
#   "look:<yaw>,<pitch>@<t>" with yc, pc the yaw and pitch in degrees from (EYE_X, EYE_Y, EYE_Z) to
#   c(t) (yaw atan2(dy, dx), pitch atan2(dz, hypot(dx, dy))), s = min(1, (t - K) / BLEND_MS),
#   w = s^2 (3 - 2 s), yaw = YAW0 + w * d with d = yc - YAW0 wrapped to (-180, 180], the result
#   wrapped to (-180, 180]; pitch = PITCH0 + w (pc - PITCH0); both printed %.2f.
#   YAW0/PITCH0 are the viewer's held view at K and EYE_* its eye point (measured for the scene).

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

scene10_frag_looks() {
    if ! awk -v victim="$2" -v half="$3" -v y0="$4" -v p0="$5" -v ex="$6" -v ey="$7" -v ez="$8" \
        -v dur="$9" -v blend="${10}" '
        function wrap(a) {
            while (a > 180) a -= 360
            while (a <= -180) a += 360
            return a
        }
        function at(t, i) {
            u = (t + 10 - tl) / 1000
            cx = x + vx * u; cy = y + vy * u; cz = z + half + vz * u - 4905 * u * u
        }
        done { next }
        $1 == "tick" { ms = $2 / 1e6 - 3010 }
        $1 == "agent" && $2 == victim { tl = ms; x = $4; y = $5; z = $6; vx = $7; vy = $8; vz = $9; seen = 1 }
        $1 == "event" && $2 == "death" && $4 == victim && seen { k = ms; done = 1 }
        END {
            if (!done) exit 1
            at(k + 10)
            printf "--do\naim_point:%d,%d,%d@%d\n", int(cx), int(cy), int(cz), k + 10
            pi = atan2(0, -1)
            for (t = k + 10; t <= k + dur; t += 10) {
                at(t)
                dx = cx - ex; dy = cy - ey; dz = cz - ez
                yc = atan2(dy, dx) * 180 / pi; pc = atan2(dz, sqrt(dx * dx + dy * dy)) * 180 / pi
                s = (t - k) / blend; if (s > 1) s = 1
                w = s * s * (3 - 2 * s)
                printf "--do\nlook:%.2f,%.2f@%d\n", wrap(y0 + w * wrap(yc - y0)), p0 + w * (pc - p0), t
            }
        }' "$scene10_out/$1.trace"; then
        echo "$scene10_script: scene $1: no death of $2" >&2
        exit 1
    fi
}
