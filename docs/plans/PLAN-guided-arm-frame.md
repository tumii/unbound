# PLAN-guided-arm-frame: the utility arm's gun follows a launch frame

Status: ready
Pair: low
Backlog source: docs/backlog/ZZZ-housekeeping.md, "heavy weapon/utility arm weapon update":
> - utility arm weapons get the same auto-up-tilt as heavy-arm weapons.
Concept sources: guidance/unbound - weapons - public summary.csv row 66 "arm slot weapons are always aimed by the targeting laser, making the bearer more visible"; guidance/unbound - armors - public summary.csv row 19 "main arm ... when used as weapon slot, is aimed with targeting laser". The developer overrides "always" (arm weapons start unguided, V toggles them). The developer adds the deviation file; that rule lands in PLAN-guided-toggle, not here.
Owner of the plan: planner + developer.

This is part 1 of 4 of the guided-shoulder-weapons series:
1. **PLAN-guided-arm-frame** (this plan): presentation only. The arm slot's gun can be drawn in a launch frame. Nothing sets one for the arm yet, so the game does not change.
2. PLAN-guided-toggle: shoulder weapons start unguided, and V toggles guided. The arm slot's gravity weapons get the ballistic aim, and the name row says "(guided)". Sim and wire.
3. PLAN-guided-reach: out of reach, the barrel holds the max-range elevation, and the solve reports `reaches`. A fuse/lifetime cap is added. Sim.
4. PLAN-guided-crosshair: a link line from the tilted crosshair to the centre, an X when out of reach, and the grenade/mortar shaft drawn to the max-range drop. HUD.

## Goal

When plan 2 gives an arm weapon a ballistic launch, the utility arm's gun, muzzle and claws must be drawn along that launch, as the heavy's large gun is today. Otherwise the shell would leave a barrel that points somewhere else. This plan makes the pose code read a launch frame for the arm hold class. It is landed first so that plan 2 is a pure rule change.

## Scope

- In: rename `WeaponAim::large_frame` to `launch_frame`. `holdAimFrame` returns it for `HoldClass::k_arm` as well as `k_large`. `armReadyPose`'s side +1 fire hint reads `holdAimFrame(aim, HoldClass::k_arm)`. Rename the field in docs and comments (renderer_api.hpp, renderer3d_impl.cpp, reload_pose.hpp, arm_ready_pose.hpp).
- Out:
  - Anything that decides whether an arm weapon tilts (`ballisticAimApplies`, latch, HUD): plan 2.
  - The large side's pre-existing reach shortfall (see Derived data): it is a follow-up.
  - Human-arm and left-hand poses: these keep `aim.frame`.

## Current state

- `unbound/kinematics/weapon_pose.hpp`:
  - `struct WeaponAim { Vec3<double> frame; Vec3<Length> target; std::optional<Vec3<double>> large_frame{}; }`, documented as "the unit frame the large carrier's gun is held in when that differs from `frame` (a presentation's ballistic tilt; empty everywhere in the simulation)".
  - `withLaunchFrame(aim, look_state, launch_aim_point, clamp)` sets `large_frame = weaponAim(look_state, launch_aim_point, aimDirFromViewAngles(look_state), clamp).frame`.
  - `holdAimFrame(aim, cls)` returns `*aim.large_frame` only for `cls == HoldClass::k_large`.
  - `firingWeaponPose` and `muzzlePoint` read `aim` only through `holdAimFrame`. `holdClassForSlot` gives `k_arm` for `InventorySlot::k_arm`.
- `src/unbound/animation/arm_ready_pose.cpp` `armReadyPose`:
  - line 220: `railArmHoldHint(state, side > 0.0 ? aim.frame : holdAimFrame(aim, HoldClass::k_large), side, root, chest)`.
  - The held gun comes from `firingWeaponPose(state, aim, side > 0.0 ? InventorySlot::k_arm : largeCarrierSlot(state))`, which follows `holdAimFrame`.
  - The grapple branch uses `aim.frame` (the grapple never gets a launch frame).
- `src/unbound/render/renderer3d_impl.cpp` `withBallisticTilt` sets the frame via `withLaunchFrame` for any agent listed in `FrameScene::ballistic_tilts`, whatever its current slot. So once plan 2 lists an agent with the arm slot current, the arm reads the frame through this plan's `holdAimFrame` change, with no renderer edit.
- `large_frame` occurs in:
  - weapon_pose.hpp, renderer_api.hpp (lines ~256, ~505), renderer3d_impl.cpp (~1081), animation/reload_pose.hpp (~55), animation/arm_ready_pose.hpp (~151, ~156);
  - tests: animation/launch_frame_test.cc, animation/reload_pose_test.cc, app/sidearm_reload_pose_smoke_test.cc, app/ballistic_tilt_test.cc.
- `launch_frame_test.cc` pins the old rule in `HoldAimFrameTest.ALargeFrameIsReadByTheLargeClassAlone`, `LargeFramePoseTest.OnlyTheLargeCarriersSlotFollowsADifferentLargeFrame` and `ArmReadyLargeFrameTest.TheArmSlotSideIgnoresTheLargeFrame`. This plan inverts that rule for `k_arm`.

## Design

- Module: `//unbound/kinematics:weapon_pose` (header only), `//src/unbound/animation:arm_ready`, plus comment-only edits in `//src/unbound/render:api`, `render/renderer3d_impl.cpp` and `animation/reload_pose.hpp`. No new dependency edge, no BUILD change.
- `launch_frame` is presentation only. The sim never sets it: `fireLaunchBasis` aims with `weaponAim(...)` toward the launch aim point. So no kernel, snapshot or hold-table change.
- Reach under tilt (probe `guided-arm-1`, `generated/probe/guided-arm-1/`, BASE `298d2bcf356b13837f1fbecaf559c7c6e8f070a5`):
  - Grid: the utility arm (side +1) holding every gravity arm weapon (chaingun S, grenade launcher S, impaler S, imploder S, and the other small gravity weapons that fit the arm). View pitch -60..60 in 30° steps, tilt 0..60 in 15° steps, combined elevation ≤ 89°. The gun is in the tilted frame; body, root and chest face the view.
  - `railArmSolve(...).reached` holds on every row (84 rows per suit). Minimum comfort margin: light 28.8 mm, medium 25.5 mm, heavy 1.9 mm. Each equals the margin at tilt 0, because the margin depends only on suit and combined elevation.
  - Sanity line passed: tilt-0 rows equal production `railArmPose` bit for bit.
  - So the arm reaches every launch frame that view pitch alone already gives it.

### Public API sketch

```cpp
/// \brief An agent's aim for posing and firing: `frame` is the unit direction the suit's firing
///   positions are rigid in, `target` the world point rounds converge on, `launch_frame` the unit
///   frame the large carrier's gun and the arm slot's gun are held in when that differs from
///   `frame` (a presentation's ballistic tilt; empty everywhere in the simulation).
struct WeaponAim {
    Vec3<double> frame;
    Vec3<Length> target;
    std::optional<Vec3<double>> launch_frame{};
};

/// \brief `aim` with `launch_frame` set to the frame the simulation holds the current slot's gun
///   in for a shot launched toward `launch_aim_point`: `weaponAim(look_state, launch_aim_point,
///   aimDirFromViewAngles(look_state), clamp).frame`. `frame` and `target` are returned as given.
///   Pure.
/// \pre as `weaponAim`.
/// \detail With the tick's state and `launch_aim_point = toLength(ballisticLaunch(...)->aim_point)`,
///   `muzzlePoint(look_state, result, n)` is the origin `fireLaunchBasis(look_state, aim_point,
///   id)` fires from, within its 1 mm rounding, whenever the current slot is the large carrier's
///   or the arm slot. An aim whose current slot is on any other carrier is posed exactly as
///   without `launch_frame`. Translating `look_state`'s body and `launch_aim_point` by the same
///   vector leaves `launch_frame` unchanged. A `launch_aim_point` within
///   `k_degenerate_aim_from_spawn_mm` of the eye gives `aimDirFromViewAngles(look_state)`.
[[nodiscard]] inline WeaponAim withLaunchFrame(WeaponAim aim, PlayerState const& look_state,
                                               Vec3<Length> const& launch_aim_point,
                                               std::optional<Slice> const& clamp = std::nullopt);

/// \brief The frame a gun of hold class `cls` is held in for `aim`: `*aim.launch_frame` when it
///   has a value and `cls` is `HoldClass::k_large` or `HoldClass::k_arm`, else `aim.frame`
///   (`k_small`, `k_medium`, `k_side_arm` and every other hand-held class always get
///   `aim.frame`). Pure.
/// \pre `cls != HoldClass::k_count`.
[[nodiscard]] inline Vec3<double> holdAimFrame(WeaponAim const& aim, HoldClass cls);
```

`firingWeaponPose` and `muzzlePoint` keep their signatures. Their Doxygen changes from "`aim.frame` for every hold class but `k_large`, which reads `aim.large_frame` when set" to "`aim.frame` for every hold class but `k_large` and `k_arm`, which read `aim.launch_frame` when set".

`armReadyPose` (arm_ready_pose.hpp) keeps its signature. Its `\detail` changes:
- `h1 = railArmHoldHint(state, holdAimFrame(aim, HoldClass::k_arm), side, R, Q)` on side +1, for every type but `k_grapple`, which keeps `aim.frame`.
- `railArmHoldHint(state, holdAimFrame(aim, HoldClass::k_large), side, R, Q)` on side -1, unchanged.
- `B1 = firingWeaponPose(state, aim, k_arm)` on side +1, so it follows `launch_frame` when set.
- `T`, `R`, `J`, `B0`, `V` and `hv` still read `aim.frame` (the body faces the view).

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| unbound/kinematics/weapon_pose.hpp | //unbound/kinematics:weapon_pose | 602 |
| src/unbound/animation/arm_ready_pose.hpp | //src/unbound/animation:arm_ready | (leaf of animation; comment only) |
| src/unbound/render/renderer_api.hpp | //src/unbound/render:api | 249 (comment only) |

`weapon_pose.hpp` is included by a third of the tree. Its edit (field rename plus one condition) is sequencing step 1 on its own. Size: 7 non-test files (4 of them comment-only), 3 modules (kinematics, animation, render), 4 test files with renames. About 30 coder turns.

### Derived data

- Kernel hash, snapshot version, hold tables, arm layouts and maps: unchanged (presentation only; verified: the sim never sets the frame).
- Relation tests the arm hold must satisfy under tilt: rail reach (`railArmSolve().reached`), measured above. Heavy margin 1.9 mm, the same as today at the same combined elevation.
- Found by the same probe, not changed here: the heavy's large side (-1) misses `reached` on 10 of 25 grid points per large weapon **today, at tilt 0**: p = -30 by 4.3 mm and p = +60 by 34.1 mm. With tilt there are 8 of 21 per weapon, the worst at combined elevation 60° (-34.1 mm). This is a follow-up for the developer, not this plan.

## Acceptance criteria

- `grep -rn large_frame src unbound tools` prints nothing.
- `holdAimFrame(aim, HoldClass::k_arm)` returns `*aim.launch_frame` when set (weapon_pose.hpp Doxygen and implementation).
- `armReadyPose` side +1 with a `launch_frame` differing from `frame`, for a non-grapple arm weapon at `tau = 1`: `gun` equals `firingWeaponPose(state, aim, k_arm)` posed in `launch_frame`, and `joint[0]` equals that of the same call without `launch_frame` (the root stays). Holds for every suit.
- `armReadyPose` side +1 with `k_grapple` ignores `launch_frame` (bit-equal results).
- Every hand-held slot (melee, small, medium, side arm) of every suit is posed bit-equal with and without `launch_frame`.
- `tools/run_tests.sh` green.

## Test contract

- `holdAimFrame`: classes `k_large`, `k_arm` (follow a set `launch_frame`), and every other class (always `aim.frame`). Also `launch_frame` empty (every class `aim.frame`). Boundary: `launch_frame == frame` changes nothing.
- `firingWeaponPose` / `muzzlePoint`: for every suit and every slot, a `launch_frame` different from `frame` moves the pose only for the large carrier's slot and the arm slot. For the arm slot use a non-railgun small weapon and the railgun: both follow, since the rule is by hold class, not by weapon.
- `withLaunchFrame`: as today, with the field renamed (keeps `frame` and `target`; unit; translation invariance; a point at the eye gives the view direction).
- `armReadyPose`: side +1 follows `launch_frame` (gun pose as above, root unchanged) for `tau` in {0.5, 1}. At `tau = 0` the hang is unchanged. Grapple ignores it. Side -1 is unchanged from today.
- Retarget, not delete: `ArmReadyLargeFrameTest.TheArmSlotSideIgnoresTheLargeFrame` becomes "the arm slot side follows the launch frame", and `OnlyTheLargeCarriersSlotFollowsADifferentLargeFrame` becomes "only the large carrier's slot and the arm slot follow".
- Do not test reach margins or hold-row values (the probe measured them; they are not a contract).
- Smoke: none new. Through the app the arm never gets a frame until plan 2.

## Playtest steps

None. Nothing visible changes until PLAN-guided-toggle, whose P-WPN step covers the drawn arm.

## Sequencing

1. `weapon_pose.hpp`: rename the field, extend `holdAimFrame`, and update the Doxygen of `WeaponAim`, `withLaunchFrame`, `firingWeaponPose` and `muzzlePoint`. In the same commit rename every use (renderer3d_impl.cpp code and comment, reload_pose.hpp comment, renderer_api.hpp comments, the four tests' field name) so the tree builds. One commit.
2. `arm_ready_pose.cpp` line 220: side +1 reads `holdAimFrame(aim, HoldClass::k_arm)` unless `type == k_grapple`. Update the arm_ready_pose.hpp `\detail`. Retarget the two pinned launch_frame_test cases named above.

Disjoint from PLAN-guided-toggle except `renderer_api.hpp` comments, so it can run in parallel with it. Merge this one first.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Reach premise carries probe guided-arm-1 (sanity passed); derived data listed.
- [x] No playtest IDs needed; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared-header edit is step 1 of its own.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
