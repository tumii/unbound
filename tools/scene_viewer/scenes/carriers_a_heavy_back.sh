#!/usr/bin/env bash
# PLAN-weapon-carrier-arms, playtest step 1: a heavy with its default loadout, seen from behind at
# 200ms. Correct: chaingun S upright behind the backpack on the right, disc launcher M upright on
# the left, their top faces turned toward each other, each held by a pair of thin arms from the
# pack's sides (the small pair lower; the left member at the gun's bottom, the right member at its
# muzzle end), the
# mortar lying back over the left shoulder on a short thick arm, the utility arm on the pack's top
# right, the shotgun strapped along the right forearm, the sword along the left forearm. Wrong:
# weapons floating with no arm touching them, boxes inside each other or inside the body. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/carriers_a_heavy_back}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,shotgun,chaingun_s,disc_launcher_m,mortar,none \
    --camera back \
    --size 1280x720 \
    --at 200
