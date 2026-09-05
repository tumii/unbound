# PLAN-scene-viewer-hud-menus: the scene viewer draws the HUD and every menu on request

Status: in-progress (coder live since 2026-09-05 from main `10ac22b`; PLAN-png-screenshots merged a16dd03; alongside a HUD/minimap/audio fix batch that may touch main.cpp — steps 4–6 first)
Backlog source: docs/backlog/add-hud-and-menus-to-scene-viewer.md
Concept sources: `csvs/unbound - hud.csv` row "modability: almost all elements can be activated/deactivated, positioned, scaled,... from menus ... this config is of course sharable" (why a HUD file is a viewer input); `csvs/unbound - menus.csv` rows "loadouts: select your armor, your equipment, tune it, name it ..." and "options: set your graphic config ... same applies for hud ... and input config" (the two menus the game has today). Developer decisions 2026-09-05: all four screens (config menu, loadout screen, map-select with the funnel panel extracted from main.cpp, connecting), as a plan of its own after PNG.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The art critic judges HUD and menu changes from a scripted, deterministic batch instead of waiting for the developer's in-game screenshots. `tools/scene_viewer` gets `--hud default|<file>` and `--menu config|loadout|map-select|connecting`, drawing exactly the code paths the game draws, because the HUD assembly and the shell's own ImGui panels move out of `main.cpp` into `app/` modules both binaries call ("what the viewer renders is what the game renders"; GUIDELINES "the main loop shall be only minimal orchestration").

## Scope

- In:
  - `app/hud_state.{hpp,cpp}` (new): `hudLinesFromConfig`, `hudKeyLevelsFromActionLevels` (both moved out of `main.cpp` verbatim), `hudKeyLevelsFromInput` (new, for a caller that has a `PlayerInputState` and no key mapper), and `buildHudState(HudStateInput)` — the followed/spectating rule plus the field copies main.cpp does today. `main.cpp` calls it.
  - `app/shell_panels.{hpp,cpp}` (new): the shell's inline ImGui windows moved verbatim — the modal dim backdrop (drawn twice in main.cpp today), the "Connecting" box, the map-select funnel "Loadout" panel, and the "Spawn Here"/"Set Spawn" confirm button. `main.cpp` calls them; behaviour identical.
  - `tools/scene_viewer/scene_script.hpp`: `--hud default|<file>` and `--menu config|loadout|map-select|connecting`.
  - `tools/scene_viewer/scene_viewer.cpp`: a `GameConfig`, a parsed `HudLayout`, key labels, a real `HudState` via `buildHudState` (key levels from the script's `inputForTick`, scripted fps/ping), a per-tick `OverviewFrame` and a per-map `OverviewTerrain` so the default layout's minimap draws, and the four menus through the same functions and the same submission order as main.cpp. Menus are drawn with no mouse/keyboard (nothing is hovered, nothing is clicked).
  - `tools/scene_viewer/scenes/ui_a_hud.sh` .. `ui_e_connecting.sh`: five checked-in batch scripts at the default 1280x720.
  - `scripts/dependency_rules.txt` lines for the viewer's new edges (`tools/scene_viewer -> ui`, `-> render:hud_common`, `-> render:hud_layout`, `-> input`).
  - Smoke test additions (one runs without a GPU: the parse-error exit).
- Out (non-goals and follow-ups):
  - The tutorial checklist panel (`render::drawTutorialPanel`): 2D-course only; the viewer is 3D-only. Follow-up when the viewer grows a `--backend 2d`.
  - The chat overlay, scoreboard, match HUD, respawn countdown, spawn markers, hit marker: they stay in `main.cpp` (they join session buffers the viewer does not have). The scoreboard as a scripted screen is a follow-up.
  - Mouse hover/click simulation in menus; measured fps/ping; a second agent/roster in the viewer.
  - No change to `render/` drawers, `config_menu`, `loadout_screen`, `hud_layout` grammar, KEYS.md, config keys, wire/map formats.
  - `docs/STATUS.md` "Scene viewer" and `docs/ORCHESTRATION.md`'s interim note: the orchestrator updates them on landing.

## Current state

- `tools/scene_viewer/scene_viewer.cpp` (388 lines): `resolveMap`, `resolveLoadout` (reads `UNBOUND_CONFIG_DIR` else `resolveRuntimePath("configs")` only for `--loadout 1..9`), `placeSpawnHeight`, `aimTargetFor`, `cameraPlanFor`; `main` steps `stepWorld` at 100 Hz and, in the `render_tick` lambda, builds `FrameSceneInput` → `buildFrameScene`, then a bare `HudState{has_player_state=false, app_mode=k_playing, show_debug_panel=script.debug_panel}` and calls `renderer->beginFrame(); renderer->drawFrame(scene, hud)`. One throwaway frame runs first when `--debug-panel` is set (ImGui hides a plain `Begin` window on its first frame). `ImGui::GetIO().IniFilename = nullptr`.
- `tools/scene_viewer/scene_script.hpp`: `SceneScript` (`shots_ms`, `actions`, `out_dir`, `map_name`, `suit`, `loadout_index`, `camera`, `distance_mm`, `width=1280`, `height=720`, `spawn`, `debug_panel`); `parseSceneArgs` (every flag but `--debug-panel` takes one value; unknown flag → error string); `inputForTick`.
- `src/unbound/app/main.cpp` (2827 lines), the parts this plan moves:
  - `hudLinesFromConfig(GameConfig const&) -> std::array<std::string, 64>` (lines 152–173), `hudKeyLevelsFromActionLevels(ActionLevels const&) -> HudKeyLevels` (200–215).
  - HUD assembly (2544–2589): `has_player_state = !spectating || followed != nullptr`, `snapshot = followed ? *followed : snapshot`, then `app_mode`, `pending_suit_type`, `fps`, `max_fps = config.max_render_fps`, `timing`, `projectile_count`, `ping`, `layout = &hud_layout`, `keys`, `weapon_keys`, `key_labels`, `hide_melee_slot`, then `overview`/`overview_terrain` pointers after `buildOverviewFrame(OverviewSource{...}, map)`.
  - ImGui submission order after `renderer->beginFrame()` (2030–2470): Connecting box (2032–2041) → dim + `drawConfigMenu` (2049–2065) → dim + `drawLoadoutScreen` (2110–2125) → chat overlay → funnel "Loadout" panel (2263–2367, gated `loadout_panel_shown = !config_menu.open && !loadout_screen.open && !playing && !connecting`, returns its height via `ImGui::GetWindowHeight()` read before `End`) → `render::drawJoinPrompt` (2370–2384) → tutorial panel → "Spawn Here"/"Set Spawn" button (2447–2486, gated `!config_menu.open && !playing && !connecting && respawn_fire_at_ns < 0`, label by `map_edit_mode`, disabled when `!current_selection || !ui::canRequestSpawn(join_funnel)`) → respawn countdown → ... → `renderer->drawFrame(scene, hud_state)` (2803).
  - Callbacks the panel/button use: `request_team(std::uint8_t)`, `request_auto_team()`, `request_spectate()`, `choose_loadout(Loadout const&)`, `confirm_respawn(Vec3d point, Vec3d direction)`.
- `src/unbound/render/view_state.hpp`: `AppMode { k_connecting, k_playing, k_birds_eye_select_spawn, k_birds_eye_select_direction }`, `HudState` (fields above; non-owning `layout`/`overview`/`overview_terrain`), `HudKeyLevels`, `HudKeyLabels`, `HudWeaponKeyLabels`, `NetworkPing`, `PhysicsTickTiming`.
- `src/unbound/render/hud_layout.hpp`: `parseHudLayout(std::array<std::string, 64>) -> HudLayout`; `defaultHudLines()`. `GameConfig{}`'s `hud_element_1..15` already default to the same default layout (game_config.hpp:283–288).
- `src/unbound/config/game_config.hpp`: `parseGameConfigDomain(ConfigSection, std::string const& text, GameConfig const& base) -> DomainParseResult{config, warnings, errors}`, `loadGameConfigFromDomains(dir)`, `max_render_fps = 240.0`.
- `src/unbound/app/hud_weapon_keys.hpp`: `hudWeaponKeyLabels(GameConfig)`, `hudKeyLabels(GameConfig)`. `app/config_menu.hpp`: `ConfigMenuState`, `openConfigMenu(menu, config_dir)`, `drawConfigMenu(menu, config, hud_errors, out_open_hud_browser)`. `app/loadout_screen.hpp`: `LoadoutScreen`, `openLoadoutScreen(screen, config)`, `drawLoadoutScreen(screen, config, config_dir, on_select)`. `app/loadout_config.hpp`: `loadoutFromConfig`, `loadoutName`, `installLoadoutChoices`.
- `src/unbound/ui/join_flow.hpp`: `JoinFunnel{team_count, team, loadout_confirmed, has_body, watching, auto_pending}`, `joinStage`, `canRequestSpawn`, `suitAllowedForTeam`; `ui/join_prompt.hpp`: `joinPromptFor`, `spawnPickPromptFor`, the `k_*_hint` strings; `ui/funnel_dialog_layout.hpp`: `joinPromptAnchorY(shown, panel_h, margin, margin)`; `render/hud_common.hpp`: `drawJoinPrompt(prompt, window_width, anchor_top_y)`; `render/view_tuning.hpp`: `k_loadout_panel_margin_px = 16`, `k_funnel_dialog_width_px = 320`.
- `src/unbound/physics/overview.hpp`: `buildOverviewFrame(WorldState const&, GameMap const&, std::optional<std::uint64_t> viewer_agent_id)`; `src/unbound/world/overview_terrain.hpp`: `buildOverviewTerrain(map, cols, rows)`, `k_overview_terrain_cells = 48` (main.cpp:447 passes it for both).
- `render/renderer_api.hpp` `FrameScene`: `app_mode` drives the 3D backend's static map-select camera (`render/view_cameras.hpp:73`), `show_spawn_zones`/`spawn_zone_team` the zone overlay. `buildFrameScene` copies `app_mode` through; `show_spawn_zones` is a caller-set field.
- `scripts/dependency_rules.txt` lists the viewer's allowed edges (`app, config, core, physics, platform, render:api, render:backend_3d, render:view_tuning, testing, world`); `app -> *`.
- STATUS.md "Scene viewer" describes the CLI; ISSUES.md "scene_viewer follow-ups" (d) `k_tick_ms` twice — untouched here.

## Design

### Modules and dependency direction

- `app/hud_state` (`cc_library hud_state`, deps `//src/unbound/config`, `//src/unbound/input:keymap`, `//src/unbound/physics:types`, `//src/unbound/render:api`; `render:api` already exports `hud_layout.hpp`). `app` may depend on everything; nothing new below `app`.
- `app/shell_panels` (`cc_library shell_panels`, deps `:loadout_config`, `//src/unbound/config`, `//src/unbound/core`, `//src/unbound/physics:types`, `//src/unbound/render:view_tuning`, `//src/unbound/ui:join_flow`, `//src/unbound/ui:join_prompt`, `@imgui`). Exact `ui` target names: read `src/unbound/ui/BUILD.bazel`; use whichever targets export `join_flow.hpp` and `join_prompt.hpp`.
- `tools/scene_viewer` gains deps `//src/unbound/app:hud_state`, `:shell_panels`, `:config_menu`, `:loadout_screen`, `:hud_weapon_keys`, `//src/unbound/render:hud_common`, `//src/unbound/render:hud_layout`, `//src/unbound/ui:<join_flow>`, `<join_prompt>`, `<funnel_dialog_layout>`, `//src/unbound/physics:overview`, `//src/unbound/world:overview_terrain`. New package edges, each added to `scripts/dependency_rules.txt` under the existing `tools/scene_viewer` block: `tools/scene_viewer -> ui`, `tools/scene_viewer -> render:hud_common`, `tools/scene_viewer -> render:hud_layout`. (`physics`, `world`, `app` edges already exist.) Still never `net`/`serve`.
- Threads: none. Everything runs on the render thread of each binary with values already owned there.
- Data/algorithm split: `HudStateInput` is a leaf data struct in `hud_state.hpp`; `buildHudState` pure. `shell_panels` is ImGui immediate-mode drawing; its inputs are plain values plus `std::function` callbacks (the shell binds its lambdas, the viewer passes no-ops).

### Viewer behaviour

- `SceneScript` gains `std::string hud_source;` (empty = no HUD layout; `"default"`; else a file path) and `enum class SceneMenu { k_none, k_config, k_loadout, k_map_select, k_connecting } menu = SceneMenu::k_none;`.
- Config: the viewer holds one `GameConfig config`. It is `GameConfig{}` (compiled-in defaults), except when `--loadout 1..9` is given, in which case it is the `loadGameConfigFromDomains(config_dir)` load that `resolveLoadout` already does (hoist that load so both uses share one object). `config_dir` = `UNBOUND_CONFIG_DIR` if set and non-empty, else `resolveRuntimePath("configs")` (the existing rule, hoisted into a `resolveConfigDir()` helper). Menus and HUD read this `config`.
- HUD layout: `hud_source == ""` → `HudState::layout = nullptr` (draws nothing, as today). `"default"` → `parseHudLayout(hudLinesFromConfig(GameConfig{}))`. A path → read the file; `parseGameConfigDomain(ConfigSection::k_hud, text, GameConfig{})`; `hudLinesFromConfig(result.config)`; `parseHudLayout`. Unreadable file → `scene_viewer: cannot read hud file '<path>'` on stderr, exit 2 (before SDL init). Parse errors of individual lines are printed as `[hud] line N: <message>` (same text as main.cpp's `logHudLayoutErrors`) and the rest of the layout draws; not fatal, same as the game.
- HudState per tick, through `buildHudState`:
  - `snapshot` = the scripted agent, `spectating = false`, `followed = nullptr` → `has_player_state = true` (today's `false` goes away: the layout's bars/weapons need a body).
  - `app_mode` per `menu`: `k_map_select` → `AppMode::k_birds_eye_select_spawn`; `k_connecting` → `AppMode::k_connecting`; else `k_playing`. The same value goes into `FrameSceneInput::app_mode`.
  - `pending_suit_type = script.suit`; `fps = k_scripted_fps = 120.0`; `max_fps = config.max_render_fps`; `timing = {}`; `projectile_count = world.projectiles.size()`; `ping = {available = true, rtt_ms = k_scripted_ping_ms = 25.0}` (engineering choice: a readable, non-alarm readout, so the `fps`/`ping` elements render a number; both constants live in `scene_viewer.cpp`).
  - `keys = hudKeyLevelsFromInput(input)` for the tick's `PlayerInputState`.
  - `weapon_keys = hudWeaponKeyLabels(config)`, `key_labels = hudKeyLabels(config)` (computed once).
  - `hide_melee_slot = false`; `show_debug_panel = script.debug_panel`.
  - `overview = &overview_frame` where `overview_frame = buildOverviewFrame(world, map, world.agents.front().agent_id)` built each rendered tick (only when a layout is set; otherwise nullptr); `overview_terrain = &overview_terrain`, built once after the map loads with `buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells)`.
- Menus, submitted between `beginFrame` and `drawFrame` in main.cpp's order:
  - `k_connecting`: `drawConnectingBox("scene_viewer", 0, width, height)` (host string and port are display-only text).
  - `k_config`: once before the loop `openConfigMenu(&config_menu, config_dir)`; per frame `drawModalDim()` then `drawConfigMenu(&config_menu, &config, hud_layout.errors, &dummy_bool)`. Note `openConfigMenu` lists the files of `config_dir`, so the visible "load" combos depend on that directory: batch scripts that must be identical across machines set `UNBOUND_CONFIG_DIR` to an empty scratch directory (the checked-in `ui_b_config_menu.sh` does this).
  - `k_loadout`: once `openLoadoutScreen(&loadout_screen, config)`; per frame `drawModalDim()` then `drawLoadoutScreen(&loadout_screen, &config, config_dir, no_op)`.
  - `k_map_select`: `JoinFunnel funnel{}` (team_count 0, no team → stage `k_pick_team`, the first screen a player sees). Per frame: `float panel_h = drawFunnelPanel(funnel, config, defaultLoadout(script.suit), width, no_op_actions)`; `drawJoinPrompt(spawnPickPromptFor(joinStage(funnel), false, false), width, joinPromptAnchorY(true, panel_h, k_loadout_panel_margin_px, k_loadout_panel_margin_px))`; `drawSpawnConfirmButton(std::nullopt, canRequestSpawn(funnel), false, width, height, no_op)` (disabled button, as in the game before a team is picked). `FrameScene`: `show_spawn_zones = !map.spawn_zones.empty()`, `spawn_zone_team = 0`; the agent stays in the world (the game shows the map with the ego absent, but the viewer keeps its one agent so the scripted state is not lost; acceptable and documented in the script's `--menu` help).
  - The throwaway first frame (today only for `--debug-panel`) runs when `script.debug_panel || script.menu != SceneMenu::k_none`: every menu is an `ImGui::Begin` window. The funnel panel's height is read one frame stale (as in the game), so a second throwaway frame is not needed: the join prompt on the first real frame uses the height the throwaway frame measured.
- Determinism: no wall clock, no measured values, no ImGui input; `IniFilename` stays null. Two runs of one script are byte-identical.
- `main.cpp` after the move: calls `hudLinesFromConfig`, `hudKeyLevelsFromActionLevels`, `buildHudState`, `drawModalDim`, `drawConnectingBox`, `drawFunnelPanel`, `drawSpawnConfirmButton` from the new headers; the moved blocks and their comments are deleted there (the comments travel with the code). No behaviour change in the game — the reviewer checks the diff is a move.
- Numbers: `k_scripted_fps = 120.0`, `k_scripted_ping_ms = 25.0` (engineering choice, above); `1280x720` default (existing `SceneScript`); `k_overview_terrain_cells = 48` (existing); all layout pixels from `render/view_tuning.hpp` (existing).

### Public API sketch

`src/unbound/app/hud_state.hpp`

```cpp
#pragma once
#include <array>
#include <string>
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/render/view_state.hpp"

// The HUD half of a frame's render input (render/view_state.hpp's HudState), factored out of
// main.cpp's render loop next to app/frame_scene.hpp so tools/scene_viewer builds the same
// HudState the game does from plain values. GUIDELINES "the main loop shall be only minimal
// orchestration."
namespace unbound::app {

/// \brief The `hud` domain's 64 lines, off `config` in order (`hud_element_1` at index 0 ..
///   `hud_element_64` at index 63) -- what `render::parseHudLayout` takes. Pure.
[[nodiscard]] std::array<std::string, 64> hudLinesFromConfig(GameConfig const& config);

/// \brief This frame's `HudKeyLevels` off the sampled `ActionLevels`, for the `keymap` HUD
///   element -- render:api may not depend on `input`, so this is the one place the two
///   vocabularies cross.
/// \detail Field by field: `move_left/right/forward/back`, `jump`, `ski`, `jet`, `attach` read
///   `InputAction::k_move_left/k_move_right/k_move_forward/k_move_back/k_jump/k_ski/k_jet/
///   k_attach`. Every other action is ignored. Pure.
[[nodiscard]] HudKeyLevels hudKeyLevelsFromActionLevels(ActionLevels const& levels);

/// \brief `HudKeyLevels` off a `PlayerInputState`, for a caller that drives the sim without the
///   key mapper (tools/scene_viewer's scripted input).
/// \detail `move_left/right/forward/back` copy the same-named fields; `jump = jump_pressed`,
///   `ski = ski_held`, `jet = jet_held`, `attach = attach_held`. `thrust_z`, `dash_pressed`, fire/
///   throw/switch edges and the view angles have no key cap and are ignored. A default-constructed
///   input yields all-false levels. Pure.
[[nodiscard]] HudKeyLevels hudKeyLevelsFromInput(PlayerInputState const& input);

/// \brief Everything `buildHudState` needs. Pointer members are non-owning and may be null; the
///   caller keeps what they point at alive through the frame's `drawFrame`, exactly as
///   `HudState`'s own non-owning members require.
struct HudStateInput {
    /// The ego's own authoritative snapshot (stale or bodiless is fine; see `spectating`).
    PlayerState snapshot;
    /// True while the local player is a spectator (no body of its own, by choice or funnel).
    bool spectating = false;
    /// The agent a spectator follows this frame, or null (free-flying or not spectating).
    PlayerState const* followed = nullptr;
    AppMode app_mode = AppMode::k_playing;
    SuitType pending_suit_type = SuitType::k_light;
    double fps = 0.0;
    double max_fps = 240.0;
    PhysicsTickTiming timing;
    int projectile_count = 0;
    NetworkPing ping;
    render::HudLayout const* layout = nullptr;
    HudKeyLevels keys;
    HudWeaponKeyLabels weapon_keys;
    HudKeyLabels key_labels;
    bool hide_melee_slot = false;
    bool show_debug_panel = true;
    OverviewFrame const* overview = nullptr;
    OverviewTerrain const* overview_terrain = nullptr;
};

/// \brief Builds a frame's `HudState` from `input`.
/// \detail The one rule beyond field copies is whose state the per-player panels show:
///   `has_player_state = !input.spectating || input.followed != nullptr` and `snapshot =
///   input.followed ? *input.followed : input.snapshot` (a bodiless spectator never shows the
///   ego's stale bars: the followed agent's own state, or nothing while free-flying). Every other
///   `HudState` field is the same-named `input` field, pointers copied as-is (null stays null).
///   `gameplay_hud`, `aim_hud`, `world_hud` and `viewer_heading_yaw_override` are left at their
///   defaults -- each backend's `drawFrame` fills them from the `FrameScene`, not the caller.
///   Pure.
[[nodiscard]] HudState buildHudState(HudStateInput const& input);

}  // namespace unbound::app
```

`src/unbound/app/shell_panels.hpp`

```cpp
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/ui/join_flow.hpp"

// The shell's own ImGui windows that are neither a HUD layout element nor a menu module of
// their own: the modal dim backdrop, the connecting box, the map-select funnel panel and the
// spawn confirm button. Moved verbatim out of main.cpp so tools/scene_viewer submits the same
// windows the game does. Every function here submits ImGui windows and must be called between
// the renderer's beginFrame and drawFrame, on the render thread, with an ImGui frame open.
namespace unbound::app {

/// \brief Submits the full-viewport, input-transparent black backdrop at alpha 120/255 the
///   modal menus (settings, loadout screen) sit on.
/// \detail One window named `##modal_dim`; call at most once per frame (a second call draws a
///   darker backdrop). Reads `ImGui::GetIO().DisplaySize` for its size.
void drawModalDim();

/// \brief Submits the centred "Connecting to <host>:<port> ..." auto-sized box shown while
///   `AppMode::k_connecting`.
/// \pre window_width > 0 && window_height > 0.
void drawConnectingBox(std::string const& host, std::uint16_t port, int window_width,
                       int window_height);

/// \brief What the funnel panel's buttons do. Each may be empty (`std::function` unset) --
///   the button then draws but a click is a no-op (tools/scene_viewer).
struct FunnelPanelActions {
    std::function<void(std::uint8_t team)> request_team;
    std::function<void()> request_auto_team;
    std::function<void()> request_spectate;
    std::function<void(Loadout const&)> choose_loadout;
};

/// \brief Submits the map-select "Loadout" panel: heading (the funnel stage's own prompt title,
///   or "NEXT SPAWN" for a complete funnel), the team buttons (`F1: play` for a teamless mode,
///   `F<n>: team <n>` for 1..team_count, plus `Auto (F5)` when team_count > 0), the spectate
///   button, a separator, and the nine saved loadouts (`<i>: <loadoutName(config, i)>
///   (<suit>)`, each disabled until a team is picked or when `suitAllowedForTeam` refuses).
/// \detail Anchored by its top-right corner at (`window_width - k_loadout_panel_margin_px`,
///   `k_loadout_panel_margin_px`), fixed width `k_funnel_dialog_width_px`, title "Loadout",
///   `ImGuiWindowFlags_NoResize`. The selected team/auto/spectate/loadout button is tinted
///   (0.20, 0.55, 0.90); "selected loadout" means `funnel.loadout_confirmed` and
///   `pending_loadout`'s suit and weapons equal that row's. Returns the panel window's height
///   in pixels as ImGui reports it for THIS frame's window (one frame stale, the standard
///   immediate-mode pattern; 0 on the very first frame the window exists) -- the caller passes
///   it to `ui::joinPromptAnchorY`. The caller decides whether to call this at all (main.cpp's
///   `loadout_panel_shown` gate).
/// \pre window_width > 0.
float drawFunnelPanel(ui::JoinFunnel const& funnel, GameConfig const& config,
                      Loadout const& pending_loadout, int window_width,
                      FunnelPanelActions const& actions);

/// \brief Submits the bottom-centre confirm button of the map-select screen: "Set Spawn" when
///   `map_edit_mode`, else "Spawn Here"; disabled unless `selection` is set and
///   `can_request_spawn`; a click calls `confirm(*selection)`.
/// \detail Window "Respawn", auto-resized, no title bar, anchored bottom-centre at
///   `window_height - k_loadout_panel_margin_px`, button width 160. `confirm` may be empty (then
///   a click is a no-op). The caller decides whether to call this at all (main.cpp's gate).
/// \pre window_width > 0 && window_height > 0.
void drawSpawnConfirmButton(std::optional<Slice> const& selection, bool can_request_spawn,
                            bool map_edit_mode, int window_width, int window_height,
                            std::function<void(Slice const&)> const& confirm);

}  // namespace unbound::app
```

`tools/scene_viewer/scene_script.hpp` (additions)

```cpp
/// \brief Which of the game's screens `--menu` puts on top of the scene.
/// \detail `k_config`: the settings menu (app/config_menu) over a dim backdrop; `k_loadout`: the
///   loadout screen (app/loadout_screen) over a dim backdrop; `k_map_select`: the game's join
///   screen -- bird's-eye camera (`AppMode::k_birds_eye_select_spawn`), spawn zones, the funnel
///   "Loadout" panel at its first stage (no team picked), the join prompt and the disabled spawn
///   confirm button; `k_connecting`: `AppMode::k_connecting` with the "Connecting to ..." box.
///   Menus receive no input: nothing is hovered or clicked.
enum class SceneMenu { k_none, k_config, k_loadout, k_map_select, k_connecting };

struct SceneScript {
    // ... existing fields ...
    /// `--hud default|<file>`: empty = no HUD layout (only fps/ping-free bare frame, as before);
    /// "default" = the compiled-in default layout (`GameConfig{}`'s hud lines); otherwise a path
    /// to a `hud` domain config file (the `default.hud.cfg` format), stored as-is, read by
    /// scene_viewer.cpp, never here.
    std::string hud_source;
    SceneMenu menu = SceneMenu::k_none;
};
```

`parseSceneArgs` grammar additions: `--hud <value>` (any non-empty value; `default` is the keyword, anything else a path), `--menu config|loadout|map-select|connecting` (unknown value → `"unknown --menu '<value>'"`); both take exactly one value (missing → the existing `'<flag>' needs a value`); a repeated flag: last wins (existing behaviour for scalar flags). `--menu none` is not accepted (absent = none).

### Scene scripts (checked in, `tools/scene_viewer/scenes/`)

Each is the existing `thruster_*.sh` shape (bash, `set -euo pipefail`, `cd` to the repo root, `out="${1:-/tmp/unbound_sv/<name>}"`, runs the already-built binary), 1280x720:

- `ui_a_hud.sh`: `--hud default --suit medium --camera first --do jet:400@0,move:f:400@0 --at 300` (HUD over a first-person view with jet and forward caps lit, weapons rows, bars, minimap).
- `ui_b_config_menu.sh`: `UNBOUND_CONFIG_DIR="$(mktemp -d)"` exported, `--hud default --menu config --at 0`.
- `ui_c_loadout_screen.sh`: `--menu loadout --at 0`.
- `ui_d_map_select.sh`: `--map testbed --menu map-select --at 0`.
- `ui_e_connecting.sh`: `--menu connecting --at 0`.

## Acceptance criteria

- `app/hud_state.{hpp,cpp}` and `app/shell_panels.{hpp,cpp}` exist with the sketched signatures and Doxygen; `main.cpp` no longer defines `hudLinesFromConfig`, `hudKeyLevelsFromActionLevels`, the inline HudState block, the two dim backdrops, the Connecting box, the funnel panel or the spawn confirm button, and calls the new functions instead; `main.cpp` shrinks by at least 150 lines.
- The game's map-select screen, settings menu, loadout screen and connecting box are pixel-identical to before (playtest 1) and every button still does what it did (playtest 2).
- `scene_viewer --hud default --at 0` draws the default layout's elements (bars, weapons, keymap caps, fps `120`, ping `25 ms`, minimap with terrain) over the scene; `--hud <file>` draws that file's layout; `--hud <missing file>` exits 2 with a message naming the path.
- `--menu config`, `--menu loadout`, `--menu map-select`, `--menu connecting` each render the respective screen on the very first `--at` (no blank first frame); `--menu bogus` exits 2 with `unknown --menu 'bogus'`.
- `--menu map-select` shows the bird's-eye camera, the spawn zones of a map that has them (`testbed`), the "Loadout" panel with "CHOOSE YOUR TEAM", the join prompt below it, and a disabled "Spawn Here" button.
- Two runs of each `ui_*.sh` script into two directories are byte-identical.
- `scripts/dependency-graph.sh --check` passes with the three new rule lines; `bazel query 'somepath(//tools/scene_viewer:scene_viewer, //src/unbound/net)'` stays empty.
- `bazel test //...` green; pre-commit hook passes.

## Test contract

`app/hud_state_test.cc` (new):
- `hudLinesFromConfig`: a config with `hud_element_1 = "a"`, `hud_element_37 = "b"`, `hud_element_64 = "c"` → indices 0, 36, 63 equal those, every other index equals `GameConfig{}`'s corresponding default. `GameConfig{}` → exactly `render::defaultHudLines()`.
- `hudKeyLevelsFromActionLevels`: all-false levels → all-false; each of the eight actions set alone → only its field true; an unrelated action (`k_fire`) set → all-false.
- `hudKeyLevelsFromInput`: `PlayerInputState{}` → all-false; each of the eight fields set alone → only its level true; `thrust_z = 1`, `dash_pressed = true` → all-false.
- `buildHudState`: classes (a) `spectating=false, followed=nullptr` → `has_player_state=true`, `snapshot == input.snapshot` (compare `agent_id`/`position`); (b) `spectating=true, followed=nullptr` → `has_player_state=false`; (c) `spectating=true, followed=&other` → `has_player_state=true`, `snapshot.agent_id == other.agent_id`; (d) `spectating=false, followed=&other` → `snapshot.agent_id == other.agent_id` (followed wins whenever set). Pass-through: `app_mode`, `fps`, `max_fps`, `projectile_count`, `ping.available/rtt_ms`, `hide_melee_slot`, `show_debug_panel`, `keys`, and the three pointers (same address; null stays null). Defaults left alone: `gameplay_hud == false`, `aim_hud == false`, `world_hud == false`, `viewer_heading_yaw_override == nullopt`.
- Must not test: `HudState`'s drawing, the exact default layout text, the key-label strings (covered by `hud_weapon_keys_test`).

`app/shell_panels`: ImGui drawers with no pure core; no unit test (needs an ImGui context and a font atlas). Covered by the viewer smoke test and playtest 1–2. The reviewer verifies the move is verbatim.

`tools/scene_viewer/scene_script_test.cc` (additions):
- `--hud default` → `hud_source == "default"`; `--hud /x/y.hud.cfg` → that string; no `--hud` → empty; `--hud` as the last token → error containing `--hud`.
- `--menu config|loadout|map-select|connecting` → the matching `SceneMenu`; none → `k_none`; `--menu none`, `--menu Config` → error `unknown --menu '...'`; `--menu` last → needs-a-value error.
- Must not test: file reading (the parser stores the path only).

`tools/scene_viewer/scene_viewer_smoke_test.cc` (additions):
- `--out D --menu bogus --at 0` → exit 2 (runs without a GPU: parsing precedes SDL init; must not be skipped).
- `--out D --hud <nonexistent path> --at 0` → exit 2 (also GPU-free: the file is read before SDL init).
- `--out D --hud default --menu map-select --map testbed --at 0` → exit 0 and `D/0.png` non-empty with the PNG signature; skip on exit 3. (Needs `//maps:testbed_fpsmap` as `data` and the viewer resolves `maps/testbed.fpsmap` through `resolveRuntimePath` — check how `scene_viewer_smoke_test` or `testbed_map_test` supplies runfiles; if the runtime path cannot be resolved under `bazel test`, use `--map <runfile path to testbed.fpsmap>` since `--map` accepts a `.fpsmap` path directly.)
- Determinism test: reuse the existing two-run comparison with `--hud default --menu config` (with `UNBOUND_CONFIG_DIR` set to a fresh temp dir in the spawned environment).

Smoke scenario (end to end, playtest 3): run all five `ui_*.sh` scripts, view the five PNGs.

## Playtest steps

1. **The game is unchanged.** `./play` on `testbed`: the join screen (panel top-right with "CHOOSE YOUR TEAM", "F1: play", spectate button, nine greyed loadouts; prompt beneath; "Spawn Here" greyed at bottom centre), then Esc-menu (`bind_open_menu`) with its dim backdrop, then N (loadout screen) with its dim backdrop. Each looks exactly as before this plan (compare with a pre-merge build if in doubt). Wrong: a window moved, a backdrop missing or doubled (darker), a label changed.
2. **Buttons still act.** On the join screen click "F1: play" (tint moves), click loadout 2 (tint moves, prompt advances), click "Spawn Here" (countdown starts). `./play --connect 127.0.0.1` with nothing listening: the centred "Connecting to 127.0.0.1:<port> ..." box shows. Wrong: any click without effect.
3. **Viewer screens.** Outside the sandbox, `bazel build //tools/scene_viewer //maps:all` then run `tools/scene_viewer/scenes/ui_a_hud.sh` .. `ui_e_connecting.sh`. `ui_a`: first-person view with the default HUD; jet and forward caps lit, fps `120`, ping `25 ms`, minimap top-right with terrain shading and the viewer's dot. `ui_b`: settings menu on a dim backdrop, every domain tab present, no HUD-file error line. `ui_c`: loadout screen with nine rows. `ui_d`: overhead testbed with spawn zones, the panel, the prompt, the greyed button. `ui_e`: the connecting box. Wrong: a blank first frame (the ImGui first-frame hide), a menu drawn under the HUD, a panel at the wrong corner, a HUD element missing that the game shows in the same state.
4. **Determinism.** Run `ui_b_config_menu.sh /tmp/a` and `/tmp/b`; `cmp /tmp/a/0.png /tmp/b/0.png` prints nothing.

## Sequencing

1. `app/hud_state.{hpp,cpp}` + BUILD target + `hud_state_test.cc`; nothing calls it yet. Green.
2. `main.cpp` switches to `hud_state` (delete the moved helpers and the inline block). Build, `./play` sanity (playtest 1 partial).
3. `app/shell_panels.{hpp,cpp}` + BUILD target; then `main.cpp` switches to it (four sites). Build, playtest 1–2.
4. `scene_script.hpp/.cpp`: `SceneMenu`, `hud_source`, `menu`, parser, tests. Green.
5. `scene_viewer.cpp`: `resolveConfigDir`, one `GameConfig`, HUD layout resolution (+ exit 2 on unreadable file), `buildHudState`, overview frame/terrain, menus in main.cpp's order, throwaway-frame gate; `tools/scene_viewer/BUILD.bazel` deps; `scripts/dependency_rules.txt` three lines; smoke test additions. `bazel test //tools/scene_viewer/...`, `scripts/dependency-graph.sh --check`.
6. Five `ui_*.sh` scripts. `bazel test //...`.

Parallelism: steps 1–3 touch `main.cpp` and `app/BUILD.bazel` and cannot run alongside another plan that edits them; steps 4–6 touch only `tools/scene_viewer/` and the rules file. Must start after PLAN-png-screenshots has merged (shared `scene_viewer.cpp` output line and smoke test).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (`k_scripted_fps`/`k_scripted_ping_ms` engineering choice stated; the rest existing constants).
- [x] No new dependency edge violates MAP.md; no include cycle (`app` → everything is allowed; viewer's three new package edges are listed for the rules file; still no `net`/`serve`).
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched; the viewer's `stepWorld` loop is unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not checked by the planner: the exact `ui` BUILD target names (the coder reads `src/unbound/ui/BUILD.bazel`); whether `maps/testbed.fpsmap` resolves under `bazel test` runfiles for the new smoke case (fallback given in the test contract); whether the funnel panel's stale-height rule leaves the join prompt correctly placed on the first real frame after one throwaway frame (playtest 3 catches it; if not, run two throwaway frames when `menu == k_map_select` and say so in the code comment).
