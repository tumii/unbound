# PLAN-small-2-host-tab-and-arm-picker: map dropdown, server_clamp behind advanced, railgun in the browser arm picker

Status: ready
Pair: low
Backlog source: docs/backlog/list-of-small-changes.md, lines 2-5: "rail not selectable in homepage loadout builder -> empty gives rail as fallback (tested)"; "page->host": "map is not a dropdown yet, make sure the "normal" maps are shown, not the dev only ones"; "server-clamp shall move to advanced options". (Line 6, hiding modes, is `PLAN-small-3` and `PLAN-small-4`.)
Concept sources: guidance/unbound - menus.csv and loadout.csv have no row on these widgets. The rule followed is TARGET.md "Config as data" (the panel edits the same `key = value` text) and GUIDELINES "Data, one source of truth" (the map list comes from the game's own catalogue, the arm options mirror `fitsArmSlot`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the browser panel's play > host tab:
- the map is picked from a dropdown of the maps players may play (internal test maps left out);
- `server_clamp`, a developer knob, hides behind "advanced options".

On the loadouts page, the arm-weapon picker offers the railgun. Today it cannot be chosen there, although an arm set to "none" silently plays the railgun. The panel then shows exactly what the game will spawn.

## Scope

- In:
  - `GET /maps` (listed map stems) and its pure JSON builder;
  - `map_path` rendered as a select on the host tab, keeping a value that is not listed;
  - generic: an enum select shows a current value that is not among its choices;
  - `server_clamp` added to the advanced keys;
  - the browser arm-weapon list = railgun plus small-category weapons, no "none", with a stored value outside the list shown and saved as `railgun`;
  - closing item (a) of issue 26-11-03-03.
- Out:
  - hiding modes (`PLAN-small-3`);
  - the in-game config menu's `map_path` (stays a text field);
  - the in-game loadout screen's arm combo (keeps its `k_none` entry);
  - items (b) and (c) of issue 26-11-03-03;
  - a JS test harness (issue 26-10-31-02).

## Current state

- Host tab (`src/unbound/serve/config_page/config_page.html:265-274`):
  - `<div id="form-serve">` holds the `server` domain's rows;
  - rows are built in `loadConfigState()` (lines 1285-1338) and again in `renderDomainForm(domain)` (lines 1442-1462): `kind === 'enum'` goes to `makeSelectRow`, everything else to `makeRow` (a text input);
  - `map_path` is a `StringField` (`src/unbound/config/game_config_fields.cpp:474`), so it is free text.
- `makeSelectRow` (line 1204) lists `field.choices` and marks the one equal to `value`. A value not in the list leaves the browser showing the first option, while `values[key]` keeps the old value until changed.
- Maps:
  - `src/unbound/world/map_catalog.hpp` (`//src/unbound/world:map_catalog`): `MapCatalog{listed, all}` and `discoverMapCatalog(dir)`;
  - `listed` = every `*.fpsmap` stem minus `maps/internal_maps.txt` (`cave_stress`, `rolling_hills_1600x1600`, `testbed`, `tutorial`), sorted ascending;
  - that file's header already promises those maps are "not offered by the host tab";
  - sessions call `discoverMapCatalog(platform::resolveRuntimePath("maps"))` (`session/host_session.cpp:148`, `dedicated_server.cpp:86`, `local_session.cpp:151`);
  - `map_path` values are `maps/<stem>.fpsmap` (`configs/default.server.cfg:2`).
- Config server:
  - `ConfigServer::servePanel(config_dir, launch, replays_dir, maps_dir, render_model)` (`serve/config_server.hpp:420`); an empty `maps_dir` means the runtime `maps` dir (used for replay maps);
  - JSON routes dispatch at `config_server.cpp:1336-1346` (e.g. `/crosshairs` with `crosshairsJson`);
  - the route list is the comment block in `config_server.hpp:53-381`;
  - `//src/unbound/serve:serve` already depends on `//src/unbound/world` (rule `serve -> world`, `scripts/dependency_rules.txt:416`).
- Advanced keys:
  - `k_advanced_keys` in `game_config_fields.cpp:273` (42 entries) and the list in `FieldDescriptor::advanced`'s comment (`game_config_fields.hpp:67-82`), kept in step by hand (issue 26-09-07-15 (c));
  - `server_clamp` is not among them (`game_config_fields.cpp:479`, choices `none`, `y0`, `no_slice`);
  - both editors read `advanced`: the panel's `markAdvanced`, and `fieldShownInMenu` in `app/config_menu.cpp:75`.
- Arm picker:
  - `loadoutArmWeaponOptions()` (`config_page.html:1547`) returns `['none']` plus every weapon with `category === 'small'`, so `railgun` (`arm_only`, category not small) is missing;
  - it is used on the loadout card (line 1880) and the model page (line 2559);
  - `/loadout_tables` weapons carry `arm_only` (`config_server.cpp:386`);
  - the game's rule is `fitsArmSlot` (`unbound/game/loadout.hpp:265`: an arm item, the railgun via `isArmOnly`, or small category), and `armWeaponForChoices` (`loadout.hpp:393`) turns `k_weapon` with `none` or an unfit token into `k_railgun`;
  - the schema's `arm_weapon` choices already include `railgun` (`config/loadout_config.cpp:208-224`);
  - issue `low-26-11-03-03-readout-leftovers.md` item (a) is this defect; its code link is the `// ISSUE 26-11-03-03` line above `loadoutArmWeaponOptions`.

## Design

- Modules:
  - serve: `config_server.hpp`, `config_server.cpp`, `config_page.html`, `BUILD.bazel`;
  - config: `game_config_fields.cpp`, and the comment in `game_config_fields.hpp`.
- New BUILD dep `//src/unbound/world:map_catalog` on `//src/unbound/serve:serve`; package edge `serve -> world` exists.
- `GET /maps`: answers `mapListJson(discoverMapCatalog(maps_root))` with `application/json`. `maps_root` is `maps_dir` when non-empty, else `platform::resolveRuntimePath("maps")`. The catalogue is read per request; the page asks once per `loadConfigState`.
- Page, map row:
  - `loadConfigState()` fetches `/maps` once into `mapStems` (a failed fetch or a non-OK answer gives `[]`);
  - both row loops route key `map_path` to a new `makeMapRow(parent, field, value)`;
  - when `mapStems` is empty, `makeMapRow` falls back to `makeRow`;
  - otherwise it builds a `select` with option value `maps/<stem>.fpsmap` and label `<stem>` per stem, in `/maps` order;
  - when `value` is non-empty and equals none of these, a first extra option carries `value` as value and label;
  - the option equal to `value` is selected; `onchange` sets `values.map_path`; `markAdvanced` as for every row.
- Page, generic enum: `makeSelectRow` prepends an option with value and label `value` when `value` is non-empty and not in `field.choices`, and selects it. `PLAN-small-3` relies on this for modes hidden from the list.
- `server_clamp`: append to `k_advanced_keys` (size 43) and to the comment's list ("Exactly these 43 keys"). No other change: both editors already honour `advanced`.
- Arm picker:
  - `loadoutArmWeaponOptions()` returns the token of every `loadoutTables.weapons` entry with `arm_only === true || category === 'small'`, in table order, no `'none'`;
  - new `loadoutArmWeaponShown(token)` returns `token` when it is in that list, else `'railgun'`;
  - `renderLoadoutCard` sets `values[armWeaponKey] = loadoutArmWeaponShown(values[armWeaponKey] || 'none')` whenever `armCategory === 'weapon'`, before the arm-weapon select and `renderLoadoutRightColumn`;
  - the model page does the same for `modelLoadout.arm_weapon` while `modelLoadout.arm_item === 'weapon'`, before its arm-weapon row;
  - the comment above `loadoutArmWeaponOptions` describes the new list (mirror of `fitsArmSlot` without the arm items, which `arm_item` picks); its `ISSUE 26-11-03-03` line is deleted;
  - in the issue file, delete item (a) and the `loadoutArmWeaponOptions` mention in `Where:`.

### Public API sketch

```cpp
/// \brief The body GET /maps answers: `{"maps":[...]}`, the stems of `catalog.listed` in its
///   order (ascending, as `makeMapCatalog` sorts them), each a JSON string with `"` and `\`
///   escaped. Internal maps (`catalog.all` minus `listed`) never appear. An empty `listed` gives
///   `{"maps":[]}`. Pure.
[[nodiscard]] std::string mapListJson(MapCatalog const& catalog);
```

Route comment added to `config_server.hpp`'s list:

```
//   GET  /maps                   JSON {"maps":[stem...]}: mapListJson of
//                                discoverMapCatalog(maps_dir, or the runtime maps dir when
//                                maps_dir is empty): every *.fpsmap stem not named in
//                                internal_maps.txt, ascending. The host tab's map_path
//                                dropdown offers "maps/<stem>.fpsmap" for each.
```

`FieldDescriptor::advanced` comment: "Exactly these 43 keys, no others:" followed by the current list plus `server_clamp`.

### Blast radius

- `src/unbound/serve/config_server.hpp`, `//src/unbound/serve:serve`: 8 dependents.
- `src/unbound/config/game_config_fields.hpp` (comment only) in `//src/unbound/config:config`: 86 dependents. Kept to the comment line; one rebuild.
- `src/unbound/world/map_catalog.hpp`: read, not changed.
- Size: 6 files (2 C++ in serve, the page, serve BUILD, `game_config_fields.cpp`, `game_config_fields.hpp`) plus the issue file; modules serve and config; about 40 coder turns.

### Derived data

- `configs/default.*.cfg`: unchanged (`server_clamp` stays in `default.server.cfg`; `advanced` only hides the row).
- The pinned advanced-key list in `config/game_config_test.cc` grows by one (tester).
- Snapshot, kernel hash, maps: none.

## Acceptance criteria

- `mapListJson` of a catalogue built by `makeMapCatalog({"b","a","testbed"}, {"testbed"})` is `{"maps":["a","b"]}` (`serve/config_server_test.cc`).
- `GET /maps` through `servePanel` on a temporary maps dir with `a.fpsmap`, `b.fpsmap` and an `internal_maps.txt` naming `b` answers `{"maps":["a"]}` (`config_server_test.cc`).
- `configSchemaJson()` marks `server_clamp` `"advanced":true`; the advanced keys are exactly the 43 listed in `FieldDescriptor::advanced`'s comment (`config/game_config_test.cc`).
- `config_page.html` diff:
  - `map_path` goes through `makeMapRow` in both row loops;
  - `makeSelectRow` keeps an unlisted current value;
  - `loadoutArmWeaponOptions` has no `'none'` and admits `arm_only`;
  - both arm-weapon callers normalise through `loadoutArmWeaponShown`.
- Issue 26-11-03-03 no longer lists item (a), and no `ISSUE 26-11-03-03` line sits above `loadoutArmWeaponOptions`.
- Merge gates pass, `scripts/dependency-graph.sh --check` included.

## Test contract

- `mapListJson`:
  - classes: empty `listed` gives `{"maps":[]}`; one stem; several stems in catalogue order;
  - an internal stem in `all` but not `listed` is absent;
  - a stem containing `"` or `\` is escaped (a JSON parser reads it back equal).
- `GET /maps` (HTTP, as the other route tests in `config_server_test.cc`):
  - a maps dir without `internal_maps.txt` lists every stem;
  - with it, the named stems are missing;
  - a missing maps dir answers `{"maps":[]}` with 200.
- Schema: `server_clamp` advanced; every other field's `advanced` unchanged.
- Smoke: start `servePanel` on a temp config dir and a temp maps dir; `GET /maps` then `GET /schema`. Every listed stem `s` gives a `map_path` value `maps/<s>.fpsmap` that `parseGameConfigDomain(k_server, "map_path = maps/<s>.fpsmap")` accepts without warning.
- Not testable here: the page's JS (no harness, issue 26-10-31-02); it is checked by the reviewer against the Design bullets and by P-CFG-37.
- Do not test: the shipped map list's contents; the count 43 as a literal apart from the existing pinned list.

## Playtest steps

- P-CFG-37 Host tab and arm picker: `./play --configure`, play > host, advanced options off.
  - Map dropdown. Correct: `map_path` is a dropdown of stems (drop, cave, skatepark, ...) without `testbed`, `tutorial`, `cave_stress`, `rolling_hills_1600x1600`. Pick `cave`, Save, reload the page: `cave` is selected and `configs/<active>.server.cfg` holds `map_path = maps/cave.fpsmap`. With `map_path = maps/testbed.fpsmap` written by hand, the dropdown shows `maps/testbed.fpsmap` selected, and a save keeps it.
  - server_clamp. Correct: no `server_clamp` row until "advanced options" is ticked; then it shows with none/y0/no_slice.
  - Arm picker: loadouts page, any card, Arm = Weapon. Correct: the picker lists Railgun and the small guns, no "none". A card whose file says `loadout_1_arm_item = weapon` and `loadout_1_arm_weapon = none` shows Railgun with the railgun's stat lines; Save writes `loadout_1_arm_weapon = railgun`. The model page's arm-weapon row behaves the same.
  - Wrong: internal maps listed; a hand-set map lost on save; "none" still offered; Railgun missing.

## Sequencing

1. `config_server.hpp`: declare `mapListJson` and the route comment. `config_server.cpp`: implement it and the `GET /maps` route. `serve/BUILD.bazel`: add `//src/unbound/world:map_catalog`. Builds alone.
2. `game_config_fields.cpp` and `.hpp`: `server_clamp` into the advanced keys and the comment list.
3. `config_page.html`: `/maps` fetch, `makeMapRow` in both loops, `makeSelectRow` unlisted value.
4. `config_page.html`: arm-weapon list and `loadoutArmWeaponShown` on card and model page; issue 26-11-03-03 item (a) and code link removed.

Runs in parallel with `PLAN-small-1` (disjoint hunks of `game_config_fields.cpp`) and `PLAN-small-5`. Must land before `PLAN-small-3` (which relies on step 3's unlisted value).

## Open questions

None. Decided with the developer: the browser arm picker drops "none", and a stored "none" shows and saves as railgun.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
