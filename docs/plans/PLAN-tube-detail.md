# PLAN-tube-detail: size on screen and detail levels

Status: ready
Pair: low
Backlog source: docs/backlog/MAJOR3-render-mesh-lod.md (piece B "Selection": "The renderer picks a level per agent from its projected height in pixels […] the current vertical FOV and viewport height. Using projected height makes scoped zoom correct for free.")
Concept sources: none. Render-side engineering only; no `guidance/` row and no `guidance/deviation-*.md` or `under-playtest-*.md` touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The renderer gets the one place that turns a world size into pixels on screen, the three detail levels, and the tube thresholds and path thinning that `PLAN-tube-skin` draws with. Nothing is drawn differently by this plan; it is the small, API-stable first step so that the tube plan, and later mesh and terrain detail levels, work from one definition of "how big is this on screen".

## Scope

- In:
  - A pure leaf `render/detail_level.hpp`: the frame's pixel scale, a world size projected to pixels, `DetailLevel`, the tube thresholds and strides.
  - `thinnedTubePath` in `render/tube_path.hpp`.
  - `EntityRenderer` carries the frame's pixel scale (`setDetailScale`) and answers `projectedSizePx`.
  - `Renderer3d::drawWorld` sets the scale each frame.
- Out (non-goals and follow-ups; do not build any of these here):
  - Any change to what a draw function emits. `addStripedTube`, `addTubeArms` and every other draw function keep their output; `PLAN-tube-skin` is the first user of the levels.
  - Hysteresis, per-agent level state, a config key, load-driven bias, mesh or terrain levels.

## Current state

Read for this plan at `3b6a242`:

- `src/unbound/render/entity_renderer.hpp` / `.cpp`: `begin(view_proj, camera_pos_mm, camera_forward, emissive)` stores `m_camera_pos_mm`; no pixel scale is known to it.
- `src/unbound/render/renderer3d_impl.cpp` `drawWorld`: `grapple_line_viewport_px_per_radian = m_height / cam.vertical_fov` (line 1375) is today's only pixel scale; `m_entity->begin(...)` at line 1402. `Camera3D::orthographic` with `ortho_half_height_mm` is the map-select camera (`render/camera3d.hpp`).
- `src/unbound/render/tube_path.hpp` (target `:tube_path`, namespace `unbound::render`): `TubeSample`, `sampleTube`, `tubeMitredPoint`.
- Why tubes: probe `generated/probe/agent-draws-2/` (BASE `3b6a242082e869078f41a42086a02086951a3ac0`, sanity passed) counted 1,687 draws for a CORE heavy in mesh mode, most of them tube pieces (`addThrusters` 870, `addCarrierArms` 619).

## Design

One module (`src/unbound/render`). No sim, wire, config, key, shader or thread change, and no change of the picture.

- New header-only leaf `src/unbound/render/detail_level.hpp`, target `:detail_level` (deps `:camera3d`), namespace `unbound::render3d`.
- New edge inside the render package: `entity_renderer -> detail_level`.
- Pixel scale. Perspective: a size `s` mm at distance `d` mm from the camera covers `s * px_per_radian / max(d, 1)` pixels, `px_per_radian = viewport height in px / vertical FOV in rad` (the grapple line's scale). Orthographic: `s * ortho_px_per_mm`, `ortho_px_per_mm = viewport height / (2 * ortho_half_height_mm)`. A scale with neither set gives infinity, so a caller that never sets one (tests, headless tools) selects the finest level.
- Tube levels by the tube's radius in pixels (engineering thresholds): near from `k_tube_near_radius_px = 4.0`, mid from `k_tube_mid_radius_px = 1.0`, far below. For a 25 mm thruster stalk at 1080p with a 59° vertical FOV (1049 px/rad) that is near within 6.6 m and far beyond 26 m; at 720p 4.4 m and 17.5 m. The thresholds are in pixels, so the quality is the same at every resolution and under scoped zoom.
- Stride per level: near 1, mid 2, far 4 (`tubeDetailStride`): how many path pieces one drawn piece spans.
- `EntityRenderer`: member `DetailScale m_detail_scale{}`; `begin()` resets it to the default; `setDetailScale` stores it; `projectedSizePx(at_mm, size_mm)` returns `render3d::projectedSizePx(m_detail_scale, m_camera_pos_mm, at_mm, size_mm)`.
- `drawWorld`, directly after `m_entity->begin(...)`:

```cpp
        m_entity->setDetailScale(render3d::DetailScale{
            .px_per_radian =
                cam.orthographic ? 0.0 : static_cast<double>(m_height) / cam.vertical_fov,
            .ortho_px_per_mm = cam.orthographic ? static_cast<double>(m_height) /
                                                      (2.0 * cam.ortho_half_height_mm)
                                                : 0.0});
```

### Public API sketch

`src/unbound/render/detail_level.hpp`:

```cpp
/// \brief How many pixels a world size covers this frame. `px_per_radian`: viewport height in
///   pixels over the vertical field of view in radians (perspective). `ortho_px_per_mm`: viewport
///   height over twice the orthographic half height in mm. At most one is positive; with neither
///   positive the scale is unset.
struct DetailScale {
    double px_per_radian = 0.0;
    double ortho_px_per_mm = 0.0;
};

/// \brief The pixels `size_mm` covers at `at_mm` seen from `camera_pos_mm`.
/// \detail `ortho_px_per_mm > 0`: `size_mm * ortho_px_per_mm`, whatever the distance. Else
///   `px_per_radian > 0`: `size_mm * px_per_radian / max(|at_mm - camera_pos_mm|, 1)` (the
///   small-angle size; the distance is floored at 1 mm). Else (unset scale): positive infinity,
///   so an unset scale selects the finest level everywhere. `size_mm <= 0` gives 0 for a set
///   scale. Pure.
[[nodiscard]] inline double projectedSizePx(DetailScale const& scale, Vec3 const& camera_pos_mm,
                                            Vec3 const& at_mm, double size_mm);

/// \brief How finely a thing is drawn: `k_near` in full, `k_mid` reduced, `k_far` at its coarsest.
enum class DetailLevel : std::uint8_t { k_near, k_mid, k_far };

/// \brief A tube whose radius covers at least this many pixels is drawn `k_near` (engineering).
inline constexpr double k_tube_near_radius_px = 4.0;
/// \brief A tube whose radius covers at least this many pixels, and fewer than
///   `k_tube_near_radius_px`, is drawn `k_mid`; below it `k_far` (engineering).
inline constexpr double k_tube_mid_radius_px = 1.0;

/// \brief `k_far` for `radius_px < k_tube_mid_radius_px`, else `k_mid` for `radius_px <
///   k_tube_near_radius_px`, else `k_near`; infinity and NaN give `k_near`. Pure.
[[nodiscard]] constexpr DetailLevel tubeDetailLevel(double radius_px);

/// \brief How many of a tube's path pieces one drawn piece spans at `level`: 1, 2, 4 for
///   `k_near`, `k_mid`, `k_far`.
[[nodiscard]] constexpr std::size_t tubeDetailStride(DetailLevel level);
```

`src/unbound/render/tube_path.hpp`:

```cpp
/// \brief Every `stride`-th sample of `path`, always with its first and its last: the samples at
///   indices `0, stride, 2 stride, ...` below `path.size()`, then the last sample when it is not
///   already the last one taken. Each kept sample is copied unchanged (centre, frame, radius,
///   arc length).
/// \pre `stride >= 1`.
/// \detail `stride == 1`, or fewer than three samples: a copy of `path`. The result has
///   `ceil((n - 1) / stride) + 1` samples for `n >= 2`. Pure.
[[nodiscard]] std::vector<TubeSample> thinnedTubePath(std::span<TubeSample const> path,
                                                      std::size_t stride);
```

`src/unbound/render/entity_renderer.hpp`:

```cpp
/// \brief Sets the pixel scale `projectedSizePx` answers with until the next `begin()`, which
///   resets it to the unset scale.
void setDetailScale(DetailScale const& scale);

/// \brief `render3d::projectedSizePx(scale, camera, at_mm, size_mm)` with the scale of
///   `setDetailScale` and the camera position of `begin()`: positive infinity while no scale is
///   set.
[[nodiscard]] double projectedSizePx(Vec3 const& at_mm, double size_mm) const;
```

`begin()`'s `\brief` gains "and resets the detail scale to unset".

### Blast radius

Counted with `bazel query 'rdeps(//..., <target>)' | wc -l`; the tree has 1279 targets.

| header | target | dependents |
|---|---|---|
| `render/detail_level.hpp` (new) | `:detail_level` | 0 before; afterwards `entity_renderer` and its 24 |
| `render/entity_renderer.hpp` (two public members added) | `:entity_renderer` | 24 |
| `render/tube_path.hpp` (one function added) | `:tube_path` | 23 |

No header the whole tree includes is touched; both shared headers get additions only. Expected size: 7 coder files (`detail_level.hpp`, `BUILD.bazel`, `tube_path.hpp/.cpp`, `entity_renderer.hpp/.cpp`, `renderer3d_impl.cpp`) plus tests; one module; about 30 coder turns.

### Derived data

None. Checked: no sim or state change, no shader, no config key, no map input; no draw changes, so no scene shot changes. The orchestrator adds the leaf to MAP.

## Acceptance criteria

- `detail_level.hpp` declares `DetailScale`, `projectedSizePx`, `DetailLevel`, the two thresholds, `tubeDetailLevel` and `tubeDetailStride` with the Doxygen of the sketch; target `:detail_level` depends on `:camera3d` only.
- `thinnedTubePath` exists with the sketched contract.
- `EntityRenderer::begin` resets the scale; `setDetailScale` and `projectedSizePx` behave as sketched; no other member changes and no add* reads the scale.
- `drawWorld` calls `setDetailScale` once, directly after `begin`, with the perspective scale for a perspective camera and the orthographic scale for the map-select camera.
- At 1280x720 and at 1920x1080 a size that covers the same number of pixels gets the same level (the thresholds are in pixels and the scale uses the viewport height).
- No file under `src/unbound/render/` other than the seven named above changes; in particular `entity_effects.cpp` is untouched.
- `bazel test //src/unbound/render:all //tools/scene_viewer:scene_viewer_smoke_test` passes, and the merge gates of CLAUDE.md pass.
- New comments describe the code as it is; no inline comments are added.

## Test contract

From the public headers alone. `EntityRenderer` needs a GPU device, so its two members are not tested; their rule is the free function.

`projectedSizePx` (free function)
- Classes: unset scale (both 0, or negative) gives positive infinity for any size and point; perspective scale; orthographic scale; both positive (orthographic wins, as documented).
- Relations: perspective size is proportional to `size_mm` and to `px_per_radian` and inversely proportional to the distance; the same point and size at twice the distance gives half the pixels; orthographic size does not depend on the point. Distance below 1 mm (camera on the point) equals the value at 1 mm. `size_mm <= 0` gives 0 for a set scale.

`tubeDetailLevel`, `tubeDetailStride`
- Boundaries through the named constants: just below `k_tube_mid_radius_px` far, at it mid, just below `k_tube_near_radius_px` mid, at it near; 0 far; infinity and NaN near. Use `std::nextafter` for "just below".
- Strides are 1, 2, 4 and strictly increase from near to far.

`thinnedTubePath`
- Classes: empty, one, two samples (copies); `stride == 1` (copy); a length where `(n - 1)` is a multiple of the stride (no duplicate last sample) and one where it is not (last sample appended); stride larger than the path (first and last only).
- Assert: first and last equal the input's; every kept sample equals an input sample bit for bit, in increasing index order; the documented count.

Smoke scenario: a path from `sampleTube(knotSpline(knots), ...)` thinned at the strides of all three levels keeps its first and last centre; the level for its radius at three distances chosen from the constants and a 1080-pixel, 59° scale (one inside the near range, one between the thresholds, one beyond the far threshold) is near, mid, far.

Must not be tested: the threshold values as literals (use the constants), anything needing an `EntityRenderer`.

## Playtest steps

None. Nothing a player sees changes; the levels are judged with `PLAN-tube-skin`'s steps.

## Sequencing

Each step builds on its own (`bazel build //src/unbound/render:all`). `PLAN-agent-cull` edits the `render.agents` loop of `renderer3d_impl.cpp`; this plan adds one statement after `m_entity->begin` in the same file, so the two can run in parallel with a trivial merge. `PLAN-tube-skin` starts after this plan has landed.

1. Add `detail_level.hpp` and its `cc_library` (`hdrs` only, deps `:camera3d`). Add `thinnedTubePath` to `tube_path.hpp` / `.cpp`. Commit.
2. `entity_renderer`: BUILD dep `:detail_level`, the member, `setDetailScale`, `projectedSizePx`, the reset in `begin`, the Doxygen. Commit.
3. `renderer3d_impl.cpp`: the `setDetailScale` call after `begin`. Commit.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
