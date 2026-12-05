#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The mortar is a unique weapon -- cooldown 1.8s, unrated (no size x profile dps target/deviation
# shown for it, same as the railgun). A heavy with the mortar in the large slot fires once at 100ms
# and again at 1900ms (100ms + the full 1.8s cooldown) -- the earliest tick a semi-auto weapon's own
# cooldown-gated fire_requested check lets a second press through. Side camera, far enough back to
# keep the freshly-launched shell (100mm/ms muzzle speed) in frame at both sample times. 150ms: the
# first shell, 50ms into flight. 1950ms: the second shell, also 50ms into flight -- same look, 1.8s
# apart, proving the weapon fires again at (not before) the cooldown. Wrong: a shell already visible
# before 1900ms's own fire (would mean the cooldown shortened further or the press queued early); no
# shell at all at either sample (would mean the mortar failed to fire). Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_k_mortar_two_shots}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons sword,pistol,chaingun_s,disc_launcher_m,mortar \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do "switch:4@0,fire@100,fire@1900" \
    --at 150,1950
