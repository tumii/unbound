#!/usr/bin/env bash
# PLAN-arm-alternatives, art-critic fix round 2 ("rail_side_up" -- the viewer's own `look` action
# takes DEGREES, not radians or a normalized fraction; an earlier round's own verification used a
# sub-degree value and proved nothing, since a beam a few hundredths of a degree off level reads as
# indistinguishable from level in any screenshot): the same side-orbit shoulder-mount/streak shot
# as arm_c_railgun_fire_side.sh, but aimed a full 40 degrees UP (`look:0,40`) before firing, so the
# beam's own pitch is unambiguous in the screenshot. Round 2's own bug (fixed): the render's
# beam-trail muzzle reconstruction (render/weapon_pose.hpp's beamMuzzlePoint) fed the fired
# direction AFTER projectile.cpp's own muzzle-to-aim-point correction into a formula keyed on the
# PRE-correction direction the true muzzle was actually placed with, drifting the drawn beam off
# the round's own straight line -- for the near-hitscan rail slug (resolved within its own spawn
# tick, so the endpoint is often still close to the muzzle) that drift's angle read as grossly
# exaggerated even though its magnitude was only centimeters. The fix trusts
# ProjectileState::prev_position directly (exactly the muzzle for a freshly-fired LOCAL round, zero
# reconstruction) whenever the round's own age this tick is under one physics tick, matching every
# other projectile kind's own seedTrail; see physics/projectile_test.cc's
# RailgunMuzzleAndLaunchDirectionMatchTheDocumentedFormulaForLevelAndFortyDegreeAims for the
# equivalent pinned physics-level contract (muzzle within 1mm, launch direction within 1e-3 of the
# aim). Companion: arm_h_railgun_fire_side_look_down.sh (`look:0,-40`), arm_c_railgun_fire_side.sh
# (level). Wrong: a beam pitched far more (or less) than ~40 degrees up from the shoulder mount, a
# beam that does not visibly track the look angle at all, no streak. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_g_railgun_fire_side_look_up}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons melee,pistol,none,none,none,railgun \
    --box 40000 \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do "switch:5@0,look:0,40@0,fire@600" \
    --at 600,605,610,615,650,1000,2200
