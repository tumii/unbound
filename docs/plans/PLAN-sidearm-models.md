# PLAN-sidearm-models: side arms 20 % larger, the ball launcher a short truncated cone

Status: ready
High pair: no
Backlog source: none; developer request in the planning session 2026-09-30: "side-arm weapons can be scaled up by 20% (except ball launcher, that can be scaled down and the box may be replaced by a cut-off cone (new primitive we have) that would almost fit the ball."
Concept sources: csvs/unbound - weapons - public summary.csv row "side arms, general: in this category there are quite some unique choices ... side arms are mounted to the right arm, always ready"; csvs/unbound - armors - public summary.csv row "side arm, is attached to right arm with some mechanic that can snap it into the right hand at any time".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The pistol is a 40 x 40 x 260 mm stick in a fist and reads as nothing; the ball launcher is a 310 x 260 x 310 mm cube on the forearm. Side arms grow by a fifth (length and grip section), and the ball launcher becomes a 200 mm truncated cone whose muzzle is just narrower than its ball.

## Scope

- In: side-arm class target (40, 130, 45) -> (48, 156, 54); side-arm grip floor 20 -> 24 mm half section; applies to pistol, shotgun, thumper. A cross-section the bore sets (thumper, shotgun width) stays as it is: the round does not grow.
- In: ball launcher envelope (140, 100, 140), one `k_frustum` part: rear radius 50 mm, muzzle radius 140 mm, half length 100 mm; its grip box is the rear radius.
- In: `WeaponPartShape::k_frustum`; an opaque frustum draw in the 3D backend; the 2D backend draws it as its bounding box.
- Out: muzzle positions (no simulation change), small/medium/large weapons, the railgun, reload props, the map structure frustum (`world/structure_primitive.hpp`, unrelated code), the pistol magazine size.

## Current state

- `unbound/modelling/weapon/weapon_geometry.hpp`: `weaponClassTarget`, `k_weapon_grip_min_half_section` (20, 0, 20), `detail::classRuleHalfExtents`, `weaponBoreHalfExtents` (ball launcher: single bore, 155), `weaponBoxHalfExtents`, `weaponParts` (empty for pistol, thumper, ball launcher: one box), `weaponGripHalfExtents`, `weaponTriggerBox`, `detail::weaponMuzzleInset`. Today: pistol (20, 130, 20), shotgun (36, 130, 20), thumper (75, 130, 75), ball launcher (155, 130, 155).
- `unbound/modelling/weapon/weapon_part.hpp`: `WeaponPartShape { k_box, k_cylinder }`, `WeaponPart`.
- `src/unbound/pose/weapon_motion.hpp` `weaponPartPoses`: copies a part's shape and `weaponFrameVec(half_extents)`.
- `src/unbound/render/entity_effects.cpp` `addWeaponPart`: box or cylinder. `src/unbound/render/renderer.cpp`: every part through `drawWeaponBoxRect`.
- `src/unbound/render/entity_renderer.hpp/.cpp`: `addTranslucentOrientedCone(start, end, start_radius, end_radius, ...)` draws a frustum with the unit cylinder mesh and the vertex shader's `radius_range`; there is no opaque twin.
- Firing-pose clearance contract: `physics/weapon_pose.hpp` `firingWeaponPose` Doxygen; tests `pose/weapon_clearance_test.cc`, `pose/carrier_rest_clearance_test.cc`, `pose/carrier_arm_pose_test.cc` (each already skips the ball launcher).

## Design

- Modules: `//unbound/modelling:weapon` (data), `pose` (no code change expected; the frustum passes through `weaponPartPoses`), `render` (`entity_renderer`, `entity_effects`, `renderer.cpp`). No new edge.
- Side-arm rule in `detail::classRuleHalfExtents`: the grip floor is `k_weapon_side_arm_grip_min_half_section` (24, 0, 24) for `k_side_arm`, `k_weapon_grip_min_half_section` for the other classes. Results: pistol (24, 156, 24), shotgun (36, 156, 24), thumper (75, 156, 75). Shotgun barrel boxes follow from the envelope (their `right` offsets stay +-18 mm).
- Ball launcher: `weaponBoxHalfExtents` returns (`k_ball_launcher_muzzle_radius`, `k_ball_launcher_half_length`, `k_ball_launcher_muzzle_radius`) before the class rule; `weaponBoreHalfExtents(k_ball_launcher)` returns (muzzle radius, 0, muzzle radius) (the muzzle is 10 mm narrower than the ball: "almost fit"); `weaponParts` returns one `k_frustum` part; `weaponGripHalfExtents` returns (rear radius, half length, rear radius), so the trigger box hangs under the cone's rear and overlaps the cone's slant by design.
- `WeaponPart` for a frustum: axis = weapon forward, `half_extents.right` = radius at the front end (`+forward`), `half_extents.up` = radius at the rear end, `half_extents.forward` = half length. No new field.
- 3D: `EntityRenderer::addOrientedFrustum` (opaque twin of the four-radius `addTranslucentOrientedCone`, same matrices and `radius_range`, submitted to the opaque list; verify `render()` pushes `radius_range` for opaque draws, it builds the vertex uniforms per draw for both lists). `addWeaponPart` maps `k_frustum` to it: start `center - forward * hz` with the rear radius (`half_extents.y`), end `center + forward * hz` with the front radius (`half_extents.x`).
- 2D: for a `k_frustum` part, `drawWeaponBoxRect` gets the pose with `half_extents.x` and `.y` both set to the larger radius.
- Clearance: if `weapon_clearance_test` fails for a side arm at the new length, raise that weapon's `detail::weaponMuzzleInset` in 10 mm steps to the smallest value that passes (the rule its Doxygen states) and list the value there. If a rest or carrier-arm clearance test fails for the thumper, the thumper keeps `forward = 130` (an explicit case in `weaponBoxHalfExtents`, documented as the exception) and the run log says so. No test is relaxed.
- Simulation: unchanged. Muzzles are placed on the suit's firing point whatever the envelope; the shotgun's barrel offsets do not move. `k_kernel_identity_hash` must not change; a change means a muzzle moved and is a defect.
- Numbers: 6/5 from the developer's "20%"; cone radii and length are engineering choices from "scaled down" and "almost fit the ball" (ball radius 150 mm, `unbound/common/weapon/projectiles.hpp`).

### Public API sketch

```cpp
// unbound/modelling/weapon/weapon_part.hpp
/// \brief A weapon part's solid: a box (half extents along right/up/forward), a cylinder whose
///   axis is the weapon's `forward` (`half_extents = {.right = radius, .forward = half_length,
///   .up = radius}`), or a frustum (truncated cone) about `forward`: `half_extents.right` is its
///   radius at the front end (`+forward`), `half_extents.up` its radius at the rear end,
///   `half_extents.forward` its half length.
enum class WeaponPartShape : U8 { k_box, k_cylinder, k_frustum };

// unbound/modelling/weapon/weapon_geometry.hpp
/// \brief The smallest half cross-section of a side arm's grip box: 6/5 of
///   `k_weapon_grip_min_half_section` (developer 2026-09-30, side arms 20 % larger).
inline constexpr FrameOffsetMm k_weapon_side_arm_grip_min_half_section{
    .right = 24 * mm, .forward = 0 * mm, .up = 24 * mm};

/// \brief The ball launcher's cone: radius at the muzzle (10 mm under its ball's 150 mm, "almost
///   fit the ball"), radius at the rear, and half length. Engineering choices, developer
///   2026-09-30.
inline constexpr MilliMeterI32 k_ball_launcher_muzzle_radius = 140 * mm;
inline constexpr MilliMeterI32 k_ball_launcher_rear_radius = 50 * mm;
inline constexpr MilliMeterI32 k_ball_launcher_half_length = 100 * mm;

/// \brief The class target envelope (half extents) of `category`: side arm (48, 156, 54), small
///   (80, 200, 80), medium (100, 250, 95), large (130, 300, 120) as (right, forward, up); zero
///   for every other category. Strictly increasing on every axis from side arm to large. A
///   maximum, as before: every gun's length is its class's `forward` (except the ball launcher),
///   its cross-section what bore and grip need.
[[nodiscard]] constexpr FrameOffsetMm weaponClassTarget(weapon::WeaponCategoryType category);

/// \brief (additions to the existing contract) For a side arm other than the ball launcher the
///   grip floor is `k_weapon_side_arm_grip_min_half_section`; for small, medium and large
///   `k_weapon_grip_min_half_section`. `k_ball_launcher`: `(k_ball_launcher_muzzle_radius,
///   k_ball_launcher_half_length, k_ball_launcher_muzzle_radius)`, shorter than its class length
///   and narrower than its ball (a development tool the developer exempts). Every other
///   statement of the existing \detail holds; "every weapon's cross-section holds its round"
///   reads against `weaponBoreHalfExtents`, which for the ball launcher is its muzzle.
[[nodiscard]] constexpr FrameOffsetMm weaponBoxHalfExtents(weapon::WeaponType type);

/// \brief (change) `k_ball_launcher`: `(k_ball_launcher_muzzle_radius, 0,
///   k_ball_launcher_muzzle_radius)`, its muzzle, not its ball plus wall. Every other type as
///   before.
[[nodiscard]] constexpr FrameOffsetMm weaponBoreHalfExtents(weapon::WeaponType type);

/// \brief (addition) `k_ball_launcher`: one `k_frustum` part at offset 0 with `half_extents =
///   {.right = k_ball_launcher_muzzle_radius, .forward = k_ball_launcher_half_length, .up =
///   k_ball_launcher_rear_radius}`; `spins`, `folds`, `breaks` false, roll 0. It lies inside the
///   envelope and its front end is the envelope's front face.
[[nodiscard]] constexpr std::span<WeaponPart const> weaponParts(weapon::WeaponType type);

/// \brief (addition) `k_ball_launcher`: `(k_ball_launcher_rear_radius,
///   k_ball_launcher_half_length, k_ball_launcher_rear_radius)`, the cone's rear; so
///   `weaponTriggerBox` hangs under the rear and its top overlaps the cone's slant.
[[nodiscard]] constexpr FrameOffsetMm weaponGripHalfExtents(weapon::WeaponType type);

// src/unbound/render/entity_renderer.hpp
/// \brief Submits an OPAQUE truncated cone from `start_mm` (radius `start_radius_mm`) to
///   `end_mm` (radius `end_radius_mm`): the opaque twin of the four-radius
///   `addTranslucentOrientedCone`, same placement and per-ring radii, lit like the cylinders.
///   Ignored when both radii are `<= 0` or `start_mm == end_mm`.
void addOrientedFrustum(Vec3 const& start_mm, Vec3 const& end_mm, double start_radius_mm,
                        double end_radius_mm, SDL_FColor const& color, float glow = 0.0f);
```

`weaponPartPoses`' Doxygen gains: "a `k_frustum` part is posed like a box part; its `half_extents` keep the frustum meaning (x front radius, y rear radius, z half length)". `WeaponPartPose`'s comment names the three shapes. `addWeaponBoxes`' Doxygen (entity_effects.hpp) names the frustum draw.

## Acceptance criteria

1. `weaponClassTarget(k_side_arm)` is 6/5 of the former target on every axis and still strictly below the small class on every axis.
2. Pistol, shotgun and thumper are `weaponClassTarget(k_side_arm).forward` long (the thumper only if its documented exception was not needed); pistol's cross-section is the side-arm grip floor; shotgun's and thumper's bore-set extents are unchanged.
3. Small, medium and large weapons and the railgun have the envelopes, parts, muzzles and trigger boxes they had.
4. The ball launcher's envelope is smaller than before on every axis; its one part is a frustum wider at the muzzle than at the rear, its muzzle radius below its ball's radius.
5. The world muzzle point (`muzzlePoint`) of every weapon is what it was for every suit and aim (a raised inset changes `weaponMuzzles(...).forward`, never the world point); `k_kernel_identity_hash` is unchanged.
6. The firing-pose clearance contract holds for every suit and every side arm except the ball launcher (light, medium, heavy; hand mount and, for a side arm on a larger carrier, that carrier's mount).
7. 3D draws the ball launcher as an opaque truncated cone in hand, at rest on the forearm and as the arm-slot weapon; 2D draws its bounding box.
8. The right fist sits under each side arm's grip as before (`fistGripPoint` relation), on every suit.
9. `tools/run_tests.sh` green; dependency check unchanged.

## Test contract

`unbound/modelling/weapon/weapon_geometry_test.cc`:
- `weaponClassTarget`: strictly increasing side arm < small < medium < large per axis; zero for other categories. The side-arm numbers (48, 156, 54) are the documented contract and may be asserted once.
- `weaponBoxHalfExtents`: per class the length relation; side arms use the side-arm grip floor, the other classes the general one; ball launcher equals the three cone constants' envelope and is below its former class length; bore containment for every weapon against `weaponBoreHalfExtents`.
- `weaponParts(k_ball_launcher)`: size 1, `k_frustum`, front radius > rear radius > 0, inside the envelope, front end on the front face. Every other weapon: part shapes as before.
- `weaponGripHalfExtents` / `weaponTriggerBox`: ball launcher's trigger top face at `up = -k_ball_launcher_rear_radius`; others unchanged relations.
- `weaponMuzzles`: `right`/`up` by the documented rules for every weapon (the shotgun's follow its barrel parts); `forward <= 0` and inside the model. `physics/weapon_pose_test.cc`: `muzzlePoint` of a single-muzzle side arm equals the slot's firing point for every suit.
- `pose/weapon_motion_test.cc`: `weaponPartPoses` for the ball launcher yields a `k_frustum` part with the documented half extents and the trigger box last.
- Clearance tests: run unchanged for pistol, shotgun, thumper on every suit.
- Smoke: `weaponBoxPoses` + `weaponPartPoses` for a light suit holding each side arm at level aim: every part's centre within the envelope pose, trigger box under the grip.
- Do not test: the cone constants' values, `addOrientedFrustum` (GPU), colours.

## Playtest steps

1. Each suit, pistol in the side-arm slot, first and third person: the pistol reads as a gun in the fist, not a stick; the fist is under it. Wrong: hand through the gun, gun through the chest at level aim. Over-corrected: it hides the crosshair area in first person.
2. Shotgun and thumper the same; thumper at rest on the forearm does not cut into the body.
3. Ball launcher in the side-arm slot and as the arm weapon: a short cone, muzzle just smaller than the ball that leaves it; much smaller than the old cube.
4. Fire each: rounds leave from the muzzle as before.

## Sequencing

1. `weapon_part.hpp`: `k_frustum`. `entity_effects.cpp` `addWeaponPart` and `renderer.cpp` get the new case in the same commit (a switch over the enum must stay complete); `EntityRenderer::addOrientedFrustum` first.
2. `weapon_geometry.hpp`: side-arm target and grip floor. Run the pose clearance tests; apply the inset or thumper rule from Design if needed.
3. `weapon_geometry.hpp`: ball launcher constants, envelope, bore, parts, grip.
4. Doxygen in `weapon_motion.hpp` and `entity_effects.hpp`.
5. Art-critic pictures: each suit with pistol, shotgun, thumper, ball launcher, first and third person, 720p and 1080p.

Touches `render/entity_effects.cpp` (`addWeaponPart`), as PLAN-laser-beam-glow and PLAN-marker-compact do in other functions: merge one after the other.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change; the kernel hash is the check).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
