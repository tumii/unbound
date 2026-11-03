# PLAN-speed-lance-3-rules: the speed lance's geometry, damage and reach as pure leaves

Status: ready
Pair: low (six files in three new leaf targets with no dependents yet; pure functions, every formula written down; no sim, wire or threading change)
Backlog source: docs/backlog/ZZZ-housekeeping.md, bullet "add weapon: speed lance", refined with the developer in planning (draft quoted in `PLAN-speed-lance-4-sim.md`).
Concept sources: guidance/unbound - numbers - weapons.csv row "speedlance,damage dependent on current velocity" and the melee note "Melee ignores shield"; guidance/unbound - weapons - public summary.csv row "(speed) lance,weapon with a bit of range, damage proportional to relative speed"; guidance/unbound - numbers - weapons.csv weapons note "There will be no one-shotting, a few exceptions may apply (e.g. mortar)". The developer decided that the draft's base + quadratic rule with its one-shot at 300 km/h is a reading of these rows and needs no deviation file. guidance/deviation-armor-damage-reduction.md applies: "each pellet, blast, shockwave part and melee swing pays it once".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 3 of 5. Series: 1 wire (`PLAN-speed-lance-1-wire.md`) -> 2 row (`PLAN-speed-lance-2-row.md`) -> **3 rules** (this) -> 4 sim (`PLAN-speed-lance-4-sim.md`) -> 5 visuals (`PLAN-speed-lance-5-visuals.md`, draft).

## Goal

The sim's lance pass (plan 4) and the lance's drawing (plan 5) must read one definition of where the lance is and what a hit deals, so that "visuals are identical to the physical hit zone" (draft). This plan writes that definition as three small leaf targets that nothing depends on yet. They can be built and tested in isolation without rebuilding the tree.

## Scope

- In: `//unbound/modelling:speed_lance` (length, tip distance, tuck point per suit); `//unbound/game:speed_lance` (base damage, the 300 km/h one-shot reference, `speedLanceHitpoints`, `speedLanceOneShotSpeed`, `holdsToDeploy`); `//unbound/kinematics:speed_lance` (`SpeedLanceAxis`, `speedLanceAxis`, `speedLanceTouches`, `speedLanceClosingSpeed`).
- Out: any caller (plans 4 and 5); visual-only numbers (shaft radius, taper, ring placement: plan 5); hits on deployables or flags (melee never hits them); a line-of-sight test (the blade has none either).

## Current state

- `unbound/kinematics/weapon_pose.hpp` (`:weapon_pose`): `eyePoint(state)` (the sim eye of the committed look, following the posed head), `aimDirFromViewAngles(state)` (unit view direction from `live.look.view_yaw/view_pitch`), `detail::aimBasis(aim_dir)` (orthonormal `forward`/`right`/`up`; `right = cross(aim, world_up)`, the viewer's right; a world +x fallback near vertical).
- `unbound/kinematics/suit.hpp` (`:suit`): `suitCapsule(suit)`. A capsule's bottom sphere centre is at the feet + `radiusMm()`, and its core segment is `segmentLengthMm()` long and vertical (`Capsule`, `kinematics/volume.hpp`).
- `unbound/modelling/suit/body.hpp` (`//unbound/modelling:suit`): `BodyProportions` (`shoulder_up`, `shoulder_half_width`, ...), `eyeRestPoint(p)`; `suit_geometry.hpp`: constexpr `suitGeometry(t).body_proportions`. `derivedThrowOffset` is the precedent for "a body-frame point minus the eye rest point = an aim-frame offset with its origin at the eye".
- `unbound/common/suit/suits.hpp`: `armor` 500/1500/3500, `armor_damage_reduction` 1/2/4 (light/medium/heavy). `unbound/game/armor_hit.hpp` (`:armor_hit`): `reducedArmorDamage`. `unbound/game/shock.hpp` is the precedent for a constexpr manual rounding (`+ 0.5`, since `llround` is not constexpr).
- `unbound/common/units.hpp`: `Speed` (m/s, F64), `MilliMeterI32`, `ExactSpeed` vectors on `AgentBody::velocity`.
- After plan 2, `weapon::WeaponType::k_speed_lance` exists.

## Design

Three new targets, each one header, header-only. All three are leaves: nothing in the tree depends on them until plan 4. New edges are all package edges that MAP.md already allows (modelling -> common; game -> common; kinematics -> modelling, game, state, common).

**`unbound/modelling/weapon/speed_lance.hpp`**, target `//unbound/modelling:speed_lance`, deps `:frame_offset`, `:suit`, `//unbound/common:suit`, `//unbound/common:units`.
- `k_speed_lance_length = 3000 * mm` (`MilliMeterI32`). Source: draft "The lance is 3m long".
- `k_speed_lance_tip_distance = 3000 * mm`. Source: draft "the tip is actually in the center in 3m distance".
- `k_speed_lance_tuck_drop = 150 * mm`. Engineering choice: how far below the shoulder joint the lance passes under the arm. Plan 5 may retune it when it poses the arm, and the sim follows from the same constant.
- `speedLanceTuckOffset(suit)`: the point the lance passes under the left arm, in the aim frame with its origin at the eye. With `p = suitGeometry(suit).body_proportions` and `e = eyeRestPoint(p)`: `{.right = -p.shoulder_half_width - e.right, .forward = -e.forward, .up = p.shoulder_up - k_speed_lance_tuck_drop - e.up}` (body-frame left shoulder line, at the torso's mid depth, minus the eye, as in `derivedThrowOffset`). Source: draft "held under the left arm".

**`unbound/game/speed_lance.hpp`**, target `//unbound/game:speed_lance`, deps `:armor_hit`, `//unbound/common:suit`, `//unbound/common:units`, `//unbound/common:weapon`.
- `k_speed_lance_base_hitpoints = 100`. Source: draft "100 damage per hit".
- `k_speed_lance_one_shot_speed = (300.0 / 3.6) * m / s` (300 km/h). Source: draft "with 300kph delta v you can one-shot a full-health heavy".
- `k_speed_lance_reference_suit = suit::SuitType::k_heavy`. Same source.
- `detail::speedLanceHitpointsPerSpeedSquared()`: `(A + r - B) / v^2` in hp per (m/s)^2, with `A`/`r` the reference suit's `armor`/`armor_damage_reduction`, `B` the base and `v` the reference speed in m/s. "Full health" means armour alone, because melee ignores the shield. The reduction is added so that the reduced hit still covers the armour (deviation-armor-damage-reduction.md).
- `speedLanceHitpoints(closing)`, `speedLanceOneShotSpeed(suit)`, `holdsToDeploy(t)`: see the API sketch. For orientation only (do not test these): the one-shot speeds come out at about 103 / 193 / 300 km/h for light / medium / heavy.

**`unbound/kinematics/speed_lance.hpp`**, target `//unbound/kinematics:speed_lance`, deps `:weapon_pose`, `:suit`, `:volume`, `//unbound/modelling:speed_lance`, `//unbound/modelling:frame_offset`, `//unbound/state:agent`, `//unbound/common:units`, `//unbound/common:vec3`.
- The lance is rigid in the view frame: its tip is always on the view ray at the tip distance, so in first person the tip sits on the crosshair at every pitch. It points from the tuck point toward the tip, and its butt is one lance length behind the tip.
- Reach test: the lance's axis (a segment, no thickness) against the target's capsule. The drawn shaft is thin (plan 5), so the visual and the hit agree within its radius. Hit-zone source: draft "so that visuals are identical to physical hit zone".
- Closing speed: the relative velocity's component along the lance, never negative. Source: developer decision in planning ("closing along the lance"). For a standing target it is the wielder's own speed along the lance, which is what the rings show (plan 5).

### Public API sketch

```cpp
// unbound/modelling/weapon/speed_lance.hpp  (namespace unbound, inline namespace modelling)
/// \brief The speed lance's length, butt to tip.
inline constexpr MilliMeterI32 k_speed_lance_length = 3000 * mm;
/// \brief How far the lance's tip is from the eye, along the view.
inline constexpr MilliMeterI32 k_speed_lance_tip_distance = 3000 * mm;
/// \brief How far below the shoulder joint the lance passes under the left arm.
inline constexpr MilliMeterI32 k_speed_lance_tuck_drop = 150 * mm;

/// \brief The point the speed lance passes under `suit`'s left arm, in the aim frame (`forward`
///   the view direction, `right` the viewer's right, `up` completing it) with its origin at the
///   eye: the body-frame point `(right = -shoulder_half_width, forward = 0, up = shoulder_up -
///   k_speed_lance_tuck_drop)` of `suitGeometry(suit).body_proportions` minus
///   `eyeRestPoint(body_proportions)`, componentwise. Pure integer arithmetic.
/// \pre `suit` valid (`< suit::SuitType::k_count`).
/// \detail `right < 0` for every suit (the left side). `up < 0` for every suit (below the eye).
[[nodiscard]] constexpr FrameOffsetMm speedLanceTuckOffset(suit::SuitType suit);

// unbound/game/speed_lance.hpp  (namespace unbound, inline namespace game)
/// \brief Armour damage of a speed lance hit at zero closing speed.
inline constexpr std::int32_t k_speed_lance_base_hitpoints = 100;
/// \brief The closing speed at which a hit kills a fresh `k_speed_lance_reference_suit` (300 km/h).
inline constexpr Speed k_speed_lance_one_shot_speed = (300.0 / 3.6) * m / s;
/// \brief The suit `k_speed_lance_one_shot_speed` is defined against.
inline constexpr suit::SuitType k_speed_lance_reference_suit = suit::SuitType::k_heavy;

/// \brief Armour damage (before the target's `armor_damage_reduction`) of a speed lance hit at
///   closing speed `closing`: `k_speed_lance_base_hitpoints + floor(c * closing^2 + 0.5)`, with
///   `closing` in m/s and `c = (A + r - k_speed_lance_base_hitpoints) /
///   k_speed_lance_one_shot_speed^2`, where `A`/`r` are `armor`/`armor_damage_reduction` of
///   `suit::describe(k_speed_lance_reference_suit)`.
/// \pre `0 m/s <= closing <= 10 000 m/s` (the result fits `std::int32_t`).
/// \detail Exactly the base at 0. Non-decreasing in `closing`, and the speed term grows with
///   its square. At `k_speed_lance_one_shot_speed`, `reducedArmorDamage(result, r) >= A`: one hit
///   kills a fresh reference suit, whose shield melee ignores. Pure, constexpr.
[[nodiscard]] constexpr std::int32_t speedLanceHitpoints(Speed closing);

/// \brief The closing speed from which one speed lance hit kills a fresh `suit` (full armour;
///   the shield is ignored): `sqrt(max(0, A + r - k_speed_lance_base_hitpoints) / c)` with `A`/`r`
///   of `suit::describe(suit)` and `c` as in `speedLanceHitpoints`.
/// \pre `suit` valid.
/// \detail `reducedArmorDamage(speedLanceHitpoints(v), r) >= A` at `v = result`; below it at
///   `v = 0.99 * result` whenever `result > 0`. For `k_speed_lance_reference_suit` the result is
///   `k_speed_lance_one_shot_speed` within rounding. Strictly increasing over light, medium,
///   heavy. 0 m/s for a suit the base alone kills (none today). Pure.
[[nodiscard]] inline Speed speedLanceOneShotSpeed(suit::SuitType suit);

/// \brief Whether the melee weapon `t` is held out while its key is held (the speed lance)
///   instead of being swung: `t == weapon::WeaponType::k_speed_lance`. Pure, constexpr.
[[nodiscard]] constexpr bool holdsToDeploy(weapon::WeaponType t);

// unbound/kinematics/speed_lance.hpp  (namespace unbound)
/// \brief Where an agent's speed lance is: its butt, its tip and the unit direction butt -> tip.
struct SpeedLanceAxis {
    Vec3<Length> butt;
    Vec3<Length> tip;
    Vec3<double> direction;
};

/// \brief `state`'s speed lance for its committed look. With `e = eyePoint(state)`,
///   `f = aimDirFromViewAngles(state)` and `(f, R, U) = detail::aimBasis(f)`:
///   `tip = e + f * k_speed_lance_tip_distance`; the tuck point
///   `k = e + R * o.right + U * o.up + f * o.forward` with `o = speedLanceTuckOffset(suit)`;
///   `direction = normalize(tip - k)`; `butt = tip - direction * k_speed_lance_length`.
/// \pre `state.spawn.suit_type` valid.
/// \detail Reads only `spawn.suit_type`, `live.body.position` and `live.look.view_yaw/view_pitch`
///   (whether the lance is deployed is the caller's business). `|tip - e| =
///   k_speed_lance_tip_distance` and `tip - e` is parallel to `f`, at every yaw and every pitch
///   within the view-pitch range. `|tip - butt| = k_speed_lance_length`. `direction` is unit,
///   points from the tuck point toward the tip, and lies within 20 degrees of `f` for every suit.
///   Translating `live.body.position` translates all three points; turning `view_yaw` turns them
///   about the vertical through the feet. Pure.
[[nodiscard]] SpeedLanceAxis speedLanceAxis(PlayerState const& state);

/// \brief Whether `axis` (the segment butt -> tip, no thickness) reaches `target`'s capsule: the
///   least distance between that segment and the capsule's vertical core segment (from `target`'s
///   feet + its radius up to the feet + radius + `segmentLengthMm()`, `suitCapsule(target's suit)`)
///   is at most the capsule's radius.
/// \pre `target.spawn.suit_type` valid; `axis.butt != axis.tip`.
/// \detail Compared in double millimetres; a target within rounding of the bound may fall either
///   side (deterministic for one build). The least distance is the exact segment-segment
///   minimum, clamped at both ends of both segments (e.g. the closest-point method in Ericson,
///   Real-Time Collision Detection, 5.1.9), including parallel segments. So: a capsule the tip
///   is inside -> true; a capsule only the lance's backward extension beyond the butt, or its
///   forward extension beyond the tip, would cross -> false; a capsule beside the shaft at
///   exactly its radius -> true. Pure.
[[nodiscard]] bool speedLanceTouches(SpeedLanceAxis const& axis, PlayerState const& target);

/// \brief The closing speed of a speed lance hit: `max(0, dot(wielder_velocity -
///   target_velocity, direction))`, in m/s.
/// \pre `direction` is a unit vector.
/// \detail 0 for bodies moving apart along the lance, at relative rest, or passing each other
///   perpendicular to it. The wielder's own speed along the lance for a target at rest. Swapping
///   the two velocities and negating `direction` gives the same value. Pure.
[[nodiscard]] Speed speedLanceClosingSpeed(Vec3<ExactSpeed> const& wielder_velocity,
                                           Vec3<ExactSpeed> const& target_velocity,
                                           Vec3<double> const& direction);
```

(`speedLanceAxis`, `speedLanceTouches` and `speedLanceClosingSpeed` may be `inline` in the header, which keeps the target header-only. `speedLanceOneShotSpeed` is `inline` because `std::sqrt` is not constexpr in C++20.)

The "within 20 degrees" bound on `direction` is a contract the tester pins. With the tuck point well under a metre from the eye and the tip 3 m out, the angle is about 10 to 12 degrees for every suit.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/modelling/weapon/speed_lance.hpp` | `//unbound/modelling:speed_lance` (new) | 0 |
| `unbound/game/speed_lance.hpp` | `//unbound/game:speed_lance` (new) | 0 |
| `unbound/kinematics/speed_lance.hpp` | `//unbound/kinematics:speed_lance` (new) | 0 |

Plus the three `BUILD.bazel` files. No existing header changes. Size: 6 files, 3 packages (new leaves only), about 30 coder turns. `scripts/unused_deps.py --check` must not flag the new targets. Every dep listed above is used: drop any the final header does not include rather than allowlisting it.

## Acceptance criteria

- The three targets exist with exactly the declarations of the API sketch and their Doxygen. `bazel build //unbound/...` builds them.
- `speedLanceHitpoints(0 m/s) == k_speed_lance_base_hitpoints`; at `k_speed_lance_one_shot_speed` the reference suit's reduced hit covers its armour.
- `speedLanceOneShotSpeed` strictly increases light < medium < heavy, and equals the reference speed for heavy within 1e-6 relative.
- `speedLanceAxis` puts the tip on the view ray at the tip distance for each suit at pitches 0, +60 deg, -60 deg and both view-pitch limits.
- No existing file outside the three `BUILD.bazel` files changes. Merge gates pass.

## Test contract

- `speedLanceTuckOffset`: each suit: `right < 0`, `up < 0`, and equal to the formula in its `\brief` evaluated from `suitGeometry(suit).body_proportions`. Do not pin values.
- `speedLanceHitpoints`: classes: 0 (equals the base); small speeds (base plus a non-negative term); the reference speed (`reducedArmorDamage(result, r_heavy) >= armor_heavy` with both read from `suit::describe`); twice a speed gives a speed term about four times as large (within rounding of 1 hp); monotonic over a sweep. Precondition violations (negative, above 10 km/s) are undefined: do not test them.
- `speedLanceOneShotSpeed`: per suit, the one-shot relation at `v` and its failure at `0.99 v`; ordering over suits; heavy equals the reference speed.
- `holdsToDeploy`: true for `k_speed_lance`; false for `k_melee`, `k_shock_lance`, `k_none` and a gun row.
- `speedLanceAxis`: per suit, yaw in {0, pi/2, a non-axis angle}, pitch in {0, +, -, limits}: tip-eye distance and parallelism, butt-tip length, unit direction within 20 degrees of the view, translation and yaw covariance. Build states with `rules::makeSpawnState` or the kinematics test fixtures, never a hand-filled `PlayerState` missing `suit_type`.
- `speedLanceTouches`: a target whose capsule contains the tip -> true; directly in front at distance tip distance + radius + 10 mm -> false; beside the shaft at radius - 1 mm -> true and radius + 1 mm -> false; behind the butt along the backward extension -> false; a level lance passing over the capsule with its axis `radius - 1 mm` above the top sphere's centre -> true, `radius + 1 mm` -> false; a hand-built vertical `SpeedLanceAxis` parallel to the core segment at `radius - 1 mm` / `radius + 1 mm` from the core axis -> true / false.
- `speedLanceClosingSpeed`: wielder moving along `direction` at speed u, target at rest -> u; target moving away faster -> 0; perpendicular relative velocity -> 0; head-on (target moving at -u') -> u + u'; the swap-and-negate symmetry.
- Smoke: two spawn states on a flat floor, the wielder looking straight at the target 2.5 m away: `speedLanceTouches(speedLanceAxis(wielder), target)` true; 4 m away false; then `speedLanceHitpoints(speedLanceClosingSpeed(v_w, 0, axis.direction))` at `v_w` along the view at `speedLanceOneShotSpeed(target suit)` kills the target's armour after `reducedArmorDamage`.
- Do not test: the 3000 mm / 150 mm / 100 hp / 300 km/h literals as numbers (assert relations to the named constants), the orientation figures (103 / 193 km/h), internal `detail::` functions.

## Playtest steps

None: nothing calls these yet.

## Sequencing

1. `//unbound/modelling:speed_lance` header + BUILD target. Build it.
2. `//unbound/game:speed_lance` header + BUILD target. Build it.
3. `//unbound/kinematics:speed_lance` header + BUILD target. Build it, then run the merge gates.

Needs `PLAN-speed-lance-2-row.md` (the enumerator). Disjoint in files from `PLAN-speed-lance-1-wire.md`, so it may run in parallel with it once plan 2 has landed.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
