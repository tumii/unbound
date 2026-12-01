# PLAN-weapon-drawn-parts-split: the drawn weapon parts in a leaf header of their own

Status: ready
Pair: normal
Backlog source: docs/plans/PLAN-RUNWAY-sidearms.md, "Open decisions for the developer", architecture follow-up (developer chose to do it, session of 2026-12-01)
Concept sources: none (a build-structure change; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`unbound/modelling/weapon/weapon_geometry.hpp` holds both the numbers the simulation reads (envelopes, muzzles, grip, trigger box, rail) and the drawn solids (`weaponParts` and every part table).
So any change to a drawn part (a model shape, a revolver drum, an impaler limb's look) rebuilds and re-tests 666 targets, 175 of them physics, kinematics and server.
After this plan the drawn parts live in a leaf header that 194 targets reach, none of them simulation targets. A model change then costs about a third of today's rebuild, and the simulation never recompiles for one.
No value changes: every envelope, muzzle, part and pose stays the same to the millimetre.

## Scope

- In: a new header `unbound/modelling/weapon/drawn_weapon_parts.hpp` (target `//unbound/modelling:drawn_weapon_parts`) holding every declaration in the "Moves" list below. In `weapon_geometry.hpp`, `weaponMuzzleSet` and `weaponFoldedHalfExtents` are restated from the envelope constants instead of reading part tables. Static asserts in the new header prove the restated values equal the part-derived ones. Includes and BUILD deps follow in every user and test.
- Out: any value change; renaming any public symbol; splitting `weapon_geometry_test.cc` into two suites (the tester may do it later); the model-shape issues 26-09-29-03 and 26-11-14-12; the unused `weapon_geometry.hpp` include in `src/unbound/render/course_prop.cpp` (leave it); MAP.md (the orchestrator updates it on landing).

## Current state

- `//unbound/modelling:weapon` (`unbound/modelling/BUILD.bazel` lines 41-54) has hdrs `weapon/round_size.hpp`, `weapon/weapon_geometry.hpp`, `weapon/weapon_part.hpp`, and deps `:frame_offset`, `//unbound/common:fundamental_types`, `//unbound/common:units`, `//unbound/common:weapon`.
- `weapon_geometry.hpp` is 1531 lines. Sim-visible reads: `kinematics/weapon_pose.hpp` reads `weaponGripPoint`, `weaponBoxHalfExtents`, `weaponMuzzles`, `weaponMuzzleAnchor`, `muzzleIndexForShot` and `k_grapple_launcher_half_extents`. `physics/action_gate.hpp` and `physics/projectile.hpp` read `muzzleIndexForShot`. `weaponGripPoint` reads `weaponTriggerBox` and `weaponRail`. `modelling/suit/suit_geometry.hpp` reads `k_melee_grip_half_extents` and `k_weapon_trigger_half_extents`. `modelling/suit/tube_arms.hpp` reads `weaponFoldedHalfExtents` and `weaponGripPoint`. `modelling/suit/thruster_placement.hpp` reads `weaponClassTarget`. `modelling/suit/rail_claw.hpp` reads `weaponRail`, `k_rail_grip_saddle_half_length` and `k_weapon_rail_half_section`.
- Two sim-visible functions read the part tables today:
  - `detail::weaponMuzzleSet` (line 1324): the chaingun s/m muzzle `up` is `topSpinningPartUp(k_chaingun_s_parts / k_chaingun_m_parts)`, and the shotgun muzzles are the offsets of `k_shotgun_parts`.
  - `weaponFoldedHalfExtents` (line 988): the impaler/imploder s/m/l use `detail::foldedRadius(weaponParts(type), parts[0])`, and the impaler/imploder XS use `detail::k_impaler_xs_spine` and `detail::k_impaler_xs_parts[1]`.
- Drawn-only users, outside tests:
  - `src/unbound/animation/weapon_motion.hpp` (target `//src/unbound/animation:weapon`): `weaponParts`, `k_weapon_part_max`, `weaponMagazineBox`, `k_shotgun_break_deg`, `k_pistol_magazine_half_extents`.
  - `src/unbound/animation/reload_hand.hpp` and `.cpp` (target `:human_arm`): `weaponParts`, `k_shotgun_break_deg`, `k_pistol_magazine_half_extents`, `k_pistol_magazine_seat_drop`, `k_revolver_frame_half_width`.
  - `src/unbound/animation/arm_layout.cpp` line 1513 (target `:arm_layout`): `weaponParts`.
- Tests that use moved symbols: `//unbound/modelling:weapon_geometry_test` (`weapon_geometry_test.cc`), `//src/unbound/animation:weapon_motion_test`, `:sidearm_reload_test`, `:sidearm_snap_test`, `:reload_motion_test`, and `//src/unbound/app:chaingun_barrel_smoke_test`.
- Dependency rules (`scripts/dependency_rules.txt`) are per package: `animation -> modelling`, `render:* -> modelling` and the app tests' edges already allow a new `//unbound/modelling` target. No rule edit is needed.
- Issue links inside the moved text: `/// \todo ISSUE 26-09-29-03` on `weaponParts` (line 915) moves with it. 26-09-07-09 (line 32), 26-10-19-09 (80), 26-11-04-04 (315), 26-09-03-21 (442) and 26-09-28-17 (1258) stay.

## Design

### What moves and what stays

`drawn_weapon_parts.hpp` includes `weapon_geometry.hpp`, because parts are built inside the envelope. Nothing in `weapon_geometry.hpp` may include or name anything from the new header. Namespaces stay as they are: public names in `unbound::modelling` (inline), helpers in `unbound::detail`.

**Moves** (verbatim with their Doxygen, in their current relative order):
- public: `k_pistol_receiver_half_length`, `k_pistol_barrel_half_length`, `k_revolver_frame_half_width`, `k_revolver_rear_half_length`, `k_revolver_drum_half_length`, `k_revolver_strap_half_thickness`, `roundedCornerRadius`, `weaponParts` (with its ISSUE 26-09-29-03 link), `k_weapon_part_max`, `k_pistol_magazine_half_extents`, `k_pistol_magazine_seat_drop` with its static_assert, `weaponMagazineBox`, `k_shotgun_break_deg`.
- `detail`:
  - Part tables: `shotgunParts`, `k_shotgun_parts`, `k_ball_launcher_parts`, `roundedLauncherParts`, `k_mortar_parts`, `k_thumper_parts`, `k_grenade_launcher_s_parts`, `_m_parts`, `_l_parts`, `k_railgun_parts`, `pistolParts`, `k_pistol_parts`, `revolverParts`, `k_revolver_parts`, `chaingunParts`, `k_chaingun_s_parts`, `_m_parts`, `_l_parts`.
  - Crossbow construction: `halfLimbs`, `impalerSpine`, `impalerLimb`, `k_impaler_xs_spine`, `impalerXsParts`, `k_impaler_xs_parts`, `k_impaler_s_limb`, `_m_limb`, `_l_limb`, `k_impaler_s_spine`, `_m_spine`, `_l_spine`, `rolledLimb`, `impalerParts`, `k_impaler_s_parts`, `_m_parts`, `_l_parts`.
  - Checks and part-reading helpers: `foldedLimbsStayOnTheSpine` with its four static_asserts, `foldedRadius`, `cornerRadiiFitTheirParts` with its static_assert, `topSpinningPartUp`, `chaingunLRingRadiusMatchesItsBarrels` with its static_assert, `weaponMuzzlesInsideTheModel`, `everyWeaponsMuzzlesInsideTheModel` with its static_assert.

**Stays** in `weapon_geometry.hpp`: everything not listed above. That includes all envelope, bore, class-target and grip-floor rules; the chaingun ring radius and barrel constants; `k_chaingun_l_axis_right` and the `k_chaingun_l_left_axis` / `k_chaingun_l_right_axis` / `k_chaingun_l_ring_radius` constants; the impaler limb constants and `impalerLimbHalfSpan` / `impalerEnvelope`; the revolver drum and chamber constants; `k_shotgun_barrel_gap` (the shotgun bore reads it); `weaponFoldedHalfExtents`; the trigger box, rail, grip point and muzzle functions; the melee and grapple extents; and every static_assert not named above.

**Split**: `detail::foldedEnvelopesFitTheBox` keeps only its first loop part (folded no larger than the box, every type) and stays. Its crossbow-structure part moves to the new header as `detail::crossbowsHoldTheirSpineAndLimbs()`: `parts[0].offset == 0` and `parts.size() == 1 + 2 * crossbowLimbCount(type)` for every type with `crossbowLimbCount(type) > 0`. It carries its own static_assert.

### Restated sim-visible values (in `weapon_geometry.hpp`, no part table read)

- `weaponMuzzleSet`, `k_chaingun_s` and `k_chaingun_m`: `up = chaingunRingRadius(type)`. The first barrel of `chaingunParts` sits at angle 0, `up = roundedMm(ring * cos 0) = ring`, and every other barrel is lower, so this equals `topSpinningPartUp(parts)`.
- `weaponMuzzleSet`, `k_shotgun`: with `E = weaponBoxHalfExtents(k_shotgun)`, entry 0 is `{-(E.right / 2), forward, 0}` and entry 1 is `{E.right / 2, forward, 0}`. `shotgunParts` puts its barrels at `+-E.right / 2`, `up = 0`.
- `weaponFoldedHalfExtents`, impaler/imploder s/m/l: `(R, spine.forward, R)`, where `spine = detail::classRuleHalfExtents(type)` and `R = detail::impalerFoldedRadius(type)` (new, below). `foldedRadius` over the parts gives the same: every folding part is the same limb at another roll, `rolledLimb` changes only `roll`, and the limb's `offset.up`, `half_extents.up` and `half_extents.forward` are `spine.up + k_impaler_hinge_standoff`, `k_impaler_limb_half_thickness` and `k_impaler_limb_half_width`.
- `weaponFoldedHalfExtents`, impaler/imploder XS: with `spine = detail::classRuleHalfExtents(k_pistol)`: `right = max(spine.right, detail::k_impaler_xs_limb_half_width)`, `forward = spine.forward`, `up = max(spine.up, spine.up + detail::k_impaler_xs_hinge_standoff + detail::k_impaler_xs_limb_half_thickness)`. This is the same construction `weaponBoxHalfExtents` already uses for the XS envelope's `up`.

### Proof that the restated values equal the parts (new, in `drawn_weapon_parts.hpp`)

`detail::restatedValuesMatchTheParts()` with a static_assert. It checks, for every `WeaponType`:
- chaingun s/m: `weaponMuzzles(t)[0].up == topSpinningPartUp(weaponParts(t))`;
- shotgun: the two muzzles' `(right, up)` equal the `(offset.right, offset.up)` of the two `weaponParts(k_shotgun)` boxes, ordered by increasing `right`;
- every crossbow with `crossbowLimbCount(t) > 1`: `weaponFoldedHalfExtents(t) == (r, parts[0].half_extents.forward, r)` with `r = foldedRadius(parts, parts[0])`;
- every crossbow with `crossbowLimbCount(t) == 1`: `weaponFoldedHalfExtents(t)` equals the previous formula `(max(spine.right, limb.half_extents.forward), spine.forward, max(spine.up, limb.offset.up + limb.half_extents.up))`, with `spine = k_impaler_xs_spine.half_extents` and `limb = k_impaler_xs_parts[1]`.

If a later drawn-part edit breaks one of these, the build fails. That is intended: a muzzle or folded-envelope change is a sim change and must be made in `weapon_geometry.hpp`.

### Dependency direction

`//unbound/modelling:drawn_weapon_parts` depends on `:weapon`, `:frame_offset`, `//unbound/common:fundamental_types`, `//unbound/common:units` and `//unbound/common:weapon`. `:weapon` must not depend on it (no cycle). New edges: animation `:weapon`, `:human_arm` and `:arm_layout`, and the six test targets above, to `//unbound/modelling:drawn_weapon_parts`. All of them fall under existing package rules.

### Public API sketch

New header top comment and the new or changed declarations. Every moved declaration keeps its current Doxygen word for word.

```cpp
// unbound/modelling/weapon/drawn_weapon_parts.hpp
// The solids each weapon is drawn from (weaponParts and its tables), the pistol's magazine, the
// shotgun's break and the checks that bind them to the envelope, muzzles and folded extents of
// weapon_geometry.hpp. Presentation reads this header; nothing the simulation builds includes it.

namespace unbound::detail {
/// \brief The folded radius of impaler or imploder s/m/l `type`: the smallest integer mm
///   `R >= max(spine.right, spine.up)` with `R^2 >= (spine.up + k_impaler_hinge_standoff +
///   k_impaler_limb_half_thickness)^2 + k_impaler_limb_half_width^2`, `spine =
///   classRuleHalfExtents(type)`. Pure, constexpr.
/// \pre `crossbowLimbCount(type) > 1`.
[[nodiscard]] constexpr MilliMeterI32 impalerFoldedRadius(weapon::WeaponType type);
}  // lives in weapon_geometry.hpp, beside impalerEnvelope

/// \brief The envelope of `type` drawn folded (at rest), as half extents in the weapon frame.
/// \detail Impaler / imploder s/m/l: `(R, spine.forward, R)` with `spine =
///   detail::classRuleHalfExtents(type)` (the first `weaponParts` entry's half extents) and `R =
///   detail::impalerFoldedRadius(type)`, so every part of the impaler, the spine included and
///   every half-limb fully folded (`weaponPartPoses` at `fold = 1`) at every roll, lies inside
///   this envelope (drawn_weapon_parts.hpp static_asserts the equality with the parts).
///   `k_sword`, `k_shock_baton`, `k_speed_lance` and `k_buckler`: `k_melee_grip_half_extents`
///   (the grip alone; the blade is drawn only in the swing). The wrist crossbows (impaler and
///   imploder XS), with `spine = detail::classRuleHalfExtents(k_pistol)`: `(max(spine.right,
///   detail::k_impaler_xs_limb_half_width), spine.forward, max(spine.up, spine.up +
///   detail::k_impaler_xs_hinge_standoff + detail::k_impaler_xs_limb_half_thickness))`, the
///   folded bar at its one roll; its `right` never exceeds the side-arm class rule's
///   (static_asserted). Every other type: `weaponBoxHalfExtents(type)`. Never larger than
///   `weaponBoxHalfExtents(type)` on any axis. Pure, constexpr.
[[nodiscard]] constexpr FrameOffsetMm weaponFoldedHalfExtents(weapon::WeaponType type);

/// weaponMuzzles: Doxygen unchanged except these two entries:
///   - `k_chaingun_s`/`k_chaingun_m`: `right == 0`, `up = chaingunRingRadius(type)`, the ring's top
///     barrel (equal to the largest `offset.up` among the weapon's `spins` parts of `weaponParts`,
///     static_asserted in drawn_weapon_parts.hpp).
///   - `k_shotgun`: with `E = weaponBoxHalfExtents(k_shotgun)`, entry 0 `(-(E.right / 2), forward,
///     0)`, entry 1 `(E.right / 2, forward, 0)`: the `offset.right`/`offset.up` of the two
///     `weaponParts` boxes ordered by increasing `right` (static_asserted in
///     drawn_weapon_parts.hpp).
```

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `weapon_geometry.hpp` | `//unbound/modelling:weapon` | 666 today, 175 of them in physics, kinematics, server and serve |
| `drawn_weapon_parts.hpp` (new) | `//unbound/modelling:drawn_weapon_parts` | 194 after the plan (the rdeps of animation `:weapon`, `:human_arm` and `:arm_layout` plus two tests); none in physics, kinematics, server or serve |
| `weapon_motion.hpp`, `reload_hand.hpp` | animation `:weapon` (143), `:human_arm` (193) | include line only |

Each of steps 1 to 3 touches `weapon_geometry.hpp` or the users of it once, so each rebuilds the 666 targets once. Commit each step on its own.
Size: 15 files (2 headers, 4 animation sources, 6 test sources, 3 BUILD files), 3 packages (modelling, animation, app tests only). That is over the dozen-file guide, but 11 of the 15 files get only an include line or a dep line. About 60 coder turns.

### Derived data

None. Every value is unchanged, so the kernel hash, the snapshot version, the hold tables, the layouts and the residual lists stay as they are. MAP.md's `//unbound/modelling` paragraph gains the new header; the orchestrator writes that on landing.

## Acceptance criteria

- `grep -nE "weaponParts|k_[a-z_]*_parts\b|weaponMagazineBox|k_shotgun_break_deg|k_pistol_magazine_|k_weapon_part_max|roundedCornerRadius|foldedRadius|topSpinningPartUp" unbound/modelling/weapon/weapon_geometry.hpp` matches only Doxygen text, no declaration or use in code.
- `unbound/modelling/weapon/drawn_weapon_parts.hpp` declares every name in the "Moves" list, plus `detail::crossbowsHoldTheirSpineAndLimbs` and `detail::restatedValuesMatchTheParts`, each with its static_assert.
- `bazel query 'somepath(//src/unbound/physics/... + //unbound/kinematics/... + //src/unbound/server/... + //src/unbound/serve/..., //unbound/modelling:drawn_weapon_parts)'` prints nothing.
- `bazel query 'rdeps(//..., //unbound/modelling:drawn_weapon_parts)' | wc -l` is at most 200.
- No existing test's assertion changes: the diff of every `*_test.cc` adds only `#include "unbound/modelling/weapon/drawn_weapon_parts.hpp"`, and each test target's BUILD block adds only the new dep.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` all pass.
- `grep -rn "ISSUE 26-09-29-03" unbound/modelling/weapon/` finds the link only in `drawn_weapon_parts.hpp`.

## Test contract

This is a refactor, so the existing suites are the contract and must pass unchanged. Optional for the tester, only where `weapon_geometry_test.cc` does not already cover it:
- `weaponMuzzles`: for `k_chaingun_s` and `k_chaingun_m`, `up == chaingunRingRadius(type)` and equals the largest `offset.up` of the `spins` parts of `weaponParts(type)`. For `k_shotgun`, the two muzzles mirror each other (`right` opposite, `up` equal) and match the two `weaponParts` boxes' offsets.
- `weaponFoldedHalfExtents`: for every crossbow (XS, s, m, l of both families), every part of `weaponPartPoses` at `fold = 1` lies inside the folded envelope, and the folded envelope is no larger than `weaponBoxHalfExtents` on any axis.
- `detail::impalerFoldedRadius`: for s, m and l, the result is at least `max(spine.right, spine.up)`, and `R - 1` breaks the stated inequality (`R` is the smallest). Its precondition is `crossbowLimbCount(type) > 1`; other types are undefined and must not be tested.
- Must not be tested: any literal mm value (radii, half extents, part counts beyond the stated relations), and header placement (that is the reviewer's grep).
- Smoke: `//:smoke` and `//src/unbound/app:chaingun_barrel_smoke_test` pass unchanged (the drawn chaingun, impalers and pistols render from the moved tables).

## Playtest steps

None. Nothing a player sees changes.

## Sequencing

Every step builds green and is one commit. Run `bazel build --config=quiet //... //:smoke` and `bazel test --config=quiet //...` before each commit.

1. **Forwarding header and edges.** Add `unbound/modelling/weapon/drawn_weapon_parts.hpp`, containing only the top comment above, `#pragma once` and `#include "unbound/modelling/weapon/weapon_geometry.hpp"`. Add the `cc_library` `drawn_weapon_parts` to `unbound/modelling/BUILD.bazel` with the deps from "Dependency direction". Add the include to `src/unbound/animation/weapon_motion.hpp`, `reload_hand.hpp`, `reload_hand.cpp` and `arm_layout.cpp`, and to the six test sources; add the dep to their targets (animation `:weapon`, `:human_arm`, `:arm_layout`, and the six test targets). Keep every existing `weapon_geometry.hpp` include and `:weapon` dep where the file still uses a staying name. Run `python3 scripts/unused_deps.py --check`; the forwarding header counts as used wherever it is included.
2. **Restate.** In `weapon_geometry.hpp`, add `detail::impalerFoldedRadius` right after `detail::impalerEnvelope`, using the same `ceilSqrt` form: `R = max(ceilSqrt(w^2 + rt^2), max(spine.right, spine.up))`. Rewrite the chaingun s/m and shotgun cases of `weaponMuzzleSet` and the crossbow cases of `weaponFoldedHalfExtents` as in "Restated sim-visible values", with the Doxygen from the API sketch. Keep the part tables where they are for now, so the existing static_asserts (muzzles inside the model, folded fits the box) check the restatement in this same build. Add `detail::restatedValuesMatchTheParts` and its static_assert at the end of `weapon_geometry.hpp` for now.
3. **Move.** Cut every declaration in the "Moves" list into `drawn_weapon_parts.hpp`, after its include, in the current relative order with Doxygen and issue links. Split `foldedEnvelopesFitTheBox` as described, and move `restatedValuesMatchTheParts` to the end of the new header. Add `<array>`, `<cstddef>`, `<optional>`, `<span>` and `<numbers>` to the new header as its code needs. Remove includes from `weapon_geometry.hpp` that it no longer uses. Then run the four gates from the acceptance criteria.

This plan cannot run in parallel with a plan that edits `weapon_geometry.hpp`, `weapon_motion.hpp`, `reload_hand.*` or `arm_layout.cpp`. It can run beside the audio plan `PLAN-heavy-bullet-sound.md` (disjoint files).

## Out of scope / follow-ups

- Splitting `weapon_geometry_test.cc` (1880 lines) into envelope and drawn-part suites, so a part change re-runs only the part tests: the tester's call, or a later plan.
- `src/unbound/render/course_prop.cpp` includes `weapon_geometry.hpp` but uses none of its names. A one-line follow-up, not this plan.
- Worth a later look: `weaponTriggerBox` and `weaponRail` stay sim-visible through `weaponGripPoint`, so a trigger or rail look change still rebuilds the sim. Splitting them would need a sim-side grip rule independent of the drawn boxes.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (rdeps counts from `bazel query` at 0a2fd06).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise needs a probe: the equalities are compile-time static_asserts in the coder's own build.
- [x] No playtest, no issue closed; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`drawn_weapon_parts -> weapon` only).
- [x] Blast radius filled in; each shared-header edit is a step of its own; the size is stated and justified.
- [x] Simulation invariants hold (no value changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
