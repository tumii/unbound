# PLAN-hold-aim-fire: every gun held at every pitch by a searched hold table, aimed along the view without covering more than 30 % of it, visible, and fired from where it is held

Status: ready
High pair: yes (sim change with a kernel re-pin across every mount, plus a search-backed data table; the normal pair's two-round budget is too small for it)
Backlog source: docs/backlog/intervention.md, "general priorities and procedure", items 1-6, and "to stress the point: changing where the bullets spawn is natural part of this, this shall never be a constraint but is rather a result of where the weapon is held! 1) hold gun, always 2) aim it in the best possible way (aligned with the view without blocking the view) 3) fire it (this is the result, not a precondition/constraint)".
Concept sources: `guidance/unbound - weapons - public summary.csv` and `guidance/unbound - loadout.csv` (weapon sizes, carrier classes; no row is changed); `guidance/unbound - gunplay.csv` (rounds go where the crosshair is). Deviations touching these rows: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Plan 3 of 4 of the modelling intervention; runs after PLAN-review-cameras and PLAN-model-viewer (review with their free camera, F5 debug spectate and model viewer). PLAN-core-tube-arms runs after it and takes its grip points for the hand-over.

## Goal

The sim fires from a fixed per-mount offset table (`firingOffset`) plus a steep-aim standoff, and the hands are fitted to that point afterwards: looking straight down or up the right arm stays forward and the wrist breaks, the right hand lets go above a per-gun grip top, the heavy's chaingun L fills almost half the first-person view, the arm-slot guns are not visible, and grips leave reach. This plan inverts the order the developer set. A searched hold table first puts every gun in its holder's grip at every pitch, with the arm following the pitch. The gun is then aimed as well as the view allows: barrel along the view, never more than 30 % of the screen covered, and visible where it should be. The fire point is wherever the held gun's muzzle ends up, so the sim reads the same table and the kernel changes.

## Scope

- In:
  - Hold table: per suit and carrier class (side arm, small, medium, large shoulder carrier, utility arm), keyed over pitch -89..+89, giving the grip point, barrel axis and elbow hint in the aim-heading frame; interpolated in pitch; produced by a search (`tools/arm_layout --hold`), checked in as data.
  - `weaponGripPoint(type)`: each gun's holder contact point in the weapon frame, moved into `//unbound/modelling/weapon` so the sim can use it (today the hand-side rule lives in `animation/human_arm_pose.hpp`).
  - The sim's `firingPoint`/`muzzlePoint` (non-throw mounts) and `grappleMuzzlePoint` read the hold table: the muzzle of the held gun is the fire point; rounds fly from it at the aim target as today. `firingOffset`'s non-throw rows, `firingSteepStandoff`/`lookSteepStandoff*` and the steep standoff in `mountPoint` are removed. Kernel identity hash re-pinned.
  - Presentation reads the same table: `firingWeaponPose`/`heldWeaponPose`, the right hand (always on the grip; the grip tops and their release are removed), the utility arm (`armPose`/`railArmPose` to the arm gun's grip), the large carrier's claws.
  - A pure view-cover metric (`//src/unbound/animation:view_cover`) on a 64x36 ray grid, and tests that hold every suit x gun x pitch to the cover, visibility, reach, joint-limit and no-clip rules.
  - Weapon shapes and grip points may change where a rule needs it (e.g. a side bar on the chainguns for the left hand). The utility arm's base position and its two 200 mm base segments are fixed; only its 400 mm end segment may extend at extreme aim angles, and the arm guns' mounting rail may change shape (e.g. curved) to make a hold work.
- Out (non-goals and follow-ups):
  - Stow, switch motion and carrier pairs (PLAN-core-tube-arms). The existing switch keeps working on the new hold points (its end key is the hold at the current pitch).
  - Left-hand steadying beyond today's rule (nice to have): the left hand keeps `k_steady_pitch_intervals` and its margin rule, evaluated on the new gun pose; no new left-hand work.
  - Throw position and animation (`k_throw` keeps its eye-relative offset), melee swing, reload motions.
  - Third-person rules: the third-person silhouette changes with the hold ("form follows function", developer); no separate third-person criterion.
  - The side arm's rest and draw (PLAN-sidearm-snap, parked); this plan only gives the drawn side arm its own one-handed hold.
  - Balance: switch 150 ms, damage, speeds, cooldowns unchanged.

## Decisions (developer, 2026-10-14)

- L guns stay on the heavy's left-shoulder carrier and keep their mount; they follow this plan's hold, cover and visibility rules.
- View rules by ray grid (below): cover <= 30 % at every pitch for every gun; visible >= 1 % for pitch -89..+30 for hand-held guns (side arm, small, medium), and for pitch -10..+10 ("visible at straight aim") for the shoulder guns: L guns on the large carrier and the arm-slot guns on the utility arm.
- Switch stays 150 ms. The kernel may change; the snapshot format does not (fire points are derived, not serialized).
- Third-person look follows from the first-person hold; no third-person rule.
- Small and medium guns differ in size and may have different grip points; they fire from roughly the same position (below: one hold curve each, their grips within 60 mm of each other per key).
- A drawn side arm is always in the hand, on its own one-handed curve (the arm moves differently from small/medium).
- The utility arm's root and its two 200 mm base segments are fixed. At extreme aims its 400 mm end segment may extend, or the arm guns' mounting rail may change shape (e.g. curved).
- Keep the search cheap: hand-seeded keys, a bounded local refinement, a good solution over a perfect one. Edge-case residuals above the 30 % cover may be accepted at this development phase.

## Current state

- Sim fire origin: `spawnFiredProjectile` (`src/unbound/physics/projectile.cpp:1216`) -> `fireLaunchBasis` (`:1184`) -> `muzzlePoint(author, aim, index)` (`unbound/kinematics/weapon_pose.hpp:617`) = `firingPoint(...)` (`:509`) + the barrel's muzzle offset; `firingPoint` = `detail::mountPoint` (`:413`): pivot `feet + (0,0,shoulder_up)`, then `firingOffset(suit, mount)` (`unbound/modelling/suit/suit_geometry.hpp:1377`; rows per suit ~l.713/807/906, (right, forward, up) in the aim basis from the capsule axis at eye height) plus `heading * S * aim_dir.z^2` with `S` from `lookSteepStandoff` (`unbound/kinematics/look_rig.hpp:396`, non-zero for `k_hand`/`k_sidearm` only). `throwOrigin` (`weapon_pose.hpp:657`) = `firingPoint(k_throw)` (eye-relative); `grappleMuzzlePoint` (`:665`) = `firingPoint(k_right_shoulder)`. Mount per slot: `firingMountForSlot` (`:396`) -> `firingMount(carrierClass(...))` (`suit_geometry.hpp:1397`): side_arm `k_sidearm`, small/medium `k_hand`, large `k_left_shoulder`, arm `k_right_shoulder`.
- Aim: `weaponAim` (`weapon_pose.hpp:319`): frame = normalize(target - eye) up to 75 deg elevation, heading blends to the view yaw 75-85, elevation capped at 89 (`unbound/kinematics/tuning.hpp` `k_aim_frame_*`). Rounds fly along `roundDirection(origin, aim)` toward the target.
- Drawn gun: `detail::weaponPoseAt` (`weapon_pose.hpp:434`) puts the muzzle anchor on the firing point with forward = `roundDirection`; `firingWeaponPose`/`heldWeaponPose` (`:589/603`); the gun rolls about its barrel below -87 deg (issue 26-10-01-10).
- Hands (`src/unbound/animation/human_arm_pose.hpp`): `settledHoldTargets` (`:830`) grips only side_arm/small/medium; `gripPitchWeight` (`:200`) releases the right hand over 5 deg above `k_grip_pitch_tops` (`unbound/modelling/suit/steady_pitch.hpp:141`); left steady `k_steady_pitch_intervals` (`:40`); two-bone `solvedArmPose` (`:359`), `clampedToReach` (`:386`), `readyElbowHint` (`:397`); grip contact rules `triggerGripPoint`/`fistGripPoint`/`gripPalmPoint` (`:418/430/447`).
- Utility arm (`animation/arm_pose.hpp`, `arm_ready_pose.hpp`, `rail_arm.hpp`): FK keyframes; arm gun = `armWeaponBoxPose` (`:410`) at `firingWeaponPose(..., k_arm)`; segments 200/200/400 mm (`suit_geometry.hpp:162-172`), unreached at most pitches (issue 26-10-12-00). Large carrier: 2 x 200 mm, claws on the `k_large` rail (`railClawAnchor`).
- Layout tooling: `animation/arm_layout.hpp` (`armFiringViolations`, `armReadyViolations`), `animation/held_arm_model.hpp` (grip and arm-clip assertions on the held set), joint limits `animation/joint_limits.hpp`, search `tools/arm_layout` (`layout_search`, `search_main.cpp`).
- First-person draw: `src/unbound/render/renderer3d_impl.cpp:1458-1500`. No cover metric exists.
- Pinned origins: `src/unbound/physics/kernel_identity_test.cc` (the hash pinned there when this plan starts; PLAN-state-datums phase 4 re-pins it), `projectile_test.cc` `SpawnFiredProjectileTest` (~l.2445-2857), `weapon_pose_test.cc` (muzzle, firing point), `muzzle_alignment_smoke_test.cc:60`, `steep_aim_smoke_test.cc:138/145`.
- Issues this plan closes (the coder deletes each file and every `ISSUE` link to it in the branch): high-26-09-28-01 (chaingun L fills first person), high-26-10-01-10 (gun roll below -87), low-26-09-28-13 (weapon arms cannot reach grips), low-26-10-06-02 (held arm in the view ray), low-26-10-12-00 (utility arm reach), low-26-10-03-04 (arm-slot pose art), low-26-09-28-12 (held box vs chest), low-26-10-12-04 (mount search ignores clearance and view ray), low-26-10-12-07 (held grip release contracts), low-26-09-30-02 (gun covers a quarter of the screen), low-26-09-16-11 (rounds leave below aim). Trimmed, not closed: low-26-09-28-03 (first-person clutter: only its gun and arm items), low-26-09-30-11 (steep-aim art: only the hold items). Left open: high-26-09-03-22 (fire origin while moving: a read-order question).

## Design

### Data: the hold table (`//unbound/modelling/suit:hold_table`, new)

- `HoldClass { k_side_arm, k_small, k_medium, k_large, k_arm }`, one per carrier class (`holdClass(weapon::WeaponCategoryType)`, the type `carrierClass` returns; melee has none).
- Keys at `k_hold_key_pitches_deg = {-89, -60, -30, 0, 30, 60, 89}`.
- `HoldKey`, all in the hold frame (below), integer mm / milli-units so the rows are `constexpr` data like `k_suit_geometries`:
  - `grip`: the holder's contact point on the gun (`FrameOffsetMm`);
  - `barrel`: the gun's forward axis (`DirectionMilli`, three int16 components, normalised at use);
  - `elbow_hint`: the elbow pole point for the holding limb (hand classes: the human right arm; k_arm: the utility arm's middle joint; k_large: the carrier's joint).
- Hold frame: origin at the shoulder pivot `feet + (0, 0, shoulder_up)` (`mountPoint`'s pivot); axes from the aim heading: right, horizontal forward and world up (`headingBasis(aim.frame)`). The pitch is the aim frame's elevation `asin(aim.frame.z)` in degrees.
- Interpolation (`holdAt`): between the two neighbouring keys, linear in pitch for `grip` and `elbow_hint`, normalised linear (nlerp) for `barrel`; clamped at ±89.
- Rows: `k_hold_curves[suit][class]`, hand-seeded, refined by the search and pasted in; the file header says so and names the command. `k_hold_cover_residuals` lists the accepted residual samples (see Search).

### Data: grip points (`//unbound/modelling/weapon`)

- `weaponGripPoint(type)`: the holder contact point in the weapon frame, relative to the muzzle anchor (`weaponMuzzleAnchor`). For hand-held guns, the palm point of the existing grip rule (`gripPalmPoint` for the gun at the identity pose); for large and arm guns, the claw or gripper anchor (`railClawAnchor`'s point for `k_large`, the arm gripper's for arm guns). `human_arm_pose.hpp`'s grip helpers call it, so drawn and simulated grips are one number.

### Sim (`unbound/kinematics/weapon_pose.hpp`)

- `heldGunMuzzleAnchor(state, aim, weapon, cls)`: `g = pivot + H * holdAt(...).grip`, `f = H * barrel`, weapon basis `B = aimBasis(f, heading)`; the muzzle anchor is `g - B * weaponGripPoint(weapon)` (the grip point is given relative to the muzzle anchor). `H` maps the hold frame to world.
- `firingPoint(state, aim, mount)`: unchanged for `k_throw`; every other mount maps to its hold class through the weapon in the current slot and returns `heldGunMuzzleAnchor`. `muzzlePoint` adds the per-barrel muzzle offset in `B` (as today it does in the aim basis). `grappleMuzzlePoint` uses the k_arm curve.
- Rounds: `roundDirection(origin, aim)` unchanged: from the muzzle at the aim target. The drawn gun points along `f`; their angle is the "aim error" the search minimises.
- Removed: `firingOffset` rows for `k_hand`, `k_left_shoulder`, `k_right_shoulder`, `k_sidearm` (the `k_throw` row and `derivedThrowOffset` stay), `lookSteepStandoff`, `lookSteepStandoffAt`, `derivedSteepStandoff`, `k_steep_aim_margin`, the standoff term of `mountPoint`.
- Kernel identity hash re-pinned in `kernel_identity_test.cc`; the commit says "fire points follow the hold table".

### Presentation

- `firingWeaponPose`/`heldWeaponPose`: the box at `heldGunMuzzleAnchor` with basis `B` (not `roundDirection`), so no roll flip: `B`'s up is the heading frame's up made orthogonal to `f`, and `f` never reaches ±vertical (the keys stop at ±89 and the search keeps `|f.z| <= sin 89 deg`).
- Right hand: always on the grip for hand classes (`k_grip_pitch_tops`, `gripPitchWeight`, `k_grip_everywhere_deg` removed); target = the world grip, pole = the world elbow hint; `solvedArmPose`.
- Utility arm: at full ready its gripper sits on the arm gun's world grip (chain solve with the elbow hint); `ArmKeyframe::weapon_idle` stays for the hang. The arm root (`arm_root`) and the two 200 mm base segments (`suit_geometry.hpp:162-172`) do not change. Where the gripper cannot reach the grip at an extreme pitch, in this order: the 400 mm end segment extends for that pitch range (a pitch-dependent length in the hold row, the segment drawn telescoped), or the arm gun's mounting rail changes shape (straight to curved) so the grip comes into reach; the report names which rows use either.
- Large carrier: claws on the L gun's world grip.
- Left hand: unchanged rule on the new pose.

### View-cover metric (`//src/unbound/animation:view_cover`, new)

- First person at the posed head (`eyePoint(state)`, view yaw/pitch from `state.look`), horizontal FOV 90 deg, aspect 16:9, `k_view_cover_columns` 64 x `k_view_cover_rows` 36 rays through pixel centres.
- Hits: first hit along each ray, up to 3 m, against the posed held set at zero `BodyMotion`: the held gun's box (`heldWeaponPose`), both human arms (upper arm, forearm as capsules of their radii) and hands (spheres of the palm radius), the utility arm segments when it holds the gun, the large carrier segments when it holds the gun.
- `cover` = rays hitting any of them / all rays; `gun` = rays whose first hit is the gun box / all rays.

### Search (`tools/arm_layout --hold`): cheap, seeded by hand, bounded

Brute-force searches have cost this project whole budgets, and simple human guidance later solved the same problem in minutes. This search is therefore a small local refinement of hand-authored keys, never an exploration of the parameter space:

- **Seed by hand first.** The coder writes the 7 keys per suit and class from the anatomy: the arm rotates about the shoulder with the pitch, the elbow bends naturally, the barrel lies along the view; the scene viewer's free camera and the model viewer show each key. Most keys should already pass from the seed.
- **Refine locally.** The search only nudges the seeded parameters (a coordinate descent with steps of 10 mm / 2 deg shrinking to 1 mm / 0.25 deg), one key at a time, from the seed.
- **Hard budget.** At most 30 s per suit and class on one core, 10 minutes for the whole table. No grid over the full parameter space, no restarts, no random sampling.
- **Stop, do not widen.** When a key does not converge within its budget, the best value found is kept and its residual reported. If a whole class fails, the coder stops and puts pictures of the failing keys (free camera, first person) to the developer instead of growing the search.


- For each suit, class and key pitch: parameters grip (3), barrel (yaw, pitch), elbow hint (3). Constraints: holder reach (`k_hold_reach_fraction` 19/20 of the limb or chain length), joint limits (the existing joint-limit model for the human arm; the chain's own limits for the utility arm and the carrier), no clip of gun or holder with `buildCoreBody` on the look-posed body, cover <= 0.30, visibility per class band, `|f.z| <= sin 89 deg`, and for `k_small`/`k_medium` of one suit: grips within 60 mm of each other at each key. Objective: minimise the aim error (angle between `f` and the direction from the muzzle to a target 30 m along the view ray). Output: the rows in C++ syntax plus a report (aim error, cover, gun share, reach margin per key, residuals). The existing `layout_search` coordinate search is the engine, within the budget above.
- Between keys the tests (below) check every 5 deg sample; a failure between keys is fixed by the search (it samples the interpolated curve too), never by an extra key at run time.
- **Accepted residuals.** A good solution beats a perfect one at this development phase. Cover above 30 % or a gun share below 1 % is accepted outside the strict bands (criterion 3) when the search cannot remove it within its budget: each such sample is listed in `k_hold_cover_residuals` (suit, class, weapon, pitch, measured value) in the hold table header, the tests assert the listed values as measured (so a regression shows), and the merge summary names them for the developer.

### Numbers

- Keys -89..+89 at 30 deg steps plus ±89: the aim frame's elevation cap (`k_aim_frame_max_elevation` 89 deg).
- 64 x 36 rays, FOV 90, 16:9, 30 % cover, 1 % visible, -89..+30 hand guns, -10..+10 shoulder guns: developer decisions (2026-10-14); 16:9 and FOV 90 are the game's defaults (1280x720, `fov` 90).
- 3 m ray length: beyond any held part (the longest gun plus arm is < 1.6 m).
- 30 m target for the aim error: an engineering choice (a typical engagement distance in the TARGET.md arena sizes); the criterion below bounds the error.
- 60 mm small/medium grip spread: engineering choice for "roughly the same position" (less than a palm width).
- `k_hold_reach_fraction` 19/20: the existing reach rule (`weapon_pose.hpp`).

### Public API sketch

```cpp
// unbound/modelling/suit/hold_table.hpp
namespace unbound::suit {

/// \brief Which hold curve a gun uses: one per carrier class that holds a gun.
enum class HoldClass : U8 { k_side_arm, k_small, k_medium, k_large, k_arm, k_count };

/// \brief The hold class of `carrier` (what `carrierClass` in unbound/game/loadout.hpp returns);
///   nullopt for k_none and k_melee (no gun to hold).
[[nodiscard]] constexpr std::optional<HoldClass> holdClass(weapon::WeaponCategoryType carrier);

/// \brief Pitches (aim elevation, degrees) of the hold keys, ascending, both ends at the aim cap.
inline constexpr std::array<std::int16_t, 7> k_hold_key_pitches_deg{-89, -60, -30, 0, 30, 60, 89};

/// \brief A unit direction stored as three components in thousandths (|v| within 1/1000 of 1000).
struct DirectionMilli { std::int16_t right; std::int16_t forward; std::int16_t up; };

/// \brief One hold key, in the hold frame: origin the shoulder pivot (feet + shoulder height),
///   axes the aim heading's right, horizontal forward and world up.
struct HoldKey {
    FrameOffsetMm grip;          ///< the holder's contact point on the gun
    DirectionMilli barrel;       ///< the gun's forward axis
    FrameOffsetMm elbow_hint;    ///< the holding limb's pole point
    /// k_arm only: how far the utility arm's 400 mm end segment is extended at this key (0 = not
    ///   extended; the root and the two 200 mm base segments never change). 0 for other classes.
    MilliMeterI32 end_extension;
};

/// \brief The keys of `suit`'s curve for `cls`, one per k_hold_key_pitches_deg entry.
/// \pre suit and cls valid (cls != k_count).
[[nodiscard]] constexpr std::array<HoldKey, 7> const& holdCurve(SuitType suit, HoldClass cls);

/// \brief One interpolated hold: grip and elbow hint in mm, barrel a unit vector, hold frame.
struct HoldSample { Vec3<double> grip_mm; Vec3<double> barrel; Vec3<double> elbow_hint_mm; };

/// \brief The hold of `suit`/`cls` at aim elevation `pitch_deg`.
/// \detail pitch clamped to [-89, 89]; between neighbouring keys grip and elbow hint are linear in
///   pitch and barrel is the normalised linear blend; exactly the key's values at a key pitch.
/// \pre suit and cls valid.
[[nodiscard]] HoldSample holdAt(SuitType suit, HoldClass cls, double pitch_deg);

}  // namespace unbound::suit
```

```cpp
// unbound/modelling/weapon/weapon_geometry.hpp
/// \brief Where the holder touches `type`, in the weapon frame relative to its muzzle anchor:
///   the palm point of the grip rule for hand-held guns, the claw anchor for large-carrier guns,
///   the gripper anchor for arm guns.
/// \detail The point lies inside the grip box (hand guns) or on the rail/mount face (others).
[[nodiscard]] constexpr FrameOffsetMm weaponGripPoint(weapon::WeaponType type);
```

```cpp
// unbound/kinematics/weapon_pose.hpp
/// \brief A held gun: its muzzle anchor in the world and its basis (forward = the barrel).
struct HeldGun { Vec3<Length> muzzle_anchor; AimBasis basis; };

/// \brief The muzzle anchor of `weapon` held by `cls` for `aim`, and the gun's basis.
/// \detail grip_world = pivot + H * holdAt(suit, cls, asin(aim.frame.z) in deg).grip with H the
///   hold frame of headingBasis(aim.frame); forward = H * barrel; the basis is aimBasis(forward,
///   heading); the anchor is grip_world minus the basis applied to weaponGripPoint(weapon).
///   Translating the body and the target together translates the result; it does not depend on
///   the view direction except through aim.frame.
/// \pre aim.frame unit; cls valid for weapon's carrier.
[[nodiscard]] HeldGun heldGunMuzzleAnchor(PlayerState const& state, WeaponAim const& aim,
                                          weapon::WeaponType weapon, suit::HoldClass cls);

/// \brief (changed) ... every mount but k_throw returns the held gun's muzzle anchor of the
///   weapon the slot holds (heldGunMuzzleAnchor with holdClass(carrierClass(...))); k_throw is
///   unchanged.
[[nodiscard]] Vec3<Length> firingPoint(PlayerState const& state, WeaponAim const& aim,
                                       FiringMount mount);
```

```cpp
// src/unbound/animation/view_cover.hpp
namespace unbound::animation {

inline constexpr int k_view_cover_columns = 64;
inline constexpr int k_view_cover_rows = 36;

/// \brief Shares of the first-person view rays that hit the held set.
struct ViewCover { double cover = 0.0; double gun = 0.0; };

/// \brief The view cover of `state` in first person (posed head, FOV 90 deg, 16:9, 64 x 36 rays
///   through pixel centres, 3 m), at zero BodyMotion.
/// \detail cover counts rays whose first hit is the held gun, either human arm or hand, or the
///   utility arm or large carrier when they hold the gun; gun counts rays whose first hit is the
///   held gun. A state holding nothing (empty slot, melee) has gun 0 and counts only arms and
///   hands. Pure; deterministic.
[[nodiscard]] ViewCover viewCover(PlayerState const& state);

}  // namespace unbound::animation
```

## Acceptance criteria

For every suit, every gun that suit can hold in each of its carrier classes (side arm, small, medium, large on the heavy, the arm-slot guns railgun and grapple), and every pitch from -89 to +89 in 5-degree steps plus ±89:

1. The holder is on the grip: hand guns' right palm, the large carrier's claws, the utility arm's gripper within 1 mm of the world grip point.
2. The holding limb is within its joint limits, and neither the gun nor the holder clips `buildCoreBody` of the look-posed body.
3. `viewCover(state).cover <= 0.30` strictly in the normal firing bands (hand guns -30..+30, shoulder guns -10..+10); outside them either <= 0.30 or listed in `k_hold_cover_residuals` with its measured value.
4. `viewCover(state).gun >= 0.01` for large and arm guns at -10..+10 and for hand guns at -30..+30 strictly; for hand guns at -89..-30 either >= 0.01 or listed in `k_hold_cover_residuals`.
5. The aim error (barrel vs the direction from the muzzle to a target 30 m along the view) is at most 20 deg for hand guns at -60..+30 and for shoulder guns at -10..+10; the search report lists it for every key.
6. Sim and drawing agree: `muzzlePoint` equals the drawn gun's muzzle within 0.5 mm, for the local and a remote view of the same state.
7. Continuity: between adjacent 1-degree samples the muzzle moves less than 30 mm and the gun's right axis never flips sign.
8. Small and medium grips of one suit are within 60 mm of each other at every key.
9. The kernel hash is re-pinned; snapshot format unchanged; every listed issue file and its links are gone.
10. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `holdClass`: each carrier class maps as listed; k_none and k_melee -> nullopt.
- `holdAt`: equals the key exactly at each key pitch; linear in pitch between keys for grip and elbow hint (midpoint is the mean); barrel unit everywhere; clamped below -89 and above +89; depends on suit and class only through `holdCurve`.
- `holdCurve` rows: every `DirectionMilli` within 1/1000 of unit length; `|barrel.up| <= sin 89 deg`; small/medium grips within 60 mm per key and suit.
- `weaponGripPoint`: inside the grip box for every hand gun; on the mount face for large and arm guns; the human-arm grip helpers agree with it at the identity pose.
- `heldGunMuzzleAnchor`: translation invariance (body and target moved together); rotation with the heading (yaw changes rotate the result about the vertical through the pivot); equals pivot + H*grip - B*weaponGripPoint for a hand-built state.
- `firingPoint`: k_throw unchanged (equality with the previous formula on a sample of states); other mounts equal `heldGunMuzzleAnchor` of the slot's gun.
- `viewCover`: a state with an empty slot and arms out of view gives cover from the arms only; a synthetic box filling the view gives cover 1 and gun 1; rays are counted on the 64 x 36 grid (a box covering exactly the left half gives 0.5 within one column).
- Matrix tests (criteria 1-8) as one parameterised test per class over suits, guns and pitches; criterion 5's numbers come from the same computation the search reports. Samples listed in `k_hold_cover_residuals` are asserted at their listed values (within 0.01), not against the 30 % / 1 % thresholds.
- The search itself is not run by `bazel test`; one smoke test refines a single key from its seed and checks it finishes within its budget.
- `SpawnFiredProjectileTest`, `weapon_pose_test`, `muzzle_alignment_smoke_test`, `steep_aim_smoke_test`: updated to the new relations (origin equals `muzzlePoint`; rounds fly at the target), not to new literals. The steep-standoff tests are deleted with the standoff.
- Smoke: a two-agent `stepWorld` scenario where each suit fires one gun per class at pitches -80, 0 and +80; the round's first position equals the muzzle of the drawn gun at that tick.
- Do not test: the hold rows' literal values, the search's internal steps, pixels.

## Playtest steps

- P-WPN: `./play`, each suit with its default loadout and loadouts covering every gun class. Look straight down, level, straight up while holding each gun: the arm swings with the view, the hand never lets go, the wrist does not break. Wrong: the arm stays forward looking down, the hand leaves the grip. Over-corrected: the gun hides behind the arm at level aim.
- P-WPN: first person, heavy with chaingun L, mortar and railgun: at level aim each is visible and leaves most of the screen free; shots leave the drawn muzzle (F5 debug spectate, freelook, to check from the side).
- P-WPN: host + joined client: a remote player's shots start at their drawn muzzle at every pitch.

## Sequencing

1. `holdClass`, `DirectionMilli`, `HoldKey`, `holdCurve` with provisional rows equal to today's firing points (grip back-computed from `firingOffset` and `weaponGripPoint`; barrel = aim frame), `holdAt` + tests. Builds; no behaviour change yet.
2. `weaponGripPoint` + tests; `human_arm_pose.hpp` grip helpers call it.
3. `animation/view_cover` + tests (on today's poses: it reports today's cover, which fails criterion 3 for the known cases; the matrix test is added in step 6).
4. Hand-authored seed keys for every suit and class (pictures in the free camera); then `tools/arm_layout --hold` refinement within its budget + report; paste the rows and the residual list.
5. Sim: `heldGunMuzzleAnchor`, `firingPoint`/`muzzlePoint`/`grappleMuzzlePoint` on the table; remove the standoff and the non-throw `firingOffset` rows; update the pinned tests; re-pin the kernel hash. One commit.
6. Presentation: gun pose basis, right hand always on the grip (grip tops removed), utility arm and carrier to the grip; the matrix tests (criteria 1-8); delete the closed issue files and links.
Steps 1-3 are independent. This plan conflicts with PLAN-core-tube-arms on `suit_geometry.hpp`, `weapon_motion.hpp` and `human_arm_pose.hpp`: it must merge first.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`//unbound/modelling` data read by kinematics and animation, as `suit_geometry` is; `animation:view_cover` reads state, kinematics and modelling, never physics: structural assertion 11).
- [x] Simulation invariants in GUIDELINES.md hold (the hold table is static data; `stepWorld` stays pure and deterministic; the kernel change is deliberate and re-pinned).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
