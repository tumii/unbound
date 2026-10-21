#!/usr/bin/env bash
# The mesh-mode boots and foot-orb housings, each suit, 1280x720, mesh mode. Output:
# <out>/<suit>/<view>/ standing bare (`--weapons melee,none,none,none,none,none`) with views "heel"
# (body-frame camera behind, right and above the right heel), "side" (to the right of the right
# foot) and "front" (in front of the feet); then <out>/<suit>_jet/<camera>/ jetting straight down
# with the "back" and "side" cameras 3 m away.
# Correct: the boots read as solid armoured shoes, the medium's and heavy's clearly thicker than
# the light's; each heel orb sits low at the heel inside a team-coloured cup that grows out of the
# ankle and boot; the heavy's outer orb sits in a cup on the outer side of the foot; the flames
# fire straight down and out without touching a housing or a boot.
# Wrong: an orb floating behind the heel; a gap between housing and boot; a flame passing through
# a housing; a housing covering the orb's glowing dish. Over-corrected: a housing swallowing the
# whole orb; clown shoes (boot wider than the drawn foot); a housing as large as the boot.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/armor_feet}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

views=(
    "heel:600,-900,300:100,0,120"
    "side:1200,0,250:100,0,150"
    "front:300,1200,300:100,0,150"
)

for suit in light medium heavy; do
    for view in "${views[@]}"; do
        IFS=: read -r name camera_at look_at <<<"$view"
        "$V" --out "$out/$suit/$name" --suit "$suit" --suit-model mesh \
            --weapons "melee,none,none,none,none,none" --camera free --camera-frame body \
            --camera-at "$camera_at" --look-at "$look_at" --at 100 --size 1280x720 "$@"
    done
    for camera in back side; do
        "$V" --out "$out/${suit}_jet/$camera" --suit "$suit" --suit-model mesh --camera "$camera" \
            --distance 3000 --size 1280x720 --do "jet:800@0" --at 300 "$@"
    done
done
