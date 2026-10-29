# PLAN-playtest-ui-quick: F3 Profile window starts collapsed, flat overviews drop the glowing rims, loadout screen on L

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "tutorial F3 now also opens draw timings, by default that window shall be minimized to not interfere.", "minimap shall not draw the glowing outlines of buildings etc.", "loadout screen should go to `L` instead of `N`"
Concept sources: guidance/unbound - hud.csv (minimap readability); no guidance/deviation-*.md touches these rows. Engineering choices otherwise, decided with the developer.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Three small playtest irritations go away. F3 (debug panel) also opens the "Profile" timing window, which then covers the view in the tutorial: it now opens collapsed, title bar only. The HUD minimap and the 2D bird's-eye draw each structure's rim in the map's glowing crease-outline colour, which reads as neon clutter at minimap size: they now always draw the rim as the darkened fill. The loadout screen key moves from N to L.

## Scope

- In:
  - `drawProfilePanel` collapses the "Profile" window the first time it is shown in each run; the player can expand it, and it stays as set for the rest of the run.
  - `buildOverviewStructures`: `rim` is always the fill darkened by `k_overview_structure_rim_darken`, alpha 1; the map's `outline_color` is ignored by the flat overviews.
  - Default `bind_loadout_screen` = `L` (code default and `configs/default.input.cfg`), and the join prompt's hint `k_loadout_screen_key_hint` = `"L"`.
- Out (non-goals and follow-ups):
  - The "Player Debug" window F3 also opens: unchanged.
  - The 3D map-select overview's structure outlines (`render/structure_renderer.cpp`, authored outline): unchanged.
  - Other minimap work of ISSUE 26-09-05-02 (terrain, aspect, structure contrast, heading): stays open.
  - Personal config sets (`configs/tester*.input.cfg` and the like) keep whatever they bind; only the shipped default changes.
  - Making the join prompt's hint read the live binding instead of a constant: follow-up (the default-keymap cluster, `PLAN-default-keymap`).
  - The rest of the default-keymap redesign (shift/ctrl/space): `PLAN-default-keymap` (draft).

## Current state

- `src/unbound/render/hud.cpp` `drawProfilePanel` (~line 220): `SetNextWindowPos`/`SetNextWindowSize` with `ImGuiCond_FirstUseEver`, then `ImGui::Begin("Profile", nullptr, ImGuiWindowFlags_HorizontalScrollbar)`. Doxygen in `src/unbound/render/hud.hpp` (~line 43). Both backends call it (`renderer2d_impl.cpp`, `renderer3d_impl.cpp`). ImGui keeps `imgui.ini` in the working directory, so `FirstUseEver` does not apply on machines that already have the window in their ini.
- `src/unbound/overview/overview_structures.cpp` `rimFor(fill, outline)`: returns `outline` when `outline.a > 0`, else the darkened fill. Contract in `overview_structures.hpp` `buildOverviewStructures` `\detail`. Test `overview_structures_test.cc` line ~52-60 asserts `rim == s.style.outline_color` for a structure with an outline (this test changes meaning).
- Consumers: `render/hud.cpp` `drawMinimapElement` -> `drawOverviewStructureSymbol` (HUD minimap); `render/renderer.cpp` ~line 216 (2D bird's-eye).
- `src/unbound/config/game_config.hpp:484` `Binding bind_loadout_screen{"N", ""}`; `configs/default.input.cfg` `bind_loadout_screen = N`; `src/unbound/ui/join_prompt.hpp:27` `k_loadout_screen_key_hint = "N"` (tests compare against the constant, not the literal). No hard-coded `SDL_SCANCODE_L` in `src/`; L is unbound in the default input file. Tutorial texts use the `{loadout}` placeholder (real key names), so they follow the binding.
- STATUS "Suits and loadouts": "Loadout screen (N)"; KEYS.md row `bind_loadout_screen` default N, and the tutorial paragraph "F1-F10, N and M are inert ...". The orchestrator updates these docs on landing.

## Design

- No new module, no new dependency edge, no sim, wire or threading change.
- `drawProfilePanel`: add `ImGui::SetNextWindowCollapsed(true, ImGuiCond_Once)` before `Begin`. `ImGuiCond_Once` applies once per run (per ImGui context), whatever `imgui.ini` holds, so every run starts collapsed and an expand by the player holds until the run ends. Position and size keep `ImGuiCond_FirstUseEver`.
- `rimFor` collapses to the darkened fill: delete the `outline` parameter, the function becomes `rimFor(fill)` (or inline it). `k_overview_structure_rim_darken` (0.6, existing) stays the one number.
- Loadout key: change the code default, the default file line, and the hint constant to `L`. `config/default_config_files_test` pins key presence, not values; it stays green.

### Public API sketch

```cpp
// src/unbound/overview/overview_structures.hpp
/// \brief The map's structures that are visible from above, in map order. Built once per map.
/// \detail A structure is included iff `structureFootprint(s).top_z_mm >= sampleGround(map,
///   s.center_x_mm, s.center_y_mm).height_mm`. `fill = s.style.fill_color`; `rim =
///   {fill.r, fill.g, fill.b} * k_overview_structure_rim_darken` with alpha 1, whatever
///   `s.style.outline_color` holds (the flat overviews never draw the authored crease outline).
///   A map without structures yields an empty vector. Pure; cost is one ground sample per
///   structure.
/// \pre map.width_m > 0 && map.depth_m > 0 and at least one layer (sampleGround's own
///   precondition).
[[nodiscard]] OverviewStructures buildOverviewStructures(GameMap const& map);

// src/unbound/render/hud.hpp (drawProfilePanel, Doxygen sentence added)
/// \brief The F3 "Profile" window: ... (unchanged) ...
/// \detail ... (unchanged) ... The window starts collapsed (title bar only) the first time it is
///   drawn in a run; an expand or collapse by the player then holds for the rest of the run.
void drawProfilePanel(HudState const& hud_state, int display_w, int display_h);

// src/unbound/ui/join_prompt.hpp
/// \brief Opens the full loadout editor (app/loadout_screen.hpp), named on the loadout step's
///   aside: the shipped default of bind_loadout_screen.
inline constexpr char const* k_loadout_screen_key_hint = "L";
```

## Acceptance criteria

- `buildOverviewStructures` returns `rim` = darkened fill with alpha 1 for a structure with an authored `outline_color` (any alpha > 0) and for one without; `fill` unchanged.
- HUD minimap and 2D bird's-eye draw no structure rim in the authored outline colour on any map (`tutorial`, `skatepark`, a classic `_t2` map).
- With F3 in a run (2D and 3D backend, with and without an existing `imgui.ini` that has the window expanded), the "Profile" window first appears collapsed; expanding it works and holds until the run ends; the next run starts collapsed again.
- A fresh config dir (seeded from `default`) opens the loadout screen with L, not N; N does nothing by default.
- The join prompt's loadout aside names "L".
- `GameConfig{}.bind_loadout_screen` and `configs/default.input.cfg` agree (the existing default-config test, plus the new test below).
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` green.

## Test contract

- `buildOverviewStructures` (`overview/overview_structures_test.cc`): classes: a structure with `outline_color.a > 0` (rewrite the existing test: rim now equals the darkened fill, not the outline), one with `outline_color.a == 0` (existing test stays), one with a fully transparent fill (rim rgb 0, alpha 1). Assert the relation `rim.rgb == fill.rgb * k_overview_structure_rim_darken` by naming the constant; never write 0.6 in a test.
- Loadout default (`config/` test beside `default_config_files_test`, or `game_config_test.cc`): the parsed `configs/default.input.cfg` `bind_loadout_screen` equals `GameConfig{}.bind_loadout_screen`, and its first name equals `ui::k_loadout_screen_key_hint`. This pins the three spots to agree, not the letter.
- `drawProfilePanel`: ImGui-only, not unit tested; covered by the playtest step.
- Do not test: the darken constant's value, ImGui window flags, imgui.ini content.
- Smoke: none new (no new entry point); `//:smoke` stays green.

## Playtest steps

- P-HUD: `./play` (3D), tutorial or local play on `tutorial`: press F3. Correct: the "Profile" window shows only its title bar at its usual place; the "Player Debug" window shows as before. Click the collapse arrow: it expands with the per-thread tables. F3 off and on again in the same run: it keeps the state you left it in. Restart: collapsed again. Wrong: the window opens expanded over the view.
- P-HUD: local play on `tutorial` and on `skatepark`, 1280x720 and 1920x1080: minimap structures show their fill with a darker edge of the same hue, no bright/neon outlines. Over-corrected: structures lose their edge entirely and merge into the terrain. Same check on the 2D bird's-eye (M in a 2D session).
- P-CFG: fresh config dir (`./play --config-dir /tmp/ub-fresh`): in play L opens the loadout screen, N does nothing; the loadout step's aside reads L.

## Sequencing

1. `overview_structures.{hpp,cpp}` + its test (one commit, builds alone).
2. `hud.cpp`/`hud.hpp` Profile window collapse (one commit).
3. `game_config.hpp`, `configs/default.input.cfg`, `ui/join_prompt.hpp` + the agreement test (one commit).

Steps are independent and disjoint; each builds and tests green alone. Disjoint from PLAN-tutorial-course-tweaks, PLAN-boom-blaster-range-damage, PLAN-attach-hum; shares `game_config.hpp` with PLAN-render-fps-cap (different lines, merge trivially).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
