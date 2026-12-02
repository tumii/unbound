#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A medium suit with a small and a medium impaler. The medium impaler is drawn at spawn (the default
# spawn slot), so at 50 ms only the small one rests with its limbs folded back along its spine while
# the medium one is held open. The small impaler is switched in at 100 ms (slot 2) and unfolds while
# it comes to the hands (150 and 200 ms mid-switch, 250 ms held open); over the same switch the
# medium one returns to its rest and folds (100 to about 250 ms). It fires its two-round magazine
# (fire@400..550; one shot per 150 ms cooldown), so the 650 ms magazine reload
# (magazineReload(k_impaler_s)) starts at about 550 ms: 650 ms is in its first 20 % (limbs folding
# in), 750 and 875 ms in its folded middle (875 ms about its midpoint), and 1300 ms after it ends
# (limbs open again).
# Correct: folded limbs at rest; the hands on the thin spine; the limbs folding in, staying folded,
# then opening smoothly. Wrong: limbs sticking out at rest; the hands below the spine; limbs popping.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/fold_a_impaler}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --weapons sword,pistol,impaler_s,impaler_m,none,none \
    --camera side \
    --size 1280x720 \
    --do "switch:2@100,fire@400,fire@450,fire@500,fire@550" \
    --at 50,150,200,250,650,750,875,1300
