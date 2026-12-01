#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A heavy with its default loadout, seen from behind at 200ms. Correct: chaingun S pointing straight
# back from the lower pack, disc launcher M pointing straight back from the upper pack, both with the
# grip to the right, each held by two tubes from the pack's sides (the right tube at the gun's rear,
# the left tube on the barrel behind the muzzle), the mortar hanging down and back from the short
# two-segment arm on the pack's top left, the utility arm on the pack's top right with its forearm
# hanging back, the shotgun strapped along the right forearm, the sword along the left forearm.
# Wrong: weapons floating with no tube touching them, boxes inside each other or inside the body.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/carriers_a_heavy_back}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons sword,shotgun,chaingun_s,disc_launcher_m,mortar,none \
    --camera back \
    --size 1280x720 \
    --at 200
