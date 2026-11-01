# PLAN-spawn-funnel-4-column: draw the three-panel column on the spawn screen

Status: ready
Pair: normal
Backlog source: none; the developer's request quoted in `docs/plans/PLAN-spawn-funnel-1-model.md` ("Source request"), part 4 of 5 (series table and the developer's decisions there).
Concept sources: as plan 1.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Needs plans 1, 2 and 3 merged.

## Goal

The player sees what the funnel wants next: on the spawn screen the right-hand column holds three fixed panels, SELECT TEAM, SELECT LOADOUT and SELECT SPAWN, each at full brightness while it is the step to take, at 60 % while it is not reachable yet, and (SELECT TEAM only) at 20 % once done, clickable to change the team. While a team is being chosen, the compact scoreboard covers the lower two panels and hovering a team lights its spawn zones on the dimmed map. This replaces today's single "Loadout" window and the join prompt under it.

## Scope

- In: `app/shell_panels` drawing the column (replacing `drawFunnelPanel`); `app/main.cpp` wiring it (view, actions, hover, scoreboard, Settings) and no longer drawing the old panel, the join prompt or its "Spawn Here"/"Set Spawn" button; `auto_close_spawn_screen` in the menu's live-apply list; `tools/scene_viewer`'s `--menu map-select` drawing the column, with a stage and hover flag for screenshots.
- Out: shell behaviour (plan 2); deleting the now-unused prompt code (`render::drawJoinPrompt`, `ui::joinPromptAnchorY`, `PanelActions::confirm_remembered_spawn`: plan 5); the SPAWN NOW button and spawn countdown (unchanged); the 3D/2D map view's size (the column keeps `k_funnel_dialog_width_px`, so `k_funnel_dialog_reserved_width_px` and the map's fit are unchanged).

## Current state

- `app/shell_panels.{hpp,cpp}`: `FunnelPanelActions`, `drawFunnelPanel` (one auto-height "Loadout" window top-right: team block, loadout list, Settings), `drawCentredText`.
- `app/main.cpp` ~1615-1673: `loadout_panel_shown = !config_menu.open && !loadout_screen.open && !playing && !connecting`; `drawFunnelPanel`; then `drawJoinPrompt` with a `SpawnConfirmSpec` ("Spawn Here"/"Set Spawn", `confirm_remembered_spawn`), anchored by `ui::joinPromptAnchorY`. `next_panel_actions` is the `shell::PanelActions` the shell reads next frame. `open_settings_menu` is the Settings callback; `openLoadoutScreen(&loadout_screen, config)` opens the L editor; the tutorial gate for the editor is `tutorial_view.gates.loadout_screen || tutorial_view.completed` (~1479).
- `app/config_menu.cpp` `fieldAppliesLive`: the game-domain keys that apply live (`kill_cam`, ...).
- `tools/scene_viewer/scene_viewer.cpp` ~896-912: `--menu map-select` draws `drawFunnelPanel` + `drawJoinPrompt` for a default `JoinFunnel`; `scene_script.{hpp,cpp}` parse `--menu`.
- From plans 1-3: `ui/funnel_panels.hpp` (`funnelPanels`, `panelAlpha`, titles, `owedPanel`, `suitCountFor`, `suitCountText`, `suitLetter`, `spawnPanelText`, `compactScoreboardColumns`, `funnelColumnLayout`), `shell::funnelPanelsOf`, `PanelActions::open_team_panel` / `hovered_team`, `SceneOverlays::scoreboard` filled while SELECT TEAM is active, `render::drawScoreboardIn`.

## Design

### `app/shell_panels`

`drawFunnelPanel` and `FunnelPanelActions` are replaced by the declarations below. `k_funnel_auto_button_w_px` goes. Deps of `:shell_panels` add `//src/unbound/ui:funnel_panels` and `//src/unbound/world:color_palette`; `//src/unbound/ui:join_prompt` stays (key hints).

Drawing rules (`drawFunnelColumn`):
- Each panel is its own ImGui window `"##funnel_team"`, `"##funnel_loadout"`, `"##funnel_spawn"` at its `layout` rect (`SetNextWindowPos`/`SetNextWindowSize`, `ImGuiCond_Always`), flags NoTitleBar, NoResize, NoMove, NoCollapse, NoSavedSettings, NoScrollbar, NoScrollWithMouse; background alpha `k_join_prompt_bg_alpha`'s value 0.72 (named `k_funnel_panel_bg_alpha` in shell_panels.cpp: the prompt's backdrop it replaces). The whole window draws under `ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ui::panelAlpha(state))`.
- A k_locked or k_done panel draws only its title (`ui::k_*_panel_title`) centred in the rect at 2x the font size (`k_panel_title_font_scale = 2.0F`, the SPAWN NOW label's scale). A k_locked window adds `ImGuiWindowFlags_NoInputs`. A k_done team panel covers its rect with one `InvisibleButton`; a click calls `actions.open_team_panel`.
- Glow (the "currently active" choice): button fill, hover and active colours set to the glow fill, text colour `k_glow_text = (0.06, 0.06, 0.08, 1)`. Glow fill: a team button's team effect colour (`paletteTeam(palette, team).effect`, opaque); every other glowing button `k_glow_fill = (0.92, 0.92, 0.92, 1)`.
- Team panel, active: one full-width button per team, height 36, inside the panel padding 8 and row gap 4 (plan 1 numbers): label `teamDisplayName(team) + "  (F<n>)"`, n = team; a teamless mode has one button `teamDisplayName(k_merc_team) + "  (F1)"` for team 0. It glows iff `!funnel.watching && funnel.team == team`. `ImGui::IsItemHovered()` on a team button reports that team; no team button hovered reports nullopt (once per frame, through `actions.hovered_team`). Below, one row of height 28: with teams, `"AUTO  (" + ui::k_auto_team_key_hint + ")"` and the spectate button at half width each (half = (inner width - item spacing) / 2); teamless, the spectate button alone at full width. AUTO glows while `funnel.auto_pending`; spectate glows while `funnel.watching`; its label is `"SPECTATE  (" + ui::k_spectate_key_hint + ")"`, or `"FORFEIT  (...)"` with the same key when `ui::isLocalDuelist(match)` (`spectateActionWord`, upper-cased).
- Loadout panel, active: rows i = 1..9, height 26, gap 4: a button `std::to_string(i) + "  " + loadoutName(config, i)` of width inner width - 16 - 56 - 2 x item spacing; then on the same line the suit letter (`ui::suitLetter`, 16 px column, centred) and the readout (`ui::suitCountText(suit_counts[suit])`, 56 px column, right-aligned). The row is disabled (greyed, not clickable) while `!suit_open[suit]` and while no team is picked. It glows iff `funnel.loadout_confirmed && selected_loadout == i`. Under the rows a full-width button height 28 `"EDIT LOADOUTS  (" + edit_key + ")"`, disabled while `!edit_loadouts_enabled`, calling `actions.open_loadout_editor`.
- Spawn panel, active: `spawn_text` centred, wrapped at the inner width.
- Nag: while `nag_panel` is set and `nag_blink_on` is false, that panel's window draws a 3 px border in `k_banner_alert_color` (the colour of today's step prompt), inside its rect, at full alpha (drawn after popping the style alpha).
- Settings: a full-width button `"Settings"` in `layout.settings`, its own window `"##funnel_settings"` (same flags, no background), always full alpha, calling `actions.open_settings`.

### `app/main.cpp`

- Gate: the column draws exactly when the old panel did (`!config_menu.open && !loadout_screen.open && !playing && !connecting`). So L from the spawn screen hides the column under the editor and closing L shows it again with the edited loadouts (`loadoutFromConfig` reads the live config).
- Inputs: `panels = shell::funnelPanelsOf(shell.funnel, session)`; `layout = ui::funnelColumnLayout({ui_w - k_loadout_panel_margin_px, k_loadout_panel_margin_px, k_funnel_dialog_width_px, k_loadout_panel_margin_px}, view->team_count)`; `suit_open[s]` as today; `suit_counts[s] = ui::suitCountFor(view->match, ui::localBodyTeam(...), local body suit (view->local.state.spawn.suit_type while view->local.has_body, else nullopt), funnel team (0 when none), s, ui::bodiesInSuit(*view->others, funnel team, s))`; `spawn_text = ui::spawnPanelText(!view->local.has_body && ui::teamOutOfLives(view->match, funnel team), shell.funnel.spawn_pick_refused)`; `nag_panel = labels.spawn_exit_nagging ? ui::owedPanel(panels, join_funnel) : nullopt`; `nag_blink_on = ui::spawnZoneBlinkOn(now_ns - *shell.funnel.spawn_exit_refused_at_ns)` while nagging; `edit_key = app::bindingKeyLabel(config.bind_loadout_screen)` (`shell/hud_weapon_keys.hpp`, namespace `unbound::app`); `edit_loadouts_enabled` = not a replay and, in a tutorial, the editor gate above.
- Actions: team, AUTO, spectate, loadout rows and Settings as today's callbacks; `open_team_panel` -> `next_panel_actions.open_team_panel = true`; `hovered_team` -> `next_panel_actions.hovered_team`; `open_loadout_editor` -> `openLoadoutScreen(&loadout_screen, config)` (as the menu's button does). In a tutorial `team_choice` stays false, so the shell drops team actions as today.
- Scoreboard: after the column, when `panels.scoreboard_over_lower`, `render::drawScoreboardIn(<the frame's SceneOverlays::scoreboard rows>, ui::compactScoreboardColumns(view->match.mode), shell.palette, layout.scoreboard.{x,y,w,h})`.
- Removed: the `drawFunnelPanel` call, `loadout_panel_height_px`, the `drawJoinPrompt` block with `SpawnConfirmSpec`, and every write of `next_panel_actions.confirm_remembered_spawn` (the field itself goes in plan 5).

### `app/config_menu.cpp`

`fieldAppliesLive`: `auto_close_spawn_screen` joins the game-domain list (the shell reads it from the running config each frame).

### `tools/scene_viewer`

- `scene_script.hpp/.cpp`: `--funnel-stage team|loadout|spawn|reopen` (needs `--menu map-select`, else exit 2 with `"--funnel-stage needs --menu map-select"`; bad value `"invalid --funnel-stage '<v>'"`), default `team`; `--funnel-hover N` (1..4, needs `--funnel-stage team` or `reopen`, else `"--funnel-hover needs --funnel-stage team or reopen"`). Stage -> `JoinFunnel` with `team_count` 2: team = {}, loadout = {team 1}, spawn = {team 1, loadout_confirmed}, reopen = spawn + `team_panel_open`.
- `scene_viewer.cpp` `k_map_select`: draws `drawFunnelColumn` with that funnel, no-op actions, `edit_key` from the config, `spawn_text` the hint; the compact board from `scene_fixtures`' scoreboard rows while `scoreboard_over_lower`; the scene's `spawn_zone_veil = ui::k_map_inactive_veil_alpha` and own zones dimmed while `!map_active`, `spawn_zone_team` = the hover team and own zones lit with `--funnel-hover`.

### Public API sketch

```cpp
/// \brief What the spawn screen's column shows this frame.
struct FunnelColumnView {
    ui::FunnelPanels panels;
    ui::FunnelColumnLayout layout;
    ui::JoinFunnel funnel;
    MatchViewState const* match = nullptr;           ///< never null
    GameConfig const* config = nullptr;              ///< never null; loadout rows and names
    ColorPalette const* palette = nullptr;           ///< never null; team glow colours
    std::optional<int> selected_loadout;             ///< 1..9, the row pending_loadout came from
    std::array<bool, 3> suit_open{};                 ///< index = SuitType: the team may field it
    std::array<ui::SuitCount, 3> suit_counts{};      ///< index = SuitType
    char const* spawn_text = "";                     ///< ui::spawnPanelText
    std::optional<ui::FunnelPanelId> nag_panel;      ///< the owed panel during an exit nag
    bool nag_blink_on = true;                        ///< ui::spawnZoneBlinkOn of the nag's age
    std::string edit_key;                            ///< the loadout editor key's label
    bool edit_loadouts_enabled = true;
};

/// \brief What the column's controls do. Each may be empty: the control draws, a click is a no-op.
struct FunnelColumnActions {
    std::function<void(std::uint8_t team)> request_team;
    std::function<void()> request_auto_team;
    std::function<void()> request_spectate;
    std::function<void(int index, Loadout const&)> choose_loadout;  ///< index 1..9
    std::function<void()> open_team_panel;      ///< a click on the done SELECT TEAM panel
    std::function<void()> open_loadout_editor;  ///< EDIT LOADOUTS
    std::function<void()> open_settings;        ///< Settings
    /// Called once per draw: the team whose button the mouse is over, nullopt when none.
    std::function<void(std::optional<std::uint8_t>)> hovered_team;
};

/// \brief Submits the spawn screen's right column: the team, loadout and spawn panels in their
///   `view.layout` rects at ui::panelAlpha of their state, and the Settings button.
/// \pre An ImGui frame is open; the view's pointers are non-null.
/// \detail As the plan's "Drawing rules": collapsed panels show their title centred at 2x; the
///   done team panel is one click target; the active team panel shows a full-width button per team
///   (teamless: MERC), then AUTO and SPECTATE/FORFEIT (teamless: spectate full width); the active
///   loadout panel shows nine rows (button, suit letter, readout) and EDIT LOADOUTS; the active
///   spawn panel shows `spawn_text`. The chosen team, AUTO while pending, SPECTATE while
///   watching and the confirmed loadout glow (dark text on a bright fill; a team in its effect
///   colour). The nag border shows on `nag_panel` while `!nag_blink_on`. ImGui; not unit-tested.
void drawFunnelColumn(FunnelColumnView const& view, FunnelColumnActions const& actions);
```

### Blast radius

Counted from the BUILD files (the orchestrator re-runs `bazel query` before dispatch):
- `//src/unbound/app:shell_panels`: 4 direct, 9 transitive. `app:main` and `tools/scene_viewer` rebuild; nothing else.
- `tools/scene_viewer` script library: its tests only.

Expected size: about 10 files (`shell_panels.{hpp,cpp}`, `main.cpp`, `config_menu.cpp`, `app/BUILD.bazel`, `scene_script.{hpp,cpp}`, `scene_script_test.cc`, `scene_viewer.cpp`, `tools/scene_viewer/BUILD.bazel`), 2 modules (app, tools), about 120 coder turns.

## Acceptance criteria

All at 1280x720 and 1920x1080 (logical viewport from `render/ui_scale.hpp`), 2D and 3D backends.
- Fresh join: SELECT TEAM active at full brightness with one full-width button per team (CORE, DEEP) and AUTO / SPECTATE at half width below; the compact scoreboard (name, K, D, SCORE) covers exactly the loadout and spawn rects; the map is veiled; hovering CORE lights CORE's zones, leaving the button dims them again.
- After a team pick: SELECT TEAM shows only its title at 20 %; SELECT LOADOUT active with nine rows, each with its suit letter and `n / m` (or `n / -`), the full suits' rows greyed; SELECT SPAWN shows its title at 60 %; EDIT LOADOUTS names the configured key (L by default) and opens the editor; closing the editor returns to the same screen with the edited names.
- After a loadout pick: the row glows; SELECT SPAWN shows the hint; the map is no longer veiled; a click outside the own zone veils it for the refusal time as today and the panel shows the refusal line; press-drag-release spawns and the screen closes.
- Clicking the done SELECT TEAM brings back the team buttons (the current team glowing) and the scoreboard; the same team closes it again with loadout and spot kept; another team lands on SELECT LOADOUT.
- Teamless mode: one MERC button, SPECTATE at full width, no AUTO.
- Tutorial: SELECT TEAM shows its title at 60 % and takes no click; EDIT LOADOUTS follows the tutorial's editor gate.
- A refused M/Escape blinks the owed panel's border in phase with the own zones' blink.
- No "Loadout" window, no join prompt and no "Spawn Here"/"Set Spawn" button remain; Settings opens the settings menu.
- The column ends above the bottom margin with four teams at 1280x720; no part overlaps the map view.
- `auto_close_spawn_screen` changed in the in-game menu acts without restart.
- `scene_viewer --menu map-select --funnel-stage team|loadout|spawn|reopen [--funnel-hover 1]` produce the matching screens; the scene script grammar tests cover the new flags and errors.
- `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

- `scene_script_test.cc`: each `--funnel-stage` value; default; bad value; missing `--menu map-select`; `--funnel-hover` range (0 and 5 rejected, 1 and 4 accepted) and its stage requirement.
- `config_menu` live-apply: if a `fieldAppliesLive` test exists, `auto_close_spawn_screen` is live; otherwise none (one-line list entry).
- ImGui drawing is not unit-tested; the art critic judges the scene viewer screenshots below, and the playtest steps cover the live game.
- Smoke: `scene_viewer_smoke_test` gains one `--menu map-select --funnel-stage spawn` run if the smoke test enumerates menus; otherwise none.
- Do not test: pixel positions, colours, label spacing.

Screenshots for the art critic (3D, `--map rolling_hills_1600x1600` or the scene viewer's default stage when it has spawn zones; 1280x720 and 1920x1080): `--funnel-stage team`, `team --funnel-hover 1`, `loadout`, `spawn`, `reopen`.

## Playtest steps

The orchestrator copies these into PLAYTEST.md as `P-FUNNEL-<NN>`.
1. `./play --host`, fresh join. Expect: only SELECT TEAM bright; the map and the other panels dim; the scoreboard over the lower two panels. Hover CORE, then DEEP: each lights its own spawn zones only while hovered. Wrong: zones light without a hover, or the map stays bright. Over-corrected: the map so dark the zones are unreadable.
2. Pick CORE. Expect: SELECT TEAM collapses to a dim title, SELECT LOADOUT bright, SELECT SPAWN at the in-between brightness. Each loadout row shows H/M/L and `n / m` that matches the team (`n / -` where the mode caps nothing).
3. Pick a loadout (click and keypad). Expect: it glows (dark text on bright), the map brightens, SELECT SPAWN shows the drag hint. Click outside the zone: the map greys briefly and the panel says why. Press-drag-release inside: you spawn facing the drag, the screen is gone at once.
4. Alive, press M. Expect: loadout and spawn both active. Pick another loadout: back in your body at once, the loadout applies at the next spawn. Press M, drag a new spot: back in your body at once; die: you respawn at the new spot.
5. Die and wait in the spawn hold; press M; pick a loadout. Expect: back in the hold, the held body in the new loadout. Repeat with a spot.
6. Settings > advanced > `auto_close_spawn_screen` off. Repeat 4: the screen stays after each pick; M or Escape leaves (to the body when alive, the hold when dead).
7. M, click SELECT TEAM: the team buttons and scoreboard return, CORE glowing. Click CORE: the panel closes, nothing else changed. Click it again, pick DEEP: SELECT LOADOUT is active again and a new spot is needed.
8. From M, press L, change a loadout's name and suit, close L. Expect: back on M, the row shows the new name and letter; M did not close.
9. Pick SPECTATE: the screen closes into the spectator cameras. Press M: SELECT TEAM active with SPECTATE glowing; the other panels at the in-between brightness.
10. Repeat 1-3 at 1920x1080 and with the 2D backend.

## Sequencing

1. `config_menu.cpp` live-apply entry. Green alone.
2. `shell_panels`: add `FunnelColumnView`, `FunnelColumnActions`, `drawFunnelColumn` beside the old function. Green.
3. `main.cpp`: switch to the column, drop the old panel and join-prompt block. Green.
4. Remove `drawFunnelPanel`, `FunnelPanelActions`, `k_funnel_auto_button_w_px` once `scene_viewer` is switched in the same step: `scene_script` flags + tests, `scene_viewer.cpp` fixture. Green.

Not parallel with plans 2, 3 (inputs) or 5 (deletes what step 3 stops using).

## Open questions

None.

## Out of scope / follow-ups

- Issue 26-09-21-00 (bird's-eye camera shift while connecting) is untouched; the column keeps the reserved width.
- `main.cpp` keeps growing with panel wiring; moving the spawn-screen column wiring into an `app/funnel_column` unit is a follow-up for the developer.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (plan 1's geometry and alphas; the title scale is the SPAWN NOW label's; the backdrop the join prompt's; glow colours are a stated engineering choice).
- [x] No new dependency edge violates MAP.md (`app -> ui`, `app -> world` exist; `tools/scene_viewer -> ui` exists).
- [x] Blast radius filled in; no shared header changes; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
