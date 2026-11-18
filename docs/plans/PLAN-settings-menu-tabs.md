# PLAN-settings-menu-tabs: settings menu in tabs, Quit on top, per-tab save, restart tags

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md ("go through all in-game menus and reorder/hide etc. - QUIT must stay on top, SAVE can go (every tab has its save, nag on quit with unsaved changes) - can we have tabs (not infinity scroll?) - note the options that need a restart rather than all live options (consider live as default, check if any is not live that easily could be)")
Concept sources: guidance/unbound - menus.csv row "options, set your graphic config (separate for pub/comp/spectating), store them, share them. same applies for hud (...) and input config". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The in-game settings menu (Esc) is one long scroll of nine collapsing domains under a global Save button and a paragraph about what applies when. Developer decisions:
- Quit sits on top. The global Save goes: each domain is a tab with its own save bar.
- The menu's Quit warns when a domain has unsaved changes. Closing the window still quits at once.
- Live is the default: only the fields that need a restart carry a "(restart)" tag.
- Fields that were already live but marked as needing a restart are relabelled. The audit found nothing else that is cheap to make live (below).

Scope is the settings menu only, by the developer's choice.

## Scope

- In:
  - Layout: a top row with the red "Quit game" button and the "advanced options" tick; below it a tab bar, one tab per `ConfigSection` in `allConfigSections()` order plus a last "development" tab; each tab holds its domain bar, its status lines and buttons, and its field rows in a scrolling child.
  - Global "Save" button and its explanatory text removed; the domain bar's button becomes "save" (with an optional new-name field).
  - Unsaved tracking: `ConfigMenuState::saved` (the active files' content), the tab's unsaved dot, and the quit confirm listing unsaved domains.
  - `fieldAppliesLive` rewritten per the audit; per-row "(restart)" tag in a reserved column that never overlaps the value (closes issue 26-10-25-00); the "(live)" tag and "(restart to apply)" headers removed.
  - `commitSaveAsPrompt` writes only the prompt's domains (resolves item (d) of issue 26-09-20-17).
  - Dead code after the global Save: `changedProtectedDomains`, `saveActiveDomains`, `DomainSaveVerdict`, `domainSaveVerdict`, `sectionAppliesLive`.
  - Scene viewer: `--menu-tab <name>` to shoot a given tab; `ui_b_config_menu.sh` shoots `graphics` at 1280x720 and 1920x1080.
- Out:
  - Making window size, UI scale, mesh quality, render mode, view mode or server keys live (audit: not cheap).
  - The browser panel, the loadout screen, the spawn panel, the voice menu.
  - Window close (X, Alt+F4) nagging; issue 26-09-20-17 items (a) to (c).

## Current state

- `src/unbound/app/config_menu.hpp/.cpp` (`//src/unbound/app:config_menu`, 12 dependents):
  - `drawConfigMenu` (`config_menu.cpp:529-647`): `Begin("Settings (Esc to close)")`, a "Save" button with a wrapped explanation, a red "Quit game" button, the "advanced options" tick, then one `CollapsingHeader` per section (header `configSectionName` plus " (restart to apply)" when `!sectionAppliesLive`). Each section has `drawDomainBar`, hud/loadouts extras, then rows: label at x 0, `TextDisabled("(live)")` after the label for live fields in restart domains (`// ISSUE 26-10-25-00`), value widget at `k_label_column_px = 220`. Then `drawDevelopmentSection` (a collapsing header), `drawSaveAsPrompt` and `drawQuitConfirm`.
  - `drawDomainBar` (`:318-362`): load combo (160 px), save-as text (140 px), "save as" button; the empty text resolves to the active name (`resolveSaveAsName`); a protected name opens `save_prompt` for that domain.
  - `commitSaveAsPrompt` (`:466-489`) writes the prompt's domains under the new name, then `saveActiveDomains` writes every other k_write domain.
  - `openConfigMenu` (`:491-500`) reads `active.cfg` and the discovered names.
  - `loadDomainInto` (`:258`) parses one domain file onto defaults and copies its fields (`copyDomainFields`).
  - `quitConfirmText(hosting)`: "Quit the game?", plus "\nPlayers connected to you will be dropped." when hosting.
- `fieldAppliesLive` (`config_menu.cpp:49-73`): live = whole input, player, hud, sound and recording domains; in game: `color_scheme`, `color_own_*`, `color_enemy_*`, `speed_unit`, `kill_cam`, `auto_close_spawn_screen`, `first_person_tilt_percent`, `fov_*`; in graphics: `window_mode`, `suit_model`, `body_motion`, `death_debris`, `glow_percent`, `self_view`, `vsync`, `max_render_fps`; in server: `respawn_delay_s`, `spawn_reservation_distance_m`; loadouts false. No other caller in `src/` or `tools/`.
- `domainDiffers(domain, a, b)` (`config/game_config.hpp:1113`) compares canonical serializations.
- ImGui 1.92.8 (`imgui.h:32`): `BeginTabBar`, `ImGuiTabBarFlags_FittingPolicyScroll` (`:1407`), `ImGuiTabItemFlags_UnsavedDocument` ("display a dot next to the title", `:1420`), `ImGuiTabItemFlags_SetSelected`, `InputTextWithHint` (`:718`).
- `imgui.ini` keeps the window's saved size, so a changed default size does not reach existing users.
- Scene viewer: `--menu config`, `--menu-advanced`, `--menu-focus` (`tools/scene_viewer/scene_script.hpp:416-425`, parsing `scene_script.cpp:858`); `scene_viewer.cpp:565` opens the menu. `tools/scene_viewer/scenes/ui_b_config_menu.sh` shoots 1280x720 only.
- Issues: `low-26-10-25-00-config-menu-live-tag-overlaps-value.md` (closed here), `low-26-09-20-17-config-save-scope-fixes.md` item (d) (resolved here; the file stays for (a) to (c)), `low-26-09-30-06` (`\todo` on `drawConfigMenu`, kept).

### Audit: which fields are live

Read for this plan; "per frame" means the value is read from the menu-edited `config` every frame through `FrameInputs::config` (`main.cpp:1338`, `shell.cpp:162` keeps a reference).

| Field(s) | Today | Where read | Verdict |
|---|---|---|---|
| `third_1..3_enabled` | restart | `cameras.cpp:359` `thirdPortsEnabled(*in.config)` per frame | already live: relabel |
| `third_1..3_distance_m/height_m/side_m` | restart | `frame_assembly.cpp:363-366`, `shell.cpp:702` `thirdPortRig(config, …)` per frame | already live: relabel |
| `spectator_fly_speed_mps`, `spectator_fly_boost`, `spectator_flyto_*` (3) | restart | `cameras.cpp:562` `cameraTuningFrom(*in.config)` per frame | already live: relabel |
| `screenshot_dir` | restart | `main.cpp:1941` at each screenshot | already live: relabel |
| `loadout_*` (loadouts domain) | restart | `loadoutFromConfig(config, i)` on use (`shell.cpp:403,430`, `loadout_screen.cpp:124`) | already live: relabel |
| `view_mode` | restart | `cameras.cpp:254`, `main.cpp:1070` at start (the start view) | stays restart |
| `window_width`, `window_height` | restart | `main.cpp:453,727` at start; the window-mode apply (`main.cpp:1147-1213`) rebuilds the renderer and saves the graphics domain | stays restart (live would rebuild the renderer and save on every slider step) |
| `ui_scale_percent` | restart | `main.cpp:738` once (fonts) | stays restart |
| `mesh_quality` | restart | `main.cpp:740` once (meshes) | stays restart |
| `render_mode` | restart | `main.cpp:537` start backend; the live swap is gated in the cameras | stays restart |
| server keys except the two live ones | restart | host start | stay restart |

## Design

Modules: `app` (config_menu), `tools/scene_viewer` (flag and script). No new dependency edge.

Live rule (`fieldAppliesLive`), true for:
- every field of input, player, hud, sound, recording and loadouts;
- every game field except `view_mode`;
- graphics `window_mode`, `suit_model`, `body_motion`, `death_debris`, `glow_percent`, `self_view`, `vsync`, `max_render_fps`, `screenshot_dir`;
- server `respawn_delay_s`, `spawn_reservation_distance_m`.

False otherwise: `view_mode`, `window_width`, `window_height`, `ui_scale_percent`, `render_mode`, `mesh_quality`, and every other server field.

Layout (`drawConfigMenu`):
1. Top row: red "Quit game" button (as today) then, on the same line, the "advanced options" tick. Nothing above it.
2. `BeginTabBar("##config_tabs", ImGuiTabBarFlags_FittingPolicyScroll)`; one `BeginTabItem` per section in `allConfigSections()` order, label `configSectionName(section)`, flag `ImGuiTabItemFlags_UnsavedDocument` when the section is in `unsavedDomains(*config, menu->saved)`, plus `ImGuiTabItemFlags_SetSelected` on the frame `menu->select_tab` names it; last a "development" tab with today's development section content (no collapsing header). `select_tab` is cleared after the frame it was applied.
3. In a section tab: `drawDomainBar`, the hud and loadouts extras as today, one line "(restart) fields take effect on the next start" in tabs that have at least one shown restart field, then `BeginChild("##rows")` with the rows (the child scrolls; the bar stays).
4. Row: label at x 0 (unchanged), the value widget at `k_label_column_px`. Fields drawn with a width-taking widget (int, double, string, enum) take `SetNextItemWidth(-r)` with `r = CalcTextSize("(restart)").x + ItemSpacing.x`; then, for a restart field, `SameLine` and `TextDisabled("(restart)")` in that reserved column. Bool, colour and binding widgets are narrow and take the tag after them on the same line. Live fields have no tag. No tag is drawn in the label column.
5. Domain bar: the button reads "save"; the name field becomes `InputTextWithHint("##saveas", "new name (optional)", …)`; the behaviour stays (empty text saves to the active name; protected name opens the prompt).

Unsaved tracking:
- `ConfigMenuState::saved` (a `GameConfig`): `openConfigMenu` fills each domain from `<active name>.<domain>.cfg` with `loadDomainInto` (active name "default" when the domain is missing from `active.cfg`).
- After a domain-bar save or load, and after each domain `commitSaveAsPrompt` writes, that domain's fields are copied from `*config` into `saved` (`copyDomainFields`).
- `unsavedDomains(config, saved)`: the domains, in `allConfigSections()` order, where `domainDiffers`.
- The quit confirm shows `quitConfirmText(hosting, unsavedDomains(*config, menu->saved))`; "Quit" still quits whatever is unsaved.

`commitSaveAsPrompt(menu, config)`: validates the name as today; writes each prompt domain to `<name>.<domain>.cfg`, makes `name` its active selection, copies it into `saved`, writes `active.cfg`, refreshes `discovered_names`, clears the prompt. It writes no other domain. The `default_config` parameter is dropped (no reader is left).

Scene viewer: `--menu-tab <name>` sets `SceneScript::menu_tab` (a string); with `--menu config` the viewer sets `config_menu.select_tab` to it after `openConfigMenu`. A name that is neither a `configSectionName` nor "development" exits 2 with "unknown --menu-tab '<v>'". Without `--menu config` the parser returns "--menu-tab needs --menu config".

### Public API sketch

```cpp
// src/unbound/app/config_menu.hpp

/// \brief Whether an edit to this field takes effect in the running game with no restart.
/// \detail True for every field of the input, player, hud, sound, recording and loadouts domains;
///   in game for every field except view_mode (the view the game starts in); in graphics for
///   window_mode, suit_model, body_motion, death_debris, glow_percent, self_view, vsync,
///   max_render_fps and screenshot_dir; in server for respawn_delay_s and
///   spawn_reservation_distance_m. False for every other field: view_mode, window_width,
///   window_height, ui_scale_percent, render_mode, mesh_quality and the rest of server. Pure;
///   drawConfigMenu tags exactly the false ones "(restart)".
[[nodiscard]] bool fieldAppliesLive(FieldDescriptor const& field);

/// \brief The domains, in allConfigSections() order, whose fields differ between `config` and
///   `saved` (domainDiffers). Pure.
[[nodiscard]] std::vector<ConfigSection> unsavedDomains(GameConfig const& config,
                                                       GameConfig const& saved);

/// \brief The quit confirm's text: "Quit the game?"; then, when `hosting`, a line "Players
///   connected to you will be dropped."; then, when `unsaved` is non-empty, a line "Unsaved
///   changes in: " + the configSectionName of each, in the given order, joined by ", " + ". Save
///   them in their tabs first." Lines are joined by "\n". Pure.
[[nodiscard]] std::string quitConfirmText(bool hosting, std::span<ConfigSection const> unsaved);

struct ConfigMenuState {
    // ... existing members (open, config_dir, active_selection, discovered_names, save_as_name,
    //     capturing, show_advanced, save_prompt, hosting, quit_confirm_open) ...
    /// What the active files hold, per domain: filled by openConfigMenu, updated by every save
    /// and load the menu does. unsavedDomains(config, saved) drives the tab dots and the quit text.
    GameConfig saved;
    /// A tab to select on the next drawConfigMenu frame (a configSectionName or "development");
    /// cleared once applied. The scene viewer's --menu-tab sets it.
    std::optional<std::string> select_tab;
};

/// \brief Commits `menu->save_prompt`: rejects (sets its `error` non-empty, writes nothing,
///   returns false) a name that fails isValidConfigName or is protected; otherwise writes each
///   prompt domain of `config` to `<name>.<domain>.cfg` under menu->config_dir, makes `name`
///   those domains' active selection, copies those domains of `config` into `menu->saved`, writes
///   active.cfg, refreshes discovered_names, clears save_prompt and returns true. No other domain
///   file is written.
/// \pre menu->save_prompt has a value.
bool commitSaveAsPrompt(ConfigMenuState* menu, GameConfig const& config);

/// \brief Opens the menu: seeds active_selection and discovered_names from `config_dir`, and
///   `saved` from each domain's active file (`<name>.<domain>.cfg`, "default" when active.cfg
///   names none; a missing file gives that domain's schema defaults).
/// \detail Call once on the toggle-open edge. Clears quit_confirm_open; hosting, show_advanced
///   and select_tab are kept.
void openConfigMenu(ConfigMenuState* menu, std::string const& config_dir);

/// \brief Renders the modal window. No-op (returns false) while closed. Returns true when a domain
///   load replaced the input domain's bindings this frame.
/// \detail Top row: the red "Quit game" button (opens the quit confirm), then the "advanced
///   options" tick. Below, a tab bar: one tab per ConfigSection in allConfigSections() order,
///   labelled configSectionName, marked unsaved (ImGui's unsaved dot) while the domain is in
///   unsavedDomains(*config, menu->saved), then a "development" tab (the session-only time-scale
///   controls, as before). A section tab shows its domain bar ("config:" load combo, a name field
///   with the hint "new name (optional)", a "save" button: empty name saves to the active file, a
///   protected name opens the "Save as new config" prompt for that domain), the hud and loadouts
///   extras, the line "(restart) fields take effect on the next start" when a shown field of the
///   tab is not fieldAppliesLive, then its field rows in a scrolling child: label, value widget,
///   and "(restart)" after the value for each field that is not fieldAppliesLive, in a column
///   reserved on every row so it never overlaps the value. There is no global Save. Quit
///   confirm: quitConfirmText(menu->hosting, unsavedDomains(*config, menu->saved)), "Quit" sets
///   `*out_quit_game` true that frame, "Cancel" closes it. (Edits, hud errors and staleness hint,
///   hud browser, loadout screen, time scale and save prompt as before.)
/// \pre out_open_hud_browser, out_open_loadout_screen, time_scale, out_quit_game non-null.
bool drawConfigMenu(ConfigMenuState* menu, GameConfig* config,
                    std::vector<render::HudParseError> const& hud_errors,
                    bool* out_open_hud_browser, bool* out_open_loadout_screen,
                    TimeScale* time_scale, bool time_scale_allowed, bool* out_quit_game);

// Deleted: DomainSaveVerdict, domainSaveVerdict, changedProtectedDomains (no caller left).

// tools/scene_viewer/scene_script.hpp, SceneScript
/// `--menu-tab <name>`: with `--menu config`, the settings tab to show (a configSectionName or
/// "development"; the viewer rejects any other name with exit 2). Without `--menu config` the
/// parse fails with "--menu-tab needs --menu config". Absent: the first tab.
std::optional<std::string> menu_tab;
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/app/config_menu.hpp` | `//src/unbound/app:config_menu` | 12 |
| `tools/scene_viewer/scene_script.hpp` | `//tools/scene_viewer:scene_script` | tools only |

No widely included header changes. Expected size: 7 files (`config_menu.hpp/.cpp`, `scene_script.hpp/.cpp`, `scene_viewer.cpp`, `ui_b_config_menu.sh`, issue files), 2 modules, about 60 to 90 coder turns.

### Derived data

None in the sim, wire or maps. `imgui.ini` keeps the user's window size; no default size change.

## Acceptance criteria

- `drawConfigMenu` draws, top to bottom: the Quit/advanced row, the tab bar, the tab content; no global "Save" button and no wrapped explanation (read in `config_menu.cpp`).
- `fieldAppliesLive` returns exactly the table above; `sectionAppliesLive`, `DomainSaveVerdict`, `domainSaveVerdict`, `changedProtectedDomains` and `saveActiveDomains` are gone.
- `commitSaveAsPrompt` writes only the prompt's domains; `docs/issues/low-26-09-20-17-config-save-scope-fixes.md` no longer lists item (d).
- `git grep -n '26-10-25-00'` returns nothing and its issue file is deleted.
- Scene viewer shots `ui_b_config_menu.sh` (graphics tab, 1280x720 and 1920x1080, the script shoots both): the tab bar shows every tab name untruncated or scroll arrows, never a cut glyph; every "(restart)" tag lies right of its value widget with no overlap; the Quit button is the first widget under the title bar.
- `tools/run_tests.sh` and the merge gates pass.

## Test contract

- `fieldAppliesLive`: true for one field of each live domain (input, player, hud, sound, recording, loadouts); for `third_2_side_m`, `spectator_fly_boost`, `screenshot_dir`, `window_mode`, `respawn_delay_s`; false for `view_mode`, `window_width`, `ui_scale_percent`, `render_mode`, `mesh_quality`, `game_mode`. Iterate `fieldDescriptors()`: every false field is in the listed restart set (the whole set, names from this plan's Design).
- `unsavedDomains`: equal configs give empty; one changed field in graphics gives exactly `{k_graphics}`; changes in input and server give them in `allConfigSections()` order; a change that serializes the same gives nothing.
- `quitConfirmText`: the four combinations of hosting and empty/non-empty unsaved, exact text per the Doxygen; order of names follows the span.
- `openConfigMenu` + `saved` (temp config dir with a named set written by `saveConfigDomain`, `active.cfg` naming it): after open, `unsavedDomains(config loaded from those files, menu.saved)` is empty; edit one field in `config` and it lists that domain; a domain missing from `active.cfg` compares against `default`.
- `commitSaveAsPrompt`: valid new name for one domain writes exactly that domain's file and `active.cfg` (no other `<name>.*.cfg`, no other domain's active file rewritten: compare file mtimes or contents), and afterwards that domain is not in `unsavedDomains(config, menu.saved)`; invalid and protected names write nothing and set `error`.
- Scene script: `--menu-tab graphics` with `--menu config` parses into `menu_tab == "graphics"`; without `--menu config` returns "--menu-tab needs --menu config".
- `drawConfigMenu` itself is ImGui-bound: covered by the scene shots and the playtest. Do not test widths, colours or pixel positions.

## Playtest steps

- P-CFG-42 Settings in tabs (`./play`, 1280x720 then 1920x1080; Esc):
  - Correct: "Quit game" is the first thing in the window; tabs player … server, development; each tab has its own config bar with a "save" button; graphics shows "(restart)" after window size, UI scale, render mode, mesh quality, nothing after window mode or glow; game shows it only after view mode; change the third-person distance and see the camera move at once.
  - Change a graphics value, do not save: the graphics tab shows a dot; "Quit game" says "Unsaved changes in: graphics"; save in the tab and the dot and the line disappear.
  - Wrong: a global Save, tags overlapping values, a tab name cut mid-glyph, a dot that stays after saving.
  - Over-corrected: the quit confirm blocks quitting (it must still quit on "Quit").

## Sequencing

1. `config_menu.hpp/.cpp`: `fieldAppliesLive` rule, `unsavedDomains`, `quitConfirmText(hosting, unsaved)`, `ConfigMenuState::saved` and `select_tab`, `openConfigMenu` filling `saved`, `commitSaveAsPrompt` scope and signature; delete the dead helpers. Update the tests that call the deleted or changed functions (`config_menu_test.cc`: `domainSaveVerdict`, `changedProtectedDomains`, `commitSaveAsPrompt`, `quitConfirmText`, the live-field cases) so the tree builds. Builds alone with the old layout.
2. `config_menu.cpp` `drawConfigMenu`/`drawDomainBar`/`drawQuitConfirm`: the layout above; remove the `ISSUE 26-10-25-00` link and delete that issue file; drop item (d) from `low-26-09-20-17-config-save-scope-fixes.md`.
3. `tools/scene_viewer`: `--menu-tab`, `select_tab` wiring, `ui_b_config_menu.sh` shooting `--menu-tab graphics` at 1280x720 and 1920x1080 (shot time 0); shoot it outside the sandbox.

Disjoint from every other plan of this batch; runs in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (ImGui 1.92.8 header in the Bazel output base).
- [x] Geometric premises: none.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (UI only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
