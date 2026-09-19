# PLAN-chaingun-tracer: chaingun rounds draw a tapered cone trail instead of a bead chain

Status: ready
High pair: no
Sequence: 3 of 12 from `polishing-and-overcharge.md` (after PLAN-rail-idle-and-crosshair).
Backlog source: docs/backlog/polishing-and-overcharge.md ("chaingun bullet trace visibility is too low and still looks like a beadchain => maybe use an actual trail for rendering (e.g., cylinder, or narrow cone)")
Concept sources: csvs/unbound - weapons - public summary.csv chaingun rows (no trail wording; presentation only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A chaingun stream must read as lines of fire. Today each round's streak is a row of translucent spheres (`buildTracerStreak` samples), which at 833 m/s and 10 ms ticks shows as beads with gaps and at 0.1 head alpha is nearly invisible. Each round instead draws one narrow translucent cone per path segment: wide and bright at the round, a point at the tail.

## Scope

- In: a pure segment builder `buildTracerCones` in `ui/projectile_tracer`; the 3D backend draws `k_chaingun_round` (live and frozen trails) through it with `addTranslucentOrientedCylinder`-style cone submission; brighter head alpha for the kind; the protector turret's rounds and shotgun pellets (same kind) inherit it.
- Out: other kinds (disc, grenade, mortar, shuriken, bolt keep the sphere streak), the 2D backend (its `drawTrailTube` already draws swept capsules, not beads), ISSUES "Projectile/trail rendering rework" as a whole (this plan is its chaingun slice; leave that entry open, note the slice), a new shader.

## Current state

- `render/renderer3d_impl.cpp` `drawProjectiles` (L~1200-1300): per live round builds a head-first `TracerPathPoint` path from `m_projectile_trails[id]`, calls `ui::buildTracerStreak(path, params, trailWindowNsForProjectile(kind), sim_now_ns)` and submits one `addTranslucentSphere` per sample; the same for trails whose round is gone.
- `ui/projectile_tracer.hpp`: `TracerSample{center, radius_mm, alpha}`, `TracerPathPoint{position, timestamp_ns}`, `TracerParams{base_radius_mm, fill_step, max_fill, head_alpha, tail_radius_scale}`.
- `render/entity_visual_tuning.hpp`: `k_tracer_head_alpha = 0.1f`, `tracerHeadAlphaForProjectile(kind)`, `tracerTailRadiusScaleForProjectile(kind)`. `render/visuals.hpp`: `trailWindowNsForProjectile(k_chaingun_round) = 100 ms`, `projectileHeadRenderRadiusMm`.
- `render/entity_renderer.hpp` L193 `addTranslucentOrientedCylinder(center, axis, radius_mm, half_length_mm, color)`. There is no cone primitive.
- ISSUES: "Chaingun tracer look", "Investigate shotgun tracer visibility in the 2D view" (2D, stays open), "Shuriken leftovers" (g) "stack of coins ribbing" (same bead artefact on other kinds, stays open).

## Design

Modules: `ui:projectile_tracer` (pure), `render:common` tuning, `render:backend_3d` (`entity_renderer`, `renderer3d_impl.cpp`). No new edge (`backend_3d -> ui` exists, MAP "Known leftovers").

- `buildTracerCones(path_head_first, params, window_ns, now_ns)` returns one `TracerCone` per consecutive path pair inside the window: `start`/`end` positions (head side first), `start_radius_mm`/`end_radius_mm` and `start_alpha`/`end_alpha` from the same age ramp `buildTracerStreak` uses (`t = age / window`, radius `base * lerp(1, tail_radius_scale, t)`, alpha `head_alpha * (1 - t)`); a segment straddling the window edge is clipped at the edge (linear in time). Zero-length segments are dropped.
- Cone draw: `EntityRenderer::addTranslucentOrientedCone(start, end, start_radius_mm, end_radius_mm, start_color, end_color)`. Implement as a truncated cone mesh variant of the existing translucent cylinder path: reuse the unit cylinder mesh and pass the two radii and two alphas through the existing per-instance data if it has room, else add a second unit mesh "frustum" with a per-instance `radius_ratio`; per-vertex alpha is NOT required — use one alpha per cone = mean of the two ends (segments are short; 10 per window). Decide by reading `entity_renderer.cpp`'s instance layout; do not add a shader unless the instance struct cannot carry a second radius (if a shader change is unavoidable, regenerate `.spv` with `tools/shaders/recompile.sh` and check both in).
- Tuning (`entity_visual_tuning.hpp`): `tracerHeadAlphaForProjectile(k_chaingun_round) = 0.55f`, `tracerTailRadiusScaleForProjectile(k_chaingun_round) = 0.0` (a point). `usesConeTracer(kind)` = true only for `k_chaingun_round`. Engineering values; the look is a playtest.
- `drawProjectiles`: both loops branch on `usesConeTracer(kind)`.

### Public API sketch

```cpp
// ui/projectile_tracer.hpp
/// \brief One drawable truncated-cone piece of a tracer, head side first.
struct TracerCone {
    render3d::Vec3 start;
    render3d::Vec3 end;
    double start_radius_mm = 0.0;
    double end_radius_mm = 0.0;
    float start_alpha = 0.0f;
    float end_alpha = 0.0f;
};

/// \brief The tracer of a head-first path (`path[0]` = the round now, timestamps non-increasing)
///   as contiguous cones: one per consecutive pair whose NEWER point is younger than `window_ns`
///   at `now_ns`. Radius at age `a`: `base_radius_mm * (1 + (tail_radius_scale - 1) * a /
///   window_ns)`; alpha at age `a`: `head_alpha * (1 - a / window_ns)`; both clamped at the window
///   edge, where a straddling segment is cut (position linear in time). Consecutive cones share
///   their joint exactly (`cones[i].end == cones[i+1].start`, same radius and alpha). Pairs with
///   equal positions are skipped. Empty for a path of fewer than 2 points or `window_ns <= 0`.
/// \pre `path_head_first` timestamps are non-increasing; `params.base_radius_mm >= 0`.
[[nodiscard]] std::vector<TracerCone> buildTracerCones(
    std::span<TracerPathPoint const> path_head_first, TracerParams const& params,
    std::int64_t window_ns, std::int64_t now_ns);
```

## Acceptance criteria

- `k_chaingun_round` trails (player, shotgun pellet, protector) submit cones, no streak spheres; every other kind is unchanged.
- Cones are contiguous with no gap and no overlap along a straight path; the tail end radius is 0 at the window edge.
- A round that died on its spawn tick (two-point trail) still draws one cone.
- `bazel test //...` green; shaders unchanged or regenerated and checked in.

## Test contract

- `buildTracerCones`: empty path; single point; two points inside the window; path longer than the window (last cone clipped: `end_alpha == 0`, `end_radius == base * tail_scale`); all points older than the window -> empty; duplicate positions skipped while continuity holds; joint continuity over a 10-point path; `window_ns <= 0` -> empty. Assert relations to `params`, not literals.
- Smoke: scene viewer script `weapons_c_chaingun_m` side camera at 15 m while firing — art critic compares against `/tmp/unbound_sv/` history: continuous lines, no beads.
- Do not test: `0.55f`, instance layout, mesh vertex counts.

## Playtest steps

1. `./play`, chaingun M, fire a long burst across a dark hillside and against the sky, third person and first person: bright tapered lines from the muzzle. Wrong: dots/beads, or invisible against sky. Over-corrected: a solid laser wall hiding the target, or the ego's own stream filling the first-person view.
2. Shotgun: six short needles. Protector turret volleys: same look.

## Sequencing

1. `TracerCone` + `buildTracerCones` + tests.
2. `addTranslucentOrientedCone` in `entity_renderer`.
3. Tuning + `usesConeTracer`; switch both loops in `drawProjectiles`.
4. Re-shoot the chaingun scenes.

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief`/`\pre`.
- [x] Numbers sourced (engineering, stated; look is a playtest).
- [x] No new dependency edge.
- [x] Simulation untouched.
- [x] Criteria and tests cover the "In" lines.
- [x] Open questions empty.
- Not checked: `entity_renderer.cpp`'s per-instance layout (whether a second radius fits without a shader change) — the plan states the rule for both cases.
