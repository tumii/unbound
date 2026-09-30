#!/usr/bin/env bash
# PLAN-death-debris, criterion 10: a two-agent scene where one suit is killed by a blast. Agent 1
# (light, team 2) stands at x=5000mm; the ego (heavy, team 1, medium disc launcher) faces +x, aims
# at it and fires at 600 ms (the first disc throws it to about x=7.9 m with 236 health left), aims
# again and fires at 2500 ms; the second disc kills it (`event death 0 1` beside the disc's `event
# explosion` at world tick 2550 ms). A shot named N shows the world after the step that starts at
# N, i.e. world tick N + 10 ms, so the death frame is shot 2540. Front camera at 13 m: it stands
# on +x beyond the victim looking back at the ego, so the victim's death point (about x=7.6 m) is
# in the middle of the frame, in front of the ego. At 1280x720 and 1920x1080.
# The criterion's shots: 2540 (the frame of the death), 2740 (+200 ms), 3540 (+1 s), 5540 (+3 s),
# 6540 (+4 s), 7540 (+5 s). The scene viewer renders only at shot times and the debris memory
# resets after a gap above 1 s, and a suit falls apart only when the renderer drew it on an earlier
# frame, so the other shots (2530, the last frame with the victim alive, and the fill shots every
# 500 ms) keep the renderer's frames connected; they are not judged.
# Correct: the pieces are recognisably the suit's parts, fly away from the blast, lie on the
# ground at +1 s and +3 s, are faint at +4 s and gone at +5 s. Wrong: pieces sinking into the
# ground, hanging in the air, a second burst, pieces at +5 s.
# Extra arguments after the output directory go to the scene viewer (`--death-debris off` shows
# the body simply vanishing). Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/death_debris_a_blast_kill}"
shift || true
shots="2530,2540,2740,3040,3540,4040,4540,5040,5540,6040,6540,7040,7540"
for size in 1280x720 1920x1080; do
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${size}" \
        --agent "suit=light,team=2,x=5000" \
        --suit heavy \
        --ego-team 1 \
        --weapons "melee,shotgun,chaingun_s,disc_launcher_m,mortar,none" \
        --do "0:aim_at:1@0,0:switch:3@0,0:fire_hold:100@600,0:aim_at:1@2400,0:fire_hold:100@2500" \
        --camera front \
        --distance 13000 \
        --size "$size" \
        --at "$shots" \
        "$@"
done
