# PLAN-grapple-aim-flight: the grapple aim help draws the hook's flight instead of its reach shell

Status: ready (run after PLAN-laser-hit-dot; both edit `render/renderer_api.hpp`, `entity_effects` and the 3D renderer's overlay phase)
Pair: normal (a recorded path in the pure aim preview, a changed overlay struct and its draw call; no sim, wire or threading change)
Backlog source: docs/backlog/open-decisions-review.md, item 26-10-25-11 ("Decide: should the grapple hook's ballistic arc be visible?"). Developer verdicts (planning session):
- "Like 2 and drop the sphere": option 2 was "Aim help draws the flight: the aim help draws the predicted arc, like the laser's ballistic aim".
- Asked which sphere: "The reach shell". The hit orb stays at the end of the drawn path.
Recorded in docs/plans/PLAN-runway.md, plan C.
Concept sources: no `guidance/` row covers the grapple aim help; `guidance/unbound - weapons - public summary.csv` names the arm's grapple. No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

While a grapple cast is charging, the aim help shows the path the hook will fly: a thin line in the rope's colour from the launch point along its falling arc to where it lands. The orb stays where the hook will hold. The translucent reach sphere around the player, which tinted the whole view, goes. The player reads the arc instead of guessing at a 1.2 m drop over 40 m.

## Scope

- In:
  - `GrappleAimPreview::path` and `k_grapple_aim_path_sample_ticks` (preview).
  - `GrappleAimOverlay`: the reach-shell fields go, `path_mm` and `path_color` arrive (render API).
  - The builder `buildGrappleAimPart` (app).
  - `render::addGrappleAim` draws the path, not the shell, with a new signature.
  - Its call in the 3D renderer.
  - Removing `k_grapple_aim_shell_alpha`.
  - Closing issue 26-10-25-11.
- Out:
  - The hook's real flight and speed (unchanged; the arc stays as flat as it is).
  - The 2D renderer (it draws no grapple aim).
  - Rope wrapping and the ego's own motion during the flight (the preview already ignores both).
  - The orb's size and colours.

## Current state

- `src/unbound/preview/grapple_aim.hpp`/`.cpp` (`//src/unbound/preview:preview`, 25 dependents):
  - `struct GrappleAimPreview { Vec3<Length> origin; Length range; GrappleHit hit; };`.
  - `previewGrappleAim(world, map, ego, held_aim_target)` launches like the sim (`grappleLaunchBasis`, `hookLaunchVelocity`), then repeats `stepHookFlight` at most `k_grapple lifetime / k_physics_tick` times. A hit ends it with `k_attached`/`k_ground`; a straight distance above `Grapple::range`, or running out of steps, ends it as `k_miss` with the anchor at that position.
  - `grappleAimOrbRadiusMm(distance)`.
- `src/unbound/render/renderer_api.hpp` (`//src/unbound/render:api`, 157 dependents): `struct GrappleAimOverlay { struct Orb {center_mm, radius_mm, color, opaque}; Vec3d origin_mm; double range_mm; RenderColor shell_color; std::optional<Orb> orb; };`. `FrameScene`-side `std::optional<GrappleAimOverlay> grapple_aim`.
- `src/unbound/render/entity_effects.hpp`/`.cpp` `addGrappleAim(entity, aim)`: `addGhostShell(origin, range, shell_color)`, then the orb (`addSphere` if opaque, else `addTranslucentSphere`). It carries `\todo ISSUE 26-09-28-04 Aim aids art …`, which stays.
- `addMarkerBeam(entity, beam, camera_pos_mm, viewport_px_per_radian)` draws a straight emissive line at least `k_marker_beam_target_px` (2 px) wide. A beam without `wrist_agent` skips its first part near the camera (`markerBeamStartOffsetMm`).
- `src/unbound/render/entity_visual_tuning.hpp`: `k_grapple_aim_shell_alpha = 0.08f` (used only by the builder), `k_grapple_aim_ground_color`.
- `src/unbound/app/preview_overlays.hpp`/`.cpp` `buildGrappleAimPart`: sets `origin_mm`, `range_mm`, `shell_color` (`k_grapple_line_color` RGB at `k_grapple_aim_shell_alpha`) and the orb by outcome (attached: opaque, `k_grapple_line_color`; ground: translucent, `k_grapple_aim_ground_color`; miss: none). The `grapple_aim` paragraph of `buildPreviewOverlays`' Doxygen states this.
- `src/unbound/render/renderer3d_impl.cpp`: `if (s.grapple_aim.has_value()) render::addGrappleAim(*m_entity, *s.grapple_aim);` in the overlays phase, where `cam.position` and `grapple_line_viewport_px_per_radian` are in scope.
- `src/unbound/physics/grapple.hpp` `stepHookFlight` carries `/// \todo ISSUE 26-10-25-11 …`.

## Design

- Modules: `preview`, `render`, `app`, plus one comment line in `physics/grapple.hpp` (the issue link). No new target or edge.
- The path is the preview's own flight, sampled every `k_grapple_aim_path_sample_ticks` steps to keep the draw cheap. A cast flies up to its lifetime of ticks at 100 Hz; drawing every tick would mean dozens of beam chains per frame.
- The path draws as consecutive `addMarkerBeam` segments (screen-constant 2 px, emissive, no translucency) in the rope colour at alpha 1. The first segment starts at the cast origin near the camera, and `addMarkerBeam`'s own near-camera skip keeps it out of the eye.
- Numbers: `k_grapple_aim_path_sample_ticks = 5` (20 points per second of flight; engineering choice: the arc's curvature is small, and 5 ticks of flight are under a metre at hook speed, well below a visible kink).

### Public API sketch

`src/unbound/preview/grapple_aim.hpp`:

```cpp
/// \brief Every how many flight steps the aim preview records a path point (engineering choice).
inline constexpr std::int64_t k_grapple_aim_path_sample_ticks = 5;

struct GrappleAimPreview {
    Vec3<Length> origin;
    Length range;
    GrappleHit hit;
    /// The hook's flight as drawn: `origin`, then its centre after every
    /// k_grapple_aim_path_sample_ticks-th step, then the flight's end (the hit's anchor on
    /// k_attached/k_ground, the last position on k_miss) unless it equals the last point.
    /// Always at least two points.
    std::vector<Vec3<Length>> path;
};
```

`previewGrappleAim`'s Doxygen gains the `path` sentence. The preview steps are unchanged.

`src/unbound/render/renderer_api.hpp`:

```cpp
/// \brief The grapple aim help: the hook's predicted flight and, when it holds or lands, the orb.
struct GrappleAimOverlay {
    struct Orb { … unchanged … };
    std::vector<Vec3d> path_mm;  ///< the flight, launch first, mm world; at least two points
    RenderColor path_color;      ///< k_grapple_line_color, alpha 1
    std::optional<Orb> orb;
};
```

(`origin_mm`, `range_mm` and `shell_color` are removed.)

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief Draws the grapple aim help: the path as `addMarkerBeam` of each consecutive pair
///   (`MarkerBeam{path_mm[i], path_mm[i + 1], path_color}`, no wrist agent) with `camera_pos_mm`
///   and `viewport_px_per_radian`, then the orb when set: `addSphere(center_mm, radius_mm, color)`
///   when `orb.opaque`, else `addTranslucentSphere` with the same arguments. No reach shell. A
///   path with fewer than two points draws no line.
/// \pre `viewport_px_per_radian > 0`.
void addGrappleAim(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::GrappleAimOverlay const& aim,
                   unbound::render3d::Vec3 const& camera_pos_mm, double viewport_px_per_radian);
```

`src/unbound/app/preview_overlays.hpp`, the `grapple_aim` paragraph becomes: "… `path_mm` = the preview's `path` (mm doubles), `path_color` = `k_grapple_line_color`'s RGB at alpha 1. Its orb, by the cast's outcome: … radius grappleAimOrbRadiusMm(|anchor - preview origin| in mm) …" (orb rules unchanged).

`src/unbound/render/entity_visual_tuning.hpp`: delete `k_grapple_aim_shell_alpha`.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/physics/grapple.hpp` (link line only) | `//src/unbound/physics:types` | 189 |
| `src/unbound/render/renderer_api.hpp` | `//src/unbound/render:api` | 157 |
| `src/unbound/render/entity_visual_tuning.hpp` | `//src/unbound/render:entity_visual_tuning` | 53 |
| `src/unbound/preview/grapple_aim.hpp` | `//src/unbound/preview:preview` | 25 |
| `src/unbound/render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 18 |
| `src/unbound/app/preview_overlays.hpp` (Doxygen) | `//src/unbound/app:preview_overlays` | app |

Size: about 10 production files; three modules with logic (`preview`, `render`, `app`) plus one link line in `physics`. About 50 coder turns.

### Derived data

None. No kernel hash (the preview is not the sim), wire, map or layout change.

## Acceptance criteria

1. While a grapple charges, a 2 px line in the rope colour runs from the cast origin along the hook's predicted arc to its end, with the orb at the end on an attach (opaque) or ground hit (translucent grey), and no orb on a miss. This holds for every suit, at 1280x720 and 1920x1080.
2. No reach shell is drawn.
3. `previewGrappleAim`'s `path` starts at `origin`, has at least two points, samples every 5th step, and ends at the hit's anchor (hit) or the last position (miss). The `hit` outcome and anchor are unchanged from today.
4. `k_grapple_aim_shell_alpha` no longer exists. `rg -n 'ISSUE 26-10-25-11' src` is empty and the issue file is deleted.
5. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

- `previewGrappleAim` (fixture world and map):
  - Not charging: nullopt (unchanged).
  - A cast that attaches to a structure at about 20 m: `path.front() == origin`, `path.back() == hit.anchor`, size = floor(steps / 5) + 2 or + 1 when the last sample is the anchor, the points in flight order, z non-increasing after the apex.
  - A cast into open sky: k_miss, `path.back()` = the last position, `|path.back() - origin|` about `range`.
  - A cast whose first step already hits: two points (origin, anchor).
- `buildPreviewOverlays`' `grapple_aim`: `path_mm` equals the preview's path in mm, `path_color` is the rope colour at alpha 1, and the orb rules are unchanged per outcome.
- `addGrappleAim`: if `render`'s tests have an `EntityRenderer` recorder, pin "path.size() - 1 beams, then the orb as before, no ghost shell". Otherwise the art critic covers it.

Do not test: colours beyond the named constants, the sample period as a magic number beyond the documented relation.

## Playtest steps

- `./play` local on `testbed`, grapple on the arm. Hold the throw key aiming at a structure 10, 30 and 40 m away: a thin rope-coloured line arcs from your hand to the orb on the structure. Aim at the ground: grey orb. Aim at the sky: the line ends at the grapple's reach with no orb. The big translucent sphere around you is gone.
- Check at 1280x720 and 1920x1080 in first and third person.
- Wrong: a straight line to the orb with no droop at 40 m, the line starting inside the camera, the reach sphere still drawn.
- Art critic: the grapple scenes under `tools/scene_viewer/scenes/` (`grapple-rope` shots named in the issue).

## Sequencing

1. `grapple_aim.hpp`/`.cpp`: the constant, `path`, recorded in the existing loop. Builds alone. Commit.
2. `renderer_api.hpp` (`GrappleAimOverlay`), `entity_visual_tuning.hpp` (remove the alpha), `entity_effects.hpp`/`.cpp` (`addGrappleAim`), `renderer3d_impl.cpp` (the call), `preview_overlays.hpp`/`.cpp` (the builder and Doxygen). These only build together. Remove the `\todo ISSUE 26-10-25-11` line in `physics/grapple.hpp` and delete the issue file. Commit.

After `PLAN-laser-hit-dot` (shared render files).

## Out of scope / follow-ups

None new. Issue 26-09-28-04 (aim aids art) stays open for its other items.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every changed declaration has its doc; `addGrappleAim` has `\pre`.
- [x] The one new number has its reason (engineering).
- [x] Every "Current state" claim cited from code (`grapple_aim.hpp`, `GrappleAimOverlay`, `addGrappleAim`, `buildGrappleAimPart`, the renderer call, `grapple.hpp` link).
- [x] Derived data listed (none).
- [x] No new dependency edge.
- [x] Blast radius filled in; three logic modules, explained; about 10 files.
- [x] Simulation invariants untouched (preview only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
