# PLAN-flag-physics-2-push-shares: a lighter-feeling flag in the air, a planted flag that only lifts out

Status: ready (after `PLAN-flag-physics-1-plant-normal.md` has merged)
Pair: normal (sim rule change, kernel hash)
Backlog source: docs/backlog/improve-the-flags.md, "flag physics":
> - flag shall be back to 10kg
> - flag shall get a flat inertial dampening of 50% for getting pushed around
> - planted flag shall have a flat inertia cancellation for any force component that goes INTO the plane where it sticks in.
> - flag's center of mass is centrally between the flag cloths (this should make un-earthing it easier and reduce the "you hit it flat on and it moves DOWN rather than forward effect)

Developer decisions (planning session), which replace the draft's numbers:
- The body stays 10 kg (it already is). A flying flag gets **0.2** of a free body's push, not 0.5. The flag body's **air drag is halved**. Developer: "I guess we will re-tune this once the unearthing changed."
- Planted: pushes are cancelled "into +10 degree, so that a sideward movement is not possible (push needs upward component)". A planted flag gets **0.1** of a free body's push ("in the earth it is still sturdier").
- **No threshold**: a push that passes the 10 degree cone launches the flag with the whole push. The 15 m/s threshold, the 25 % excess share and the 2 m/s lift gate go.
- The plane is the stored landing normal (part 1).
- The carried flag's drag load on its carrier and the throw range follow the halved drag (one body row).

Concept sources: `guidance/unbound - gunplay.csv` row "(vft) take the flag from me,you can throw the flag like a grenade, making (e)-sport passes possible \o/" (passes carry further with less drag). No CSV row gives the flag's mass, push or drag; no deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A flying flag reacts to blasts and rounds twice as much as today and flies further, which makes passes and knock-aways readable. A planted flag only leaves the ground when it is pushed up out of it, by more than 10 degrees above its surface. Then it leaves with the whole push, so a blast at its foot pops it out. A blast level with the cloth, or from above, never slides it through the ground or drives it into it.

## Scope

- In:
  1. `k_flag_impulse_scale` 0.1 -> 0.2 (flying flag: blasts, the round pair pass, shockwave parts).
  2. New `k_planted_flag_impulse_scale` = 0.1 for every push on a planted flag (blasts, shockwave parts).
  3. `k_flag_com_height_mm` becomes the cloth's centre: pole height minus half the patch side (2000 -> 2500 mm).
  4. The `k_flag` body's air drag 2e-5 / mm -> 1e-5 / mm.
  5. The planted rule: the summed push launches the flag iff it points more than `k_flag_unearth_min_elevation` (10 degrees) above the plane of `plant_normal`. It then launches with the whole push. `plantedFlagLaunchVelocity` is the pure rule.
  6. Delete `k_flag_unearth_min_delta_mm_s`, `k_flag_unearth_excess_scale`, `k_flag_unearth_min_lift_mm_s`.
- Out:
  - Grapple pulls on a planted flag keep today's rule: any non-zero pull launches it, unscaled, no cone (`grapple_step.cpp:746`). The draft's "push" is blasts and rounds; a grapple pull is a tool of its own (since the 09-26 flag plan, "the grapple pull keeps its own speeds").
  - The throw speed formula (`flagThrowSpeed`, mass-based) and the conc / in-place drop speeds: unchanged.
  - Direct hits on a planted flag still never move it (static obstacle).
  - The hit volume, the drawn flag, home and carried flags.

## Current state

- `unbound/game/flag.hpp` (`//unbound/game:flag`):
  - `k_flag_impulse_scale = 0.1`;
  - `k_flag_com_height_mm = 2000 mm` ("engineering");
  - `k_flag_unearth_min_delta_mm_s` (15 m/s), `k_flag_unearth_excess_scale` (0.25), `k_flag_unearth_min_lift_mm_s` (2 m/s);
  - `k_flag_pole_height_mm` 3000, `k_flag_patch_mm` 1000. The patch hangs from the pole top, so its centre is 2500 mm up (`flagHitVolume` patch box centre, `flagPoseAt().patch_center`).
- `unbound/common/weapon/projectiles.hpp` (`//unbound/common:weapon`): the `k_flag` row has mass 10 kg, restitution 0 and `air_drag = 2e-5 / mm`. Its comment says "10 kg, double drag and no bounce".
- `src/unbound/physics/flag_step.cpp` `unearthPlantedFlags` (line 371):
  - sums `plantedFlagBlastVelocityDelta` over blasts and adds the shockwave `PlantedFlagPush`es;
  - gates on `|sum| > T` and `sum.z >= lift`;
  - launches with `sum * (|sum| - T) * k / |sum|`, owner the first contributor, return timer kept.
- `src/unbound/physics/flag_hit_volume.cpp:115`: `plantedFlagBlastVelocityDelta` and `flagBlastVelocityDelta` both scale by `k_flag_impulse_scale`; the planted one aims at `base + (0, 0, k_flag_com_height_mm)`.
- `src/unbound/physics/shockwave.cpp`:
  - `flagPushDelta` (line 56) scales by `k_flag_impulse_scale` for flying and planted flags alike;
  - `flagCentreOfMass` (line 51) reads `k_flag_com_height_mm`;
  - planted pushes go through `pushPlantedFlags` (line 197).
- `src/unbound/physics/projectile.cpp:151`: the pair pass scales a flying flag round's velocity change by `k_flag_impulse_scale` (unchanged code, new value).
- `unbound/kinematics/flag.hpp` `flagCarryVelocityCorrection` reads the `k_flag` row's mass and `air_drag`, so the carrier's drag load halves with the row.
- After part 1, `FlagLive::plant_normal` holds the landing normal on the `k_attach_normal_scale` grid; `(0, 0, 1)` before the first plant.
- Issue `low-26-09-13-07-flag-physics-docs.md` item (e) asks for docs of T, k and the ranges. Those constants go away here: the coder removes the `\todo ISSUE 26-09-13-07` line from `unearthPlantedFlags`, and the orchestrator drops item (e) from the issue. The issue stays open for (a)-(d) and keeps its link in `state/flag.hpp`.

## Design

Files:
- `unbound/game/flag.hpp`, `unbound/common/weapon/projectiles.hpp`;
- `src/unbound/physics/flag_step.{hpp,cpp}`, `flag_hit_volume.{hpp,cpp}`, `shockwave.{hpp,cpp}`;
- `kernel_identity_test.cc`, plus the existing tests that pin the old rule.

No new dependency edge, no wire change (shares, drag and centre of mass are not on the wire).

### Numbers

| Name | Value | Source |
|---|---|---|
| `k_flag_impulse_scale` | 0.2 | developer: "0.2" (flying share) |
| `k_planted_flag_impulse_scale` | 0.1 | developer: "while stuck, do the 0.1" |
| `k_flag_unearth_min_elevation` | 10 deg (`DegreeI32`, like `k_thruster_forbidden_cone`) | developer: "Cancel into +10 degree" |
| `k_flag_com_height_mm` | `k_flag_pole_height_mm - k_flag_patch_mm / 2` = 2500 mm | draft: "centrally between the flag cloths" (the patch's centre) |
| `k_flag` `air_drag` | 1e-5 / mm | developer: "half the air resistance" |

Peak pushes, from `weapon::Explosion::peak_impulse / 10 kg`, i.e. within half the blast radius of the nearest flag point (f = 1). Today's value in brackets.

| Blast | flying flag (x 0.2) | planted flag launch (x 0.1, whole push) |
|---|---|---|
| disc (all sizes), 4.0e6 kg mm/s | 80 m/s (40) | 40 m/s (6.25) |
| mortar, 9.6e6 | 192 (96) | 96 (20.25) |
| thumper, grenade launcher L, 1.8e6 | 36 (18) | 18 (0.75) |
| impulse grenade or mine, grenade launcher S, 1.2e6 | 24 (12) | 12 (never) |
| explosive grenade or mine, 0.6e6 | 12 (6) | 6 (never) |
| shock grenade, 0.3e6 | 6 (3) | 3 (never) |

The planted column holds only when the push points more than 10 degrees above the plant plane. A blast below the cloth's centre beside the pole passes. A blast level with the cloth's centre, or above it, never does.

### The planted rule

Per `k_dropped` flag, `unearthPlantedFlags` sums this tick's contributions as today:
- every blast whose radius reaches the nearest flag point, through `plantedFlagBlastVelocityDelta` (now x `k_planted_flag_impulse_scale`, aimed at the new centre of mass);
- every shockwave `PlantedFlagPush` (now x `k_planted_flag_impulse_scale`).

Then `plantedFlagLaunchVelocity(sum, flag.live.plant_normal)` decides. A value launches the flag through `launchFlagProjectile` at its `position` with that velocity, owner the first contributor, return timer kept. `nullopt` leaves the flag planted. No event either way.

### Public API sketch

`unbound/game/flag.hpp`:

```cpp
/// \brief Height of a flag's centre of mass above its pole base: the centre of the cloth (the
///   patch hangs from the pole top, so `k_flag_pole_height_mm - k_flag_patch_mm / 2`). It is the
///   point a push on a planted flag (`plantedFlagBlastVelocityDelta`) and every shockwave push on
///   a flag (`applyShockwavePushes`) aims at; a blast on a flying flag stays at the nearest
///   hit-volume point.
inline constexpr MilliMeterF64 k_flag_com_height_mm = k_flag_pole_height_mm - k_flag_patch_mm / 2.0;

/// \brief Share of the velocity change a projectile, a blast or a shockwave part would give a
///   free body of the flag's mass that a FLYING flag receives: 0.2. Read by `applyExplosionForce`,
///   `resolveProjectileCollisions` (pair pass) and `applyShockwavePushes` (free flag rounds).
inline constexpr double k_flag_impulse_scale = 0.2;

/// \brief Share of that velocity change a PLANTED (`k_dropped`) flag receives: 0.1, below the
///   flying share, so a flag stuck in the ground is sturdier. Read by
///   `plantedFlagBlastVelocityDelta` and `applyShockwavePushes` (planted flags).
inline constexpr double k_planted_flag_impulse_scale = 0.1;

/// \brief The least angle above its plant plane a planted flag's summed push must point to lift
///   it out (`plantedFlagLaunchVelocity`): 10 degrees. A push into the plane, along it or within
///   this angle above it is cancelled whole.
inline constexpr DegreeI32 k_flag_unearth_min_elevation = 10 * deg;
```

The three constants `k_flag_unearth_min_delta_mm_s`, `k_flag_unearth_excess_scale` and `k_flag_unearth_min_lift_mm_s` are deleted, with every mention in Doxygen.

`src/unbound/physics/flag_step.hpp`:

```cpp
/// \brief The velocity a planted flag leaves the ground with under the summed push `push_mm_s`
///   (mm/s) of one tick, or nullopt when that push leaves it planted.
/// \pre `plant_normal` is not the zero vector (any length: it is normalized); every component of
///   both arguments finite.
/// \detail `v` = `push_mm_s` rounded per component to the nearest whole mm/s (`std::llround`,
///   halves away from zero), `n = plant_normal / |plant_normal|`. Returns `v` iff `dot(v, n) > |v| * sin(
///   k_flag_unearth_min_elevation)`, i.e. `v` points strictly more than that angle above the
///   plane through the base with normal `n`; otherwise nullopt. So:
///   - a zero `v` (no push, or one that rounds to zero) never launches;
///   - a push into the plane, along it, or at most the angle above it never launches, whatever
///     its magnitude;
///   - a push that launches keeps its whole rounded magnitude and direction (no threshold, no
///     share of an excess).
///   The test is against the plant plane, not the horizontal: on ground tilted toward the push a
///   rising push can still be cancelled, and on ground tilted away a level push can launch.
///   Pure.
[[nodiscard]] std::optional<Vec3<ExactSpeed>> plantedFlagLaunchVelocity(
    Vec3d const& push_mm_s, Vec3<double> const& plant_normal);
```

`unearthPlantedFlags` `\brief`/`\detail` are rewritten to the rule above:
- the sum of `plantedFlagBlastVelocityDelta` terms and shockwave pushes;
- `plantedFlagLaunchVelocity(sum, flag.live.plant_normal)`;
- launch at `position` with that velocity, owner the first contributing event's owner (a shockwave push's owner when no blast contributed), return timer kept; no event.

Its consequence bullets become:
- a blast beside the pole below the centre-of-mass height pushes up and away and launches the flag with its whole push;
- a blast level with the centre of mass or above it never launches it on level ground;
- two pushes in one tick add before the angle test;
- an event whose weapon has no `weapon::Explosion` never contributes;
- direct hits never move a planted flag.

The bullets on T, k, the lift gate and the disc range go. The `\todo ISSUE 26-09-13-07` line goes.

`src/unbound/physics/flag_hit_volume.hpp`, `plantedFlagBlastVelocityDelta` `\detail`, the magnitude sentence becomes:

```cpp
///   Magnitude: `peak_impulse * f / m * k_planted_flag_impulse_scale`, with f, m and the
///   nearest-point distance as in `flagBlastVelocityDelta`; so it equals, to floating-point
///   rounding, `k_planted_flag_impulse_scale / k_flag_impulse_scale` times
///   `magnitude(flagBlastVelocityDelta(explosion, peak_impulse, base))`. Zero (the zero vector)
///   when `explosionRadius(explosion) <= 0` or the nearest point is at or beyond the radius.
///   Direction: `normalize(com - centre)`, `com = base + (0, 0, k_flag_com_height_mm)` (the centre of
///   `flagHitVolume(base).patch`), ...
```

(The rest of that `\detail` stays.) The `\brief`'s clause about the excess over the threshold goes.

`src/unbound/physics/shockwave.hpp`, `applyShockwavePushes` `\detail`:
- free flag rounds gain `J * k_flag_impulse_scale / flag body mass`;
- planted flags add a `PlantedFlagPush` of `J * k_planted_flag_impulse_scale / flag body mass` along the same direction rule.

In `shockwave.cpp`, `flagPushDelta` takes the share as a parameter.

`unbound/common/weapon/projectiles.hpp`, the `k_flag` row: `.air_drag = 1e-5 / mm`. The row comment says "10 kg, no bounce; drag ten times the grenade's".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/common/weapon/projectiles.hpp` | `//unbound/common:weapon` | 812 |
| `unbound/game/flag.hpp` | `//unbound/game:flag` | 464 |
| `flag_step.hpp`, `flag_hit_volume.hpp`, `shockwave.hpp` | `//src/unbound/physics:sim` | 183 |

(Of 1116 targets.) The shared headers change in two small commits of their own:
- step 1 adds two constants (API-additive);
- step 3 changes three values and deletes three constants that step 2 left unused.

Expected size: about 10 changed source files plus the retargeted physics tests, modules `common` and `game` (one line each) and `physics`, about 70 coder turns.

### Derived data

- Kernel identity hash: changes with the rule (step 2, if the scenario's blasts reach a planted flag) and with the values (step 3). Re-pin when `kernel_identity_test` fails; the commit message names "flag push shares, drag, centre of mass, planted cone rule".
- Snapshot version: unchanged (no serialized field changes).
- Relation tests touching these values: the flag tests in `flag_step_test`, `flag_hit_volume_test`, `shockwave_test`, `explosion_test` and `projectile_contact_test`.
  - Those that pin the threshold, the excess share, the lift gate or "planted magnitude equals flying magnitude" follow the new contract (coder retargets them, listing them under "Tests I rewrote or deleted").
  - Those that pin a number now changed are rewritten as the relation (the coder contract's rule).
- The info page and card read no flag constant (`grep` found none outside physics).

## Acceptance criteria

1. `k_flag_impulse_scale` is 0.2 and `k_planted_flag_impulse_scale` 0.1; `k_flag_com_height_mm` is defined as `k_flag_pole_height_mm - k_flag_patch_mm / 2`; the `k_flag` row's `air_drag` is 1e-5 / mm.
2. `grep -rn 'k_flag_unearth_min_delta_mm_s\|k_flag_unearth_excess_scale\|k_flag_unearth_min_lift_mm_s' src unbound tools` finds nothing.
3. `plantedFlagLaunchVelocity` exists in `flag_step.hpp` with the Doxygen above, and `unearthPlantedFlags` launches exactly when it returns a value, with that value.
4. Every planted-flag push (blast and shockwave) is scaled by `k_planted_flag_impulse_scale`. Every flying-flag push (blast, pair pass, shockwave) is scaled by `k_flag_impulse_scale`.
5. `unearthPlantedFlags` carries no `\todo ISSUE 26-09-13-07` line; the issue file itself is the orchestrator's.
6. `tools/run_tests.sh` and the merge-gate scripts pass; the kernel hash commit names the change.

## Test contract

- `plantedFlagLaunchVelocity`:
  - level plant (`n = (0, 0, 1)`):
    - straight up `(0, 0, 5000)` returns it;
    - straight down returns nullopt;
    - horizontal `(5000, 0, 0)` returns nullopt;
    - the 10 degree boundary on whole mm/s: `(1000, 0, 176)` (9.98 deg) returns nullopt, `(1000, 0, 177)` (10.03 deg) returns `(1000, 0, 177)`.
  - Rounding: `(0.4, 0.4, 0.4)` rounds to zero, so nullopt; a launching push with fractional components (e.g. `(0.4, 0, 5000.6)`) returns the per-component rounded vector (`(0, 0, 5001)`).
  - Types: `push_mm_s` is a `Vec3d` (common/types.hpp, the sum's type); `plant_normal` is a `Vec3<double>` (`FlagLive::plant_normal`).
  - Tilted plant:
    - with `n` 30 deg from up, tilted toward +x (`(sin 30, 0, cos 30)`), the push `(-1000, 0, 400)` launches on level ground but not on that slope (it points into the slope's plane);
    - the push `(1000, 0, 100)` launches on that slope but not on level ground.
  - Normal length: `plant_normal` scaled by 2 gives the same result as the unit one.
  - Precondition: a zero `plant_normal` is undefined (not tested).
- `plantedFlagBlastVelocityDelta`:
  - its magnitude equals `k_planted_flag_impulse_scale / k_flag_impulse_scale` times `flagBlastVelocityDelta`'s for the same blast and base (relative 1e-9);
  - its direction points from the blast to `flagHitVolume(base).patch` centre;
  - a blast at the pole base has a positive z component; one level with the patch centre has zero z.
- `unearthPlantedFlags`:
  - A planted flag on level ground with a single explosive-grenade blast (`k_grenade_impact_explosive`) at its base launches. The velocity equals `plantedFlagLaunchVelocity(plantedFlagBlastVelocityDelta(...), plant_normal)` and points up. (Under the old threshold this blast never launched it.)
  - The same blast level with the patch centre, 2 m to the side, leaves it planted.
  - A blast above the patch leaves it planted.
  - The same low blast with `plant_normal` tilted 45 deg toward the blast: the result equals the rule's for that normal.
  - Two blasts whose pushes each point within the cone's cut but whose sum points above it launch with the sum.
  - A shockwave `PlantedFlagPush` alone launches by the same rule; its owner is the launch owner when no blast contributed.
  - Owner is the first contributing blast's; the return timer is kept; flags not `k_dropped` are untouched; no event is emitted.
- Flying flag (`applyExplosionForce` with a `k_flag` round): its velocity change equals `flagBlastVelocityDelta`. Its magnitude is `k_flag_impulse_scale` times `peak_impulse * f / mass` (relation, no literal).
- Shockwave: a free flag round's gain and a planted flag's `PlantedFlagPush` for the same part and geometry differ by the ratio of the two shares.
- Carry: `flagCarryVelocityCorrection`'s drag term follows `weapon::describe(k_flag).air_drag` (relation, already the contract).
- Smoke (`stepWorld`):
  - Setup: `flatFloor`, a flag planted by a launch that came to rest (so `plant_normal` is part 1's stored value), and an impact grenade (`k_grenade_impact_explosive`) fired at the ground 1 m from the pole base.
  - On the detonation tick the flag is `k_flying` with positive z velocity.
  - Within the next 300 ticks it is `k_dropped` again with its `plant_normal` stored.
- Must not be tested: the values 0.2, 0.1, 10 degrees, 1e-5 / mm and 2500 mm as literals (assert relations to the named constants), flight distances, how high the smoke flag rises.

## Playtest steps

P-WPN-54 (next free in WPN):
- Setup: `./play --host`, then `/force mode ctf` and `/force map dangerous_crossing_t2`. Grab the enemy flag, then K: the flag drops and plants.
- Steps:
  1. Fire a disc into the ground about 1 m beside the planted pole. Correct: the flag pops up and flies tens of metres. Wrong: it stays planted.
  2. Fire a disc at the cloth's height beside it. Correct: nothing moves. Wrong: it slides along the ground.
  3. Throw an explosive grenade at its foot. Correct: it hops out (today it does not move).
  4. Throw the flag (grab it, throw) and hit it in flight with a disc. Correct: it is knocked visibly further than before.
  5. Throw a flag flat. Correct: it carries noticeably further than before.
  6. Plant it on a hillside, then blast it from the uphill and the downhill side at its foot. Correct: both pop it out away from the blast.
- Over-corrected: every grenade anywhere near sends the flag across the map. Flag that for re-tuning (the developer expects to re-tune these numbers after this lands).

## Sequencing

1. `unbound/game/flag.hpp`: add `k_planted_flag_impulse_scale` and `k_flag_unearth_min_elevation` with their Doxygen. Nothing reads them yet. Builds and tests green. Commit (464 dependents rebuild once).
2. Physics:
   - `plantedFlagLaunchVelocity` (`flag_step.hpp/.cpp`);
   - the new `unearthPlantedFlags` rule and Doxygen, without the issue link;
   - `plantedFlagBlastVelocityDelta` and the shockwave planted push on `k_planted_flag_impulse_scale` (same value as today's share, so only the rule changes here);
   - every Doxygen mention of the three old constants removed;
   - existing tests retargeted to the new rule;
   - kernel hash re-pinned if it moves.

   The three old constants are now unreferenced but still declared. Green. Commit.
3. Values: `game/flag.hpp` (`k_flag_impulse_scale` 0.2, `k_flag_com_height_mm` derived, delete the three constants) and `projectiles.hpp` (`air_drag`, row comment). Tests that pinned old numbers rewritten as relations; kernel hash re-pinned. Green. Commit (812 dependents rebuild once).

Runs after part 1 (it reads `plant_normal`). It shares no file with `PLAN-flag-faction-models.md`, which can run beside it.

## Out of scope / follow-ups

- Re-tuning the shares and drag after playtest (developer).
- Whether grapple pulls on a planted flag should obey the 10 degree cone (developer, if P-WPN-54 shows a problem).
- `low-26-09-26-09-flag-physics-nits.md` (rail slug vs thin patch) and `low-26-09-19-03-flag-physics-push-cadence.md` (grapple drag cadence) stay open.

## Open questions

None.
