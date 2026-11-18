# PLAN-spawn-zone-tint: spawn zones tint the overview instead of covering it

Status: ready
Pair: art-ultra (recommended: the result is judged by how the map-select screen looks; `normal` also fits, the code change is small)
Backlog source: docs/backlog/ZZZ-housekeeping.md ("spawn zones are too bright -> see if we can merge the gray-scale heightmap/buildings with the overlay, it totally overwrites them, see (screenshot_20261116_083516.png)")
Concept sources: guidance/unbound - gameplay.csv row "spawn-where-you-want, after death choose spawn location inside your spawnzone"; guidance/unbound - gametypes.csv row "spawn zones, usually approx 25% of the map close to your base". No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the spawn screen's map the player picks a spawn point inside a zone. Today the zones are opaque, saturated fills (yellow and cyan on skatepark, `screenshots/screenshot_20261116_083516.png`) that hide the relief, the structures and the ground under them, which is exactly what a player reads to choose a spot. The zones become a multiplicative tint of the grey overview: the ground's relief and structure tops stay visible inside the zone, in the team hue, and a crisp outline marks the edge. Developer decision: tint (multiply), usable zones stronger, foreign zones weaker, the usable-zone glow replaced by the outline.

## Scope

- In:
  - 3D map select (`SpawnZoneRenderer`): fills drawn with a multiply blend, unlit, in `spawnZoneTint`; a 1 px outline per zone in `spawnZoneOutlineColor`, drawn after the fills; the usable-zone glow removed (parameter, `usableZoneGlow`, `flatTopLight`).
  - 2D birds-eye (`drawSpawnZonesBirdsEye`): fills drawn with `SDL_BLENDMODE_MUL` in `spawnZoneTint`, the draw blend mode restored afterwards; outline unchanged.
  - `render/visuals.hpp`: new `spawnZoneTint`; the comments and Doxygen that say "opaque" rewritten.
  - Close issue 26-10-27-06 (spawn zone glow): its three items lapse with the glow.
- Out:
  - The veil (`spawn_zone_veil`, ISSUE 26-11-01-01), spawn markers, the pick crosshair, zone geometry (`spawn_zone_mesh`), team colours (ISSUE 26-10-18-01), the minimap.
  - A wider (more than 1 px) or glowing outline; any halo.

## Current state

- `src/unbound/render/spawn_zone_renderer.hpp/.cpp` (`//src/unbound/render:spawn_zone_renderer`): one opaque pipeline and one alpha-blended pipeline (veil), entity shaders, depth test and write off, cull none. `render()` draws the veil first (when `veil_alpha > 0`), then each zone with `uniformColorFragUniforms(spawnZoneColor(effect, serves_viewer), glow && serves_viewer ? usable_glow : 0)`, lit by `k_flat_entity_lighting` (the default of `uniformColorFragUniforms`, `entity_shader_uniforms.hpp:170`). `usableZoneGlow`/`flatTopLight` carry `// ISSUE 26-10-27-06`. Vertex and index buffers hold every fill plus the veil quad (at `top_mm + 1 m`), built once.
- Call site: `src/unbound/render/renderer3d_impl.cpp:1964`, `m_spawn_zones->render(cmd, pass, mvp_f, palette, s.spawn_zone_team, s.spawn_zone_effective_teams, s.spawn_zone_own_dimmed, s.spawn_zone_veil, s.glow_percent > 0)`, after terrain and structures, before entities (spawn markers).
- `src/unbound/render/renderer.cpp:2313` `drawSpawnZonesBirdsEye` (in `//src/unbound/render:backend_2d`, `renderer.hpp:411`): per fill an `SDL_RenderGeometry` with `texture == nullptr` in `spawnZoneColor`, then `SDL_RenderLines` over `boundary_xy_mm` in `spawnZoneOutlineColor`.
- `src/unbound/render/visuals.hpp:372-406` (`//src/unbound/render:visuals`): `k_spawn_zone_foreign_dim = 0.40`, `k_spawn_zone_outline_lift = 0.45`, `k_spawn_veil_rgb`, `spawnZoneColor` (serving: the effect; foreign: the effect times 0.40; alpha 1), `spawnZoneOutlineColor` (`spawnZoneColor` lifted 45 % toward white). The comment above says the fill is opaque on purpose; this plan reverses that by the developer's decision.
- `SpawnZoneFill::boundary_xy_mm` (`render/spawn_zone_mesh.hpp:48`) is the closed plan-view outline, last point equal to the first.
- `k_unlit_entity_lighting` (`entity_shader_uniforms.hpp:52`): with it the entity shader outputs exactly `colour + emissive` for a colour in [0, 1]; `setFragLighting` (line 154) writes it into a uniform block.
- Library behaviour, read in this repo's SDL3 source:
  - `SDL_gpu.h:1243` has `SDL_GPU_BLENDFACTOR_DST_COLOR` and `SDL_GPU_BLENDFACTOR_ZERO`; `SDL_GPU_PRIMITIVETYPE_LINESTRIP` exists.
  - `SDL_blendmode.h:60`: `SDL_BLENDMODE_MUL` is `dstRGB = srcRGB * dstRGB + dstRGB * (1 - srcA)`, `dstA = dstA`.
  - `SDL_render.c` `PrepQueueCmdDraw` (around line 569): a draw without a texture uses `renderer->blendMode`, the one `SDL_SetRenderDrawBlendMode` sets, so `SDL_RenderGeometry(renderer, nullptr, ...)` blends by the draw blend mode.
  - The software triangle filler applies the top-left rule (`software/SDL_triangle.c:367`), so adjacent fill triangles never cover a pixel twice.
- Issues: `docs/issues/low-26-10-27-06-spawn-zone-glow.md` (closed by this plan), `low-26-10-18-01` (kept, its link on `k_spawn_zone_foreign_dim` stays).

## Design

Module: `render` only. No new dependency edge, no new file.

Colour rule (`visuals.hpp`):
- `spawnZoneTint(zone_effect, serves_viewer)`: serving: the effect's RGB; foreign: each channel `1 - (1 - c) * k_spawn_zone_foreign_tint`; alpha 1. `k_spawn_zone_foreign_tint = 0.40` (engineering value; the same share as today's dim, now toward white). A foreign zone is a light wash of its hue, a serving zone the full hue.
- `spawnZoneColor` stays as the outline's base (unchanged values), its Doxygen says so; `spawnZoneOutlineColor` unchanged. `k_spawn_zone_foreign_dim` keeps its name and value (outline base).
- The comment block above `k_spawn_zone_foreign_dim` / `k_spawn_zone_outline_lift` is rewritten: the fill multiplies the overview so the ground under it stays legible; the outline is the crisp edge.

3D (`SpawnZoneRenderer`):
- The opaque zone pipeline becomes the multiply pipeline: colour blend enabled, `src_color_blendfactor = DST_COLOR`, `dst_color_blendfactor = ZERO`, `color_blend_op = ADD`, `src_alpha_blendfactor = ZERO`, `dst_alpha_blendfactor = ONE`, `alpha_blend_op = ADD`; depth test and write stay off, cull none.
- Each fill's fragment uniforms: `uniformColorFragUniforms(tint, {0,0,0,0})` then `setFragLighting(u, k_unlit_entity_lighting)`, so the output is exactly the tint and the relief comes from the ground already drawn, not from the fill's own normals.
- A new outline pipeline: same shaders and vertex layout, `SDL_GPU_PRIMITIVETYPE_LINESTRIP`, no blending, depth test and write off. The constructor appends each fill's `boundary_xy_mm` as `EntityVertex`es at the veil's height `veil_z` (normal (0, 0, 1)) to the shared vertex buffer and records `outline_first_vertex` and `outline_vertex_count` in `ZoneDraw`. `render()` draws, in order: veil, every fill (multiply), every outline (`SDL_DrawGPUPrimitives(pass, count, 1, first, 0)`, colour `spawnZoneOutlineColor(effect, serves_viewer)`, unlit). The map-select camera is orthographic and top-down, so the outline's height does not move it on screen.
- The `glow` parameter, `usableZoneGlow`, `flatTopLight`, `k_tied_channel_ratio`, `k_no_zone_glow` and the `glow.hpp`/`glow_tuning.hpp` includes are removed; the call site drops its last argument. Remove `:glow`/`:glow_tuning` from the target's deps only if `unused_deps.py --check` asks for it.

2D (`drawSpawnZonesBirdsEye`):
- Before the fills: `SDL_GetRenderDrawBlendMode(renderer, &previous)`, `SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_MUL)`; fill vertex colour `spawnZoneTint(...)`; after each fill's geometry and before its outline, `SDL_SetRenderDrawBlendMode(renderer, previous)`, so the outline draws as today. On return the draw blend mode equals `previous`.

Threads: render thread only. No config key, binding, wire or map format change.

### Public API sketch

```cpp
// src/unbound/render/visuals.hpp

/// \brief How far a foreign zone's tint goes from white toward its hue (engineering value).
inline constexpr float k_spawn_zone_foreign_tint = 0.40f;

/// \brief The multiplicative tint a spawn zone lays over the map overview: the overview colour under
///   the zone is multiplied channel by channel with it.
/// \detail `serves_viewer` true: `zone_effect`'s RGB. False: each channel `1 - (1 - c) *
///   k_spawn_zone_foreign_tint` of `zone_effect`'s channel `c`, so the tint lies between the
///   serving tint and white per channel, and a white effect gives white either way. Alpha is 1 in
///   both cases. Pure, constexpr.
/// \pre every channel of `zone_effect` in [0, 1].
[[nodiscard]] inline constexpr SDL_FColor spawnZoneTint(SDL_FColor zone_effect, bool serves_viewer);

/// \brief The outline's base colour: `zone_effect` for a zone that serves the viewer, else its RGB
///   scaled by `k_spawn_zone_foreign_dim`; alpha 1. Only `spawnZoneOutlineColor` builds on it.
[[nodiscard]] inline constexpr SDL_FColor spawnZoneColor(SDL_FColor zone_effect, bool serves_viewer);
// spawnZoneOutlineColor: unchanged.

// src/unbound/render/spawn_zone_renderer.hpp
class SpawnZoneRenderer {
   public:
    /// \brief Builds + uploads the zone fills, their outlines and the veil quad and creates the
    ///   multiply, the outline and the alpha-blended pipeline matching `color_format`/`depth_format`.
    ///   A map with no spawn zones yields an empty renderer whose render() is a no-op.
    /// \pre `device` must outlive this renderer.
    /// \throws std::runtime_error on any GPU-object failure.
    SpawnZoneRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                      SDL_GPUTextureFormat depth_format, GameMap const& map);

    /// \brief Records the veil (when `veil_alpha > 0`), then every zone's fill, then every zone's
    ///   outline into `pass`, as an overlay over whatever is already there.
    /// \detail `mvp` is 16 floats, column-major (projection * view; fills are world space).
    ///   Fill: multiplies the colour already in the target by `spawnZoneTint(effect, serves)`
    ///   (unlit, no emissive; the target's alpha is kept), so ground and structures drawn before it
    ///   stay visible in the zone's hue. Outline: the fill's `boundary_xy_mm` as a 1 px line strip in
    ///   `spawnZoneOutlineColor(effect, serves)`, opaque. `effect` is `paletteTeam(palette,
    ///   t).effect` of `t = teamOfFill(zone team, effective_teams, zone index)`; `serves` is
    ///   `!own_dimmed && zoneTeamServes(t, viewer_team)`. `effective_teams` (empty = none) overrides
    ///   each zone's authored team, one entry per `map.spawn_zones`. The veil is one quad over the
    ///   map extent grown by 1 km on every side, at 1 m above the highest terrain sample or
    ///   structure top, in k_spawn_veil_rgb at `veil_alpha`, alpha-blended; `veil_alpha` 0 draws
    ///   none. Nothing carries an emissive term. Depth test and depth write are off for all three,
    ///   which is why this pass is picker-only. A map without spawn zones draws nothing.
    /// \pre `veil_alpha` in [0, 1].
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
                ColorPalette const& palette, std::uint8_t viewer_team,
                std::span<std::uint8_t const> effective_teams = {}, bool own_dimmed = false,
                float veil_alpha = 0.0F);
};

// src/unbound/render/renderer.hpp
/// \brief Paints each authored spawn zone's plan-view footprint over the birds-eye terrain: a
///   multiplicative fill (`SDL_BLENDMODE_MUL`, vertex colour `spawnZoneTint(effect, serves)`, so
///   the overview pixel under the zone becomes that pixel times the tint per channel) plus its
///   `spawnZoneOutlineColor` outline drawn with the caller's draw blend mode.
/// \detail (rest of today's Doxygen unchanged: fills, `effective_teams`, `own_dimmed`, view.)
///   The renderer's draw blend mode on return equals the one on entry.
void drawSpawnZonesBirdsEye(...);  // signature unchanged
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `render/visuals.hpp` | `//src/unbound/render:visuals` | 91 |
| `render/spawn_zone_renderer.hpp` | `//src/unbound/render:spawn_zone_renderer` | 13 |
| `render/renderer.hpp` (Doxygen only) | `//src/unbound/render:backend_2d` | 13 |

`visuals.hpp` gains one constant and one function; its existing declarations keep their signatures, so it is its own first step. Expected size: 6 to 7 files (`visuals.hpp`, `spawn_zone_renderer.hpp/.cpp`, `renderer.hpp/.cpp`, `renderer3d_impl.cpp`, the issue file deleted), one module, about 30 to 50 coder turns plus art rounds.

### Derived data

None: no sim, wire, map or kernel-hash effect. Scene-viewer shots of the map select change (`tools/scene_viewer/scenes/ui_d_map_select.sh`, `ui_g_map_select_skatepark.sh`); nothing pins their pixels.

## Acceptance criteria

- `spawnZoneTint` exists in `render/visuals.hpp` with the Doxygen above; `drawSpawnZonesBirdsEye` and `SpawnZoneRenderer::render` paint fills in `spawnZoneTint`, not `spawnZoneColor`.
- `SpawnZoneRenderer::render` has no `glow` parameter; `usableZoneGlow` and `flatTopLight` are gone; `git grep -n '26-10-27-06'` returns nothing and `docs/issues/low-26-10-27-06-spawn-zone-glow.md` is deleted.
- The 3D fill pipeline's colour blend is `DST_COLOR * src + ZERO * dst` and its fill uniforms use `k_unlit_entity_lighting` (read in `spawn_zone_renderer.cpp`).
- 3D map select, scene viewer `--menu map-select --size 1280x720` on `skatepark` and on `tutorial`: inside every zone the overview's shading (bright hill, darker hollows) and every structure top in the zone are visible, in the zone's hue; each zone has a 1 px outline; no zone pixel is brighter than the overview pixel under it would be without the zone (no glow, no halo). The art critic judges these shots.
- 2D: the test below shows the multiply and the restored blend mode.
- The comment above `k_spawn_zone_foreign_dim` no longer says the fill is opaque.

## Test contract

- `spawnZoneTint` (pure, `render/renderer_test.cc` or a new `visuals_test.cc`):
  - serving: RGB equals the effect's, alpha 1;
  - foreign: each channel lies in [the effect's channel, 1], alpha 1; a channel at 1 stays 1; a channel at 0 gives a value strictly between 0 and 1; a foreign tint is never darker than the serving tint of the same effect in any channel;
  - classes: a saturated effect (one channel 0), a near-grey effect, white.
  - Do not assert `k_spawn_zone_foreign_tint`'s value.
- `drawSpawnZonesBirdsEye` (smoke, through the entry point the 2D renderer uses): an `SDL_CreateSoftwareRenderer` over an RGBA surface filled with one mid-grey `g` (for example 128), the draw blend mode set to `SDL_BLENDMODE_BLEND`; a map from `testing/map_fixtures` with one spawn zone (its fills from `render3d::buildSpawnZoneFills`), an `OverviewView` that maps it to the middle of the surface; after the call:
  - a pixel at the zone's centroid reads `g * tint` per channel within 2/255 for a serving zone and for a foreign zone (`viewer_team` that the zone does not serve);
  - a pixel well outside the zone still reads `g`;
  - `SDL_GetRenderDrawBlendMode` returns `SDL_BLENDMODE_BLEND`.
- `SpawnZoneRenderer` needs a GPU and has no unit seam; it is covered by the scene-viewer shots and the playtest. Do not test pipeline internals.
- Existing tests: `SpawnZoneColorTest.*` keep their meaning (outline base and outline); rename the fixture or comments only where they say "fill".

## Playtest steps

- P-FUNNEL-19 Spawn zones tint the map (`./play --host`, `bots 0`, 1280x720 then 1920x1080; 3D, then `view_mode` 2D; `/force mode ctf`, `/force map skatepark`, then `rabbit_hole` and the tutorial):
  - Correct: on the spawn screen every zone shows the ground beneath it (hills, hollows, structure tops) in its team's hue, with a thin bright outline; your own zones read stronger than the other team's; nothing glows.
  - Wrong: a zone is a flat solid colour hiding the ground, or a zone cannot be told apart from the ground at all (tutorial's grey zones included: the outline must still show it).
  - Over-corrected: the tint is so faint that you cannot tell your zone from the enemy's without the outline.

## Sequencing

1. `render/visuals.hpp`: add `k_spawn_zone_foreign_tint` and `spawnZoneTint`; rewrite the comment and `spawnZoneColor`'s Doxygen. Builds alone.
2. `render/renderer.cpp/.hpp`: the 2D multiply and blend-mode restore; Doxygen. Builds alone.
3. `render/spawn_zone_renderer.hpp/.cpp` and the call in `render/renderer3d_impl.cpp`: multiply pipeline, unlit tint, outline buffer and pipeline, glow removed. Delete `docs/issues/low-26-10-27-06-spawn-zone-glow.md` (its only links are in `spawn_zone_renderer.cpp`). Shoot `ui_g_map_select_skatepark.sh` and `ui_d_map_select.sh` (outside the sandbox) for the art critic.

Disjoint from PLAN-blast-yield-rename, PLAN-conc-flag-drop and PLAN-settings-menu-tabs; runs in parallel with them. Touches the same `render` module as PLAN-buckler-emitter, but no shared file.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (SDL3 sources in the Bazel output base).
- [x] Geometric, manoeuvre or search premises carry a probe result: none (blend rule, no geometry).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples (`--at 0`); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
