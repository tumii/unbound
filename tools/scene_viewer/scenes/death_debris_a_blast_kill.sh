#!/usr/bin/env bash
# PLAN-death-debris, criterion 10: a two-agent scene where one suit is killed by a blast. Agent 1
# (light, team 2) stands at x=5000mm; the ego (heavy, team 1, medium disc launcher) aims at it and
# fires at 600 ms (the first disc throws it to about x=7.9 m with 236 health left), aims again and
# fires at 2500 ms; the second disc kills it at 2550 ms (`event death 0 1` beside the disc's
# `event explosion`, same tick). At 1280x720 and 1920x1080, side view.
# The criterion's shots: 2550 (the frame of the death), 2750 (+200 ms), 3550 (+1 s), 5550 (+3 s),
# 6550 (+4 s), 7550 (+5 s). The scene viewer renders only at shot times and the debris memory
# resets after a gap above 1 s, so the other shots (2540, the frame before the death, which lets
# the renderer remember the suit, and the fill shots every 500 ms) keep the renderer's frames
# close enough together; they are not judged.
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
shots="2540,2550,2750,3050,3550,4050,4550,5050,5550,6050,6550,7050,7550"
for size in 1280x720 1920x1080; do
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${size}" \
        --agent "suit=light,team=2,x=5000" \
        --suit heavy \
        --ego-team 1 \
        --weapons "melee,shotgun,chaingun_s,disc_launcher_m,mortar,none" \
        --do "0:aim_at:1@0,0:switch:3@0,0:fire_hold:100@600,0:aim_at:1@2400,0:fire_hold:100@2500" \
        --camera side \
        --distance 9000 \
        --size "$size" \
        --at "$shots" \
        "$@"
done
