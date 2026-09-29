# PLAN-flag-blast-push: blasts push a flag away from where they touch it, not down from its pole base

Status: ready
High pair: no
Backlog source: docs/backlog/side-fixes.md:
> * flag physics improved BUT, when hit mid-air, it pretty much always is catapulted DOWN rather than away from the hit/explosion => is there an artifact due to the multiple hit zones, or in general?

Developer decision 2026-09-29: measure the blast at the nearest point of the flag's hit volume, for both the push direction and the falloff distance.
Concept sources: `csvs/unbound - gametypes.csv` CTF flag rows (flag handling), unchanged.
Owner of the plan: planner + developer.

Scheduling: independent; may run in parallel with anything that does not edit `physics/explosion.cpp` or `physics/flag_step.*` (no main-line plan does).

## Goal

The answer to the draft's question is: an artifact, in general. A free flag flies as a projectile whose position is its pole base (plus the 40 mm body radius). `applyExplosionForce` pushes every free projectile along `normalize(position - blast centre)`, with falloff over that distance. A round that bursts on the patch (the top metre of the 3 m pole) therefore explodes about 2.5 m above the point being pushed, and the flag goes down, weakly. After this plan, the flag is pushed away from where the blast touches it (a blast on the patch's side pushes it sideways) and at the strength that distance implies.

## Scope

- In: the blast push on a free (`k_free`) flag projectile in `applyExplosionForce`, and the push that unearths a planted (`k_dropped`) flag in `unearthPlantedFlags`, both evaluated at the nearest point of `flagHitVolume(base)` to the blast centre; a regression test that reproduces the downward catapult first.
- Out: direct (non-explosive) hits on the flag (their contact response already uses the swept contact normal); any other projectile's push; flag mass, `k_flag_impulse_scale`, thresholds; rotation of the flag (it stays a point mass).

## Current state

- `src/unbound/physics/explosion.cpp` ~146: for each free projectile, `delta = explosionVelocityDelta(explosion, scaled_peak_impulse, toVec3d(p.position), mass)`, times `k_flag_impulse_scale` for a flag.
- `src/unbound/physics/flag_step.cpp`: `flagCentreOffset()` = (0, 0, body radius); the flag projectile's `position = pole_base + offset`. `unearthPlantedFlags` (flag_step.hpp ~121): push `k_flag_impulse_scale * normalize(c - centre) * peak_impulse * falloff` with `c` the flag's point (doc).
- `src/unbound/physics/flag_hit_volume.hpp`: `flagHitVolume(base)` (pole capsule from `base` up `k_flag_pole_height_mm` = 3000, radius `k_flag_pole_radius_mm`; patch box `k_flag_patch_mm` = 1000 at the top). `unbound/game/flag.hpp`: the constants.

## Design

- New pure function in `flag_hit_volume.hpp` (`:sim`): `nearestFlagPoint(base, point)`, the point of the flag hit volume (pole capsule or patch box, whichever is nearer; the pole on a tie) nearest to `point`; `point` itself when it lies inside the volume.
- `explosionVelocityDelta` gains an overload taking the evaluation point and the direction origin separately, or the flag branch computes its own delta. Rule for a `k_flag` body: with `base = poleBaseOf(p.position)`, `q = nearestFlagPoint(base, blast)`: falloff distance `|q - blast|`; direction `normalize(q - blast)`. When `|q - blast| < 1 mm` (the blast centre inside or on the volume): direction = the horizontal from the pole axis to the blast centre, negated (away from the blast across the pole), `(0, 0, 1)` when that is shorter than 1 mm too. Magnitude by the existing falloff and mass formula, then `k_flag_impulse_scale`, no cap (as today).
- `unearthPlantedFlags` uses the same rule (same helper), so a planted flag and a flying one react alike.
- Every other projectile is unchanged.
- Kernel hash: re-pin if the identity scenario's seeded blasts reach a flag, reason "flag blast push at the nearest point".

### Public API sketch

```cpp
/// \brief The point of `flagHitVolume(base)` nearest to `point`: the nearer of the pole capsule's
///   nearest point and the patch box's nearest point (the pole on a tie); `point` itself when it
///   lies inside or on either part. Pure.
[[nodiscard]] Vec3<Length> nearestFlagPoint(Vec3<Length> const& base, Vec3<Length> const& point);

/// \brief The velocity change a blast gives a free or planted flag at pole base `base` (plan
///   Design): falloff over `|q - centre|` with `q = nearestFlagPoint(base, centre)`, along
///   `normalize(q - centre)` (the documented fallbacks when `q` is within 1 mm of the centre),
///   the flag body's mass, times `k_flag_impulse_scale`. Zero beyond the blast radius.
/// \pre `explosion` has a positive radius.
[[nodiscard]] Vec3d flagBlastVelocityDelta(Explosion const& explosion, double scaled_peak_impulse,
                                           Vec3<Length> const& base);
```

## Acceptance criteria

1. Regression (written first, failing on today's code): a flag in flight, a blast at patch height beside the patch face (outside the volume, 0.3 m from the face, on the side of `+x`) → the flag's velocity change points away (`-x` component dominant) and its `z` component is at most small (|z| below 0.25 of the horizontal magnitude); today it points mostly down.
2. A blast below the pole base pushes the flag up; a blast beside the pole's middle pushes horizontally away.
3. The push magnitude follows the falloff at `|q - centre|` (a patch-level blast pushes as strongly as a blast at the same distance from the base did before).
4. Non-flag projectiles' pushes are bit-identical to before.
5. A planted flag unearths under the same rule.
6. `bazel test //...` green; kernel hash re-pinned only if it changed, with the reason.

## Test contract

`nearestFlagPoint`: points beside the pole (nearest on the capsule surface), beside the patch face, above the patch top, inside the patch (the point itself), below the base (the capsule's bottom cap), on a tie.

`flagBlastVelocityDelta`: direction classes of criteria 1-2, the inside-volume fallbacks (horizontal away; straight up when on the axis), zero beyond the radius, magnitude equal to the old rule's at the same distance for a blast on the pole's axis below the base.

World smoke (physics test through `stepWorld`): a thrown flag passes a detonating disc at patch height; after the tick the flag's velocity turned away from the blast and not downward.

Do not test: exact velocities (relations only).

## Playtest steps

`./play`, local, CTF map, any suit with a disc launcher. Throw the flag (F while carrying) high, shoot a disc at its patch from the side. Correct: the flag is knocked sideways, away from you. Wrong: it drops straight down. Also shoot below a flying flag: it goes up.

## Sequencing

1. The failing regression test (skipped with a clear reason, not merged red), then `nearestFlagPoint` + tests.
2. `flagBlastVelocityDelta`, used in `applyExplosionForce` and `unearthPlantedFlags`; un-skip the regression; tests.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` present.
- [x] Every number has a source.
- [x] No new edge (inside `physics:sim`).
- [x] `stepWorld` stays pure; a deliberate sim change, hash re-pin named.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
