#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The slim pack: every suit from behind and the side, 2 m away, mid detail (--suit-model body), only
# the melee slot (the viewer rejects a loadout without one: validateLoadout), shot at 100, at
# 1280x720 only. Output: <out>/<suit>_<size>/<camera>/.
# Correct: a slim rounded slab in the undersuit tone on the back, narrower at the bottom, its top at
# the trapezius, its front on the lower back; the bottom-row mains behind its lower edge with their
# tops at belt height; in mesh mode each orb held by one plain stalk into the body.
# Wrong: a thick or floating pack; a pan, yoke or strut; an orb floating more than a ball's width
# off the body on a long bare stalk (except the heavy's rear pair, a ball behind the bottom row).
# Known: on the medium the small stowed gun may sit inside the medium stowed gun.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/thruster_orbs/thruster_orbs_c_pack"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    for size in 1280x720; do
        for camera in back side; do
            "$V" --out "$out/${suit}_${size}/$camera" --suit "$suit" --suit-model body \
                --camera "$camera" --distance 2000 --size "$size" \
                --weapons sword,none,none,none,none,none --at 100 "$@"
        done
    done
done
