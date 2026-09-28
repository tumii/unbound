#!/usr/bin/env bash
# PLAN-held-weapon-poses: a medium suit swings its sword (fire@100; current slot 0 is the melee
# slot at spawn, as melee_pitch_a.sh relies on), seen from the top. The blade now starts at the
# left hand, which carries it through the arc; its tip reaches exactly as far as before (the sim's
# melee range). 150ms: near the left end of the 250ms swing; 220ms: past the centre; 300ms: at the
# right end, where the arm stretches. Correct: the left hand on the blade's rear end throughout.
# Wrong: the blade starting at the chest centre with no hand on it; a shorter reach than before.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hands_e_melee_left}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --weapons melee,pistol,chaingun_s,none,none,none \
    --camera top \
    --size 1280x720 \
    --do "fire@100" \
    --at 150,220,300
