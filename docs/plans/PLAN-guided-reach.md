# PLAN-guided-reach: out of reach the barrel holds the max-range elevation

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "heavy weapon/utility arm weapon update":
> - if a target is out of reach, it stays at maximum-range tilt, but the center crosshair becomes an X instead
Concept sources: guidance/unbound - numbers - weapons.csv, mortar "explodes on impact after min 2s", overridden by guidance/deviation-mortar-fuse.md (the shell arms 0.5 s after launch, bounces 1 s, hard fuse in `unbound/common/weapon/fuse.hpp`). This plan reads the fuse, it does not change it. No other row is touched.
Owner of the plan: planner + developer.

Part 3 of 4 of the guided-shoulder-weapons series (PLAN-guided-arm-frame, PLAN-guided-toggle, **PLAN-guided-reach**, PLAN-guided-crosshair). Needs PLAN-guided-toggle merged first, because both edit `physics/ballistic_aim.*`.

## Goal

When a guided shoulder weapon's laser mark is out of reach, the barrel should hold the elevation that throws farthest toward it. Today it holds the arc that passes nearest the mark, counting flight below the floor. The solve should also say whether the mark is in reach, so the crosshair (plan 4) can show an X.

A round that bursts before it gets there also counts as out of reach. Today a grenade launcher's mark up to ~363 m counts as reachable, but its 2 s hard fuse bursts the grenade at ~129 m (probe below).

The plan also adds the level max-range elevation per weapon, which plan 4 draws as the ladder's length.

## Scope

- In:
  - `BallisticFlight::range_mm`.
  - The out-of-reach pick: max range at the mark's height, falling back to today's nearest approach when no arc reaches that height.
  - `BallisticDirection{direction, reaches}` from `ballisticLaunchDirection`.
  - `BallisticLaunch::reaches`.
  - `ballisticFlightTicks(weapon)`: the flight cap from the hard fuse and lifetime, used by `ballisticLaunch`.
  - `levelMaxRangeElevation(weapon)`.
  - Closes ISSUE 26-09-30-32 items (a) and (b).
- Out:
  - Solve cost (item (c)) and the over-capacity loadout (item (d)): unchanged, stay open.
  - The proximity fuse, bounce window and impact behaviour: not modelled by the solver.
  - Any HUD use of `reaches` or `levelMaxRangeElevation`: plan 4.

## Current state

- `src/unbound/physics/ballistic_flight.hpp` (in `//src/unbound/physics:types`, 371 rdeps): `BallisticFlight{bool reaches; double height_error_mm; double closest_mm;}` and `BallisticLaunch{aim_point, elevation_rad, mark, muzzle}`.
- `src/unbound/physics/ballistic_aim.cpp`:
  - `ballisticFlight` integrates doubles per tick: drag `v * (-air_drag * |v|)`, gravity, `v += a dt`, `p += v dt`. It stops at the first `s >= D` (reaches), after `max_ticks`, or at `v.z < 0 && z < target.z - D`.
  - `closest_mm` is taken over every point, including flight below the target height. That is ISSUE 26-09-30-32 (b), where "count only flight above the floor" was decided.
- `ballisticLaunchDirection`:
  - It scans `e_i` from -88° to +88° in 2° steps and stops at the first candidate that is "above" (reaches with `height_error_mm >= 0`), then bisects 16 times.
  - With no candidate above, it takes the smallest `closest_mm`.
  - It returns only the unit direction.
- `ballisticLaunch` runs two passes (`O1`, `O2`), both with `max_ticks = k_ballistic_max_ticks` (1000 = 10 s), whatever the weapon's fuse. ISSUE 26-09-30-32 (a).
- Callers of `ballisticLaunchDirection`: ballistic_aim.cpp (two passes) and `physics/tick_start_launch_test.cc:703`. `BallisticLaunch` is read by `app/ballistic_tilt.cpp` (`tiltOf`, `BallisticTiltCache::Solve`) and tests. The extra field passes through unchanged.
- Fuses (`unbound/common/weapon/fuse.hpp`, read with `extension<weapon::Fuse>(w)`, as projectile.cpp:211 does):
  - grenade launchers S/M/L: hard fuse 2 s;
  - mortar: 20 s;
  - thumper: 5 s;
  - impact/sticky grenades: 5 s.
- `weapon::describe(w).lifetime` is the backstop. A static_assert in fuse.hpp guarantees that a fused weapon's lifetime exceeds its hard fuse.

## Design

- One module: `//src/unbound/physics` (`:types` for ballistic_flight.hpp, `:sim` for ballistic_aim). No new edge: ballistic_aim.cpp already includes `weapon_table`/`weapons`; add `unbound/common/weapon/fuse.hpp` and `unbound/common/extension.hpp` (both in `//unbound/common:weapon` / `//unbound/common`, already deps of `:sim`; the coder checks with `bazel query` and adds a dep line if needed).
- Probe `guided-arm-1` (`generated/probe/guided-arm-1/`, BASE `298d2bcf356b13837f1fbecaf559c7c6e8f070a5`):
  - Setup: flat-ground maximum range from 1.6 m above the plane, shooter at rest, the same flight step as `ballisticFlight`. Sanity passed: production `ballisticFlight` agrees at every best elevation.
  - Uncapped (10 s) vs capped (fuse/lifetime):

    | Weapon | Uncapped | Capped |
    |---|---|---|
    | grenade launcher S/M/L | 363 m at 42.5° | 129 m at 7.75°, air burst at 2 s |
    | mortar | 285 m at 35.5° | unchanged |
    | impaler / imploder S/M/L | 909 m at 28.25° | 408 m at 10.75°, air burst at the 4 s lifetime |
    | chaingun S/M/L (bullets) | 6951 m | 1212 m at 0.5°, air burst at the 1.5 s lifetime |

  - So the fuse cap is decisive for the launcher, the bolt weapons and bullets, and inert for the mortar.
- Expected run time per solve: at most the same flights as today. The cap shortens the grenade launcher's flights from up to 1000 to 200 ticks.

### The out-of-reach rule

- **range.** For each candidate, `range_mm` is the horizontal distance along `a` at which its flight comes down to the mark's height, counted over the simulated flight.
- **pick.** With no candidate above, the result is:
  - the candidate with the largest range (smallest index among equals);
  - if no candidate has a range (the mark is higher than every arc gets before its flight ends), the candidate with the smallest `closest_mm`, as today.
- On level ground this is the max-range elevation the draft asks for. For a mark lower or higher, it is the max range on the plane through the mark. An air burst counts at the burst point, because the flight is capped at `ballisticFlightTicks`.
- ISSUE (b) is resolved by the range rule, since flight below the mark no longer decides the pick. The `closest_mm` fallback only applies when the whole flight stays below the mark, where "above the floor" leaves nothing to count.

### Public API sketch

```cpp
// src/unbound/physics/ballistic_flight.hpp
struct BallisticFlight {
    /// The round came level with the target horizontally (see `ballisticFlight`).
    bool reaches = false;
    /// Height of the path above the target where it comes level, mm; 0 when `!reaches`.
    double height_error_mm = 0.0;
    /// Smallest distance to the target in the vertical launch plane over the flight, mm.
    double closest_mm = 0.0;
    /// How far along the target's bearing the flight comes down to the target's height, mm (see
    ///   `ballisticFlight`); empty when the flight is never at or above that height.
    std::optional<double> range_mm;
};

/// \brief A launch direction and whether it passes through the target (see
///   `ballisticLaunchDirection`).
struct BallisticDirection {
    /// Unit launch direction, horizontal part along the target's bearing.
    Vec3<double> direction;
    /// Some candidate's flight passes the target at or above it: the direction is the low arc
    ///   through the target. False: out of reach, the direction is the max-range (or nearest)
    ///   fallback.
    bool reaches = false;
};

struct BallisticLaunch {
    Vec3Point<ExactLength> aim_point;
    double elevation_rad = 0.0;
    Vec3Point<ExactLength> mark;
    Vec3Point<ExactLength> muzzle;
    /// The second pass's `BallisticDirection::reaches`: the mark is in reach of this weapon
    ///   within its flight cap (`ballisticFlightTicks`).
    bool reaches = false;
};

// src/unbound/physics/ballistic_aim.hpp
/// \brief Simulates the free flight ... (unchanged text up to `closest_mm`), then:
/// \detail ... `range_mm`: with `z_k` the height after tick `k` (`z_0 = origin.z`, `s_0 = 0`) over
///   the simulated ticks (up to whichever stop ends the flight): at the first tick `k` with
///   `z_{k-1} >= target.z`, `z_k < target.z` and `v.z < 0` after that tick, `s` interpolated
///   linearly to `z = target.z` between ticks `k - 1` and `k`; when no such tick occurs and the
///   last simulated point has `z >= target.z`, that point's `s` (the flight ran out of ticks
///   still at or above the target's height, e.g. an air burst); otherwise empty (the flight
///   never came back down through the target's height and ends below it: it never rose to it,
///   or it ended by reaching `D` below the target). Pure.
[[nodiscard]] BallisticFlight ballisticFlight(/* unchanged parameters */);

/// \brief The launch on `target`'s bearing from `origin` whose free flight passes through
///   `target` on the lowest arc, or, out of reach, the one that throws farthest toward it.
/// \pre as `ballisticFlight` (without the elevation).
/// \detail Candidates `e_i` and the "above" test as today. Let `j` be the smallest `i` that is
///   above.
///   - Some candidate is above: as today (`j == 0` uses `e_0`; otherwise 16 bisection steps
///     between `e_{j-1}` and `e_j`, the result uses the above end); `reaches = true`.
///   - No candidate is above (out of reach, `reaches = false`): among the candidates whose
///     `range_mm` has a value, the one with the largest `range_mm` (the smallest `i` among
///     equals); when no candidate has one, the one with the smallest `closest_mm` (the smallest
///     `i` among equals).
///   `direction = a * cos(e) + (0, 0, 1) * sin(e)` for the chosen `e`. So on level ground an
///   out-of-reach target gets the scan's max-range elevation within the 2-degree step; a body
///   without gravity and a shooter at rest point at the target with `reaches = true`. Pure.
[[nodiscard]] BallisticDirection ballisticLaunchDirection(/* unchanged parameters */);

/// \brief The flight cap, in physics ticks, the ballistic aim simulates a round of `weapon`
///   for: `min(k_ballistic_max_ticks, floor(hard_fuse / k_physics_tick)` when
///   `extension<weapon::Fuse>(weapon)` has `hard_fuse > 0`, `floor(lifetime / k_physics_tick)`
///   when `weapon::describe(weapon).lifetime > 0`)` -- the terms that do not apply are left
///   out. So a grenade launcher (2 s hard fuse) gets 200, the mortar (20 s) keeps 1000, a
///   weapon with neither keeps 1000. Always >= 1 for a weapon with `hasBallisticAim`. Pure.
/// \pre `hasBallisticAim(weapon)`.
[[nodiscard]] int ballisticFlightTicks(weapon::WeaponType weapon);

/// \brief The launch elevation, radians in [0, 88 degrees], that throws a round of `weapon` the
///   farthest on level ground: launched and landing at the same height, shooter at rest, flight
///   capped at `ballisticFlightTicks(weapon)` (an air burst counts where it bursts).
/// \pre `hasBallisticAim(weapon)`.
/// \detail With `R(e)` = `ballisticFlight(origin, target, zero velocity, launch speed, body, e,
///   ballisticFlightTicks(weapon)).range_mm` (0 when empty) for `origin = (0, 0, 0)` and `target
///   = (1e9 mm, 0, 0)` (never reached): scan `e` = 0, 1, ..., 88 degrees and keep the largest
///   `R` (smallest `e` among equals) as `b`; then scan `e = b - 1 + 0.05 k` degrees, `k = 0..40`,
///   clamped to [0, 88], with the same tie rule. Returns that `e` in radians. Costs at most 130
///   capped flights (about 130k steps for a 1000-tick cap); deterministic. Plan users cache it per
///   weapon. Pure.
[[nodiscard]] double levelMaxRangeElevation(weapon::WeaponType weapon);

/// \brief The ballistic launch ... (unchanged), with both passes simulated for
///   `ballisticFlightTicks(weapon)` ticks instead of `k_ballistic_max_ticks`, and `reaches` the
///   second pass's `BallisticDirection::reaches`.
[[nodiscard]] std::optional<BallisticLaunch> ballisticLaunch(/* unchanged parameters */);
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| src/unbound/physics/ballistic_flight.hpp | //src/unbound/physics:types | 371 |
| src/unbound/physics/ballistic_aim.hpp | //src/unbound/physics:sim | 358 |

ballistic_flight.hpp gains POD fields only (API-stable for every reader). It is sequencing step 1 on its own. Size: 3 non-test files (ballistic_flight.hpp, ballistic_aim.hpp, ballistic_aim.cpp) plus `physics/kernel_identity_test.cc` hashes, one module. Test retargets in ballistic_aim_test.cc and tick_start_launch_test.cc (`.direction`). About 50 coder turns.

### Derived data

- Kernel identity hashes: change (`stepWorld` fires through `ballisticAimTarget`). Re-pinned in step 2.
- Snapshot version: unchanged (no serialized field).
- Replays: invalidated by the kernel change (game version cut at series end).
- ISSUE 26-09-30-32: (a) and (b) done. The orchestrator ticks them and keeps the file for (c) and (d).

## Acceptance criteria

- `ballisticFlightTicks` is 200 for each grenade launcher, 1000 for the mortar, and `min(1000, lifetime ticks)` for an unfused gravity weapon (relations in ballistic_aim.hpp's Doxygen; the test derives them from fuse.hpp and the weapon rows, not literals).
- A guided grenade launcher L at a mark on level ground beyond its capped max range (e.g. 200 m) gives `reaches == false`. A mark at 80 m gives `reaches == true`.
- Out of reach on level ground, the launch elevation is within two scan steps (4°) of `levelMaxRangeElevation` for the same weapon. The scan step is 2°, and the muzzle sits under 2 m above the level-launch case.
- A mortar mark the uncapped and capped solves agree on (e.g. 150 m) gives the same launch before and after this plan (the cap is inert for the mortar).
- `ballisticLaunchDirection` with a body without gravity and a shooter at rest points at the target with `reaches == true`.
- `tools/run_tests.sh` green with the new kernel hashes.

## Test contract

- `ballisticFlight::range_mm`:
  - level target far away: equals the landing distance (descending crossing);
  - target above the apex of a flat shot: empty;
  - origin above the target, launched down: the first crossing;
  - flight ended by `max_ticks` while above the target height: `s` at the last tick;
  - a reaching flight below the target: empty.
  - Bounds: a target just below and just above the apex (±1 mm of the apex height) switches between a value and empty.
- `ballisticLaunchDirection`:
  - in reach: as today, with `reaches = true` (direction bit-equal to today's for an in-reach target with `max_ticks` unchanged);
  - out of reach on level ground: the result's range is ≥ every scan candidate's range;
  - mark higher than any arc: the `closest_mm` fallback, `reaches = false`;
  - determinism (equal inputs, equal bits).
- `ballisticFlightTicks`: a fused weapon, an unfused weapon with a lifetime, and the mortar (cap inert). Each value is derived in the test from `extension<weapon::Fuse>` and `describe(w).lifetime`. Precondition violation (a non-gravity weapon): undefined, not tested.
- `levelMaxRangeElevation`: for the grenade launcher and the mortar, `R(result) >= R(result ± 1°)` and `R(result) >= R(result ± 5°)`. The result lies in [0, 88°]. Do not pin the degrees.
- `ballisticLaunch`: `reaches` mirrors the second pass. Out of reach, `mark` is still the laser mark.
- Smoke (through `stepWorld`):
  1. A heavy, guided, grenade launcher L on the large slot, laser warm, on the testbed map, aims at level ground 250 m away.
  2. The fired grenade's launch elevation is within 4° of `levelMaxRangeElevation(k_grenade_launcher_l)`.
  3. It bursts by its hard fuse short of the mark.
  4. `ballisticLaunch(...).reaches` is false for that shot and true for a mark 60 m away.
- Must not be tested: exact ranges, elevations in degrees, the scan step or bisection count, flight cost.

## Playtest steps

- **P-WPN-104** (out-of-reach tilt): heavy, guided, grenade launcher L on the large slot, then the mortar. Open ground (`/dev_test_map testbed`), first person, 720p.
  - Sweep the laser from 50 m out to 400 m on level ground, firing every 50 m.
  - Correct: the grenade launcher's barrel stops rising at about 130 m. Beyond that, grenades burst in the air at about the same distance, and the barrel holds a low angle (under ~10°) however far the mark goes. The mortar keeps hitting the mark out to about 280 m, then holds a ~35° tilt with shells landing short.
  - Wrong: the barrel keeps rising past those distances; the barrel jumps between two angles at the edge of reach; shells land farther with a lower tilt.

## Sequencing

1. ballistic_flight.hpp: add `range_mm`, `BallisticDirection` and `BallisticLaunch::reaches` (with Doxygen). Builds alone, since nothing reads them yet.
2. ballistic_aim.hpp/.cpp:
   - `range_mm` tracking in `ballisticFlight`;
   - the new pick and the `BallisticDirection` return in `ballisticLaunchDirection`;
   - `ballisticFlightTicks` and `levelMaxRangeElevation`;
   - `ballisticLaunch` uses the cap and fills `reaches`.

   Retarget tick_start_launch_test.cc (`.direction`) and the ballistic_aim_test cases whose out-of-reach expectation followed `closest_mm`; list them. Re-pin `kernel_identity_test`. One commit.

Not parallel with PLAN-guided-toggle (same files). PLAN-guided-crosshair depends on this plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (fuse.hpp, weapon rows, probe guided-arm-1), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The range premise carries probe guided-arm-1 (sanity passed); derived data listed.
- [x] Playtest ID P-WPN-104 free; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared-header edit is step 1 of its own.
- [x] Simulation invariants: the solve stays pure and deterministic (doubles in a fixed order, as today); `stepWorld` unchanged in shape.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
