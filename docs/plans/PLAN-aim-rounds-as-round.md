# PLAN-aim-rounds-as-round: the ballistic aim flies the round the game flies

Status: ready
Branch: feature/physics-exact
Pair: normal
Backlog source: none; `docs/reports/2026-12-22-physics-review.md` X1 option 1, piece PX-3 of `PLAN-RUNWAY-physics-exact.md`
Concept sources: none
Owner of the plan: planner + developer.

## Goal

A round's position and velocity are stored in whole mm and mm/s every tick; the ballistic aim integrates the same flight without rounding.
The two drift apart: 18 mm on average and 82 mm at worst after 5 s, over 147 mortar shots.
After this plan the aim judges its final candidates with the stored flight, through the one step function the round itself uses.

## Scope

- In: a shared free-flight step; `stepProjectile` calling it; `ballisticFlight` able to fly the stored round; the bisection of `ballisticLaunchDirection` using that.
- Out: any change to a round's motion; the scan's cost (ISSUE 26-09-30-32 (c) stays open); `levelMaxRangeElevation`; the third muzzle point `ballisticAimTarget` documents; finer state (`PLAN-sub-mm-state.md`, parked).

## Current state

- `src/unbound/physics/projectile.cpp` `stepProjectile` integrates `new_v = prev_v + accel * k_physics_tick; new_pos = prev_pos + new_v * k_physics_tick` with `accel` = gravity (when `affected_by_gravity`) plus `prev_v * (-air_drag * prev_speed)`, in `Vec3<Length>`/`Vec3<Speed>`, then stores through its file-local `toExactLengthPoint`/`toExactSpeedVec` (`std::llround` per axis).
- `projectileFromBasis` (same file) stores the launch velocity rounded: shooter velocity + direction * launch speed.
- `src/unbound/physics/ballistic_aim.cpp` `ballisticFlight` repeats the integration in raw doubles, unrounded. `ballisticLaunchDirection` scans up to 89 elevations and bisects 16 times between the last candidate below and the first above.
- An out-of-reach mark costs the whole scan twice per shot. Rounding adds about 40 % per simulated tick (measured in a standalone model: 13.0 -> 18.4 ns), so the scan must not round.
- `physics/ballistic_flight.hpp` holds the aim's plain result types (target `physics:types`).

## Design

1. New `src/unbound/physics/free_flight.{hpp,cpp}` in target `physics:sim`, with the two functions below. The expressions move out of `stepProjectile` unchanged, term order included, so its results stay bit-identical.
2. `stepProjectile` calls `freeFlightStep` for `new_v` and `new_pos`. Everything after that line is untouched.
3. `FlightRounding` in `ballistic_flight.hpp`. `ballisticFlight` takes it as a last parameter, defaulted to `k_none`, so every existing caller keeps its result.
4. In `ballisticLaunchDirection` the scan flies `k_none`, the bisection `k_stored`. The scan's bracket may be off by the drift; the bisection then ends at one end of the bracket, which is within millimetres of the crossing.

A standalone model of the mortar (100 m/s, its drag, a moving shooter, 395 reachable marks between 20 and 280 m): the stored round's miss in height at the mark falls from 5.9 mm mean and 53 mm worst to 1.6 and 13 mm. What remains is the 1 mm/s step of the launch velocity.

### Public API sketch

```cpp
// free_flight.hpp

/// \brief A flying round's position and velocity between two contacts, unrounded.
struct FlightPoint {
    Vec3<Length> position;
    Vec3<Speed> velocity;
};

/// \brief One contact-free tick of a round of `physics` from `position` at `velocity`.
/// \detail accel = (0, 0, -k_gravity) when `physics.affected_by_gravity`, plus velocity *
///   (-physics.air_drag * |velocity|); velocity += accel * k_physics_tick; then position +=
///   the new velocity * k_physics_tick. Nothing collides and nothing is rounded. Pure.
[[nodiscard]] FlightPoint freeFlightStep(Vec3<Length> const& position, Vec3<Speed> const& velocity,
                                         weapon::ProjectileDescription const& physics);

/// \brief A flying round's position and velocity as the world state stores them.
struct StoredFlightPoint {
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
};

/// \brief freeFlightStep from a stored point, stored again: each component rounded to the nearest
///   whole mm or mm/s, halves away from zero.
/// \detail Equals what stepProjectile stores for a free round that touches nothing, stays inside
///   the map, is not held to a slice and is not slowed below k_zero_velocity_threshold. Pure.
[[nodiscard]] StoredFlightPoint storedFlightStep(StoredFlightPoint const& from,
                                                 weapon::ProjectileDescription const& physics);
```

```cpp
// ballistic_flight.hpp

/// \brief Whether a simulated flight keeps fractions of a millimetre.
enum class FlightRounding : std::uint8_t {
    k_none,    ///< Unrounded, in doubles.
    k_stored,  ///< Launch point, launch velocity and every tick rounded as the world state stores a
               ///< round (storedFlightStep).
};
```

`ballisticFlight(..., int max_ticks, FlightRounding rounding = FlightRounding::k_none)`, added to `\detail`: "With `k_stored` the launch point and the launch velocity are rounded to whole mm and mm/s and each tick is `storedFlightStep`, so the path is the one a launched round flies; `s`, `z` and every result are read from the rounded points." The sentence "Each tick applies `stepProjectile`'s free-flight step in doubles" gains "(`k_none`)".

`ballisticLaunchDirection`, `\detail`: the candidates of the scan are flown with `k_none`, the bisection's midpoints with `k_stored`; "so the stored round passes the target within a few centimetres of its height, limited by the 1 mm/s step of the launch velocity".

### Blast radius

`ballistic_flight.hpp` is in `physics:types`; `physics:sim` has 432 dependents. Six files (`free_flight.{hpp,cpp}`, `projectile.cpp`, `ballistic_flight.hpp`, `ballistic_aim.{hpp,cpp}`) and `physics/BUILD.bazel`; one module; roughly 35 coder turns.

### Derived data

- Kernel hashes: must not move. No scenario fires a guided shot, and a round's motion is unchanged. A moved hash means step 1 changed the integration: fix that, do not re-pin.
- Snapshot version, routes, maps: unchanged. A replay with a guided shot can land a few cm elsewhere; a new game version is cut at the branch end.

## Acceptance criteria

- `stepProjectile` and `storedFlightStep` share `freeFlightStep`; no second copy of the integration remains in `projectile.cpp`.
- Both kernel identity hashes are unchanged in the diff and `kernel_identity_test` passes.
- `ballisticLaunchDirection`'s scan uses `k_none` and its bisection `k_stored`.
- `ballisticFlight` without the new argument returns what it returned before.
- The existing accuracy tests in `ballistic_aim_test.cc` pass unchanged.

## Test contract

- `storedFlightStep` against `stepProjectile`: bodies with and without gravity and drag (at least the mortar shell, the launcher grenade and a chaingun bullet), started high above a flat floor inside a large map, free heading, several launch directions, 300 ticks or until the round leaves the map: position and velocity equal after every tick.
- `freeFlightStep`: without gravity and drag the velocity is unchanged and the position moves by velocity x tick; at rest with gravity only z changes.
- `ballisticFlight` with `k_stored`: `reaches`, and `height_error_mm` equal to the same crossing computed by the test from repeated `storedFlightStep` calls, to 1e-6 mm.
- `ballisticFlight` with `k_none` equals the call without the argument.
- `ballisticLaunchDirection`: for reachable marks from 20 m up to 200 m for the mortar, at, above and below the shooter's height, shooter at rest and moving, the flight along the result with `k_stored` passes within 25 mm of the mark's height. The bound is the model's worst case, 13 mm, with a margin.
- Out of reach: `reaches` is false and the direction is unchanged by this plan (it comes from the scan alone).

Smoke: the existing `BallisticAimWorldTest` cases.
Do not test: the bisection count, the scan step, timings.

## Playtest steps

None: a few centimetres at the mark are not visible next to the mortar's blast.

## Sequencing

1. `free_flight.{hpp,cpp}` and its BUILD entries.
2. `stepProjectile` calls `freeFlightStep`; `kernel_identity_test` passes before going on.
3. `FlightRounding`, `ballisticFlight`'s parameter, the bisection, the Doxygen.

## Open questions

None.
