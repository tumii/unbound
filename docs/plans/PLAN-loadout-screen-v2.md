# PLAN-loadout-screen-v2: two-column loadout screen, the same in the browser, a hint in the settings menu

Status: ready
High pair: no
Sequence: 8 of 8 from `misc-loadouts-weapons.md` (after PLAN-loadout-free-slots; last, so every new weapon and the capacity model show up).
Backlog source: docs/backlog/misc-loadouts-weapons.md ("loadout screen improvements: web-version shall be refined to resemble in-game loadout screen more; esc-menu version (raw cfg viewer/editor) shall hint at loadout screen (N by default); in-game loadout screen shall get a visual overhaul: two column layout, choose things left, see stats right; if you select the armor, you see the hitpoints, energy, mass, available weapon capacity... on the right; then you have the number of slots ... the counter on the right shows, e.g., 0/1 heavy weapons; the stats of the last selected weapon is shown below the armor stats on the right; arm defaults to 'utility' and then has the grenade submenus, if it is de-selected there is a warning on the right that says: you cannot carry/return the flag without utility arm")
Concept sources: csvs/unbound - numbers - armors.csv stats rows (mass, armor, shield, energy, energy-regen, #thrusters, weaponslots, #grenades); csvs/unbound - loadout.csv "very special: the arm slot ... alternatives ... can, however, not effectively play the usual objective: the flag"; csvs/unbound - menus.csv row "loadouts: select your armor, your equipment, tune it, name it, put it into one of your unlimited ... slots" (nine slots today; "unlimited" stays out of scope).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Picking a loadout becomes a conversation with the game's own numbers: choose on the left, read on the right -- the suit's hitpoints/shield/energy/regen/mass/thrusters, the per-class capacity counters ("0/1 large"), the last-touched weapon's stats (dps from `nominalDps`, per-shot damage, rate, speed, splash, magazine), and the arm's flag warning. The browser panel renders the same two columns from the same numbers (served as JSON from the same C++ tables), and the settings menu's raw loadouts section points players to the screen. TARGET.md horizon 1 ("suit/weapon stats shown in the UI pulled from the game's own data tables") and "Config as data ... the browser UI, which round-trips the same text".

## Scope

- In: `app/loadout_stats` moves to `physics/loadout_stats.hpp` (`:types`, namespace `unbound`) and grows (suit block, capacity counters, per-weapon stats, arm block + warning); a pure `app::loadoutPanelModel` that turns a row + focused slot into the right column's lines; `drawLoadoutScreen` two-column layout; `GET /loadout_tables` JSON and the browser loadouts tab rebuilt as nine two-column cards (pickers left over the same config fields, stats right from the JSON), suit-dependent slot hiding and arm-dependent grenade pickers (ISSUES "Config/front-end mini findings" (c) and the second half of (d)); the settings menu hint + "Open loadout screen" button; tests; a viewer scene for the screen.
- Out: drag-and-drop; per-loadout inheritance settings; a stats comparison between two rows; browser-side live re-reading of saved loadouts by the running game (ISSUES "Weapons-balance follow-ups" (f)); the `default.loadouts.cfg` write-back problem (ISSUES "keeps turning up modified").

## Current state

- `app/loadout_screen.hpp/.cpp` (358 lines): `LoadoutScreen{open, rows[9], dirty}`, `drawLoadoutScreen(screen, config, config_dir, on_select)` renders nine rows top to bottom (name, suit combo, weapon combos wrapping, arm/grenade combos, a one-line stats string, Select) plus Save/Revert; `openLoadoutScreen`; `weaponOptionsForSlot`; `loadoutRowValid`.
- `app/loadout_stats.hpp/.cpp`: `LoadoutStats{suit_name, mass_kg, energy_max, armor_max, weapon_names[6], dps_estimate[6], grenade_count, grenade_line}`, `loadoutStats(loadout)`.
- `physics/suit.hpp`: per-suit `name/mass/energyMax/energyRegenPerSecond/armorMax/thrusterCount/grenadeCount/dashEnergyCost`; `sim_constants.hpp` `k_shield_max_hitpoints = 500`; `physics/loadout.hpp` (after PLAN-loadout-free-slots) `suitCapacity`, `suitWeaponSlotCount`, `weaponFitsLoadout`; `physics/weapon_rating.hpp` `nominalDps`, `nominalShotDamage`, `DamageProfile`; `weapon_table.hpp` `magazine`/`magazine_reload` (PLAN-impaler); `physics/flag.hpp` `armCanHandleFlag`; `weapon.hpp` `armItemName`, `armCapacity`.
- `serve/config_server.cpp`: the page's embedded HTML/JS; loadouts tab = flat field rows grouped by `loadoutGroupLabel`; `makeSelectRow` with `titleCaseToken`; JSON endpoints `configsJson`, `crosshairSelectorsJson`, `overviewJson` (hand-built strings, no library); `serve -> physics` is an allowed edge (`scripts/dependency_rules.txt`), `serve/BUILD.bazel` does not yet depend on `//src/unbound/physics:types`.
- `app/config_menu.cpp` L375-400: per-section `CollapsingHeader` + `drawDomainBar`; the `k_hud` section has an "Edit in browser" button that sets `*out_open_hud_browser`; `drawConfigMenu(menu, config, ..., hud_errors, bool* out_open_hud_browser)`.
- `app/main.cpp` L782/L1529: the loadout screen toggle on `bind_loadout_screen`.
- `tools/scene_viewer` `--menu loadout` renders the screen; scene `ui_c_loadout_screen.sh`.
- ISSUES "Loadouts tab in the browser panel is still a placeholder", "Deployables leftovers" (h) (`loadout_stats` doc ignores `arm_item` -- fixed by the move), "Config/front-end mini findings" (c)/(d).

## Design

Modules: `physics` (`loadout_stats.hpp/.cpp` new home, `:types` target member -- pure reads of `suit.hpp`, `loadout.hpp`, `weapon_table.hpp`, `weapon_rating.hpp`, `projectile_properties.hpp`, `grenade.hpp`, `arm_item.hpp`, `flag.hpp`), `app` (`loadout_screen`, new `loadout_panel_model.hpp/.cpp`, `config_menu`, `main.cpp`), `serve` (endpoint + JS + BUILD dep on `//src/unbound/physics:types`), tests. New BUILD dep `serve -> physics:types` (edge already allowed in `dependency_rules.txt`; state it in the commit).

### Stats (`physics/loadout_stats.hpp`)

```cpp
/// \brief One weapon's readout, every number from the catalogue and the rating leaf.
struct WeaponStats {
    WeaponType type;
    std::string_view name;               // weaponSpec().name
    SlotCategory category;               // weaponSpec().slot
    DamageProfile profile;
    double dps;                          // nominalDps
    double shot_damage;                  // nominalShotDamage
    double shots_per_second;             // pellets * 1e9 / fire_cooldown_ns (0 when cooldown 0)
    double muzzle_speed_kph;             // launch_speed_mm_per_second * 3.6 / 1000
    double splash_radius_m;              // yield explosion_radius_mm / 1000, 0 when no explosion
    std::uint8_t magazine;               // 0 = none
    double magazine_reload_s;            // 0 when no magazine
    bool arm_only;
};
/// \brief One class counter: carried vs capacity.
struct ClassCount { SlotCategory category; std::uint8_t used; std::uint8_t capacity; };
/// \brief One loadout's full readout.
struct LoadoutStats {
    std::string_view suit_name;
    double mass_kg; int armor_max; int shield_max; int energy_max; int energy_regen_per_s;
    int thruster_count; int dash_energy_cost;
    std::uint8_t weapon_slot_count;                                // suitWeaponSlotCount
    std::array<ClassCount, 4> class_counts;                        // sidearm, small, medium, large
    std::array<std::optional<WeaponStats>, k_inventory_slot_count> weapons;  // nullopt for k_none
    std::uint8_t arm_capacity;                                     // armCapacity(suit, arm_item)
    std::string arm_line;                                          // the old grenade_line rule
    bool arm_can_handle_flag;                                      // armCanHandleFlag(arm_item)
};
/// \brief `loadout`'s readout, read from the physics tables only (see each field). `class_counts`
///   counts the four positions' weapons by their own category (melee/arm excluded), capacity from
///   `suitCapacity`. Pure.
[[nodiscard]] LoadoutStats loadoutStats(Loadout const& loadout);
/// \brief `t`'s readout (the WeaponStats row above). \pre `t` is a valid WeaponType with pellets > 0.
[[nodiscard]] WeaponStats weaponStats(WeaponType t);
/// \brief The fixed warning shown when the arm cannot handle the flag.
inline constexpr std::string_view k_arm_flag_warning = "You cannot carry or return the flag without the utility arm.";
```

### Panel model (`app/loadout_panel_model.hpp`, pure, no ImGui)

```cpp
/// \brief The right column as text lines, one vector per block, ready to draw or to compare.
struct LoadoutPanelModel {
    std::vector<std::string> suit_lines;      // "Heavy", "Hitpoints 3500", "Shield 500", "Energy 4000 (+1000/s)", "Mass 700 kg", "Thrusters 8", "Weapon slots 4"
    std::vector<std::string> capacity_lines;  // "sidearm 1/1", "small 1/1", "medium 0/1", "large 0/1"
    std::vector<std::string> weapon_lines;    // for the focused weapon: name, "dps 1125", "per hit 750", "rate 1.5/s", "speed 500 km/h", "splash 4.5 m" (omitted when 0), "magazine 4, reload 2.0 s" (omitted when 0)
    std::vector<std::string> arm_lines;       // "Arm: 5 x Bouncy Explosive" or "Arm: Railgun (5 shots)" ...
    std::optional<std::string> warning;       // k_arm_flag_warning when !arm_can_handle_flag
};
/// \brief Builds the model for `row` with the weapon in `focused_slot` (nullopt or an empty slot ->
///   no weapon_lines). Number formatting: integers unless a value has a fractional part that matters
///   (rate and reload one decimal, speed integer, splash one decimal). Pure.
[[nodiscard]] LoadoutPanelModel loadoutPanelModel(LoadoutScreenRow const& row, std::optional<InventorySlot> focused_slot);
```

`LoadoutScreen` gains `int selected_row = 1` and `std::optional<InventorySlot> focused_slot`. `drawLoadoutScreen`: window split with `ImGui::BeginChild` left (55 %) / right (45 %). Left: a selectable list of the nine rows (key, name; INVALID tag), then for the selected row: name field, suit radio (Light/Medium/Heavy), one combo per position `1..suitWeaponSlotCount` (options `weaponOptionsForSlot(row.loadout, slot)`, live-filtered), arm combo (label "Arm: Utility" for `k_grenade`, then Protector/Weapon/Grapple), and under it -- only for `k_grenade` -- the chassis and payload combos ("grenade submenus"); Select/Save/Revert at the bottom. Any combo change sets `focused_slot` to that slot (suit/arm changes clear it) and runs `sanitizeLoadout` as today. Right: the four blocks of `loadoutPanelModel`, the warning in red. Keys 1-9 still select a row (main.cpp unchanged) and now also make it the `selected_row`.

### Browser (`serve`)

- `GET /loadout_tables` -> JSON: `{"suits":[{"token","name","hitpoints","shield","energy","regen","mass_kg","thrusters","grenades","slots","capacity":{"sidearm","small","medium","large"}}...], "weapons":[{"token","name","category","profile","dps","shot_damage","rate","speed_kph","splash_m","magazine","reload_s","arm_only"}...], "arm_items":[{"token","name","flag_capable"}...], "chassis":[tokens], "payloads":[tokens], "warning":"..."}` built with the same hand-rolled string style as `crosshairSelectorsJson`, from `loadoutStats`/`weaponStats`/`suitCapacity`/`armCanHandleFlag` -- no number typed in `serve`.
- JS: the loadouts tab renders nine cards; each card = left column (the row's existing `<select>`/`<input>` elements for `loadout_N_name/_suit/_weapon_1..4/_arm_item/_grenade_chassis/_grenade_payload/_arm_weapon`, so save/load/`values[]` are untouched) + right column (suit block, capacity counters, focused weapon block, arm line, warning) computed from `/loadout_tables` on every change. Position selects beyond the suit's `slots` are hidden; chassis/payload selects hidden unless arm_item is `grenade`; `_arm_weapon` hidden unless `weapon`; each weapon select's options are filtered by the same cumulative capacity rule (`capacityHolds` re-expressed in ~15 lines of JS -- the one duplicated rule; comment it as mirroring `physics/loadout.hpp`'s `capacityHolds`). The `<p class="dim">` placeholder text is removed.

### Settings menu

`drawConfigMenu` gains `bool* out_open_loadout_screen`; in the `k_loadouts` section, above the field rows: a wrapped line "Raw loadout fields. Edit them in the loadout screen (<key>)" where `<key>` = `config.bind_loadout_screen.primary` ("unbound" when empty), and a button "Open loadout screen" that sets the flag; main.cpp closes the menu and opens the loadout screen (the same call the N key uses) when it is set. Pure helper `app::loadoutHintText(GameConfig const&)` for the sentence (testable).

### Scene

`scenes/ui_c_loadout_screen.sh` re-shot; add `ui_f_loadout_screen_heavy_focus.sh` (`--menu loadout --loadout 3` with `focused_slot` set through a new `--menu-focus <slot>` flag on the scene script, default none) so the right column with weapon stats is photographed.

## Acceptance criteria

- `physics/loadout_stats.hpp` exists (`app/loadout_stats.*` deleted); `loadoutStats` fills every field from the tables; `weaponStats(k_disc_launcher_l).dps == nominalDps(...)`; class counts for heavy {mortar, pistol, chaingun_s, disc_m} = sidearm 1/1, small 1/1, medium 1/1, large 1/1. Counts are per class, `used` = weapons of exactly that category, `capacity` = the suit's count for that class -- so heavy {disc_m, disc_m, pistol, none} reads medium 2/1 and large 0/1 while the loadout is still valid (one medium rides the large capacity, `capacityHolds`). Document this on the field and pin it.
- `loadoutPanelModel` lines as specified; warning iff `!armCanHandleFlag`.
- Two-column screen; keys 1-9 select rows; live-filtered position combos; grenade combos only under Utility arm; INVALID/Select/Save/Revert behaviour unchanged.
- `/loadout_tables` returns valid JSON containing every `weaponConfigToken` of the table (except melee/arm_throw/none), the three suits, four arm items with `flag_capable` true only for grenade/protector, all chassis/payload tokens.
- Browser loadouts tab: nine cards, hidden slots per suit, arm-dependent pickers, right-column stats; save/load round-trips unchanged bytes for an unedited config.
- Settings menu loadouts section shows the hint with the live key name and the button opens the screen.
- Viewer scenes re-shot; ISSUES (c)/(d)/"Loadouts tab placeholder"/(h) closed by the orchestrator.

## Test contract

- `loadout_stats_test` (moved to physics): suit block values equal `LightSuit::...` etc. (compare against the suit API, not literals); shield == `k_shield_max_hitpoints`; class counts for the four cases above; `weapons[i]` nullopt for `k_none`; `weaponStats` for a magazine weapon (impaler M: magazine 4, reload 2.0) and a splash weapon (disc: splash 4.5) and a bullet (pistol: splash 0, magazine 0); `arm_can_handle_flag` for all five arm items; `arm_line` per arm item (the old `grenade_line` rules).
- `loadout_panel_model_test`: block contents for a heavy default with `focused_slot = k_weapon_4` (mortar lines present, "splash" line present, no "magazine" line); focused empty slot -> no weapon lines; warning present for `k_weapon` arm, absent for `k_grenade`; capacity line format "medium 0/1".
- `loadout_screen_test`: `weaponOptionsForSlot(row, slot)` filtering (a medium suit with disc_m in slot 1 offers no medium in slots 2-3); `selected_row` follows a 1-9 select; `focused_slot` set by a combo change (test through the pure state helper `app::noteLoadoutEdit(LoadoutScreen*, int row, InventorySlot)` the coder exposes for this).
- `config_server_test`: `/loadout_tables` status 200, JSON contains the tokens listed above (substring checks) and `"warning"`.
- `config_menu_test`: `loadoutHintText` with primary "N" and with an empty binding.
- Must NOT be tested: ImGui layout pixels, the JS (no harness -- the viewer/human confirm), exact number formatting beyond one example per rule.

## Playtest steps

PLAYTEST "Loadout screen v2": (1) `./play`, press N: two columns; click row 3 (heavy): right column shows Hitpoints 3500, Shield 500, Energy 4000, Mass 700 kg, Thrusters 8, Weapon slots 4, counters all 1/1. (2) Change slot 4 to "none": "large 0/1"; change slot 1 to Disc Launcher L: "large 1/1", "sidearm 0/1". (3) Click the slot-2 combo (chaingun S): the weapon block shows its dps/rate/speed. (4) Set Arm to Weapon: the red warning appears; back to Utility: grenade submenus return. (5) Esc menu, loadouts section: the hint names N and the button opens the screen. (6) `./play --configure`, loadouts tab: the same cards; hide/show behaves per suit and arm; save, reopen in game: identical. Wrong: any number differing between the game screen and the browser; over-corrected: pickers disabled instead of hidden.

## Sequencing

1. Move `loadout_stats` to `physics` (+BUILD `:types` member, namespace `unbound`, callers `app/loadout_screen.cpp`, tests moved) with the OLD fields only. Green.
2. Extend `LoadoutStats`/`WeaponStats`/`ClassCount` + tests.
3. `loadout_panel_model` + tests; `LoadoutScreen` state + `drawLoadoutScreen` two columns; `noteLoadoutEdit`; scene flag `--menu-focus`; scenes.
4. `serve`: BUILD dep, `/loadout_tables`, JS cards + tests.
5. Settings menu hint/button + main.cpp wiring + test; ISSUES/KEYS (no key change) updates.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` on every new declaration.
- [x] Numbers: none invented -- every displayed value is read from a table; the column split (55/45 %) is layout taste.
- [x] Dependency edges: `serve -> physics` allowed; `physics/loadout_stats` reads only `:types` leaves; no cycle.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
