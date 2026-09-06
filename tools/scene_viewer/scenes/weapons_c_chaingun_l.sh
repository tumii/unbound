#!/usr/bin/env bash
# PLAN-visual-fidelity-weapons-arm, playtest step 3: chaingun L is two clusters of four barrels
# side by side in one block (CSV "pair of two 4-barrel chainguns in one chassis"); two ticks 40ms
# apart (well past the 150ms slot-switch animation, one fire_cooldown into sustained fire) show
# each cluster's ring rotated by a full step (360/4 = 90 degrees). Round-2 art-critic finding: the
# previous ticks (140,180) sampled inside the slot switch, before the first shot, so the two
# frames were byte-identical. First person (round-1 fix, same framing as weapons_b) puts the
# shoulder-mounted weapon in frame, close to camera. Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_c_chaingun_l}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera first \
    --size 1280x720 \
    --do "switch:4@0,fire_hold:1000@100" \
    --at 700,740
