#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A two-agent scene where one suit is killed by a blast. Agent 1 (light, team 2) stands at x=5000mm;
# the ego (heavy, team 1, medium disc launcher) faces +x and fires an aimed disc at it at 600, 2500,
# 4500 and 6500 ms until one kills it (the first throws it back and a later one kills it; the extra
# shots keep the kill inside the run if the tuning changes, and a disc fired after the death hits
# nothing). Front camera at 13 m: it stands on +x beyond the victim looking back at the ego, so the
# victim's death point is in the middle of the frame, in front of the ego. At 1280x720 and
# 1920x1080. The scene viewer renders only at shot times; the debris memory resets after a gap above
# 1 s, and a suit falls apart only when an earlier rendered frame drew it. So the shots start before
# any death can happen and run every 100 ms: the frame before the death is always rendered. A shot
# named N shows the world after the step starting at N (world tick N + 10 ms). The judged shots: the
# first shot without the victim (the death frame, D), then D + 200 ms, D + 1 s, D + 3 s, D + 4 s and
# D + 5 s; every other shot only keeps the frames connected.
# Correct: the pieces are recognisably the suit's parts, fly away from the blast, lie on the
# ground at +1 s and +3 s, are faint at +4 s and gone at +5 s. Wrong: pieces sinking into the
# ground, hanging in the air, a second burst, pieces at +5 s.
# Extra arguments after the output directory go to the scene viewer (`--death-debris off` shows
# the body simply vanishing). Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/death_debris_a_blast_kill"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
shots="$(seq -s, 500 100 12000)"
for size in 1280x720 1920x1080; do
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${size}" \
        --map flat \
        --agent "suit=light,team=2,x=5000" \
        --suit heavy \
        --ego-team 1 \
        --weapons "sword,shotgun,chaingun_s,disc_launcher_m,mortar,none" \
        --do "0:aim_at:1@0,0:switch:3@0,0:fire_hold:100@600,0:aim_at:1@2400,0:fire_hold:100@2500,0:aim_at:1@4400,0:fire_hold:100@4500,0:aim_at:1@6400,0:fire_hold:100@6500" \
        --camera front \
        --distance 13000 \
        --size "$size" \
        --at "$shots" \
        "$@"
done
