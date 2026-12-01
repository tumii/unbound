#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-09-28-19 Human arm and hand pose test/doc nits
# A medium suit draws its sword (switch:0 at 0 ms; the spawn slot is a gun) and swings it once the
# 150 ms switch is over (fire@300), seen from the top. The blade starts at the left hand, which
# carries it through the 250 ms arc from the left end toward the right end; its tip reaches exactly
# the sim's melee range. The five frames sample the swing at about 0, 20, 35, 50 and 80 % of its
# progress: 310 ms at the left end, just after the swing starts; 350 and 390 ms sweeping toward the
# front; 430 ms straight ahead; 500 ms well right of centre. Correct: in every frame the left hand
# on the blade's rear end, the tip at the same distance from the suit.
# Wrong: the blade starting at the chest centre with no hand on it; a reach shorter than the sim's
# melee range; a gun spinning instead of a sword swinging. Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hands_e_melee_left}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --weapons sword,pistol,chaingun_s,none,none,none \
    --camera top \
    --size 1280x720 \
    --do "switch:0@0,fire@300" \
    --at 310,350,390,430,500
