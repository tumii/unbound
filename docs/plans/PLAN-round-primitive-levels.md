# PLAN-round-primitive-levels: spheres, cylinders and cones drawn at a detail level picked by size on screen

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md (runway piece VF-04, follow-up "parts drawn per frame"); related docs/backlog/MAJOR3-render-mesh-lod.md
Concept sources: none (render detail only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every sphere, cylinder, frustum and cone the entity renderer draws per frame (tentacle and antenna pieces, joints, thruster stalks, projectiles, explosions) uses one fixed unit mesh of 24 segments today, whatever its size on screen. This plan keeps four unit meshes of each and picks one per draw from the primitive's radius in pixels: 48 segments close up (rounder than today), 12 or 8 where it covers a few pixels (fewer triangles than today). Developer, 2026-11-16: "Speed is always most important (on settings other than ultra), so any unnecessary draw/triangle can be cut, if a sphere looks more sphere-like (or tube), that is a gain"; and the mesh-LOD work "need[s] differently detailed spheres/tubes in the first place", so they are added here.

## Scope

- In:
  - A pure level rule in `render/detail_level.hpp`.
  - Four unit spheres, cylinders (with their side-only range) and cones in `EntityRenderer`, and the level pick in every `add*` call that draws one of them.
- Out:
  - The number of draws per agent (605 on a CORE light, `generated/probe/agent-draws-2/`): `MAJOR3-render-mesh-lod.md`.
  - Capsules of the capsule suit model, the ski dish, the hemisphere, the stripe mesh, boxes, wedges, skinned tubes (`k_tube_skin_sides`), rigid meshes: unchanged.
  - A dependence on the `mesh_quality` key (a finer bound at `ultra`): follow-up; `EntityRenderer` does not receive the key today.
  - Hysteresis between levels: none; the rule is stateless. If the playtest shows popping, that is a follow-up.

## Current state

Read at `2e15e04`:

- `src/unbound/render/entity_renderer.cpp`: the constructor appends one unit sphere `buildUvSphere(1, k_sphere_rings 16, k_sphere_segments 24)`, one unit cone `buildCone(1, 1, k_capsule_segments 24)`, one unit cylinder `buildCylinder(1, 1, 24)` and `m_cylinder_side_mesh` (the cylinder's first `6 * segments` indices) to the shared vertex and index buffers as `MeshRange`s. Draw calls using them: `addSphere`, `addTranslucentSphere`, `addGhostShell` (`m_sphere_mesh`); `addOrientedCone`, `addTranslucentOrientedCone` apex form (`m_cone_mesh`); `addTranslucentOrientedCone` two-radius form, `addOrientedFrustum`, `addOrientedCylinder`, `addTranslucentOrientedCylinder` (`m_cylinder_mesh`); `addOrientedFrustumSide`, `addTranslucentOrientedTube` (`m_cylinder_side_mesh`). Draws are not instanced (`instance_step_rate = 0`).
- `EntityRenderer::projectedSizePx(at_mm, size_mm)` (`entity_renderer.hpp`) answers with the frame's `DetailScale` (`render/detail_level.hpp`), set by `renderer3d_impl.cpp` after `begin()` as viewport height over the vertical field of view, or the orthographic scale; positive infinity while unset.
- `render/detail_level.hpp` (`//src/unbound/render:detail_level`): `DetailScale`, `projectedSizePx`, `DetailLevel`, `tubeDetailLevel`, `tubeDetailStride`; used by `entity_effects.cpp` for tube strides.
- `render/primitives.hpp`: `buildUvSphere(radius, rings, segments)`, `buildCone(base_radius, height, segments)`, `buildCylinder(radius, half_length, segments)`.
- STATUS.md: the mesh-suit paragraph (round parts sized by `segmentsAround`). No issue file is closed.

## Design

One module (`render`), two targets. No new dependency edge: `entity_renderer` already includes `detail_level.hpp`. Render thread only. No config key, wire or map change.

Rule: a circle of `n` segments and radius `r_px` pixels leaves a gap of `r_px (1 - cos(pi / n))` pixels between chord and arc. A draw takes the coarsest level whose gap is at most `k_round_chord_px`, and the finest level when none is.

| Level | Segments | Sphere rings | Used for `radius_px` below |
|---|---|---|---|
| 0 | 8 | 4 | 3.28 |
| 1 | 12 | 6 | 7.34 |
| 2 | 24 | 12 | 29.22 |
| 3 | 48 | 24 | any larger, infinity, NaN |

Numbers (in `detail_level.hpp`, engineering):
- `k_round_level_segments = {8, 12, 24, 48}`: today's 24 kept as one level so mid-size draws do not change; 48 equals the suit builders' count for mid radii (`segmentsAround` at `k_high`).
- `k_round_chord_px = 0.25`: a quarter pixel of silhouette error. The bounds in the table are `0.25 / (1 - cos(pi / n))`.
- Sphere rings are half the segments, so a band turns as much as a segment (today 16 rings with 24 segments).

Example, not a contract: at 720p with a 60 degree vertical view a 25 mm stalk piece is level 3 nearer than 0.59 m, level 2 to 2.3 m, level 1 to 5.2 m, level 0 beyond. Sphere triangles per level: 48, 120, 528, 2,208 (today 720).

The radius a draw is rated by, taken at the draw's centre: a sphere's radius; a cylinder's radius; a frustum's or two-radius cone's larger end radius; an apex cone's base radius.

`EntityRenderer` holds `std::array<MeshRange, k_round_level_count>` for sphere, cone, cylinder and cylinder side in place of the four single ranges; each side range is its level's cylinder with `num_indices = 6 * segments` (as today's). The unit sizes and the matrices do not change.

### Public API sketch

`src/unbound/render/detail_level.hpp`, new:

```cpp
/// \brief How many levels of round unit meshes there are.
inline constexpr std::size_t k_round_level_count = 4;

/// \brief Segments around a round unit mesh per level, coarsest first; strictly rising
///   (engineering).
inline constexpr std::array<int, k_round_level_count> k_round_level_segments{8, 12, 24, 48};

/// \brief The largest gap (pixels) between a round primitive's chord and its arc that picks a
///   level (engineering).
inline constexpr double k_round_chord_px = 0.25;

/// \brief Bands pole to pole of the unit sphere at `level`: half its segments.
/// \pre `level < k_round_level_count`.
[[nodiscard]] constexpr int roundLevelRings(std::size_t level);

/// \brief The level a round primitive whose radius covers `radius_px` pixels is drawn at: the
///   lowest `i` with `radius_px (1 - cos(pi / k_round_level_segments[i])) <= k_round_chord_px`,
///   else the highest level.
/// \detail So the result never falls when `radius_px` grows; `radius_px <= 0` gives level 0;
///   positive infinity and NaN give the highest level (an unset `DetailScale` draws finest).
///   Pure.
[[nodiscard]] std::size_t roundDetailLevel(double radius_px);
```

`src/unbound/render/entity_renderer.hpp`, new and changed:

```cpp
/// \brief `roundDetailLevel(projectedSizePx(at_mm, radius_mm))`: the level a sphere, cylinder,
///   frustum or cone of that radius at that point is drawn at this frame; the highest level
///   while no detail scale is set.
[[nodiscard]] std::size_t roundLevel(Vec3 const& at_mm, double radius_mm) const;
```

Each of the ten draw calls named in "Current state" gains one Doxygen sentence: "Drawn with the unit mesh of `roundLevel(c, r)`, `c` the draw's centre (a sphere's centre, the midpoint of a cylinder, frustum or cone axis) and `r`" the radius named above for its kind. Their early returns and matrices are unchanged.

### Blast radius

| Target | Dependents |
|---|---|
| `//src/unbound/render:detail_level` | 31 |
| `//src/unbound/render:entity_renderer` | 28 |

Both headers only gain declarations. Expected size: 3 files (`detail_level.hpp`, `entity_renderer.hpp/.cpp`), one module, about 40 coder turns.

### Derived data

None: no table, map, hash or version reads these meshes. Golden or pixel tests: none exist for entity draws (the renderer needs a GPU device). STATUS.md's mesh-suit paragraph gains one sentence (orchestrator).

## Acceptance criteria

1. `roundDetailLevel` returns 0, 1, 2, 3 on the four bands of the table, is monotone, and maps `<= 0` to 0 and infinity and NaN to 3.
2. The constructor builds one sphere (`buildUvSphere(1, roundLevelRings(i), k_round_level_segments[i])`), one cone and one cylinder per level, and each side range has `6 * k_round_level_segments[i]` indices.
3. Each of the ten draw calls picks its range by `roundLevel` with the centre and radius the Design names; no other draw call changes; `k_sphere_rings`, `k_sphere_segments` and the cone and cylinder uses of `k_capsule_segments` are gone from the unit-mesh construction (the capsule and dish keep theirs).
4. With no detail scale set every such draw uses level 3.
5. The commit message states the triangle counts of the four sphere levels.

Not established by the planner: the frame-time effect (the developer's A/B below), whether level switches are visible as popping, the exact cap layout of `buildCylinder` (its triangle count per level is not quoted for that reason).

## Test contract

`roundLevelRings`: each level gives half its segments; out-of-range level undefined, not tested.

`roundDetailLevel`:
- Classes: non-positive; inside each band; just under and just over each band edge, computed in the test from the documented formula (`k_round_chord_px / (1 - cos(pi / n))`, one part in 10^6 inside and outside), never from the table's rounded numbers; very large finite; infinity; NaN.
- Assert the level, monotonicity over a sweep, and that every returned level below the highest satisfies the gap bound for its input.

`EntityRenderer::roundLevel`: needs a GPU device; not unit-tested. Smoke through pure code: for a 25 mm radius and distances from 0.2 m to 200 m under a perspective `DetailScale`, `roundDetailLevel(projectedSizePx(...))` never rises with distance, reaches the highest level at the near end and level 0 at the far end; under an unset scale it is the highest level.

Do not test: the segment counts or the bound as literals, triangle counts, the example distances.

## Playtest steps

**P-REN-88** (`./play`, 720p, default graphics, then the integrated GPU):
- Look: stand next to a CORE and a DEEP suit and bring the camera within half a metre of a thruster stalk, a carrier tube and a joint ball. Correct: round silhouettes, no visible corners. Then back away to 30 m. Correct: no visible change of shape; wrong: stalks turn visibly square or flicker between shapes while walking.
- Speed: on the integrated GPU, the same scene (stress host or a 16-bot match, chase view) on the merge commit and on its first parent; read the profile panel's `render.agents` and `render.gpu` means. Report both pairs; no pass bound is set, the developer decides.

## Sequencing

1. `detail_level.hpp`: constants, `roundLevelRings`, `roundDetailLevel`. Builds alone.
2. `entity_renderer.hpp/.cpp`: the per-level ranges, `roundLevel`, the ten draw calls, Doxygen.

Parallel: disjoint from `PLAN-thruster-roots-ridge` (that plan edits `entity_effects`, not `entity_renderer`), terrain and lean plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No probe: the rule is a closed formula; the table's bounds were recomputed from it (3.28, 7.34, 29.22). The speed effect is left to the developer's A/B by decision.
- [x] Playtest ID free (after `PLAN-thruster-roots-ridge`'s P-REN-87); no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
