# PLAN-blast-cover: map solid between a blast and its target reduces the splash

Status: ready
Pair: normal (geometric, but every rule is written down; `high` if the developer wants the tie-breaker pair from the start)
Backlog source: none. Developer request in the planning session: "explosions damage players through walls … a simple center to center check will not suffice … we need to check if the capsule is completely behind geometry … sampling based approaches failed in the past … a fast line vs geometry check that then can run for some extreme points of the capsule". Closes `docs/issues/low-26-12-07-04-decide-explosion-splash-ignores-cover.md`.
Concept sources: no guidance row covers splash and cover (`grep -i "splash\|cover\|blast" guidance/*.csv`: radius and payload rows only). No `guidance/deviation-*.md` or `under-playtest-*.md` touches splash.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today a blast's push and damage depend on distance only. A mortar bursting under the raindance_t1 flag-stand slab kills the light standing on the slab (issue 26-12-07-04). After this plan, map solid between the blast centre and a target reduces the splash in proportion to how much of the target it hides. A target fully behind a wall, slab or hill gets nothing. A head sticking over a crest still gets hit. The line test is exact: no sampling, so no solid of any thickness is tunnelled, and it costs a few root solves per line.

## Scope

- In:
  1. `segmentSolidLength` (new `world/segment_solid.hpp`): an exact length of a segment's parts inside map solid (terrain layers, regions, every structure kind).
  2. `blastCoverage` and the two cover-column builders (new `physics/explosion_cover.hpp`): the share of 9 lines from a blast centre to a target column that are clear.
  3. `applyExplosionForce` takes the map. Agents: push, damage and shock overcharge use falloff × coverage. Deployables: damage uses falloff at the nearest point × coverage.
  4. `stepWorld` passes the map to both callers (projectile bursts and the mine chain).
  5. Close issue 26-12-07-04: delete the file and its `\todo` link in `physics/explosion.hpp`.
- Out (follow-ups, do not add):
  - Cover for free rounds, flying flags and planted flags (`flagBlastVelocityDelta`, `plantedFlagBlastVelocityDelta`), and for rope cuts (`cutRopesByDamage`): unchanged.
  - Deployables as cover: deployables are not map solid here, as for the laser and melee lines.
  - Measuring the agent falloff anywhere but the feet point: unchanged.
  - Replacing the sampled line tests (`meleeLineClear`, the flag line, `castLaserRay`, `clearanceAlong`, issue `high-26-09-28-14-rail-slug-tunnels-thin-structures`) with `segmentSolidLength`: a follow-up each, see the end.
  - The client's predicted blast presentation: nothing to change, since prediction runs the same `stepWorld`.

## Current state

Read at `1d400ac`.

- `src/unbound/physics/explosion.hpp` / `.cpp` (target `//src/unbound/physics:types` header, `:sim` source): `applyExplosionForce(explosion, peak_impulse, blast_yield, source_owner, source_team, agents, projectiles, damage_out = nullptr, friendly_fire = false, deployables = nullptr, deployable_damage_out = nullptr, block_out = nullptr)`.
  - Agents: f = `explosionFalloff(explosion, feet)` (`unbound/kinematics/explosion.hpp`: 1 out to half the radius, linear to 0 at the radius). The velocity changes by `explosionVelocityDelta` (file-local: f · peak_impulse / suit mass, outward). Damage is `llround(f·(bluntHitpoints + blast_yield))`, or for `k_shock` `llround(f·bluntHitpoints + shockHitpoints(energy, f))` plus overcharge when f > 0, applied through `applyFrontalDamage`.
  - Deployables: f at the nearest point of `deployableSolid(d)` (`nearestStructureSurface`).
  - No structure test anywhere. The header carries `/// \todo ISSUE 26-12-07-04`.
- Callers: `src/unbound/physics/world_step.cpp` around line 664 (projectile burst, `explosion.position = p.live.position`) and around line 719 (mine chain, `explosion.position = mine.live.center`). `map` is in scope in `stepWorld`. `flag_step.cpp:440` builds an `Explosion` for the planted-flag push only; it does not call `applyExplosionForce`. Tests call it in `explosion_test.cc` (38 calls), `buckler_block_test.cc`, `flag_hit_volume_test.cc`, `physics_world_test.cc`, `projectile_contact_test.cc`, `projectile_test.cc` and `round_mass_physics_test.cc`; none passes a map.
- Blast centre against surfaces (`physics/projectile.hpp` path rule): a stored round centre "can lie up to that epsilon past the face", with `k_ground_epsilon_mm = 2.0` (`physics/constants.hpp:29`), plus whole-mm rounding. An ordinary contact keeps the round's surface on the face, so the centre is one round radius out. A mine's centre is its box centre.
- Map solid model (`world/volume_sample.hpp`, `world/structure_contains.hpp`, `world/jet_clearance.hpp`): a point is solid iff `pointInSolidColumn(map, x, y, z)` or `structureContainsPoint(s, p)` for some map structure, both surface inclusive. That is `clearanceAlong`'s sample rule, which samples at a step.
  - Layer heights are linear inside each grid triangle. The grid origin is (−width/2, −depth/2) and the cell side is `map.cell_size_m`, shared by all layers (`layerSquareAt`, `volume_sample.cpp:180`). The diagonal per square is `terrainSquareSplit45`. Outside the map, the nearest edge column is used.
  - Regions are `k_circle | k_polygon | k_wall` plan shapes (`world/region.hpp`). Their spans are `k_layer_gap` (between base layer and base+1), `k_layer_offset` (base surface + [z_min, z_max]) or `k_z_span` (absolute).
  - Structures (`unbound/structure/structure_primitive.hpp`): box (yaw, pitch, roll, top insets), wedge (yaw, pitch, roll), arc (pipe, yaw, `slope` shear, rounded or straight lips), frustum, sphere, bend (arc section revolved, `world/pipe_bend.hpp` `bendMeridianAt`), capsule (yaw, pitch). Local frame: `structureLocalPoint` / `structureAxes` / `structureCorners` (`world/structure_frame.hpp`). Broad phase: `map.structure_grid`, `structureGridCovers`, `structureGridCandidates`, `segmentMeetsBox` (`world/structure_grid.hpp`), with `structureBounds` as fallback.
- Existing line tests all sample: `clearanceAlong` (step), `meleeLineClear` (25 mm step, "below the thinnest shipped map structure, 28 mm", `physics/melee_line.hpp:12`), `castLaserRay` (250 mm, issue 26-09-28-20).
- The `capsule*Overlap` tests in `physics/collision.hpp` require an upright axis, so they cannot serve a general line.
- Agent capsule: `suitCapsule(suit)` (`unbound/kinematics/suit.hpp:56`), `Capsule::radius_mm`, `heightMm()`. The feet are `live.body.position`, and the capsule is upright with its lowest point at the feet (as `castLaserRay` builds it).
- Deployable: `deployableSolid(d)` is a yawed `k_box` at `d.live.center` with half extents `d.spawn.half_extents` (`unbound/kinematics/deployable.hpp:117`).
- `kernel_identity_test.cc`: a 1 000-tick scenario with a structure, a seeded mine and blasts. Its hash may change. The file's rule allows a plan that intends to change sim behaviour to update the constant and name it in the commit.

## Design

### Measured (probe blast-cover-1, `generated/probe/blast-cover-1/`, BASE `1d400ac`, sanity `ubd_skatepark layers=5` passed)

Thinnest solids over all 39 shipped maps:

| What | Smallest value | Where |
|---|---|---|
| Structure (box/wedge 2·half extent, sphere/capsule diameter, frustum height or diameter) | 28 mm | `ubd_tutorial` boxes 257 and 258 |
| Next thinnest structures | 41.5 mm, 44.1 mm | `ta_arx_novena` |
| Arc/bend shell thickness | 300 mm | |
| Solid region span (`k_layer_offset`, `k_z_span`) | 1 000 mm | |

Largest counts per map: `ta_drydock` has 24 312 structures and 386 regions, `ta_arx_novena` has 374 regions. That is why structures go through the grid and regions through a plan-box reject.

The layer-slab lower bound is 4 mm on `ubd_rabbit_hole`, over raw samples that include columns outside pair footprints. Per the decision rule it does not decide; see the residual risk in "Derived data".

Decision rule (fixed before the run): the threshold is min(10 mm, half the thinnest structure or solid region span), and never below 3 mm. That gives **`k_cover_min_solid_mm = 10`**. It exceeds the 2 mm + rounding a blast centre may sit inside a face, and it is under half the thinnest shipped structure (14 mm).

### Modules and files

- `world` (physics-free):
  - New leaf target `//src/unbound/world:segment_solid` (`segment_solid.hpp`, `segment_solid.cpp`).
  - Deps: `:map_data` (also gives `plan_shape.hpp`, `pipe_bend.hpp`, `box_section.hpp`), `:volume_sample`, `:structure_contains`, `:structure_frame`, `:structure_grid`, `:structure_bounds`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/structure:structure_primitive`.
  - Only `physics:explosion_cover` depends on it.
- `physics`:
  - New target `//src/unbound/physics:explosion_cover` (`explosion_cover.hpp`, `explosion_cover.cpp`), declared like `:melee_line`.
  - Deps: `//src/unbound/world:segment_solid`, `//src/unbound/world:map_data`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/kinematics:suit`, `//unbound/kinematics:deployable`, `//unbound/state:agent`, plus the state target of `DeployableState` (take the label from `bazel query 'kind(cc_library, //unbound/state:*)'`, the one whose hdrs hold `deployable.hpp`).
  - `:sim` adds `:explosion_cover` to its deps.
  - `explosion.hpp` gains `#include "src/unbound/world/map_data.hpp"` (`:types` already depends on `//src/unbound/world:map_data`).
- Dependency direction: physics → world is allowed (`scripts/dependency_rules.txt:72`). No new edge kind and no cycle (world never reaches physics).
- No threads, config keys, bindings, wire or map-format changes. No snapshot version bump.

### Algorithm of `segmentSolidLength` (decided; the coder implements exactly this)

Parametrise the segment as S(t) = a + t·(b − a), t ∈ [0, 1], with L = |b − a|. If L == 0, return 0.

1. **Inside-intervals per source.** Each source yields a sorted list of t-intervals where S(t) is inside it. For every source the rule is the same:
   - Collect candidate parameters: 0, 1, and every real root in (0, 1) of each of the source's boundary functions below.
   - Every boundary function is a polynomial in t of degree ≤ 4. Each one's roots are found together with the roots of its derivative chain (critical points). Bisect each monotone bracket that changes sign until it is ≤ 1e-4 mm / L wide. Keep every critical point as a candidate too, so double roots are never lost.
   - Sort and deduplicate the candidates. For each consecutive pair, test the source's containment predicate at the midpoint. Merge adjacent inside pieces.
   - Extra (spurious) candidates are harmless; a missing true crossing is a defect.
2. **Columns** (terrain layers plus regions; predicate `pointInSolidColumn`). Work in plan pieces first.
   - Plan cuts are the t where the plan projection crosses:
     - x_g = i·c and y_g = j·c (x_g = x + width/2, y_g = y + depth/2, c = cell_size in mm, all integers i, j);
     - both diagonal families x_g − y_g = k·c and x_g + y_g = k·c;
     - for each region whose plan bounding box meets the segment's plan box grown by 1 mm: a circle's boundary (quadratic); a wall's two side lines at ±half_width and the two lines through a and b perpendicular to the wall axis (linear), and its two cap circles (quadratic); every polygon edge's supporting line (linear).
   - Inside one plan piece every layer height is linear in t. Take hL(t) from `layerSurfaceAt` at the piece's two ends and interpolate.
   - The piece's boundary functions are z(t) − hL(t) for every layer L; z(t) − hB(t) − z_min and z(t) − hB(t) − z_max for each candidate `k_layer_offset` region (B its base layer); z(t) − z_min and z(t) − z_max for each candidate `k_z_span` region. All are linear.
3. **Structures** (predicate `structureContainsPoint`). Candidates come from `structureGridCandidates` over the segment's box grown by 1 mm, kept where `segmentMeetsBox` holds, when `structureGridCovers(map.structure_grid, map.structures.size())`. Otherwise use every structure whose `structureBounds` box the segment meets.
   - Box/wedge, tilted or not, tapered or not: work in the local frame (`structureLocalPoint` of a and b; the map is affine). The boundary functions are the planes of the convex hull of `structureCorners(s)`.
     - Box faces by corner index: (0,1,2,3), (4,5,6,7), (0,1,5,4), (1,2,6,5), (2,3,7,6), (3,0,4,7).
     - Wedge faces: (0,1,2,3), (1,2,5,4), (0,3,5,4), (0,1,4), (3,2,5).
     - Each plane comes from three non-collinear corners of its face. Linear.
   - Sphere: |S − c|² − r² (quadratic).
   - Capsule: local frame (axis = local z). x² + y² − r² (quadratic); z ∓ half_z (linear); |S − (0, 0, ±half_z)|² − r² (quadratic).
   - Frustum (world axes): z − (c_z ± half_z) (linear); (x − c_x)² + (y − c_y)² − r(z)² with r linear in z from radius_mm to top_radius_mm (quadratic).
   - Arc: local frame with z' = z − slope·y (still linear in t). The shell radii r_in, r_out from radius_mm, thickness_mm and arc_concave: x² + z'² − r_in², x² + z'² − r_out² (quadratic). Each sweep end θ ∈ {sweep_start, sweep_start + sweep} (skip both when sweep_rad ≥ 2π): x·cos θ + z'·sin θ (linear, the line through the axis). y ∓ length/2 (linear). For `k_rounded`, each lip disc centred at r_mid·(sin θ, −cos θ) (r_mid = (r_in + r_out)/2), radius (r_out − r_in)/2: (x − cx)² + (z' − cz)² − r_lip² (quadratic).
   - Bend: let q(t) = (x − c_x)² + (y − c_y)² (quadratic) and z relative to center_z (linear).
     - The planes through the bend axis along u(0) and u(bend_rad), as the cross product of u with the plan offset (linear).
     - Each circle of the section with in-plane centre (cs, cz) and radius ρ (the two shells with cs = 0; each lip disc): with R = bend_radius_mm + cs, use (q + R² + (z − cz)² − ρ²)² − 4R²·q (quartic) when R ≠ 0, and q + (z − cz)² − ρ² (quadratic) when R == 0.
     - Each faced sweep end θ (`bendSweepEndFaced`): q·cos²θ − (bend_radius_mm·cos θ − z·sin θ)² (quadratic); when |cos θ| < 1e-9, use z (linear).
4. **Union.** Merge all intervals from columns and structures, then sum (t1 − t0)·L. Stop early, returning the running sum, as soon as it reaches `stop_at_mm`.

Expected cost: a 10 m segment on a 2 m grid gives about 25 plan pieces and a few dozen `pointInSolidColumn` calls, plus a handful of structure root solves: tens of microseconds. Up to 9 calls per target inside the blast radius; nothing is sampled.

### Coverage

- **Target column.** A target is a vertical column: bottom point, top point and a half width.
  - Agent: bottom = feet + (0, 0, r), top = feet + (0, 0, h − r), with r = `suitCapsule(suit).radius_mm` and h = `suitCapsule(suit).heightMm()`. These are the capsule axis endpoints, and half_width = r.
  - Deployable: bottom/top = centre ∓ (0, 0, h_z/2), half_width = min(h_x, h_y)/2, from `spawn.half_extents`. These points lie inside the box, so a box resting on the ground never has a point in the ground.
- **The 9 points.** P(i, j) = bottom + (top − bottom)·i/2 + (j − 1)·half_width·û for i, j ∈ {0, 1, 2}.
  - û is the horizontal unit vector perpendicular to w = plan(bottom) − plan(centre), û = (−w_y, w_x, 0)/|w|. Use û = (1, 0, 0) when |w| ≤ 1 mm.
- **Clear line.** Line (i, j) is clear iff `segmentSolidLength(map, centre, P(i, j), k_cover_min_solid_mm) < k_cover_min_solid_mm`.
- **Coverage** = (number of clear lines) / 9, so it is a multiple of 1/9 in [0, 1]. Engineering choices: 3×3 and the threshold. The scaled-share rule is the developer's decision.
- **Effect.** f_eff = f × coverage replaces f in every agent formula: push, damage, shock hitpoints and the overcharge gate (f_eff > 0). For deployables, f_nearest × coverage. Coverage is computed only when `cover_map != nullptr` and f > 0; otherwise coverage = 1, which is today's behaviour.

### Public API sketch

`src/unbound/world/segment_solid.hpp`:

```cpp
/// \brief Total length in mm of the parts of the segment from `a_mm` to `b_mm` that lie inside
///   the map's solid.
/// \pre Every coordinate of `a_mm` and `b_mm` is finite; every layer height of `map` is finite
///   (MapLayer); `stop_at_mm > 0` (+infinity allowed).
/// \detail A point is solid iff `pointInSolidColumn(map, x, y, z)` holds or
///   `structureContainsPoint(s, p)` holds for some `s` in `map.structures`: clearanceAlong's
///   sample rule, surface inclusive. Deployables are not map solid. Points outside the map's
///   horizontal extent read the nearest edge column, as pointInSolidColumn does.
///   The result is |b - a| times the measure of the set of t in [0, 1] whose point
///   a + t (b - a) is solid, to within 0.01 mm. Nothing is sampled: a solid of any thickness
///   the segment crosses is counted (a 0.5 mm slab crossed square-on gives 0.5 mm), and so is a
///   segment lying in a face, along that face.
///   0 when a == b. Symmetric: swapping a and b gives the same value within 0.01 mm.
///   With L the true length: returns L when L < stop_at_mm; otherwise returns some value
///   >= stop_at_mm (the computation may stop there). The default always returns L.
///   Pure; safe to call from several threads at once.
[[nodiscard]] double segmentSolidLength(
    GameMap const& map, Vec3<double> const& a_mm, Vec3<double> const& b_mm,
    double stop_at_mm = std::numeric_limits<double>::infinity());
```

`src/unbound/physics/explosion_cover.hpp`:

```cpp
/// \brief How much solid (mm) a line from a blast centre to a cover point must cross before it
///   counts as blocked: more than a blast centre's own seat in a face (up to 2 mm plus
///   rounding), less than half the thinnest shipped map structure (28 mm).
inline constexpr double k_cover_min_solid_mm = 10.0;

/// \brief A blast target as a vertical column: the cover points span bottom..top and
///   +-half_width_mm sideways.
struct CoverColumn {
    Vec3<double> bottom_mm;
    Vec3<double> top_mm;
    double half_width_mm = 0.0;
};

/// \brief `agent`'s cover column: its upright capsule's axis endpoints and radius.
/// \detail With feet = live.body.position (mm), r = suitCapsule(spawn.suit_type).radius_mm and
///   h = suitCapsule(spawn.suit_type).heightMm(): bottom = feet + (0, 0, r), top = feet +
///   (0, 0, h - r), half_width = r. Pure.
[[nodiscard]] CoverColumn agentCoverColumn(PlayerState const& agent);

/// \brief `deployable`'s cover column: points inside its box.
/// \detail With c = live.center and (hx, hy, hz) = spawn.half_extents (mm): bottom =
///   c - (0, 0, hz / 2), top = c + (0, 0, hz / 2), half_width = min(hx, hy) / 2. Pure.
[[nodiscard]] CoverColumn deployableCoverColumn(DeployableState const& deployable);

/// \brief The share of a target column a blast at `centre_mm` reaches through `map`: the
///   number of clear lines out of 9, divided by 9.
/// \pre `column.bottom_mm` and `column.top_mm` share x and y and bottom.z <= top.z;
///   `column.half_width_mm >= 0`; every coordinate finite; the map as segmentSolidLength.
/// \detail The 9 cover points are P(i, j) = bottom + (top - bottom) * i / 2 + (j - 1) *
///   half_width * u for i, j in {0, 1, 2}. u is the horizontal unit vector perpendicular to
///   w = (bottom.x - centre.x, bottom.y - centre.y), u = (-w.y, w.x, 0) / |w|, and (1, 0, 0)
///   when |w| <= 1 mm. The line to P(i, j) is clear iff
///   segmentSolidLength(map, centre_mm, P(i, j), k_cover_min_solid_mm) < k_cover_min_solid_mm.
///   So the result is in {0, 1/9, ..., 1}: 1 with no map solid on any line, 0 when every line
///   crosses at least k_cover_min_solid_mm of solid. A line whose only solid is a stretch
///   shorter than that at either end (a centre seated up to 2 mm in a face, a point inside a
///   wall the body leans on) stays clear. Pure; safe from several threads.
[[nodiscard]] double blastCoverage(GameMap const& map, Vec3<double> const& centre_mm,
                                   CoverColumn const& column);
```

`src/unbound/physics/explosion.hpp`: the declaration gains a trailing parameter. The Doxygen changes as follows (the coder edits the existing block in place, keeping everything else):

```cpp
/// (first line of \brief unchanged; the \todo ISSUE 26-12-07-04 line is deleted)
/// \detail Cover (`cover_map`): with `cover_map == nullptr` every coverage is 1 and the results
///   are exactly the ones below without cover. Otherwise:
///   - for each agent with f > 0, c = blastCoverage(*cover_map, explosion.position,
///     agentCoverColumn(agent)) (physics/explosion_cover.hpp), and f_eff = f * c replaces f in
///     the push (f_eff * peak_impulse / suit mass), in both damage formulas (shockHitpoints
///     receives f_eff) and in the overcharge gate (f_eff > 0). A fully covered agent (c = 0) is
///     neither pushed, damaged nor overcharged, and gets no DamageEvent or BucklerBlockEvent.
///   - for each deployable with a nearest point, c = blastCoverage(*cover_map,
///     explosion.position, deployableCoverColumn(d)) and the damage is
///     llround(f_nearest * c * (bluntHitpoints(peak_impulse) + blast_yield)); a fully covered
///     deployable takes no damage and raises no DeployableDamageEvent.
///   Free projectiles (flags included) ignore cover.
void applyExplosionForce(Explosion const& explosion, MomentumF64 peak_impulse, double blast_yield,
                         std::uint64_t source_owner, std::uint8_t source_team,
                         std::vector<PlayerState>* agents,
                         std::vector<ProjectileState>* projectiles,
                         std::vector<DamageEvent>* damage_out = nullptr, bool friendly_fire = false,
                         std::vector<DeployableState>* deployables = nullptr,
                         std::vector<DeployableDamageEvent>* deployable_damage_out = nullptr,
                         std::vector<BucklerBlockEvent>* block_out = nullptr,
                         GameMap const* cover_map = nullptr);
```

`stepWorld`'s two calls pass `&map`. The `stepWorld` Doxygen (where it lists the explosion pass) gains: "blasts are reduced by map cover (applyExplosionForce's `cover_map`)".

### Blast radius

| Header / target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) | Edit |
|---|---|---|
| `//src/unbound/world:segment_solid` (new) | 0 → 2 (`:explosion_cover`, then `:sim` and its users through it) | new leaf |
| `//src/unbound/physics:explosion_cover` (new) | 0 → through `:sim` (351) | new leaf |
| `//src/unbound/physics:types` (`explosion.hpp`) | 364 | one trailing defaulted parameter, Doxygen, one include; a step of its own |
| `//src/unbound/physics:sim` (`explosion.cpp`, `world_step.cpp`, BUILD dep) | 351 | |

Size:
- Files: `world/segment_solid.hpp`, `world/segment_solid.cpp`, `world/BUILD.bazel`, `physics/explosion_cover.hpp`, `physics/explosion_cover.cpp`, `physics/BUILD.bazel`, `physics/explosion.hpp`, `physics/explosion.cpp`, `physics/world_step.cpp`, `physics/kernel_identity_test.cc` (constant only, if it changes) and the deleted issue file: 11 files in 2 modules.
- Coder turns: about 110–140, most of them in step 1.
- The defaulted parameter keeps every existing test compiling and its results unchanged.

### Derived data

- **Kernel identity hash** (`k_kernel_identity_hash`): in scope. If `kernel_identity_test` fails after step 4, update the constant in step 5 and name the sim behaviour change in the commit message. `k_ski_lock_identity_hash` has no blasts and must not change; if it does, that is a defect.
- **Snapshot / wire version, `.ubdmap` layout, baked maps, hold tables, layouts, STATUS version block:** none.
- **Relation thresholds:**
  - `k_cover_min_solid_mm` = 10 against the thinnest shipped structure, 28 mm: a 14 mm margin to half its thickness.
  - Against the blast-centre seat (2 mm + 0.87 mm rounding): a 7.1 mm margin.
- **Residual risk:** a real pair-bounded slab thinner than 10 mm, which the probe's raw-sample bound (4 mm on `ubd_rabbit_hole`) cannot rule out, would not block. Out of scope; the playtest's rabbit_hole step watches it.

## Acceptance criteria

1. `//src/unbound/world:segment_solid` exists with the API above; `segment_solid.cpp` contains no fixed-step march (no loop advancing t by a constant step). The reviewer reads it against "Algorithm".
2. For every structure kind (box plain/tapered/tilted, wedge plain/tilted, arc level/sloped with straight and rounded lips, frustum, sphere, bend corner and bowl, capsule upright and pitched), `segmentSolidLength` agrees with a dense point-sample oracle of the same solid rule within 0.2 mm (tester's oracle step 0.1 mm).
3. A segment crossing a 0.5 mm box square-on gives 0.5 ± 0.01 mm.
4. `blastCoverage` returns a multiple of 1/9, is 1 with no solid on any line, and is 0 behind a wall wider and taller than the column. This holds for each suit's `agentCoverColumn`: light, medium and heavy.
5. With `cover_map == nullptr`, every existing `applyExplosionForce` test passes unchanged.
6. In a `stepWorld` scenario, an agent hidden behind a structure wall from a bursting round takes no damage and no velocity change, while the same agent with the wall removed is damaged.
7. In a `stepWorld` scenario, a mine or burst behind a wall leaves a deployable on the far side undamaged.
8. `docs/issues/low-26-12-07-04-decide-explosion-splash-ignores-cover.md` is deleted and `grep -rn "26-12-07-04" src unbound` is empty.
9. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests come from the headers above. Use relations, never tuning literals. The documented contract numbers are the 9 points, 1/9 steps, 0.01 mm accuracy and the threshold relation.

**`segmentSolidLength`**
- Classes:
  - (a) no solid on the segment → 0;
  - (b) segment fully inside one solid → L;
  - (c) crossing a slab square-on → its thickness;
  - (d) chord through a sphere at offset d from the centre → 2·sqrt(R² − d²);
  - (e) each structure kind, including tilted, tapered, sloped, pitched, lipped and bowl variants, against the dense oracle (`pointInSolidColumn || structureContainsPoint`, step 0.1 mm), random segments near the solid, tolerance 0.2 mm;
  - (f) terrain: a flat floor (`world/flat_map.hpp`), with a vertical segment from +1 000 to −500 mm relative to the floor → 500; a sloped multi-cell layer against the oracle;
  - (g) regions: a void shaft through a slab → 0 down the shaft axis; a `k_z_span` solid region crossed vertically → its span; a `k_layer_offset` region against the oracle; a wall region and a polygon region crossed in plan against the oracle;
  - (h) a segment leaving the map's horizontal extent: matches the oracle (edge column rule);
  - (i) a map with many structures (enough that the grid covers it): the same as with the grid cleared (`structureGridCovers` false).
- Boundaries:
  - a == b → 0;
  - an endpoint on a face → length unaffected beyond 0.01 mm;
  - a 0.5 mm slab → 0.5 (no tunnelling);
  - a grazing chord through a box edge → the oracle;
  - `stop_at_mm` just below and just above the true length (L − 1 mm returns ≥ L − 1; L + 1 mm returns L within 0.01 mm);
  - swap symmetry.
- Preconditions: non-finite input is undefined; do not test it.

**`agentCoverColumn` / `deployableCoverColumn`**
- For each suit: bottom − feet = (0, 0, radius); top.z − bottom.z = height − 2·radius; half_width = radius (all from `suitCapsule`).
- Deployable: relations to `half_extents` and `center` as documented.

**`blastCoverage`**
- No solid → 1.
- A wall wider and taller than the column, between centre and column → 0.
- A wall hiding the bottom and middle rows only (centre level with the top points, wall top between the middle and top heights) → 3/9.
- A pillar narrower than the column hiding only the j = 1 points of every row → 6/9.
- Centre 2 mm inside a floor below an open column → 1.
- A wall crossed for less than `k_cover_min_solid_mm` on every line (a thin corner chip) → 1. The same wall thick enough that each line crosses at least `k_cover_min_solid_mm` → 0.
- Centre straight above the column (|w| ≤ 1 mm): the points spread along x (a wall parallel to the x axis that hides the ±x points shows it).
- Each result is a multiple of 1/9.

**`applyExplosionForce` with `cover_map`**
- nullptr → identical results to the call without it.
- c = 0 (agent behind a wall) → velocity, shield and armour unchanged, no DamageEvent, no BucklerBlockEvent, and for a `k_shock` payload no overcharge.
- 0 < c < 1 → the velocity change equals c times the open-field change (within 1 mm/s rounding); demanded damage = llround(f·c·centre hitpoints).
- Deployable behind a wall → no damage, no event. An exposed deployable → as without cover.
- Free projectiles and flags → the same velocity delta as without cover.

**Smoke** (through `stepWorld`): on a flat floor with a box wall, fire a grenade-launcher round (any explosive-payload weapon) so it bursts on the shooter's side of the wall, with a second agent standing on the far side. The far agent takes no damage. Repeat on the same map without the wall: the far agent is damaged. A self blast-jump on open ground (round bursting at the shooter's feet) pushes as it did before this plan.

**Do not test:** the value of `k_cover_min_solid_mm` (only its relations), the root-finding internals, exact per-call timing, and kernel hash values.

## Playtest steps

The orchestrator files these as P-WPN-95 to P-WPN-97 (next free: `P-WPN-94` is the last in `docs/PLAYTEST.md`).

- **P-WPN-95 (the issue's case):**
  - Setup: local session on `raindance_t1`, any suit, grenade launcher or disc launcher.
  - Action: stand on a flag-stand platform and drop a round over the edge so it bursts under the platform slab.
  - Correct: no damage, no push.
  - Wrong: damage as before.
  - Over-corrected: a round bursting on the platform beside you does nothing.
- **P-WPN-96 (convex hill):**
  - Setup: any map with a low crest.
  - Action: stand just behind the crest with your head above it while a round bursts on the far slope near the top.
  - Correct: reduced but non-zero damage.
  - Wrong: zero (centre-only test) or full.
  - Then crouch fully behind the crest (or step back down the slope) and repeat. Correct: nothing.
- **P-WPN-97 (nothing else changed):**
  - Disc-jump and grenade-jump on open ground with each suit (light, medium, heavy): the jump height matches before.
  - A round bursting against a wall you stand next to, on your side, still hurts and pushes.
  - On `ubd_rabbit_hole`, a burst on the upper slab while you stand below it does not reach you.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green.

1. **World query.** Add `//src/unbound/world:segment_solid` (`segment_solid.hpp` with the Doxygen above, `segment_solid.cpp` per "Algorithm") and its BUILD block. No other file changes. Disjoint from every plan that does not touch `src/unbound/world/BUILD.bazel`.
2. **Coverage.** Add `//src/unbound/physics:explosion_cover` (`explosion_cover.hpp` / `.cpp`) and its BUILD block, a library only, not yet in `:sim`.
3. **Header step (364 dependents).** In `physics/explosion.hpp`, add the include, the trailing `GameMap const* cover_map = nullptr` and the Doxygen changes, and delete the `\todo ISSUE 26-12-07-04` line. In `explosion.cpp`, add the parameter and leave it unused, so behaviour is unchanged. Add `:explosion_cover` to `:sim`'s deps.
4. **Behaviour.** In `explosion.cpp`, compute coverage per agent (f > 0) and per deployable with a nearest point, and apply f_eff as specified. In `world_step.cpp`, pass `&map` at both calls and add the `stepWorld` Doxygen line.
5. **Close-out.** Run `kernel_identity_test`; if `k_kernel_identity_hash` changed, update the constant and name the sim behaviour change in the commit message. Delete `docs/issues/low-26-12-07-04-decide-explosion-splash-ignores-cover.md`. Run the four gate commands.

## Out of scope / follow-ups

For the orchestrator to file as issues when the plan lands.

- Cover for free rounds, planted and flying flags, and rope cuts.
- Replace the sampled lines with `segmentSolidLength`: `meleeLineClear` (25 mm step), the flag line, `castLaserRay` (issue 26-09-28-20), and the rail slug's thin-structure tunnelling (issue 26-09-28-14).
- Thin layer slabs (< 10 mm) inside pair footprints, if P-WPN-97's rabbit_hole step fails.
- Agent falloff measured at the feet rather than at the capsule's nearest point.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probe blast-cover-1, `physics/constants.hpp`, 3×3 as an engineering choice), and every criterion was recomputed from it.
- [x] "Current state" is cited from code read at `1d400ac`.
- [x] The geometric premise (thinnest solid) carries the probe result, path and BASE, with a passed sanity line; derived data is listed.
- [x] P-WPN-95..97 are free; the issue ID exists; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge kind; no include cycle.
- [x] Blast radius filled in; the shared-header edit is step 3 alone; 11 files, 2 modules.
- [x] Simulation invariants: pure, deterministic double math inside `stepWorld` (as `explosion.cpp` already does), no state type change.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
