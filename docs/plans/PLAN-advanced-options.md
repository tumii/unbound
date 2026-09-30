# PLAN-advanced-options: an "advanced options" tick in both settings menus

Status: ready
High pair: no
Backlog source: the developer's request of 2026-10-01 in the planning conversation: "for both normal ingame esc-menu and html menu, add a "advanced options" tick, were we can hide details, e.g. tutorial finished, spectator fly speeds, glow percent, exact positons of 3rd person cameras, fox [fov] step and transition speed, in ingame the whole lists of hud/loadouts/...".
Developer decisions 2026-10-01 (planning):
- Also advanced: the server fine-tuning fields (`spawn_reservation_distance_m`, `ctf_overtime_min`, `bot_team`, `upnp`, `net_port`), `dash_while_carrying` and `dash_double_tap_ms`.
- The tick's state is UI state only: in-game for the running process, in the browser in `localStorage`. It is never in a config file.
Concept sources: `csvs/unbound - menus.csv` not changed.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

Both settings menus show only what a player normally tunes. The fine-tuning and bookkeeping fields, and in-game the raw HUD and loadout lines (which have their own editors), appear only when "advanced options" is ticked. Nothing about parsing, saving or the files changes: a hidden-by-default field still round-trips.

## Scope

- In:
  - `FieldDescriptor::advanced` and the list below;
  - `configSchemaJson` marks them;
  - `app/config_menu` `fieldShownInMenu` and the tick;
  - the browser page's tick and CSS.
- Out:
  - No change to `hidden` fields (`player_uid` stays unreachable from both editors).
  - The browser HUD rows and loadout cards stay visible: they are that page's editors.
  - The in-game development section (time scale) is unchanged.

## Current state

- `src/unbound/config/game_config_fields.hpp` `FieldDescriptor {key, section, spec, hidden}`; the table in `game_config_fields.cpp` `mutableFieldDescriptors()` (the only initializer with `hidden = true` is `player_uid`); HUD, spectator and loadout rows are appended by helper functions.
- `src/unbound/config/game_config.cpp` l. ~343: `configSchemaJson` emits `"hidden":true` for hidden fields.
- `src/unbound/app/config_menu.cpp` `drawConfigMenu`:
  - per section: domain bar;
  - hud: layout status, staleness hint, "Edit in browser";
  - loadouts: hint and "Open loadout screen";
  - then one row per non-hidden field; "(no fields yet)" when a section drew none.
- `src/unbound/serve/config_server.cpp` page JS:
  - `load()` and `renderDomainForm()` skip `field.hidden`;
  - `makeRow` / `makeSelectRow` / `makeBindRow` / `makeHudRow` build rows `<div class="row" id="row_<key>">`;
  - `refreshPlayButtons` reads `#k_tutorial_completed`, so that element must stay in the DOM.

## Design

- `FieldDescriptor::advanced : bool` (default false), after `hidden`. Parsing, serialization and files are unaffected, like `hidden`.
- Advanced keys (developer 2026-10-01):
  - `tutorial_completed`;
  - `spectator_fly_speed_mps`, `spectator_fly_boost`, `spectator_flyto_max_speed_mps`, `spectator_flyto_accel_mps2`, `spectator_flyto_turn_dps`;
  - `glow_percent`;
  - `third_1_distance_m`, `third_1_height_m`, `third_1_side_m`, and the same three for `third_2` and `third_3` (the `third_N_enabled` switches stay visible);
  - `fov_step_deg`, `fov_transition_ms`;
  - `dash_double_tap_ms`, `dash_while_carrying`;
  - `spawn_reservation_distance_m`, `ctf_overtime_min`, `bot_team`, `upnp`, `net_port`.
- `configSchemaJson`: `"advanced":true` for those (after `"hidden"` when both apply).
- In-game (`fieldShownInMenu`):
  - a field row is drawn iff `!field.hidden` and (`show_advanced` or (`!field.advanced` and the section is neither `k_hud` nor `k_loadouts`)).
  - The hud and loadouts sections keep their domain bar, status, hint and buttons at all times; only the raw line rows are advanced in-game (developer: "in ingame the whole lists of hud/loadouts").
  - A section where fields exist but the tick hides all of them shows `(advanced fields hidden)` instead of "(no fields yet)".
- `ConfigMenuState::show_advanced` (default false). A checkbox "advanced options" sits right after the top-level Save button and its note. It lives as long as the menu state (the whole run; `openConfigMenu` does not reset it).
- Browser:
  - a checkbox `<label><input type="checkbox" id="advanced-toggle"> advanced options</label>` after the `<nav>` buttons;
  - its state is read from and written to `localStorage` key `unbound.advanced` (`'1'` / `'0'`, absent = off);
  - on change it toggles the class `show-advanced` on `<body>`;
  - each row built for a field with `field.advanced` gets the class `advanced`;
  - CSS: `.row.advanced { display: none; } body.show-advanced .row.advanced { display: flex; }`. Rows are hidden, never skipped, so `#k_tutorial_completed` stays in the DOM for `refreshPlayButtons`.
  - The HUD kind switch keeps writing `row.style.display` on HUD rows only; HUD rows are never advanced.

### Public API sketch

```cpp
// config/game_config_fields.hpp, FieldDescriptor gains:
    // True for a field both EDITORS show only while their "advanced options" tick is on
    // (fine-tuning and bookkeeping; developer 2026-10-01). Parsing, serialization and the files
    // are unaffected; configSchemaJson marks it "advanced":true.
    bool advanced = false;

// config/game_config.hpp, configSchemaJson \detail gains: "A field with `advanced` carries
///   "advanced":true (after "hidden" when both are set); others carry no such key."

// app/config_menu.hpp
/// \brief Whether drawConfigMenu draws `field`'s row: false for a hidden field; otherwise true
///   when `show_advanced`; otherwise true iff !field.advanced and field.section is neither
///   k_hud nor k_loadouts (the raw HUD and loadout lines have their own editors). Pure.
[[nodiscard]] bool fieldShownInMenu(FieldDescriptor const& field, bool show_advanced);

// ConfigMenuState gains:
    bool show_advanced = false;  ///< the "advanced options" tick; kept for the whole run

/// drawConfigMenu \detail gains: "An 'advanced options' checkbox after Save edits
///   menu->show_advanced. Field rows follow fieldShownInMenu; the hud and loadouts sections'
///   domain bar, status lines and buttons always show. A section whose fields are all hidden by
///   the tick shows '(advanced fields hidden)'."
```

`serve/config_server.hpp`, `GET /` page contract gains: "an `advanced options` checkbox with id `advanced-toggle`; rows of fields whose schema entry has `"advanced":true` carry the class `advanced` and show only while it is ticked; the tick persists in the browser's localStorage key `unbound.advanced`."

## Acceptance criteria

1. With the tick off, neither menu shows any of the listed fields; in-game also no `hud_element_*`, `spectator_element_*` or `loadout_*` rows. Every other field shows as before.
2. With the tick on, both menus show everything they showed before this plan.
3. Toggling never changes, writes or marks as changed any config value; a Save with the tick off still writes every field (hidden-by-tick included) unchanged.
4. The browser remembers the tick across reloads; the game remembers it until exit.
5. The browser's Play buttons still lock and unlock from `tutorial_completed` with the tick off.

## Test contract

- Descriptor table: exactly the listed keys have `advanced`, looked up by key. The test names the keys, which is the documented contract, not tuning. `player_uid` stays hidden and not advanced.
- `configSchemaJson`: `"advanced":true` present for a listed key, absent for `mouse_dpi`.
- `fieldShownInMenu`:
  - hidden field → false both ways;
  - an advanced field → false/true;
  - a plain graphics field → true/true;
  - a `hud_element_1` and a `loadout_1_name` row → false/true;
  - a hud-section field that is not an element line does not exist today: not tested.
- Round-trip: `serializeGameConfigDomain` of a config parsed from a file carrying every advanced key reproduces them. This already holds; one test pins it for `glow_percent` and `net_port`.
- Page: `GET /` contains `advanced-toggle` and the CSS rule's class `advanced`.
- Do not test: ImGui layout, CSS values beyond the class name.

## Playtest steps

1. In game, Esc. Correct: no glow %, no third-person distance/height/side, no fov step/transition, no spectator speeds, no tutorial_completed, no raw hud/loadout lines; the hud section still has "Edit in browser", the loadouts section "Open loadout screen". Tick "advanced options": all of them appear. Close and reopen the menu: still ticked.
2. `./play --configure`: the same fields are hidden per tab. Tick: they show. Reload the page: still ticked. Untick, go to the play tab with `tutorial_completed = 0`: the Play buttons are still locked.

## Sequencing

1. `FieldDescriptor::advanced` plus the table flags plus the schema key plus tests.
2. `fieldShownInMenu`, `show_advanced`, `drawConfigMenu` wiring plus tests.
3. Page checkbox, CSS, row class, localStorage plus the page test.

Runs last in the config cluster: after PLAN-fov-sensitivity-and-spawn-key (descriptor table), PLAN-config-panel-fixes and PLAN-config-default-guard (`config_server.cpp`, `config_menu.cpp`). Parallel with PLAN-marker-turret-fixes, PLAN-mortar-arming and PLAN-ski-dish-and-disc-glow.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no numbers).
- [x] No new dependency edge.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
