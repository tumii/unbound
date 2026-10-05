#!/usr/bin/env bash
# PLAN-thruster-orbs, the slim pack: every suit from behind and the side, 2 m away, mid detail
# (--suit-model body), only the melee slot (every suit needs it), shot at 100, at 1280x720 and
# 1920x1080. Output: <out>/<suit>_<size>/<camera>/.
# Correct: a slim rounded slab in the undersuit tone on the back, narrower at the bottom, its bottom
# edge on the inner mains, its top at the trapezius, its front on the lower back.
# Wrong: a thick or floating pack; an orb inside it.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/thruster_orbs/thruster_orbs_c_pack}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    for size in 1280x720 1920x1080; do
        for camera in back side; do
            "$V" --out "$out/${suit}_${size}/$camera" --suit "$suit" --suit-model body \
                --camera "$camera" --distance 2000 --size "$size" \
                --weapons melee,none,none,none,none,none --at 100 "$@"
        done
    done
done
