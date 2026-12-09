#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The melee slot's second weapon -- same range/arc/swing/cooldown as the blade, but drawn in
# unbound/common/weapon/projectile_palette.hpp's k_shock_color cyan (render/visuals.hpp's
# meleeBladeColor) instead of the sword's grey, both for the blade box itself and the swing's own
# fading trail slabs. Ego (light, team 1) equips the shock baton in its melee slot (`--weapons
# shock_baton`); agent 1 (light, team 2, a valid melee target -- damageLands needs a different team)
# stands 1500mm ahead, inside the baton's own 2500mm range (unbound/common/weapon/melee_table.hpp).
# The ego aims
# at agent 1 the whole scene (`aim_at:1@0`, so the swing plane and blade both orient toward it) and
# commits a swing at 100ms (`fire@100`, current_slot 0 is the melee slot already, same as
# melee_pitch_a.sh -- no `switch` needed). 220ms samples the swing mid-arc (100ms commit + roughly
# half of the 250ms swing, tick-aligned to the 100Hz step like every other scene's own sample points
# -- the arithmetic 225 is not a real tick and silently yields no screenshot at all). side, distance
# 4200 (matches melee_pitch_a.sh): the world x-axis (the ego's own forward, and where agent 1 sits)
# reads left-to-right across the frame, so both the ego and its target are in shot together with the
# blade's own sweep visible between them. Wrong: the blade or its trail reading grey (the sword's
# own colour) instead of cyan; agent 1 out of frame or behind the ego. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary (never builds it itself; run
# it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/shock_baton_a}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map flat \
    --suit light --ego-team 1 \
    --weapons shock_baton \
    --agent "suit=light,team=2,x=1500,y=0" \
    --do "aim_at:1@0,fire@100" \
    --camera side \
    --distance 4200 \
    --size 1280x720 \
    --at 220
