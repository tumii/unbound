# PLAN-laser-hit-dot: the wrist laser draws a dot where it hits

Status: ready (run after PLAN-beam-screen-edge; both edit the 3D renderer's beam loop)
Pair: normal (one flag carried from the laser cast through the overlay builders to the 3D renderer, plus one new draw call; no sim, wire or threading change)
Backlog source: docs/backlog/open-decisions-review.md, item 26-10-30-04 ("Decide: a visible dot at the wrist laser's end?"). Developer verdict (planning session): "Draw a small dot where it hits", meaning a dot on the surface the laser hits (not at 750 m in the sky), sized to stay visible at range. Recorded in docs/plans/PLAN-runway.md, plan C.
Concept sources: `guidance/unbound - gunplay.csv` rows ",targeting-laser,""also always available, lot of uses, see below""" and ",aim assist?!?,""marking a point on map …""" (the laser marks points; a dot shows which). No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Where a wrist laser meets terrain, a structure or a player, a small glowing dot in the beam's colour marks the spot, the same on-screen size at any distance. A laser that runs out at its range in open sky draws no dot. That makes the laser's mark readable at range and matches what the scene header and P-WPN-13 already promise.

## Scope

- In:
  - `MarkerLaserHit::hit` (preview).
  - `OverlayBeamGeometry::hit` and `MarkerBeam::hit` (app, render), set by every wrist-laser beam builder.
  - `render::addLaserHitDot` and its constant.
  - The call in the 3D renderer's beam loop.
  - Closing issue 26-10-30-04.
- Out:
  - Marker-turret beams (no dot).
  - The 2D renderer.
  - Beam width and glow.
  - A dot for tracers.
  - Any change to the laser's cast or range.

## Current state

- `src/unbound/preview/marker_laser.hpp` (`//src/unbound/preview`):
  - `struct MarkerLaserHit { Vec3<Length> end; std::optional<std::uint64_t> agent_id; };`.
  - `castMarkerLaser(world, map, shooter_id, eye, aim_dir, range_mm)` returns an agent entry point (`agent_id` set), the first solid sample (terrain, regions, structures; `agent_id` empty), or with neither `end = eye + aim_dir * range_mm` and `agent_id` empty.
- Wrist-laser beam builders (`MarkerBeam` with `wrist_agent` set):
  - `src/unbound/app/preview_overlays.cpp` `buildLaserPart` (~line 85, the ego's beam);
  - `buildLiveBeam` (~line 122, the ego's live beam);
  - the agent loop (~line 196, other agents);
  - `src/unbound/app/world_overlays.cpp` (~line 88 casts, ~line 192 converts `OverlayBeamGeometry` to `MarkerBeam` for `agent_beams`).
  - The turret beams (`preview_overlays.cpp` ~212, `world_overlays.cpp` `turret_beams`) have no `wrist_agent`.
- `src/unbound/app/world_overlays.hpp` `struct OverlayBeamGeometry { Vec3d start_mm; Vec3d end_mm; std::uint64_t owner_id; std::uint8_t team_id; };`.
- `src/unbound/render/renderer_api.hpp` `struct MarkerBeam { Vec3d start_mm; Vec3d end_mm; RenderColor color; std::optional<std::uint64_t> wrist_agent; };`.
- `src/unbound/render/entity_effects.hpp` `addMarkerBeam(entity, beam, camera_pos_mm, viewport_px_per_radian)`:
  - opaque emissive cylinders in `fullValueColor(beam.color)`;
  - glow `k_glow_peak_marker_beam` (`render/glow_tuning.hpp`);
  - at least `k_marker_beam_target_px` (2 px, `render/entity_visual_tuning.hpp`) wide;
  - segment radius `max(k_grapple_line_min_radius_mm, d * half_angle)`.
- `renderer3d_impl.cpp` draws every `s.marker_beams` entry in the overlays phase.
- The scene `tools/scene_viewer/scenes/weapons_k_chaingun_l_far_mark.sh` carries `# ISSUE 26-10-30-04 …` on line 2 and says "dot" in its header.

## Design

- Modules: `preview` (one field, set in `castMarkerLaser`), `app` (`world_overlays`, `preview_overlays`), `render` (`renderer_api.hpp`, `entity_effects`, `entity_visual_tuning.hpp`, `renderer3d_impl.cpp`). No new target or edge.
- The flag rides with the existing structs; aggregate initialisers that omit it keep `false`. Keep it the last member of each struct so existing positional initialisers still compile.
- Numbers: `k_laser_dot_target_px = 6.0`. Engineering choice: three times the beam's 2 px, so the dot reads as a dot, not as the beam's end. It lives in `render/entity_visual_tuning.hpp` beside `k_marker_beam_target_px`.

### Public API sketch

`src/unbound/preview/marker_laser.hpp`:

```cpp
struct MarkerLaserHit {
    Vec3<Length> end;
    std::optional<std::uint64_t> agent_id;
    bool hit = false;  ///< the ray ended on an agent or a solid within range; false when it ran
                       ///< out at range_mm
};
```

`castMarkerLaser`'s Doxygen: "`hit` is true for (a) and (b), false with neither."

`src/unbound/app/world_overlays.hpp`: `OverlayBeamGeometry` gains `bool hit = false; ///< the laser's MarkerLaserHit::hit (agent beams; false for turret beams)`.

`src/unbound/render/renderer_api.hpp`:

```cpp
struct MarkerBeam {
    Vec3d start_mm;
    Vec3d end_mm;
    RenderColor color;
    std::optional<std::uint64_t> wrist_agent;
    bool hit = false;  ///< a wrist laser that ends on what it hit; the 3D renderer draws the hit
                       ///< dot at end_mm (render::addLaserHitDot). False for turret beams.
};
```

`src/unbound/render/entity_visual_tuning.hpp`:

```cpp
/// \brief The wrist laser's hit dot: its on-screen diameter in pixels at any distance.
constexpr double k_laser_dot_target_px = 6.0;
```

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief Draws the wrist laser's hit dot: an opaque, emissive sphere in
///   `fullValueColor(beam.color)` at `beam.end_mm` with glow `k_glow_peak_marker_beam`, its radius
///   `max(k_grapple_line_min_radius_mm, d * k_laser_dot_target_px / 2 / viewport_px_per_radian)`
///   with d = max(|end_mm - camera_pos_mm|, k_grapple_line_min_camera_distance_mm), so it is
///   `k_laser_dot_target_px` wide on screen at any distance; nothing unless `beam.wrist_agent` is
///   set and `beam.hit`. With the renderer's glow percent at 0 the glow is ignored, as for the
///   beam.
/// \pre `viewport_px_per_radian > 0`.
void addLaserHitDot(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::MarkerBeam const& beam, unbound::render3d::Vec3 const& camera_pos_mm,
                    double viewport_px_per_radian);
```

Builders: each wrist-laser `MarkerBeam`/`OverlayBeamGeometry` construction copies `hit.hit`. `world_overlays.cpp` passes `beam.hit` into the `agent_beams` `MarkerBeam`. Turret beams leave it false.

`renderer3d_impl.cpp`: in the beam loop, after `addMarkerBeam`, call `render::addLaserHitDot` with the same (anchored) beam, `cam.position` and `grapple_line_viewport_px_per_radian`.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/render/renderer_api.hpp` | `//src/unbound/render:api` | 157 |
| `src/unbound/render/entity_visual_tuning.hpp` | `//src/unbound/render:entity_visual_tuning` | 53 |
| `src/unbound/preview/marker_laser.hpp` | `//src/unbound/preview:preview` | 25 |
| `src/unbound/render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 18 |
| `src/unbound/app/world_overlays.hpp` | `//src/unbound/app:world_overlays` | 13 |

`renderer_api.hpp` is the widest. Its edit is one trailing field in step 1 alone.

Size: about 10 production files over three modules (`preview`, `app`, `render`). This sits at the limit: one flag threaded from cast to draw cannot avoid the three layers it crosses. About 50 coder turns.

### Derived data

None. No kernel hash, wire, map or layout change.

## Acceptance criteria

1. Every wrist laser (own and other players') that ends on terrain, a structure or a player shows a dot of its beam colour at the hit, about 6 px across at 1280x720 and 1920x1080, at 5 m, 80 m and 700 m.
2. A laser that runs out at its range shows no dot. Turret beams show no dot.
3. `castMarkerLaser` sets `hit` exactly for agent and solid hits.
4. `rg -n 'ISSUE 26-10-30-04'` is empty and the issue file is deleted.
5. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

- `castMarkerLaser`: an agent hit -> `hit` true with `agent_id`; a terrain or structure hit -> `hit` true, no `agent_id`; open sky within range -> `hit` false, end at range.
- The overlay builders (`buildPreviewOverlays` / `buildWorldOverlayParts`, whichever their tests reach through public headers): a wrist beam's `hit` equals the cast's. A turret beam's `hit` is false.
- `addLaserHitDot`: not unit-testable without a GPU entity renderer. If `EntityRenderer` has a recording or test double in `render`'s tests, pin "one sphere iff `wrist_agent && hit`", with the radius formula at two distances. Otherwise cover it with the art critic's shots only.

Do not test: colours beyond "the beam's", glow values, the exact pixel size.

## Playtest steps

- `./play` local on `testbed`, laser on: aim at the ground at 5 m, a wall at 80 m and a hill far away. A small dot sits where the beam meets the surface, the same size on screen each time. Aim into open sky: the beam fades out with no dot.
- `./play --host` plus a joiner who lasers you and the ground: the joiner's dot shows on your screen too.
- Check at 1280x720 and 1920x1080.
- Art critic: `weapons_k_chaingun_l_far_mark.sh` (its header already says "dot") and `vis_a_laser_track.sh`.

## Sequencing

1. `renderer_api.hpp` (`MarkerBeam::hit`), `world_overlays.hpp` (`OverlayBeamGeometry::hit`), `marker_laser.hpp`/`.cpp` (`MarkerLaserHit::hit`, set in the cast). Builds alone. Commit.
2. The builders in `preview_overlays.cpp` and `world_overlays.cpp` copy the flag. Commit.
3. `entity_visual_tuning.hpp` (constant), `entity_effects.hpp`/`.cpp` (`addLaserHitDot`), `renderer3d_impl.cpp` (the call). Remove `# ISSUE 26-10-30-04 …` from the scene script and delete the issue file. Commit.

After `PLAN-beam-screen-edge` (same beam loop in `renderer3d_impl.cpp`).

## Out of scope / follow-ups

- A dot in the 2D renderer, if the side view wants one.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every changed declaration has its doc; the new function has `\brief`, `\pre`, `\detail`.
- [x] The one new number has its source (3x the beam width, engineering).
- [x] Every "Current state" claim cited from code (`marker_laser.hpp`, the four builders, `MarkerBeam`, `addMarkerBeam`, the beam loop).
- [x] No new dependency edge.
- [x] Blast radius filled in; the widest header in step 1 alone; three modules, explained.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
