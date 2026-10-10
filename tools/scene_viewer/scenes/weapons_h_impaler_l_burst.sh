#!/usr/bin/env bash
# ISSUE 26-09-16-07 Weapon scene scripts: re-aim, retime and add shots
# ISSUE 26-09-16-03 Impaler model reads poorly (limb spin, silhouette)
# A heavy suit with the impaler L in the large slot (4), holding fire for
# 1200ms starting at 100ms -- long enough to empty its 6-round magazine at the 150ms burst interval
# (shots at 100/250/400/550/700/850ms) and well into the 2.5s reload that starts on the tick after
# the 6th shot. Side camera so the crossbow's limb spin (one step per shot, ccw looking along
# forward) and the freeze during the reload both read clearly against the body. 110ms: just after
# the first shot, one limb-step in. 400ms: mid-burst (the 4th shot fires exactly at 400ms). 900ms:
# past the empty magazine (fire_hold itself stops at 1300ms, but by 900ms the magazine is already
# empty and reloading) -- the limbs sit frozen at the last spin angle. 1500ms: still reloading
# (finishes at ~3360ms). 3000ms: still reloading, well before fire_hold would matter again (it
# already ended at 1300ms) -- confirms the freeze holds for the whole 2.5s reload, not just its
# first fraction. Wrong: any limb motion between shots, a limb jump larger than one step, or a spin
# still advancing after the magazine empties. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_h_impaler_l_burst}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,disc_launcher_m,impaler_l \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do "switch:4@0,fire_hold:1200@100" \
    --at 110,400,900,1500,3000
