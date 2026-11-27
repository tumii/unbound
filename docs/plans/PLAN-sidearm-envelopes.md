# PLAN-sidearm-envelopes: the smaller light pistol and the revolver's drum

Status: ready
Pair: normal
Backlog source: docs/backlog/sidearm-improvements.md ("light pistol may get a bit smaller in all dimensions (except the grip, that stays) and gets a round muzzle, heavy pistol remains square"; "heavy pistol has a cylindrical magazine (size enough to hold 6 bullets ...) => like a classic revolver drum")
Concept sources: guidance/unbound - weapons - public summary.csv rows "light pistol,"small fast projectile, high rof, medium magazine"" and "heavy pistol,"heavy fast projectile, medium rof, small magazine""; no deviation or under-playtest file touches them. Runway: docs/plans/PLAN-RUNWAY-sidearms.md (piece SA-2, decisions 3, 6, 16, 17).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The two pistols get their own sizes: the light pistol shrinks to 200 mm with a 40 mm section, the revolver grows to hold a classic six-round drum, 82 mm across, with its barrel in line with the top chamber. The envelope decides where the held gun's grip and muzzle sit, so rounds leave the new muzzles; the drawn shapes (round barrel, drum, magazines) follow in `PLAN-sidearm-models.md` (SA-5) inside these envelopes.

## Scope

- In:
  - `weaponBoxHalfExtents(k_pistol)` = (20, 100, 20); `weaponBoxHalfExtents(k_revolver)` from the drum rule; the revolver's single muzzle one chamber-ring radius above the envelope axis.
  - Drum constants in `weapon_geometry.hpp`.
  - The two wrist-crossbow static_asserts re-anchored on the side-arm class rule (`detail::classRuleHalfExtents(k_pistol)`), so the crossbows keep today's size.
  - The magazine placeholder reads the reloading weapon's own trigger box (`detail::pistolMagazineCenter`, `pistolMagazinePose`, the call in `human_arm_pose.cpp`), not always the pistol's.
  - Side-arm entries of `k_hold_cover_residuals` regenerated; side-arm rows of `k_steady_pitch_intervals` re-searched.
  - Doxygen of `weaponBoxHalfExtents`, `weaponClassTarget`, `weaponMuzzles`, the crossbow static_asserts.
  - Existing tests that pin the old pistol size or the "every single-muzzle weapon leaves on the axis" rule: updated (list below).
- Out:
  - Drawn parts (round barrel, body, drum, chambers, magazines): SA-5. Until then both pistols draw as one box filling their envelope.
  - Hold rows (SA-4), the snap mechanism (SA-6), reloads (SA-7).
  - The trigger box: unchanged rule and size (the grip "stays").

## Current state

- `unbound/modelling/weapon/weapon_geometry.hpp` (target `//unbound/modelling:weapon`, 618 dependents): `weaponClassTarget(k_side_arm)` = (48, 115, 54); `detail::classRuleHalfExtents(type)` = class length and per cross axis the larger of `weaponBoreHalfExtents(type)` and the grip floor `k_weapon_side_arm_grip_min_half_section` (24, 24), so every side arm is (24, 115, 24) except shotgun (36, 115, 24), thumper (45, 110, 45) and the crossbows. `weaponBoxHalfExtents` has a first `switch (type)` of exceptions (melee, railgun, grenade launchers, boom blaster, thumper), then the crossbows (spine `classRuleHalfExtents(k_pistol)`), then the class rule. Two static_asserts near line 855-863: the wrist crossbow "is never longer than the pistol" / "never wider than the pistol", comparing with `weaponBoxHalfExtents(k_pistol)`.
- `weaponBoreHalfExtents(type)` = `drawnRoundRadius(type) + k_weapon_bore_wall` (12 + 5 = 17 for a bullet weapon). `k_weapon_bore_wall` 5 mm; `k_bullet_draw_radius` 12 mm (`modelling/weapon/round_size.hpp`).
- `detail::weaponMuzzleSet`: one muzzle at `(0, -inset, 0)` for every side arm except the shotgun; chainguns S/M put theirs `up = topSpinningPartUp(...)` above the axis (the precedent for an off-axis muzzle). `weaponMuzzleAnchor` is the muzzles' mean; `weaponGripPoint(type, carrier)` = `(0, -E.forward, 0) + trigger.offset - anchor`; `weaponTriggerBox` puts the trigger box (15, 25, 40) under the grip box's rear third: offset `(0, -(g.forward * 4 / 6), -(g.up + 40))`, `g` the envelope for every side arm but the crossbows.
- `kinematics/weapon_pose.hpp` `heldGunMuzzleAnchor`: the hold table puts `weaponGripPoint` on the hold key's grip; the muzzle anchor follows by the offsets above. So the muzzle relative to the trigger box centre is, in the gun frame (forward, up): today's pistol (191, 64); with (20, 100, 20) (166, 60): 25 mm back, 4 mm down; the revolver below (191, 109): 45 mm higher than today's pistol.
- `src/unbound/animation/reload_hand.hpp` `detail::pistolMagazineCenter(box, p)` and `src/unbound/animation/weapon_motion.hpp` `pistolMagazinePose` use `triggerGripPoint(held, k_pistol)`; `human_arm_pose.cpp` calls `pistolMagazineCenter(reload_held, progress)` and falls back to `triggerGripPoint(reload_held, weapon::WeaponType::k_pistol)`. After `PLAN-sidearm-revolver.md` the revolver's reload uses this placeholder too.
- After `PLAN-sidearm-support-hand.md`: side arms have support rows in `k_steady_pitch_intervals` (`modelling/suit/steady_pitch.hpp`), and `search --steady` covers them.
- This plan needs `PLAN-sidearm-revolver.md` and `PLAN-sidearm-support-hand.md` merged. `PLAN-sidearm-heavy-bullet.md` may land before or after (it edits `round_size.hpp`, leaving `drawnRoundRadius(k_revolver)` at 12).

## Design

### Numbers

| Value | | Source |
|---|---|---|
| `k_pistol_half_extents` | (20, 100, 20) (right, forward, up) | runway decision 3/17: 200 mm long, 40 mm round section, below the side-arm grip floor (the trigger box is the grip) |
| `k_revolver_chamber_gap` | 2 mm | engineering: wall between neighbouring chambers |
| `k_revolver_drum_wall` | 3 mm | engineering: outer wall of the drum |
| `k_revolver_chamber_ring_radius` | `2 * k_bullet_draw_radius + k_revolver_chamber_gap` = 26 mm | six chambers 60 degrees apart: neighbour distance `2 R sin 30 = R` holds two drawn rounds and the gap |
| `k_revolver_drum_radius` | `k_revolver_chamber_ring_radius + k_bullet_draw_radius + k_revolver_drum_wall` = 41 mm | 82 mm across (runway decision 6) |
| revolver envelope | right `k_revolver_drum_radius` 41, forward class length 115, up `k_revolver_chamber_ring_radius + weaponBoreHalfExtents(k_revolver).up` = 26 + 17 = 43 | box centred on the drum axis, covering the drum and the barrel above it |
| revolver muzzle | `(0, 0, k_revolver_chamber_ring_radius)` = up 26 | classic layout: the barrel continues the top chamber (runway decision 16) |

Recomputed: pistol bore 17 <= 20 (holds its round); revolver up 43 >= 26 + 17 (holds its bore at the muzzle height); revolver right 41 >= 17. Trigger boxes: pistol offset `(0, -(100 * 4 / 6), -(20 + 40))` = (0, -66, -60); revolver `(0, -(115 * 4 / 6), -(43 + 40))` = (0, -76, -83).

### Probe results

`generated/probe/sidearm-envelopes-2/` (BASE `ea1d20d`, no fixes; on top of the support patch of `PLAN-sidearm-support-hand.md`; sanity: the side-arm hold report of that base read light "hard 0 residuals 2", medium "residuals 5", heavy "residuals 14", as measured in `sidearm-support-3`). `k_pistol` stood in for each envelope in turn, since the revolver is not on that base:

| | Light pistol (20, 100, 20) | Revolver geometry (41, 115, 43), muzzle up 26 |
|---|---|---|
| hard failures | none | none |
| side-arm residual changes | heavy -85 gun share 0.001 -> 0.000, -80 0.007 -> 0.004 | light added: -85 cover 0.306, -80 cover 0.309; heavy -85 gun 0.001 -> 0.004, -80 entry removed |
| residuals inside [-30, 30] | none | none |
| support intervals (`--steady`) | unchanged on every suit | unchanged on every suit |
| `sidearm_snap_test`, static_asserts | pass | pass |
| new test failures | `weapon_geometry_test` (11 tests, old pistol size pins); `human_arm_pose_test` `HumanArmInnerReachTest.ASettledHoldTurnsAtMostThePromisedAngle` (case "medium slot 3 on false yaw 0 pitch -45": the wrist no longer falls at the inner reach where the test expected it) | `weapon_geometry_test` (5 tests: pistol-equal pins, the on-axis muzzle rule) |

So in this plan (pistol light, revolver drum) the expected residual change is the union: the pistol's rows as in the left column, the revolver's (today equal to the pistol's) as in the right.

### Rules

- `weaponBoxHalfExtents`: `case k_pistol: return k_pistol_half_extents;` and `case k_revolver:` the revolver envelope above, in the first `switch`.
- `detail::weaponMuzzleSet`: `case k_revolver:` one muzzle `{.right = 0, .forward = forward, .up = k_revolver_chamber_ring_radius}`.
- Crossbow static_asserts: compare with `detail::classRuleHalfExtents(weapon::WeaponType::k_pistol)` ("the wrist crossbow is never longer than the side-arm class rule" / "never wider").
- Magazine placeholder: `detail::pistolMagazineCenter(WeaponBoxPose const& box, weapon::WeaponType weapon, double p)` uses `triggerGripPoint(box, weapon)`; `pistolMagazinePose` passes the current slot's weapon; the fallback in `human_arm_pose.cpp` uses the reloading weapon.

### Public API sketch

```cpp
// unbound/modelling/weapon/weapon_geometry.hpp

/// \brief The light pistol's envelope (half extents right, forward, up): 200 mm long, a 40 mm
///   section, smaller than the side-arm class rule on every axis; below the side-arm grip floor
///   because its grip is the trigger box, which keeps its size. Holds its bore
///   (`weaponBoreHalfExtents(k_pistol)`, static_asserted).
inline constexpr FrameOffsetMm k_pistol_half_extents{
    .right = 20 * mm, .forward = 100 * mm, .up = 20 * mm};

/// \brief Wall between two neighbouring chambers of the revolver's drum. Engineering.
inline constexpr MilliMeterI32 k_revolver_chamber_gap = 2 * mm;

/// \brief The revolver drum's outer wall beyond a chamber. Engineering.
inline constexpr MilliMeterI32 k_revolver_drum_wall = 3 * mm;

/// \brief Distance of each of the drum's six chamber axes from the drum axis:
///   `2 * k_bullet_draw_radius + k_revolver_chamber_gap` (six chambers 60 degrees apart are `R`
///   apart, so two drawn rounds and the gap fit between neighbours). Also the revolver's muzzle
///   height above its envelope axis (the barrel continues the top chamber).
inline constexpr MilliMeterI32 k_revolver_chamber_ring_radius =
    (2 * k_bullet_draw_radius) + k_revolver_chamber_gap;

/// \brief The drum's radius: `k_revolver_chamber_ring_radius + k_bullet_draw_radius +
///   k_revolver_drum_wall`.
inline constexpr MilliMeterI32 k_revolver_drum_radius =
    k_revolver_chamber_ring_radius + k_bullet_draw_radius + k_revolver_drum_wall;

/// weaponBoxHalfExtents \detail additions:
///   `k_pistol`: `k_pistol_half_extents` (shorter than the class length and below the grip floor).
///   `k_revolver`: centred on its drum axis: `right = k_revolver_drum_radius`, `forward` the class
///   length, `up = k_revolver_chamber_ring_radius + weaponBoreHalfExtents(k_revolver).up` (the
///   barrel above the drum axis with its wall). "Every gun's length is its class's forward except
///   the thumper's" becomes "except the thumper's and the pistol's".

/// weaponMuzzles \detail addition:
///   - `k_revolver`: `right == 0`, `up = k_revolver_chamber_ring_radius` (the top chamber's line),
///     `forward == 0`.
///   ("every other weapon: `right == up == 0`" stays for the rest.)

static_assert(weaponBoxHalfExtents(weapon::WeaponType::k_pistol).right >=
                      weaponBoreHalfExtents(weapon::WeaponType::k_pistol).right &&
                  weaponBoxHalfExtents(weapon::WeaponType::k_pistol).up >=
                      weaponBoreHalfExtents(weapon::WeaponType::k_pistol).up,
              "the light pistol holds its bore");

// src/unbound/animation/reload_hand.hpp

/// \brief The centre of the loose magazine on the held magazine side arm `weapon` posed as `box`
///   at magazine reload progress `p`, or `nullopt` from `k_pistol_magazine_seated_from` (0.8) on.
///   With `S = triggerGripPoint(box, weapon)` (seated), `O = S - box.up * k_pistol_magazine_out_mm`
///   and `D = O - (0, 0, k_pistol_magazine_drop_mm)`, linear within each fifth: `[0, 0.2)` S to O;
///   `[0.2, 0.4)` O to D; `[0.4, 0.6)` D to O; `[0.6, 0.8)` O to S. `p` below 0 counts as 0.
/// \pre `weapon` is `k_pistol` or `k_revolver`; `box` a pose of `weapon`'s envelope with unit
///   orthogonal axes.
[[nodiscard]] std::optional<Vec3<Length>> pistolMagazineCenter(WeaponBoxPose const& box,
                                                               weapon::WeaponType weapon, double p);

// src/unbound/animation/weapon_motion.hpp: pistolMagazinePose reads the current slot's weapon
// (`state.spawn.loadout.weapons[state.live.slots.current]`, the one `reloadMotion` reports) for
// every trigger point it uses; its Doxygen says "the reloading pistol or revolver".
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `modelling/weapon/weapon_geometry.hpp` | `//unbound/modelling:weapon` | 618 |
| `modelling/suit/hold_table.hpp` (residual data) | `//unbound/modelling:hold_table` | 522 |
| `modelling/suit/steady_pitch.hpp` (support rows) | `//unbound/modelling:suit` | 603 |
| `animation/reload_hand.hpp`, `weapon_motion.hpp`, `human_arm_pose.cpp` | `//src/unbound/animation:human_arm` and the weapon-motion target | about 180 |

Step 1 alone rebuilds the 618; the data steps after it rebuild their dependents once. Size: 6 production files plus about 12 test updates; 3 packages (modelling weapon, modelling suit data, animation). Estimate 60 to 100 coder turns.

### Derived data

- Muzzle anchors of the pistol and the revolver move (sim-visible): rounds leave the new muzzles. `kernel_identity_test` is run; its scenario fires no pistol or revolver, so the hash is expected unchanged; if it reports a change, rewrite it and name old and new values in the commit message. Snapshot and replay versions: unchanged (no layout or range change); recordings with pistol or revolver fire replay differently (one-binary determinism, dev formats).
- `k_hold_cover_residuals`: side-arm entries regenerated (`search --hold --class side --report`).
- `k_steady_pitch_intervals`: side-arm rows re-searched (`search --suit <suit> --steady`); expected unchanged.
- Hold rows, joint-limit tables: unchanged.

## Acceptance criteria

1. `weaponBoxHalfExtents(k_pistol) == k_pistol_half_extents` = (20, 100, 20); `weaponBoxHalfExtents(k_revolver)` = (41, 115, 43); the revolver's only muzzle is `(0, 0, 26)`; the drum constants are declared as sketched.
2. Every other weapon's envelope and muzzles are unchanged (wrist crossbows included); the crossbow static_asserts compare with `detail::classRuleHalfExtents(k_pistol)`.
3. `detail::pistolMagazineCenter` takes the weapon; no production call passes `k_pistol` for a revolver's box (`grep triggerGripPoint(.*k_pistol` finds none in `animation/`).
4. `hold_search_test` passes with regenerated side-arm residuals; the report prints no hard failure and no side-arm residual inside [-30, 30]; `k_hold_curves` untouched.
5. The side-arm rows of `k_steady_pitch_intervals` equal what `search --steady` prints for each suit.
6. `tools/run_tests.sh` and the three merge-gate scripts pass; the kernel hash is unchanged or rewritten with old and new values in the commit message.

## Test contract

- `weaponBoxHalfExtents(k_pistol)`: shorter than `weaponClassTarget(k_side_arm).forward`; `right` and `up` below `k_weapon_side_arm_grip_min_half_section`; holds its bore (`>= weaponBoreHalfExtents`). Not the literals.
- `weaponBoxHalfExtents(k_revolver)`: `right == k_revolver_drum_radius`; `up == k_revolver_chamber_ring_radius + weaponBoreHalfExtents(k_revolver).up`; `forward` the class length; wider and taller than the pistol's. `k_revolver_chamber_ring_radius >= 2 * k_bullet_draw_radius` (six drawn rounds fit the ring: neighbour distance `2 R sin 30 = R`).
- `weaponMuzzles(k_revolver)`: size 1, `(0, 0, k_revolver_chamber_ring_radius)`; every other single-muzzle weapon except the chainguns S/M keeps `right == up == 0` (the existing test, with the revolver excepted).
- `weaponGripPoint(k_revolver, k_side_arm)` and `(k_pistol, k_side_arm)` follow the documented formula; the revolver's muzzle lies `E.up + 40 + k_revolver_chamber_ring_radius` above its trigger box centre (gun frame), the pistol's `E.up + 40`.
- Wrist crossbows: envelope, trigger box and bore equal to what they were (compare with the class rule's pistol, `detail::classRuleHalfExtents(k_pistol)`, not with `weaponBoxHalfExtents(k_pistol)`); the ball launcher's envelope equals the class rule's, not the pistol's.
- `pistolMagazineCenter(box, w, p)`: for `w = k_revolver` the seated point is `triggerGripPoint(box, k_revolver)`, which differs from the pistol's on the same box; the fifths as documented for both weapons; `p >= 0.8` -> `nullopt`.
- `pistolMagazinePose` with a revolver reloading: the magazine box lies on the revolver's trigger point at `p = 0` (relation through the public function and `triggerGripPoint`).
- Smoke: a revolver held at level aim fires; the spawned round's start equals `heldGunMuzzleAnchor(state, aim, k_revolver, k_side_arm).muzzle_anchor` of the tick-start pose (the existing rule). For one state holding the revolver and the same state holding the pistol in that slot, the two anchors differ, in the held gun's frame (`HeldGun::basis`), by `weaponGripPoint(k_pistol, k_side_arm) - weaponGripPoint(k_revolver, k_side_arm)` (within 1e-6 mm): the hold puts both grip points on the same world point.
- Existing tests to update (from the probe; keep each intent): `weapon_geometry_test` cases `WeaponBoxHalfExtentsTest.EveryGunOfOneClassHasTheSameLength`, `EveryNonImpalerGunFollowsTheBoreAndGripRule`, `EverySideArmButTheThumperHasTheClassLengthAndTheThumperIsShorter`, `SideArmGripFloorIsWiderThanTheGeneralOneAndBoundsThePistol`, `WeaponClassTargetTest.SideArmTargetIsTheDocumentedMaximumBelowTheSmallClass`, `BallLauncherTest.EnvelopeIsThePistols`, `WeaponMuzzlesTest.EveryOtherSingleMuzzleWeaponLeavesOnTheEnvelopeAxis`, the `WristCrossbowGeometryTest` cases comparing with the pistol (they compare with the class rule instead); `human_arm_pose_test` `HumanArmInnerReachTest.ASettledHoldTurnsAtMostThePromisedAngle` (its case list: keep the promise check over the cases whose wrist reaches the inner reach; the promise itself, at most 15.5 degrees on light and heavy, stays).
- Must not be tested: the literals of the Numbers table beyond the documented relations, residual values, interval values.

## Playtest steps

P-WPN-87 (side-arm sizes), `./play --host` on `drop`, light suit, then heavy:
1. Pistol drawn, third person side view: the pistol is visibly shorter and slimmer than the shotgun; rounds leave its front face. Wrong: rounds appearing behind or below the drawn gun.
2. Revolver drawn: a chunky block (about 8 cm wide and tall) until its model lands; rounds leave near its top front edge, not its centre. Wrong: rounds leaving the middle of the block.
3. First person, light suit, looking about 80 degrees down with the revolver: the gun covers more of the lower screen than the pistol; acceptable as long as the screen centre stays free.

## Sequencing

1. Geometry: drum constants, `k_pistol_half_extents` and its static_assert, the two `weaponBoxHalfExtents` cases, the revolver muzzle case, the crossbow static_asserts, Doxygen; `pistolMagazineCenter`'s weapon parameter and its two callers, `pistolMagazinePose`. Build; run `bazel test //...`; update the listed `weapon_geometry_test` and `human_arm_pose_test` cases. Do not commit yet: `hold_search_test` fails until step 2.
2. Data: `bazel run //tools/arm_layout:search -- --hold --class side --report` (about 10 s), replace the side-arm entries of `k_hold_cover_residuals`; `bazel run //tools/arm_layout:search -- --suit light --steady`, `medium`, `heavy` (seconds each), replace the side-arm rows of `k_steady_pitch_intervals` with the printed ones (leave small and medium rows). `bazel test //...`; rewrite the kernel hash if reported. Commit steps 1 and 2 together (the first green tree).
3. `tools/run_tests.sh` and the three merge-gate scripts.

Needs `PLAN-sidearm-revolver.md` and `PLAN-sidearm-support-hand.md` merged. Not beside a plan editing `weapon_geometry.hpp`, `hold_table.hpp` or `steady_pitch.hpp`; may run beside `PLAN-sidearm-heavy-bullet.md` only if the orchestrator accepts both rebuilding `modelling:weapon`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`sidearm-envelopes-2`, BASE `ea1d20d`, sanity passed, no fixes; the revolver measured through the pistol as stand-in).
- [x] Playtest and issue IDs are free or exist (P-WPN-87); no scene-script shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`weapon_geometry.hpp` already reads `round_size.hpp`).
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (integer-mm envelope data; the sim reads it through `heldGunMuzzleAnchor` as today).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
