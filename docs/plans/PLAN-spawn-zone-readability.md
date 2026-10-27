# PLAN-spawn-zone-readability: show where you may spawn when a pick misses

Status: ready
Pair: normal
Backlog source: playtest findings (developer, planning session 2026-10-27): "Spawn zones are hard to read on structure (esp when they exactly match -> when mousing over the map and clicking where no spawn zone is, put a gray overlay to everywhere where there is NO spawn zones; additionally increase visibility of spawn zones overlay (glow?)". No backlog file.
Concept sources: guidance/unbound - gameplay.csv rows `,spawn-where-you-want,after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout` and `,loadout (quick/graphical),choose the loadout you are going to spawn in next (either with graphical mouse interface or quick)`. No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A click on the map/spawn screen outside every zone you may use greys out everything except the spawn zones for a moment, so the player sees at once where a pick would land. In 3D the zones you may use also glow faintly all the time. A zone that coincides with a structure top (a pillar, a roof) is otherwise indistinguishable from the structure. This is the "spawn-where-you-want" row's precondition: the player must be able to see the zone.

## Scope

- In:
  - A refused map press (refusal `k_outside_zone`) starts a veil. For `k_spawn_veil_hold_ns` it is a full translucent grey over the whole map view; it then fades out over `k_spawn_veil_fade_ns`. Every spawn-zone fill draws ON TOP of it, so only the zones read in colour. Both backends (3D map-select camera, 2D bird's-eye).
  - 3D: the zones the picking team may use (full-strength fills) draw with the faint glow level, so they bloom when `glow_percent > 0`.
- Out: hover-triggered veils (the trigger is the refused click only); zone outlines in 3D; any change to which zones a team may use; the tutorial's spawn-zone sizes (PLAN-tutorial-course-geometry); the 2D slice view.

## Current state

- `shell/funnel.cpp` `applyFunnelCommand` `MapPress`: `acceptSpawnPick` (`shell/funnel_state.cpp`) sets `FunnelState::spawn_pick_refused` (`rules/spawn_select.hpp` `SpawnPickRefusal`: `k_none`, `k_outside_bounds`, `k_outside_zone`, `k_reserved_nearby`); a refused press "changes nothing else".
- `shell/frame_assembly.cpp` ~427 fills the spawn-zone overlay fields (`show_spawn_zones`, `spawn_zone_team`, `spawn_zone_own_dimmed` from the refused-exit blink `ui::spawnZoneBlinkOn` in `ui/spawn_screen_exit.hpp`, `spawn_zone_effective_teams`) that reach `FrameScene` (`render/renderer_api.hpp` ~451).
- 3D: `render/spawn_zone_renderer.hpp` `SpawnZoneRenderer::render` draws every fill opaque, no depth test, entity shaders, colour `spawnZoneColor(...)` (`render/visuals.hpp`), called from `renderer3d_impl.cpp` ~1696 in the map-select pass. The entity shader's fragment block has a `glow` emissive term (`render/entity_shader_uniforms.hpp`; `render::glowForAlpha(GlowLevel, alpha)`; levels in `render/glow_tuning.hpp`).
- 2D: `render/renderer.hpp` `drawBirdsEyeView(..., zones, viewer_team, ..., effective_teams, own_dimmed)` paints opaque fills over the terrain (`drawSpawnZonesBirdsEye`).

## Design

- `ui/spawn_screen_exit.hpp` (pure leaf; the refused-exit blink already lives here) gains the veil timing: `k_spawn_veil_hold_ns` = 1'200'000'000 and `k_spawn_veil_fade_ns` = 400'000'000 (engineering choices: long enough to read the map, short enough not to block the next pick), and `spawnVeilAlpha`.
- `shell/funnel_state.hpp` `FunnelState` gains `std::optional<std::int64_t> spawn_veil_at_ns`. `MapPress` sets it to `in.now_ns` when `acceptSpawnPick` refuses with `k_outside_zone`. An accepted press, `leaveSpawnPicks` and leaving the spawn screen to play clear it.
- `shell/frame_assembly.cpp` sets the new `FrameScene::spawn_zone_veil` = `spawnVeilAlpha(now_ns - *spawn_veil_at_ns) * k_spawn_veil_max_alpha` while `show_spawn_zones` and the time is set, else 0.
- `render/visuals.hpp` gains `k_spawn_veil_rgb` = {0.30, 0.30, 0.32}; `ui/spawn_screen_exit.hpp` gains `k_spawn_veil_max_alpha` = 0.75F (engineering choices: grey enough to read as "not here", the terrain still recognisable beneath; the alpha lives in ui because shell may not depend on render:visuals).
- 3D: `SpawnZoneRenderer` gains a second pipeline, the same entity shaders with straight-alpha blending enabled and no depth test. When `veil_alpha > 0`, `render` first draws one quad covering the map extent grown by 1 km on every side, at the map's highest structure or terrain top plus 1 m (the camera is a straight-down orthographic one, so the quad covers the view), coloured `k_spawn_veil_rgb` at `veil_alpha`. It then draws every fill as today. A fill the viewer team may use (`zoneTeamServes(teamOfFill(...), viewer_team)` and not `own_dimmed`) gets the emissive `glowForAlpha(GlowLevel::k_faint, 1)`; all others get no emissive.
- 2D: `drawBirdsEyeView` gains `float veil_alpha = 0.0F`. When it is > 0, after the terrain, border and structures and BEFORE `drawSpawnZonesBirdsEye`, it fills the map extent's screen rect in `k_spawn_veil_rgb` at that alpha (SDL blend mode BLEND). Fills, symbols and the live pick draw after it. No glow in 2D.
- No sim, wire, config or threading change. Dependencies: unchanged edges (shell -> ui, render:backend_* -> render:visuals).

### Public API sketch

```cpp
// ui/spawn_screen_exit.hpp
/// \brief How long the refused-pick veil stays at full strength, ns.
inline constexpr std::int64_t k_spawn_veil_hold_ns = 1'200'000'000;
/// \brief How long the veil then takes to fade to nothing, ns.
inline constexpr std::int64_t k_spawn_veil_fade_ns = 400'000'000;
/// \brief The veil's alpha at full strength.
inline constexpr float k_spawn_veil_max_alpha = 0.75F;

/// \brief The veil's strength in [0, 1], `since_refused_ns` after a pick was refused for lying
///   outside every usable zone.
/// \detail 1 for 0 <= since < k_spawn_veil_hold_ns; then linear down to 0 at k_spawn_veil_hold_ns
///   + k_spawn_veil_fade_ns; 0 from there on and for a negative argument. Pure.
[[nodiscard]] constexpr float spawnVeilAlpha(std::int64_t since_refused_ns);

// shell/funnel_state.hpp, FunnelState
/// The wall time (FrameInputs::now_ns) of the last map press refused with
/// SpawnPickRefusal::k_outside_zone; cleared by an accepted press and on leaving the picks
/// (leaveSpawnPicks, or app_mode leaving the spawn screen). Drives the spawn veil.
std::optional<std::int64_t> spawn_veil_at_ns;

// render/renderer_api.hpp, FrameScene (spawn-zone block)
/// The refused-pick veil over the map view, 0 = none: its alpha in [0, k_spawn_veil_max_alpha].
/// Both backends draw it over everything of the map view except the spawn-zone fills, the
/// symbols and the live pick, which draw on top. Read only while show_spawn_zones.
float spawn_zone_veil = 0.0F;

// render/spawn_zone_renderer.hpp
/// \brief Records the veil (when `veil_alpha > 0`) and then every zone's fill into `pass`.
/// \detail As before for the fills; additionally a fill `viewer_team` may use (zoneTeamServes of
///   teamOfFill, and `own_dimmed` false) carries the emissive glowForAlpha(GlowLevel::k_faint, 1),
///   the others none. The veil is one quad over the map extent grown by 1 km on every side, at
///   1 m above the highest terrain sample or structure top, in k_spawn_veil_rgb at `veil_alpha`,
///   alpha-blended, no depth test, drawn first.
/// \pre `veil_alpha` in [0, 1].
void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
            ColorPalette const& palette, std::uint8_t viewer_team,
            std::span<std::uint8_t const> effective_teams = {}, bool own_dimmed = false,
            float veil_alpha = 0.0F);
```

`drawBirdsEyeView` gains a trailing `float veil_alpha = 0.0F` with the `\detail` sentence: "`veil_alpha` > 0 fills the map extent's screen rect in k_spawn_veil_rgb at that alpha after the terrain, border, play bounds and structures and before the zones, symbols and live pick."

## Acceptance criteria

1. On the spawn screen (3D and 2D backend), a click outside every zone the picking team may use greys the whole map view except the spawn-zone fills; the grey stays 1.2 s and fades over 0.4 s.
2. A click inside a usable zone shows no veil and clears a running one.
3. A refusal for any other reason (`k_outside_bounds`, `k_reserved_nearby`) shows no veil.
4. In 3D with `glow_percent` > 0, the usable zones glow faintly. Dimmed zones and the veil do not glow; `glow_percent = 0` shows no glow.
5. Holds at 1280x720 and 1920x1080, any map with spawn zones (tutorial, skatepark, slice_valley).

## Test contract

- `spawnVeilAlpha`: classes negative, [0, hold), [hold, hold + fade], beyond. Boundaries: 0 -> 1, hold -> 1, hold + fade -> 0, monotone non-increasing. Do not pin the two constants' values.
- Funnel (`shell/funnel_test.cc`): a `MapPress` whose pick lies outside every zone of the picking team sets `spawn_veil_at_ns` to `in.now_ns`. A press refused for reservation or bounds leaves it unset. An accepted press clears it. `leaveSpawnPicks` clears it.
- Frame assembly (`shell/frame_assembly_test.cc`): with the veil time set, `FrameScene::spawn_zone_veil` equals `spawnVeilAlpha(now - at) * k_spawn_veil_max_alpha`. It is 0 while `show_spawn_zones` is false, and 0 with no veil time.
- Renderers: not unit-tested (GPU). Scene-viewer shot for the art critic: `--map tutorial` map-select camera with a veil alpha forced through the scene grammar if it can set FrameScene fields; otherwise playtest only.
- Must not be tested: colours, the glow level's value, the quad's margin.
- Smoke: shell_smoke_test-style frame sequence: open the spawn screen, press outside the zones, step frames past hold + fade, and assert `spawn_zone_veil` goes from the maximum to 0.

## Playtest steps

`./play` on the tutorial map, 3D, past the map step (M), and once on skatepark in a team mode (F1, then the spawn screen):
1. Click a pillar's side or an empty field: everything turns grey for about a second except the coloured spawn discs. Wrong: no grey, or the zones grey too. Over-corrected: grey that never fades, or grey on a valid click.
2. Click inside a disc: no grey, the pick lands.
3. With `glow_percent = 100` the usable discs have a soft halo; at 0 none.
4. Repeat 1 with `--//src/unbound/render:backend=2d`.

## Sequencing

1. ui: `spawnVeilAlpha`, `k_spawn_veil_hold_ns`, `k_spawn_veil_fade_ns`, `k_spawn_veil_max_alpha`; test.
2. shell: `FunnelState::spawn_veil_at_ns`, MapPress / leave rules; frame_assembly into the new `FrameScene::spawn_zone_veil`; render/visuals constants; tests.
3. 3D: SpawnZoneRenderer blend pipeline, veil quad, glow on usable fills; renderer3d_impl passes `s.spawn_zone_veil`.
4. 2D: `drawBirdsEyeView` veil; renderer2d_impl passes it.
Each step builds alone (the new FrameScene field defaults to 0). Not in parallel with PLAN-slice-ground-volume (both edit `render/renderer.cpp`/`.hpp`) or PLAN-map-signs (both edit `renderer3d_impl.cpp`); fine in parallel with every tutorial plan except PLAN-tutorial-spawn-funnel (both edit `shell/funnel.cpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants hold (render/shell only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
