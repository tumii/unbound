# PLAN-flag-glow-bounds-purple: glowing flag cloth, purple play-bounds grid by default

Status: ready
Pair: low
Backlog source: docs/backlog/tidbits.md ("flag cloth shall glow in its color"; "out bound grid default color shall be purple")
Concept sources: guidance/unbound - gametypes.csv (flag objective; no row fixes its look). No deviation touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Flags are the objective and should read at range. Their cloth patch glows in its team's effect colour.
The play-area boundary grid defaults to purple instead of yellow. Yellow is DEEP's team colour (`#f2c230`), so the yellow grid reads as a team cue; purple is used by no team.

## Scope

- In:
  - the 3D flag patch draws with `GlowLevel::k_bright` emissive in its existing colour;
  - `BoundsStyle::color`'s default becomes purple (0.62, 0.20, 0.95, 1.0);
  - the map editor's default bounds colour follows;
  - docs.
- Out:
  - flag pole, T-bar or stand glow;
  - 2D rendering (no glow pipeline);
  - per-map bounds colours (a map's authored colour still wins);
  - the flag HUD markers and minimap glyphs;
  - flag model art (issue 26-09-15-00).

## Current state

- `src/unbound/render/renderer3d_impl.cpp` about line 1437: the flag loop draws the patch with `m_entity->addOrientedBox(center, half_extents, tbar_axis, patch_normal, up, patch_color)`, no glow. `patch_color` = `paletteTeam(palette, team).effect`. Every `add*` takes a trailing `glow` (`render/entity_renderer.hpp`). Glow levels are in `render/glow_tuning.hpp` (`k_none`, `k_faint`, `k_bright`, `k_flash`), converted by `render::glowForAlpha(level, alpha)`. Lit signs and course markers use `k_bright`. `m_entity->begin(..., s.glow_percent > 0)` turns emissive off when glow is 0.
- `src/unbound/world/play_bounds.hpp` line 41: `struct BoundsStyle { LayerRgba color{1.0f, 0.85f, 0.0f, 1.0f}; ... }`. Its doc says "Defaults: bright yellow (1, 0.85, 0, 1) at 1 m". Read by `render/bounds_grid_renderer.cpp` (3D) and `render/renderer.cpp` lines 930 and 2135 (2D).
- `maps/tools/editor/model.js` line 13: `DEFAULT_BOUNDS_COLOR = [1, 0.85, 0, 1]` (the editor omits an equal colour on export).
- `maps/skatepark_source/gen_skatepark.py` `BORDER_COLOR = [0.62, 0.20, 0.95, 1.0]`, written into `skatepark.json`'s `play_bounds.color`: the existing purple, which becomes the default. No other shipped map authors a bounds colour.
- `map_compile_lib` writes `bounds_style` into the baked map. `map_export` emits `color` only when it differs from `BoundsStyle{}`. The `.fpsmap` files are build products and rebake on their own.

## Design

- Flag patch: pass `render::glowForAlpha(render::GlowLevel::k_bright, 1.0F)` as the patch's trailing `glow`. The comment above the patch call gains nothing (no inline comments). The renderer's file-level doc or the flag block's preceding comment states "the patch glows (k_bright) in its team's effect colour". Every flag phase (home, dropped, flying, carried, the ego's own carried patch in first person) glows the same; with `glow_percent = 0` nothing glows (existing `begin` switch).
- `BoundsStyle::color` default `{0.62f, 0.20f, 0.95f, 1.0f}`. Source: the skatepark's authored border purple, the project's existing boundary purple. Doc: "Defaults: purple (0.62, 0.20, 0.95, 1) at 1 m (no team colour uses purple)".
- `maps/tools/editor/model.js`: `DEFAULT_BOUNDS_COLOR = [0.62, 0.2, 0.95, 1]`.
- `skatepark.json` and its generator keep their explicit colour (equal to the default, harmless). Rebake happens through the build.
- No new dependency edge; no wire or sim change (render-only data).

### Public API sketch

```cpp
/// \brief How the play-area boundary is drawn: the grid line colour (alpha = line strength) and
///   the line spacing on the vertical faces, both on the tangent and on z.
/// \detail Defaults: purple (0.62, 0.20, 0.95, 1) at 1 m; no team colour uses purple. Read by
///   render only; the sim never sees it.
struct BoundsStyle {
    LayerRgba color{0.62f, 0.20f, 0.95f, 1.0f};
    double grid_spacing_mm = 1000.0;
    [[nodiscard]] constexpr bool operator==(BoundsStyle const&) const = default;
};
```

## Acceptance criteria

- `BoundsStyle{}.color` is (0.62, 0.20, 0.95, 1.0). A map without an authored colour (e.g. `drop`, `cave`) draws a purple grid in 3D and purple ticks in 2D. Skatepark looks as before.
- The editor shows purple as the default bounds colour, and exporting a map with the default colour omits the key.
- In 3D with `glow_percent` 100, every flag patch blooms in its team's effect colour. With `glow_percent` 0 it does not.
- `bazel build //...`, `tools/run_tests.sh` and the merge gates pass (`bounds_grid_renderer_test` and map tests stay relational).

## Test contract

- `BoundsStyle`: the default equals the documented purple. This is the documented contract value, so it may be pinned.
- `packBoundsGridUniforms` (existing tests): the colour is copied from the style. Keep them relational (`BoundsStyle{}` in, its colour out); no yellow literal remains in any test.
- Map compile/export round trip: a manifest whose `play_bounds.color` equals the new default exports without `color`; one with yellow exports with it.
- Flag glow: no unit test (GPU). Do not test glow constants.
- Smoke: `bazel build //maps:all_fpsmaps` rebakes cleanly.

## Playtest steps

- P-REN: `./play --host` on `drop`, 3D, glow 100, at 1280x720. Walk to the boundary.
  - Correct: a purple grid fading in.
  - Wrong: yellow, or the grid now missing.
- P-REN: `ctf` on a map with flags (e.g. `/mode ctf` on `cave`), glow 100.
  - Correct: both flag patches glow softly in team colours from across the map; carrying your flag in first person shows a glowing patch that does not wash out the view.
  - Over-corrected: a bloom halo larger than the patch that hides the carrier.
  - Wrong: no glow.

## Sequencing

1. `BoundsStyle` default and doc, editor default, test literals. Build and tests green.
2. Flag patch glow and its comment.

Disjoint from every other plan in this batch; runs in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (purple: skatepark border; k_bright: the level lit signs and course markers use).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
