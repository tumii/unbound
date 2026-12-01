#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The melee swing tilts with the latched view pitch instead of always arcing at horizontal pitch.
# The ego looks 45 degrees UP (`look:0,45@0`) before committing a swing (`fire@100`, current_slot 0
# is the default loadout's melee slot already, so no `switch` needed) --
# resolveMeleeHits/meleeBladePose latch melee.swing_pitch from that same tick's view_pitch. From a
# fixed side orbit (world y-axis, perpendicular to the swing's own rotation axis at yaw 0 -- see
# kinematics/weapon_pose.hpp's meleeSwingDirection: at yaw 0 the swing plane is spanned by the
# tilted aim direction and pure world +y, so every point on the arc sits on the SAME ray from the
# pivot at the latched pitch angle, only its length changing -- a side view shows that ray, and
# therefore the tilt, unambiguously at every point of the sweep) the blade should read as clearly
# angled UP from the pivot at both sampled times, not level. 150ms: early in the 250ms swing
# (unbound/common/weapon/melee_table.hpp), near one arc end. 300ms: near the other end, after the
# swing has
# crossed its own centre. Companion: melee_pitch_b.sh (looking down instead of up). Wrong: the blade
# reads level (horizontal) regardless of the look angle; the blade points down instead of up. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/melee_pitch_a}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --camera side \
    --distance 4200 \
    --size 1280x720 \
    --do "look:0,45@0,fire@100" \
    --at 150,300
