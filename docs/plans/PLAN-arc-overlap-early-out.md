# PLAN-arc-overlap-early-out: skip the arc solve when a capsule cannot reach the pipe's band

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-10-performance-audit.md, open item 1 (profile `sim.projectiles` first) and item 2 / plan candidate A (structure sweeps); developer, planner session 12-12: "the order is sound" (profile first, then the sim plan it picks).
Concept sources: none (kernel cost only; no rule, tuning or feel changes).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Projectiles take about 93 % of a sim tick in the firefight bench. A profile shows that almost all of that time goes to one primitive test, the capsule-vs-arc (pipe) solve, and nearly every call to it is a clear miss.
This plan adds an exact, cheap pre-test that answers those misses before the solve runs. Every result stays bit-identical: no kernel hash, golden or wire byte moves. In the probe it cut `sim.projectiles` by 65 % and `sim.step_world` by 64 %.
That headroom serves TARGET's larger matches, and every client pays it again in prediction replay.

## Scope

- In:
  - a private helper `segmentClearOfAnnulus` and a margin constant `k_arc_band_margin_mm` in `src/unbound/physics/collision.cpp`;
  - `capsuleArcOverlap` returns false through that helper before it calls `arcSectionNearest`.
- Out (follow-ups, do not add):
  - the same pre-test for `capsuleBendOverlap` (it calls `arcSectionNearest` twice; a revolved section needs its own band bound; profile share not measured);
  - replacing `atan2`/`fmod` in `arcAngleOf`/`angleInSweep` (not bit-identical at sweep ends);
  - exact time of impact for swept tests (audit plan A, kernel hash moves): re-profile after this plan lands, then plan it;
  - any edit to `collision.hpp` (the contract does not change; `//src/unbound/physics:types` has 416 dependents);
  - the `tools/profile.sh` perf event fix (in `PLAN-perf-gate.md`).

## Current state

- `capsuleArcOverlap` (`src/unbound/physics/collision.cpp:1032`, declared `collision.hpp:276`, target `//src/unbound/physics:sim`) does three things in order:
  - transforms the capsule into the arc's frame (`toLocalAxis`, `:475`; it guarantees `a.bz <= a.tz`);
  - clamps `cy = clamp(a.py, -y_half, y_half)` and computes `lift = slope * cy` (0 when level);
  - calls `arcSectionNearest(arcSectionOf(arc), a.px, bz', tz', a.py - cy)` with `bz' = a.bz`, `tz' = a.tz` when level and `a.bz - lift`, `a.tz - lift` when sloped. It returns false when `!inside && dist >= radius_mm`.
- `arcSectionNearest` (`:943`) evaluates up to about 20 boundary candidates, each with `atan2` + `fmod` (`arcAngleOf`, `angleInSweep`, `:879-892`), plus 9 lip samples per rounded sweep end, before any distance test.
- Every candidate is a point on the section boundary, paired with a point of the segment. The rounded lips are discs of radius `half_t` centred at radius `r_mid`, and `len2` (`:50`) is the Euclidean length, so the lip test `len2(...) <= half_t` stays inside the band. So the solid of the section lies inside the annulus band `r_lo <= hypot(s, z) <= r_hi`.
- Profile, probe `projectile-profile-1` (BASE `4028e3c`, `probes/projectile-profile-1/`; perf on `skatepark_firefight`; sanity: `sim.projectiles` 1.540 ms, 92.9 % of `sim.step_world`):
  - `sweptStructureContacts` is 89.3 % of the projectile time;
  - `capsuleArcOverlap` is 78.3 % and `arcSectionNearest` 71.1 %, with libm `atan2` 32 %;
  - swept agent tests are at most 0.3 %, ground crossing and classification 10.7 %, line marches 0 %.
- Pre-test measured, probe `arc-early-out-1` (BASE `4028e3c`, `probes/arc-early-out-1/`; the function below with probe counters):

  | check run | calls | pre-test fired | reference true | fired while reference true |
  |---|---|---|---|---|
  | skatepark_firefight | 7,258,834 | 99.74 % | 0 | 0 |
  | skatepark_baseline | 325,325 | 80.0 % | 33,033 | 0 |
  | skatepark_laser | 2,141,860 | 100 % | 0 | 0 |
  | skatepark_debris | 260,260 | 100 % | 0 | 0 |

  Firefight, 3 runs each, median of the means:
  - `sim.projectiles` 1486.8 µs → 519.8 µs (−65.0 %), p99 about 1850 → 675 µs;
  - `sim.step_world` 1597.2 → 571.7 µs.

  Sanity: the "off" runs reproduce probe 1's 1.47–1.49 ms; the physics tests pass with the patch.
- `kernel_identity_test.cc` pins two scenarios (a wall and a ball, no arc), so it shows that nothing else moved. It does not cover arcs.

## Design

One file: `src/unbound/physics/collision.cpp`. No header, BUILD or dependency change.

1. In the anonymous namespace right after `arcSectionNearest` (before the comment block of `capsuleArcOverlap`), add this function verbatim; it is what probe `arc-early-out-1` ran:

```cpp
/// \brief How far past the capsule radius a segment must stay from an arc's annulus band before
///   capsuleArcOverlap skips its section solve: far above the rounding of either computation
///   (about 1e-10 mm at 1 km from the arc), far below anything a body or round can resolve.
constexpr double k_arc_band_margin_mm = 1e-3;

/// \brief Whether every point of the vertical segment at in-plane coordinate s, z over [bz, tz],
///   at perpendicular offset w from the section's plane, lies at least `reach_mm` from the annulus
///   band r_lo <= hypot(s, z) <= r_hi (the sweep ignored).
/// \pre bz <= tz, r_lo <= r_hi, reach_mm >= 0.
/// \detail hypot(s, z) over the segment runs from rho_min (at the z nearest 0) to rho_max (at the
///   end farther from 0), so the in-plane distance to the band is rho_min - r_hi when the segment
///   lies wholly outside, r_lo - rho_max when wholly inside the bore, else 0; w adds in quadrature.
///   Every solid point of an arc's section (shells, straight cuts, rounded lips) lies in that band,
///   so a true result means the section solve could only report a miss.
bool segmentClearOfAnnulus(double r_lo, double r_hi, double s, double bz, double tz, double w,
                           double reach_mm) {
    double const z_min_abs =
        (bz <= 0.0 && tz >= 0.0) ? 0.0 : std::min(std::abs(bz), std::abs(tz));
    double const z_max_abs = std::max(std::abs(bz), std::abs(tz));
    double const rho_min = std::sqrt(s * s + z_min_abs * z_min_abs);
    double const rho_max = std::sqrt(s * s + z_max_abs * z_max_abs);
    double d = 0.0;
    if (rho_min > r_hi) {
        d = rho_min - r_hi;
    } else if (rho_max < r_lo) {
        d = r_lo - rho_max;
    }
    return d * d + w * w >= reach_mm * reach_mm;
}
```

   The function stays in the anonymous namespace, which `arcSectionNearest` closes at `:1023`, so it does not leak out of the file.

2. In `capsuleArcOverlap`, after `lift` is computed and before the `ArcSectionNearest const near = ...` statement, insert:

```cpp
    ArcSection const sec = arcSectionOf(arc);
    double const radius_mm = radius.numerical_value_in(mm);
    // Every solid point of the section lies in its annulus band, so a capsule axis that stays a
    // radius (plus the margin) away from the band cannot touch the pipe: skip the section solve.
    if (segmentClearOfAnnulus(sec.r_lo, sec.r_hi, a.px, a.bz - lift, a.tz - lift, a.py - cy,
                              radius_mm + k_arc_band_margin_mm)) {
        return false;
    }
```

   Then:
   - `near` is computed from `sec` instead of calling `arcSectionOf(arc)` twice;
   - its two call branches (level `a.bz, a.tz`; sloped `a.bz - lift, a.tz - lift`) keep their current argument expressions exactly;
   - the later `double const radius_mm = ...` line is removed (it is now computed above);
   - the rest of the function is unchanged.

   On the level path `lift` is `0.0`, and `x - 0.0 == x` in IEEE arithmetic, so the pre-test sees the same segment as the solve.
3. Output parameters: on the early return `normal`, `penetration` and `contact_point` are left untouched, which is what the false return of today's path already does (`SlopedArcOverlap.FarOutsideTheShellMissesAndLeavesTheOutputsAlone` pins it).

Why it is exact:
- When the helper returns true, the segment stays at least `radius + margin` from the band, and so from every boundary point.
- `arcSectionNearest`'s `dist` is the length of a real (segment point, boundary point) pair. So `dist >= radius + margin - rounding > radius`.
- No segment point lies in the band, so `inside` is false (the lip test is a disc inside the band).
- So today's code returns false for the same input.

Threads: `capsuleArcOverlap` is a pure function. It is called from the sim, the overlays worker and the client prediction, and none of that changes.

### Public API sketch

No public declaration changes. `capsuleArcOverlap`'s contract in `collision.hpp:257-275` stays word for word and still holds. The new function and constant are file-local (anonymous namespace), shown in Design.

### Blast radius

- Changed: `src/unbound/physics/collision.cpp` only, in target `//src/unbound/physics:sim`. No header changes, so no dependent recompiles; every binary and test that links `:sim` relinks and reruns.
- Size: 1 file, 1 module, about 25 lines; about 15 to 25 coder turns.

### Derived data

- Kernel identity hashes (`kernel_identity_test.cc`), goldens and wire: unchanged by construction, and the suite must pass without re-pinning.
- Snapshot version, maps, hold tables, layouts: none.
- `docs/status/simulation.md`: the orchestrator may add that the arc test rejects capsules that cannot reach the pipe's band before solving.

## Acceptance criteria

- `git diff main -- src/` touches only `src/unbound/physics/collision.cpp`. `segmentClearOfAnnulus` and `k_arc_band_margin_mm` match the Design block token for token (names, comparisons, margin `1e-3`). Formatting may differ as the pre-commit hook makes it.
- In `capsuleArcOverlap` the pre-test runs before `arcSectionNearest`, with `(sec.r_lo, sec.r_hi, a.px, a.bz - lift, a.tz - lift, a.py - cy, radius_mm + k_arc_band_margin_mm)`, and returns false without writing an output parameter.
- Both `arcSectionNearest` call branches keep their current argument expressions.
- `tools/run_tests.sh` passes with no edit to `k_kernel_identity_hash`, `k_ski_lock_identity_hash` or any golden or pinned value file.
- `collision.hpp` is unchanged (`git diff main -- src/unbound/physics/collision.hpp` is empty).
- The orchestrator runs `tools/bench/scenarios/skatepark_firefight.sh` on `main` and on the branch (`bazel build //tools/bench` first, nothing else building). The branch's `sim.projectiles` mean is at most 0.6 × main's (probe: 0.35 ×), and `python3 tools/bench/compare.py <main> <branch>` shows no REGRESSED row on the `sim` thread.

## Test contract

`capsuleArcOverlap` (public, `collision.hpp`). The tester adds cases to `src/unbound/physics/pipe_collision_test.cc` (target `:pipe_collision_test`, deps already include `:sim`). They pin the boundary behaviour where the new pre-test decides.
Use an arc at the origin, yaw 0, `length_mm` 4000, `radius_mm` 2000, `thickness_mm` 200, `arc_concave = false`, so the band is [r_lo, r_hi] = [1800, 2000]. Use a capsule of radius `R` = 300. The first five cases hold for a level arc and for one with `slope` 0.2 (the axis inside the extrusion, `|py| < 2000`, except the length-end case), and for `arc_edge` `k_straight` and `k_rounded`:
- Outer shell, from outside: a capsule axis whose nearest point is at radial distance `r_hi + R - 1` (overlaps, returns true, penetration about 1 mm) and `r_hi + R + 1` (returns false, outputs untouched).
- Inner shell, from the bore: an axis at radial distance `r_lo - R + 1` (true) and `r_lo - R - 1` (false). The bore case must lie inside the sweep.
- Segment through the band: a vertical axis spanning z from below to above the shell at an in-sweep angle, with `rho_min < r_hi < rho_max`: true.
- Segment straddling z = 0 inside the bore: `bz < 0 < tz`, `s` so that `hypot(s, max |z|) < r_lo - R - 1`: false. Same with `hypot(s, max |z|) > r_lo - R + 1`: true when that point is in sweep.
- Past a length end: `|py| = y_half + R + 1` with the axis on the shell: false. At `y_half + R - 1`: true.
- At a sweep end with a rounded lip (an open sweep, for example `sweep_start_rad` 0 and `sweep_rad` π): an axis just past the lip disc, at distance `half_t + R + 1` from the lip centre and outside the sweep: false. At `half_t + R - 1`: true.
- A zero-radius capsule (`R` = 0, rounds can be points) whose axis lies on the band (in sweep): true. 1 mm outside the band: false.

Do not test:
- `segmentClearOfAnnulus` or `k_arc_band_margin_mm` directly (file-local);
- call counts, timing or which path ran;
- exact penetration values beyond what existing tests pin (assert true or false and "outputs untouched on false" only).

Smoke: the existing `kernel_identity_test` and the full suite pass unchanged. The skatepark bench run in the acceptance criteria is the end-to-end check on a map full of pipes.

## Playtest steps

None. The result is bit-identical; nothing a human sees changes.

## Sequencing

1. In one commit: add `k_arc_band_margin_mm` and `segmentClearOfAnnulus` (Design item 1) and wire the pre-test into `capsuleArcOverlap` (Design item 2). Separate commits would leave an unused function, which `-Werror` rejects. Build `//src/unbound/physics:sim`; run `bazel test //src/unbound/physics/...`.
2. Run `tools/run_tests.sh`. Commit message: "physics: arc overlap rejects capsules that cannot reach the pipe's band before the section solve (bit-identical)". Parallel: disjoint from `PLAN-perf-gate.md` (tools and render only). It cannot run beside another plan that edits `collision.cpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premise carries probe results (`probes/arc-early-out-1/`, BASE `4028e3c`, sanity passed); derived data listed.
- [x] Playtest steps: none needed (bit-identical).
- [x] No playtest or issue IDs used; no scene shots.
- [x] No new dependency edge; no include change.
- [x] Blast radius filled in: one `.cpp`, no header.
- [x] Simulation invariants hold (pure, deterministic, bit-identical).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
