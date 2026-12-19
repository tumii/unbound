# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Sourced by the advent video-19 capture scripts; defines nine functions and runs nothing.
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
# scene19_cap_hud: writes $scene19_out/config/cap.hud.cfg, ego.hud.cfg with its blank
#   hud_element_23 replaced by the offense voice-timer box of configs/default.hud.cfg (timers_o).
#   Exits 1 unless the file then has exactly one type=voice_timers line, printing
#   "SCRIPT: cap.hud.cfg has no voice_timers line". Run after scene19_setup.
#
# scene19_expect_step NAME AGENT DELTA FROM_MS TO_MS: the first change of AGENT's score in
#   $scene19_out/NAME.trace after its first score line: a line's recording ms is 10 x (number of
#   "tick " lines before it - 1). Passes when the change is DELTA and its ms lies in FROM_MS..TO_MS
#   (inclusive): writes "<ms> <delta>" to $scene19_out/NAME.step and prints
#   "SCRIPT: scene NAME: agent AGENT +<delta> at <ms> ms". Otherwise exits 1 with
#   "SCRIPT: scene NAME: agent AGENT steps <delta> at <ms> ms, expected DELTA in FROM_MS..TO_MS",
#   or "SCRIPT: scene NAME: agent AGENT has no score step" when the score never changes.
#
# scene19_expect_event_step NAME AGENT EVENT TAG DELTA FROM_MS TO_MS: AGENT's score step on the
#   tick of the first line of $scene19_out/NAME.trace equal to EVENT (a whole line, e.g.
#   "event death 2 9"): the AGENT score printed in that tick's block minus the last AGENT score
#   printed before that block (0 when the block prints none). A line's recording ms is
#   10 x (number of "tick " lines before it - 1). Passes when the step is DELTA and the tick's
#   ms lies in FROM_MS..TO_MS (inclusive): writes "<ms> <delta>" to $scene19_out/NAME.TAG.step
#   and prints "SCRIPT: scene NAME: TAG: agent AGENT +<delta> at <ms> ms". Otherwise exits 1
#   with "SCRIPT: scene NAME: TAG: agent AGENT steps <delta> at <ms> ms, expected DELTA in
#   FROM_MS..TO_MS", or "SCRIPT: scene NAME: TAG: no line 'EVENT'" when the trace has none.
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

scene19_cap_hud() {
    local timers="type=voice_timers name=timers_o anchor=top pivot=top-right offset=-8,80 size=220,40 timers=offense bg=#00000070 border=1 team_border=1 team_bg=1 font=13"
    local hud="$scene19_out/config/cap.hud.cfg"
    sed "s|^hud_element_23 = \$|hud_element_23 = $timers|" "$scene19_out/config/ego.hud.cfg" >"$hud"
    if (($(grep -c 'type=voice_timers' "$hud") != 1)); then
        echo "$scene19_script: cap.hud.cfg has no voice_timers line" >&2
        exit 1
    fi
}

scene19_expect_step() {
    local result
    result=$(awk -v a="$2" '
        $1 == "tick" { t++; next }
        $1 == "score" && $2 == a {
            if (!seen) { seen = 1; base = $3 }
            else if ($3 != base) { print 10 * (t - 1), $3 - base; exit }
        }' "$scene19_out/$1.trace")
    if [[ -z "$result" ]]; then
        echo "$scene19_script: scene $1: agent $2 has no score step" >&2
        exit 1
    fi
    local ms="${result% *}" delta="${result#* }"
    if ((delta != $3 || ms < $4 || ms > $5)); then
        echo "$scene19_script: scene $1: agent $2 steps $delta at $ms ms, expected $3 in $4..$5" >&2
        exit 1
    fi
    echo "$ms $delta" >"$scene19_out/$1.step"
    echo "$scene19_script: scene $1: agent $2 +$delta at $ms ms"
}

scene19_expect_event_step() {
    local result
    result=$(awk -v a="$2" -v ev="$3" '
        $1 == "tick" {
            if (found) { print 10 * (found - 1), step; done = 1; exit }
            t++; next
        }
        !found && $0 == ev { found = t; base = last; step = 0; next }
        $1 == "score" && $2 == a {
            if (found) step = $3 - base
            else last = $3
        }
        END { if (found && !done) print 10 * (found - 1), step }' "$scene19_out/$1.trace")
    if [[ -z "$result" ]]; then
        echo "$scene19_script: scene $1: $4: no line '$3'" >&2
        exit 1
    fi
    local ms="${result% *}" delta="${result#* }"
    if ((delta != $5 || ms < $6 || ms > $7)); then
        echo "$scene19_script: scene $1: $4: agent $2 steps $delta at $ms ms, expected $5 in $6..$7" >&2
        exit 1
    fi
    echo "$ms $delta" >"$scene19_out/$1.$4.step"
    echo "$scene19_script: scene $1: $4: agent $2 +$delta at $ms ms"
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
