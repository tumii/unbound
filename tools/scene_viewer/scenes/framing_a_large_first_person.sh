#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A heavy holds each large gun in first person on open ground: level at 500ms, 30 degrees up at
# 800ms. Correct: the gun sits left of and above the crosshair, the middle of the screen is free,
# and the gun can still be told apart. Wrong: it reaches toward the crosshair, or no gun is visible
# at the level look. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/framing_a_large_first_person}"
for gun in mortar chaingun_l disc_launcher_l shuriken_launcher_l impaler_l grenade_launcher_l boom_blaster; do
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$gun" --suit heavy \
        --weapons "sword,shotgun,chaingun_s,disc_launcher_m,$gun,none" --camera first \
        --size 1280x720 --map ubd_drop --spawn-xy 60000,0 --do "switch:4@0,look:0,30@600" --at 500,800
done
