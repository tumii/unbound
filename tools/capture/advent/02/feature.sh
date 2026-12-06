#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/02/feature.mp4, the "Grab a flag" section (8.00 s, 1920x1080, 60 fps):
# three route bots (katabatic_ta, raindance_t1, dangerous_crossing_t2), each shown through its
# grab, fast-forwarded home and shown again at normal speed through its capture.
#
# Per route: scene_replay records the route bot's flag run as a server replay and writes its flag
# events; the run stops if the grab or capture time differs from the one the edit list and the
# camera track were cut for. The game then captures the span from 1.4 s before the grab to 0.6 s
# after the capture with the route's camera track (feature_<route>.track), mux.py joins frames
# and audio, and clip_edit cuts the three captures by feature_edit.json (raindance ends on a held
# still of a capture frame, taken just after its capture).
#
# The captures use a config directory of their own (generated/advent/02/config: the shipped
# defaults with self_view = high), so the picture does not depend on anyone's personal configs.
# Each capture opens a hidden window and needs a display. Everything is written under
# generated/advent/02/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/02
out=generated/advent/02
config="$out/config"

bazel build //tools/scene_replay:scene_replay //src/unbound/app:main

mkdir -p "$config"
cp configs/default.*.cfg configs/no.hud.cfg configs/pov.hud.cfg configs/video.hud.cfg "$config/"
for file in configs/default.*.cfg; do
    kind="${file#configs/default.}"
    sed 's/^self_view = .*/self_view = high/' "$file" > "$config/player.$kind"
done

# route <name> <grab_ms> <capture_ms>: the replay, the checked flag times, the capture, the mp4.
route() {
    local name="$1" grab="$2" capture="$3"
    bazel-bin/tools/scene_replay/scene_replay --out "$out/$name.ubreplay" \
        --map "$name" --mode ctf --route-agent "0=routes/$name.json" --viewer 0 \
        --until 100000 --digest "$out/$name.digest"
    local got_grab got_capture
    got_grab="$(sed -n 's/^flag t_ms=\([0-9]*\) kind=grabbed .*/\1/p' "$out/$name.digest")"
    got_capture="$(sed -n 's/^flag t_ms=\([0-9]*\) kind=captured .*/\1/p' "$out/$name.digest")"
    if [[ "$got_grab" != "$grab" || "$got_capture" != "$capture" ]]; then
        echo "feature: $name grabbed at '$got_grab' (cut for $grab)," \
            "captured at '$got_capture' (cut for $capture); shift feature_edit.json" \
            "and feature_$name.track" >&2
        exit 1
    fi
    rm -rf "$out/cap_$name"
    ./play --config-dir "$config" --replay "$out/$name.ubreplay" --capture "$out/cap_$name" \
        --capture-view third --capture-hud video --capture-track "$here/feature_$name.track" \
        --capture-from "$((grab - 1400))" --capture-to "$((capture + 600))"
    python3 tools/capture/mux.py "$out/cap_$name" "$out/$name.mp4"
}

route katabatic_ta 71400 94840
route raindance_t1 24970 43490
route dangerous_crossing_t2 39780 65090

python3 tools/clip_edit/edit.py "$here/feature_edit.json" "$out/feature.mp4"
