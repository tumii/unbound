#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A heavy (default loadout; it spawns with the mortar drawn, so the shotgun is drawn at 0; back and
# side views at 600ms, once the hang has settled). Correct: the utility arm rises from the pack
# top, runs back and hangs its long segment down and back behind the guns; the two guns point straight back from the pack, the
# small one low, the medium one high, each held by its two tubes from the pack's sides. The mortar
# hangs muzzle up from the short two-segment arm held straight back from the pack's top left.
# Wrong: any arm or gun through another gun or the body; a tube through the pack or a gun.
# Over-corrected: the arm's tail sticking out a metre behind the suit.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_a_idle_heavy}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/back" \
    --suit heavy \
    --camera back \
    --size 1280x720 \
    --do switch:1@0 \
    --at 600

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/side" \
    --suit heavy \
    --camera side \
    --size 1280x720 \
    --do switch:1@0 \
    --at 600
