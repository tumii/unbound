# PLAN-first-hit-query: the exact first contact of a moving body with a solid

Status: ready
Branch: feature/physics-exact
Pair: high
Backlog source: none; `docs/reports/2026-12-22-physics-review.md` X3, E1 and R1, piece PX-5 of `PLAN-RUNWAY-physics-exact.md`
Concept sources: none
Owner of the plan: planner + developer.

## Goal

Rounds, ropes and agents find what they hit by sampling poses along their path: thin things are missed, contacts are found late, and a rope leg costs up to milliseconds.
This plan adds one query that returns the exact first contact of a translating sphere, point or upright capsule with a solid. It has no user yet; PX-6 to PX-8 move rounds, ropes and agents onto it.
The query relies on the overlap tests, so the pipe tests are made exact first, which also ends the soft contact at pipe mouths.

## Scope

- In: `firstSolidHit` and its per-solid core; `capsuleArcOverlap` and `capsuleBendOverlap` exact outside the solid (mouths, straight cuts, rounded lips, the pipe's axis line); the arc's Doxygen contract.
- Out: any caller of the query; `sweptStructureContacts`, which stays until its last user is gone; push-out depth from inside a solid (X2, PX-8); terrain, regions and ceilings; moving solids; agent against agent.

## Current state

- `physics/collision.cpp`: `capsuleStructureOverlap(bottom, top, radius, solid, &normal, &penetration, &contact)` dispatches to one test per kind. Outside the solid every test reports `penetration = radius - distance` with the outward normal.
- `arcSectionNearest` (same file, anonymous namespace) solves a pipe's cross-section for `capsuleArcOverlap` and `capsuleBendOverlap`. It is not exact in four places:
  1. Beyond an end (`w != 0`) it measures to the section's boundary, not to its face. In front of a 4 m thick wall end this overestimates the distance by up to 1.5 m (ISSUE 26-10-11-10). The bend's end sections have it too, by up to about 11 mm on the maps probed.
  2. A rounded lip is nine sample points: up to about 2.5 mm off.
  3. A straight cut is paired with one point of the axis only, so an axis end nearest to the cut's middle is missed.
  4. On the pipe's own axis line (`rad <= 1e-9`) the surface point is the axis point, so the distance is 0 instead of the shell's radius.
- `physics/solid_set.hpp`: `SolidSet`, `forEachSolidCandidate`, `SolidCandidateLease`. `world/structure_grid.hpp`: `segmentMeetsBox`, `StructureGrid::boxes`.
- `world/segment_solid.cpp` finds polynomial roots the same way (derivative chain, bisection), in its anonymous namespace.

## Design

New `src/unbound/physics/first_hit.{hpp,cpp}` in target `physics:sim`. Dependencies: `collision`, `solid_set`, `world:structure_grid`, `structure_sphere`, `structure_shape`. No new package edge, thread, config key, wire or map format.

### Pipe overlap, exact outside

In `arcSectionNearest`:

1. When `w != 0`, every axis point that lies over the section's face (inside the annular sector, or inside a faced rounded end's lip disc) is a candidate at in-plane distance 0, so its distance is `|w|` and its normal the face's. Axis points to test: both ends, the lip or cut middle's height clamped into the axis span, and the axis's crossing with each cut line.
2. A faced rounded lip is the half disc of radius `half_t` around the middle of the end radial: with `d` the vector from its centre to the nearest axis point, if `d` points to the lip's side (`dot(d, bulge) >= 0`) the surface point is `centre + half_t * d / |d|` (`bulge` when `|d| <= 1e-9`). On the other side the shells and corners cover it.
3. A faced straight cut is also paired with both axis ends, each projected onto the cut.
4. With `rad <= 1e-9` the shell's surface point is `r` along `arcRadial2(arcAngleOf(s, z))`.

`capsuleArcOverlap` and `capsuleBendOverlap` need no other change. Delete the two `// ISSUE` lines above `capsuleArcOverlap` that this closes (26-10-11-10, 26-12-13-01) and both issue files. Leave 26-12-11-63 and its link: the orchestrator re-runs its repro.

### The query for one solid

Constants, engineering choices: `k_first_hit_tolerance_mm = 1e-4` (far below the 1 mm state grid, far above rounding, about 1e-9 mm). A body touches when `capsuleStructureOverlap` with `radius + k_first_hit_tolerance_mm` is true.
Both methods aim at `reach = radius + k_first_hit_tolerance_mm / 2`, not at `radius`: at the exact contact a zero-radius body has distance 0, where the overlap test's normal is a stand-in. This is load-bearing; without it a third of the point hits on boxes get a wrong normal.

1. Clip the path to where the body's centre is within `bound + radius + axis / 2 + 1 mm` of the solid's bounding sphere centre. No overlap: no hit. Then work on the clipped part, rescaled to [0, 1].
2. Touching at the start of the clipped part: hit there.
3. **Box, wedge, frustum, sphere, capsule** (convex): the distance `f(t)` of a translating convex body from a convex solid is a convex function of t. Newton's method: at t, take distance and normal from `capsuleStructureOverlap` with radius 1e7 mm (`f = 1e7 - penetration`); if `f <= radius + tolerance`, hit; `slope = dot(normal, motion)`; if `slope >= 0`, no hit; `t += (f - reach) / -slope`; if `t > 1 + 1e-9`, no hit, else `t = min(t, 1)`. By convexity no step passes the first contact. At most 64 steps (10 seen); if they run out, report a hit at the current t.
4. **Arc, bend**: collect every t in [0, 1] at which the body can begin to touch a feature, as real roots of the equations below; add t = 1; sort; the first at which the body touches is the hit.

Equations for a pipe. `s(t)`, `z(t)` are the in-plane coordinates of an axis end, `w(t)` the offset from the section's plane; all linear in t. "Ends" are the axis's bottom and top (one for a sphere). `lo`, `hi` are the shell radii, `R` stands for each of the two, `rho2 = s^2 + z^2`. A "spot" is each corner of a sweep end (`lo u`, `hi u`, grow 0) and, for a faced rounded end, the lip centre (grow `half_t`). A closed ring has no spots and no cuts. `torus(P, A, R, q)` is `(P + A + R^2 - q^2)^2 = 4 R^2 P`, or `P + A = q^2` when `R < 1e-9`; skipped when `q <= 0`.

| Feature | In the section's plane (arc, abs(y) <= length / 2; z lowered by slope * y) | Beyond an end (w measured from it; z lowered by slope * end y) | Over a bend's revolution (D2 = x^2 + y^2 from the bend axis, B = bend radius) |
|---|---|---|---|
| inner shell, each end | `rho2 = (lo - reach)^2` if `lo > reach` | `torus(rho2, w^2, lo, reach)` | `torus(D2, z^2, B, lo - reach)` |
| outer shell, each end | `rho2 = (hi + reach)^2` | `torus(rho2, w^2, hi, reach)` | `torus(D2, z^2, B, hi + reach)` |
| outer shell, axis side | `s = +-(hi + reach)` | `(s +- hi)^2 + w^2 = reach^2` | `D2 = (B +- (hi + reach))^2` |
| spot, each end, q = grow + reach | `(s - ps)^2 + (z - pz)^2 = q^2` | `torus((s - ps)^2 + (z - pz)^2, w^2, grow, reach)` | `torus(D2, (z - pz)^2, abs(B + ps), q)` |
| spot, axis side | `s = ps +- q` | `(s - ps +- grow)^2 + w^2 = reach^2` | `D2 = (B + ps +- q)^2` |
| straight cut, each end, n = (-uz, us) | `n . (s, z) = +-reach` | `(n . (s, z))^2 + w^2 = reach^2` | `n_s^2 D2 = (+-reach + n_s B - n_z z)^2`; if `abs(n_s) < 1e-9`, the right side = 0, linear |
| end face | - | `w = +-reach` | - |

- An arc's path is split where local y crosses `+-length / 2`; each piece uses its own column and keeps only roots inside itself. The crossing times are candidates too.
- A bend uses the last column over the whole path and, when `bend_rad < 2 pi`, the middle column for both end sections; add the crossings of the two end planes. Surplus roots are harmless, the touch test decides. Each crossing time is also tried 1e-9 later.
- Degree is at most 4. Roots of a quartic: critical points through the derivative chain, bisection in each monotone bracket. Two rules for tangent contacts, which rounding otherwise loses: a quadratic with discriminant in `(-1e-9 c1^2, 0)` has its vertex as root; a quartic's critical point with `abs(P) <= 1e-10` times the sum of its absolute coefficients is a root.
- Root buffers are fixed-size arrays (a bend's upper bound fits 256 entries) or `thread_local` vectors: a query does not allocate once warm.

### The query for a set

Candidates are the grid's for the path's box, as in `forEachSolidCandidate`. With a grid, a static candidate is skipped unless the path meets its grid box grown by the body (`segmentMeetsBox`, up to the best t so far). Then `firstHit` with `t_max` = the best t so far. The earliest hit wins, the lower index on a tie.

### Public API sketch

```cpp
/// \brief How close a body comes to a solid, in mm, before firstHit calls it a touch.
inline constexpr double k_first_hit_tolerance_mm = 1e-4;

/// \brief An upright body moving in a straight line without turning: a point (both sizes 0), a
///   sphere (axis_mm 0) or an upright capsule.
struct MovingBody {
    Vec3<double> bottom_mm;  ///< The lower end of its axis at t = 0, in world mm.
    Vec3<double> motion_mm;  ///< Its displacement from t = 0 to t = 1.
    double radius_mm = 0.0;
    double axis_mm = 0.0;  ///< The axis's length, upward from bottom_mm.
};

/// \brief Where a moving body first touches a solid.
struct FirstHit {
    double t = 0.0;         ///< In [0, 1]: the body's axis bottom is bottom_mm + t * motion_mm.
    Vec3<double> normal;    ///< Unit, out of the solid toward the body.
    Vec3<double> point_mm;  ///< The contact on the solid's surface.
};

/// \brief The first touch of `body` with `solid` at a t in [0, t_max], or nullopt.
/// \pre every field finite; radius_mm >= 0, axis_mm >= 0; 0 <= t_max <= 1; `solid` meets
///   capsuleStructureOverlap's preconditions.
/// \detail The body touches at t when its distance from the solid is at most
///   k_first_hit_tolerance_mm (capsuleStructureOverlap with radius_mm +
///   k_first_hit_tolerance_mm). Returned is the least such t, to within
///   2 * k_first_hit_tolerance_mm of distance. Nothing is sampled: a solid of any thickness on the
///   path is found, at any speed. A path that only grazes the solid counts as touching. A body
///   that touches or overlaps at t = 0 gives t = 0, with that overlap's normal and point. A zero
///   motion tests the start pose alone. For a sloped arc the distance is capsuleArcOverlap's, in
///   the vertical plane of the cross-section. Pure; safe on several threads at once.
[[nodiscard]] std::optional<FirstHit> firstHit(StructurePrimitive const& solid,
                                               MovingBody const& body, double t_max = 1.0);

/// \brief A first hit and the solid it is with.
struct SolidHit {
    std::size_t solid_index = 0;
    FirstHit hit;
};

/// \brief The earliest firstHit of `body` over the solids of `solids` whose index is not in
///   `skipped`; the lower index on equal t; nullopt when there is none.
/// \pre firstHit's, for every solid.
/// \detail The same with and without a structure grid. Pure; safe on several threads at once.
[[nodiscard]] std::optional<SolidHit> firstSolidHit(SolidSet const& solids, MovingBody const& body,
                                                    std::span<std::size_t const> skipped = {});
```

`capsuleArcOverlap`, added to `\detail` (it closes ISSUE 26-12-13-01): "True when the axis comes closer than `radius` to the solid, or lies inside it. Outside: penetration = radius - distance, the normal from the nearest solid point toward the axis. Inside the wall: penetration = radius + the distance to the nearest face of the cross-section, the normal that face's. Past a length end, over the end's face, the nearest solid point is on that face: distance `|py| - length/2`, normal along the pipe's axis. A rounded lip is an exact half circle. On the pipe's own axis line the distance is the inner shell's radius."
`capsuleBendOverlap` already promises this; it needs no text change.

### Evidence

Probe `probes/first-hit-query-1` (BASE `5a7271aa7`), standalone build with the project's flags, six baked maps with all seven kinds; sanity lines passed (four hand-computed contacts, to 1e-6).
- 1,482,916 random and near-grazing paths, four body sizes (point, 7.5 mm, 120 mm, 400 mm with a 1 m axis), half of them on whole millimetres: against a march in steps of at most 0.5 mm, no contact later than 0.01 mm, no wrong normal, no Newton run out of steps.
- Work per solid: convex 1 to 3 overlap calls on average, 10 at most; arcs 2 to 4, 20 at most; bends 2 to 6, 51 at most.
- With the pipe fixes the overlap test agrees with the query at every pipe hit; without them it was silent at about 9 %. `collision_test` (80) and `pipe_collision_test` (24) pass with the fixes.
- Rope legs of 5 to 60 m through a whole map: mean 0.1 to 7 µs, worst 99 µs; the sampled sweep takes 26 to 1105 µs, worst 12 ms.
- One tick of a round or agent near structures: 0.07 to 2.2 µs against 0.18 to 2.9 µs sampled. It is slower on pipes in some cases (an agent in `ubd_rabbit_hole` 2.2 against 1.2 µs).

### Blast radius

`collision.hpp` (Doxygen only) and `collision.cpp` in `physics:types` and `physics:sim`; `physics:sim` has 432 dependents. Files: `first_hit.{hpp,cpp}`, `collision.{hpp,cpp}`, `physics/BUILD.bazel`, two issue files deleted; one module; roughly 70 coder turns.

### Derived data

- Kernel hashes: must not move; the hash scenario has no pipes. A moved hash is a finding, not a re-pin.
- Snapshot version, baked maps: unchanged.
- Replays on maps with pipes can diverge where a body met a mouth or lip; a new game version is cut at the branch end. Route checks are parked.

## Acceptance criteria

- `first_hit.cpp` contains no loop over sampled poses.
- The query decides every touch through `capsuleStructureOverlap`; it has no second distance function.
- `capsuleStructureOverlap` with radius `radius_mm + k_first_hit_tolerance_mm` is true at the pose of every returned hit.
- `arcSectionNearest` has no sampled lip.
- Nothing outside tests calls `firstHit` or `firstSolidHit`.
- Both kernel identity hashes are unchanged in the diff and `kernel_identity_test` passes.
- The issue files 26-10-11-10 and 26-12-13-01 and their links are gone.

## Test contract

`firstHit`, by hand-computed contact, for each of the seven kinds and for a point, a sphere and a capsule body:
- Straight at a face: t, normal and point. From inside a pipe's bore: the wall. Along a pipe toward its mouth, in front of the wall: the end face, normal along the axis. The same for a bend's end.
- Thin and fast: a 1 mm slab crossed in one motion of 10 m, by a point and by a sphere.
- Parallel to a face at a gap: none. The same gap, tilted into the face: a hit.
- Touching and overlapping at t = 0: t = 0. Moving away from a touching start still gives t = 0.
- Zero motion: a hit when touching, else none. `t_max` before, at and after the contact.
- Point bodies: the normal is the face's, never a stand-in, on box, wedge, frustum and both pipe kinds.

`firstHit` against a reference, fixed seed, all kinds, straight and rounded edges, level and sloped arcs, corners and bowls, under ten seconds in all: random and near-grazing paths; the reference marches with `capsuleStructureOverlap` in steps of at most 0.5 mm.
- Whenever the reference finds a contact, the query's is not later than 0.01 mm of travel after it.
- The body does not overlap by more than the tolerance at the returned pose, unless it did at t = 0.

`firstSolidHit`:
- The earliest of several; the lower index on a tie; `skipped` honoured, also when it names the only hit; extras found; empty set.
- On a baked map with many structures: equal, bit for bit, with the grid and without it.

`capsuleArcOverlap` and `capsuleBendOverlap`:
- In front of a mouth, over the wall's thickness: true exactly when closer than the radius, normal along the axis, for level and sloped arcs and both ends of a bend.
- A rounded lip approached between the old sample directions: the exact distance.
- An axis end nearest to the middle of a straight cut.
- A sphere centred on the axis line of a closed arc and of a closed bend: no contact when smaller than the bore.

Smoke: `firstSolidHit` for a point moving 694 mm on a loaded map with pipes hits a structure straight ahead.
Do not test: evaluation counts, timings, the root solver, the tolerance's value.

## Playtest steps

None. Bodies meet a pipe's mouth at its face, which the tests assert.

## Sequencing

1. `arcSectionNearest` and the arc's Doxygen; the two issues close. `kernel_identity_test`, `collision_test` and `pipe_collision_test` pass before going on.
2. `first_hit.hpp` with its types and BUILD entries, the convex kinds, `firstSolidHit`.
3. The root solver, arcs, then bends.

Can run beside PX-4 (disjoint files).

## Open questions

None.
