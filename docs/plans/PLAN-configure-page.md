# PLAN-configure-page: host tab order, tooltips and mode rows; checkboxes; save from the config bar

Status: ready
Pair: normal
Backlog source: docs/backlog/PAGE0-server-config-etc.md (whole file), plus the developer's decisions in the planning session, quoted where they apply.
Concept sources: docs/TARGET.md "Browser-served front end" and "Config as data" ("plain `key = value` data, editable by hand or through the browser UI, which round-trips the same text"); guidance/unbound - menus.csv row "options" ("set your graphic config (separate for pub/comp/spectating), store them, share them ..."). No `guidance/deviation-*.md` or `under-playtest-*.md` touches these.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The browser panel (`./play --configure`) becomes easier to host from: the host tab lists the few rows a host needs, in a fixed order, each with a tooltip, and shows only the rows the chosen mode reads.
Every on/off value on the page is a checkbox, and saving is one control per config bar instead of a second global Save button.
This serves TARGET's "the browser is the control panel and launcher".

## Scope

- In:
  1. Config schema (`config`): a `help` text per descriptor, filled for all 29 server keys; a pure predicate saying which server keys a mode reads; both emitted by `GET /schema` (`"help"`, `"modes"`).
  2. Server descriptor order and advanced set: the twelve visible host rows in the drafted order, every other server key advanced, `server_clamp` last. `configs/default.server.cfg` follows the order.
  3. Page: tooltips from `"help"`; rows of keys the selected `game_mode` does not read are hidden.
  4. Page: a checkbox for every bool field, every int field ranged exactly 0..1 and every enum whose choices are exactly `on` and `off`; the model tab's "mesh armour" becomes a checkbox.
  5. Page: the bottom Save button goes; each config bar's button saves under the typed name, or over the selected config when the name field is empty. Same rule for the crosshair bar.
  6. Page: on the crosshair kind, the zoom dropdown sits next to its label, with a gap before the "resolved" text.
- Out (non-goals and follow-ups):
  - No config key is renamed (developer: "as recommended", keep keys, explain them). `ModeRules` is untouched.
  - No C++ type or file-format change: `upnp`, `friendly_fire`, `record_replays`, `tutorial_completed` stay `IntField` 0..1, `body_motion` and `death_debris` stay `EnumField` on/off. Only the page draws them as checkboxes.
  - The in-game settings menu (`app/config_menu.*`) gets the new order and advanced set through the shared table and nothing else: no tooltip, no mode filter, no new checkbox there.
  - `configs/rabbit.server.cfg` and `configs/ftdm.server.cfg` keep their line order (the parser is order-independent; the coder's path guard does not cover them).
  - Follow-ups, for the orchestrator to file:
    - **Boolean data stored as non-boolean** (developer: "boolean information shall be boolean also in the data"). Convert to `BoolField`: `upnp`, `friendly_fire`, `record_replays`, `tutorial_completed` (int 0/1; needs a decision on old files, since `parseBool` accepts only `true`/`false` and a personal player set holds `tutorial_completed = 1`), `body_motion`, `death_debris` (enum on/off). Same family: `attach_mode` is an enum `hold|toggle` while `trajectory_preview_toggle`, `marker_laser_toggle` and `melee_deploy_toggle` are bools for the same choice; the model shot spec's `mesh_armor` is the text `on|off` (`serve/model_shot_spec.hpp`). The comments at `game_config.hpp` `upnp` and `friendly_fire` still say "no BoolField kind in the descriptor table yet"; `BoolField` exists.
    - In-game settings menu: tooltips from `FieldDescriptor::help` and the mode filter from `fieldAppliesToMode`.
    - The page's script is still never parsed by the build (ISSUE 26-10-28-03); this plan's script changes are confirmed only by P-CFG-39.
    - The page has no "unsaved" mark; picking another config in a bar drops unsaved edits of that domain without asking (unchanged by this plan, more visible without the global Save).

## Current state

All cited from the code at `56e0ace`.

- Descriptor table: `src/unbound/config/game_config_fields.hpp` (`FieldDescriptor { key, section, spec, hidden, advanced }`, `fieldDescriptors()`), rows in `game_config_fields.cpp` `mutableFieldDescriptors()` (server rows at lines 485 to 525), advanced keys in `k_advanced_keys` (43 keys, marked by the `k_advanced_marked` pass). `serializeGameConfigDomain` (`game_config.cpp:582`) writes a domain's keys in table order, so table order is file order and page order.
- Server keys today, in table order: `map_path, net_port, upnp, server_name, max_players, server_clamp, respawn_delay_s, spawn_reservation_distance_m, game_mode, team_count, score_limit, match_limit, map_time_limit_s, time_limit_s, warmup_s, intermission_s, friendly_fire, suit_cap_light, suit_cap_medium, suit_cap_heavy, flag_return_s, ctf_overtime_min, flag_kill_holder, flag_kill_others, flag_hold_score, bots, bot_team, record_replays, replay_fidelity` (29). Advanced among them: `spawn_reservation_distance_m, ctf_overtime_min, bot_team, upnp, net_port, server_clamp`.
- Schema JSON: `game_config.cpp` `fieldSchemaJson` (line 351) emits `key, section, kind`, the per-kind constraints and `default`, then `"hidden":true`, then `"advanced":true`. Kind names: `int, bool, double, string, enum, color, keybind`. A `BoolField` is written `true`/`false` (`formatField`), and `parseBool` accepts only those two words.
- What the rules read (`src/unbound/rules/match.cpp`, `config/game_config.cpp` `modeRulesFromConfig`):
  - `score_limit`: starting lives under `k_lives`, kills under teamless `k_kills` (line 904), team score otherwise (916), round wins in round-based modes; nothing reads it under `ScoringKind::k_none`.
  - `match_limit`, `map_time_limit_s`: only through `mapLevel()` = `ladderNow() && ...` (line 687), i.e. `usesLadder(kind, life)` (`unbound/game/round_roster.hpp`).
  - `time_limit_s`: every mode (continuous match clock line 928, ladder round clock 649, shootout bout clock 502).
  - `friendly_fire`: `damageLands` (`physics/physics_world.hpp:362`) lets every hit land when either side is team 0, so it matters only with teams. `bot_team`: `resolveBotTeam(bot_team, team_count)`.
  - `ctf_overtime_min`: applied only for `k_ctf` (`game_config.cpp:49`). `flag_hold_score`: `team_count == 0` and `k_kills` (match.cpp 1016). `flag_kill_holder/others`: `k_kills` (1007) and `k_lives` (1033).
- Presets (`unbound/game/game_mode.hpp` `rulesFor`), the facts the predicate uses: roam (0 teams, `k_none`, continuous), duel (2, `k_rounds`, round-based), shootout (2, `k_rounds`, round-based), ffa (0, `k_kills`, continuous), tdm (2, `k_lives`, continuous), ctf (2, `k_captures`, continuous), control (2, `k_kills`, continuous), roughball (2, `k_captures`, continuous), slice_wars (2, `k_rounds`, round-based). Offered modes (`isOfferedMode`): roam, duel, shootout, ffa, tdm, ctf.
- Page: `src/unbound/serve/config_page/config_page.html` (2869 lines, embedded by `embed_html.py`).
  - Row builders: `makeRow` (340), `makeSelectRow` (1204), `makeMapRow` (1239), `makeBindRow` (1268), `makeHudRow` (885); `markAdvanced(row, field)` (336) is called by the first four.
  - The same kind dispatch is written twice: `loadConfigState` (1354 to 1369, over `keyOrder`) and `renderDomainForm` (1502 to 1509, over the schema).
  - A bool field renders through `makeRow` as a text input holding `true`/`false`.
  - Save: `<div id="actions">` (289) holds the Save button (`onclick="save()"`) and `setup-resume`. `save()` (2102) posts every domain; `start(mode)` (2289) calls it before every launch. `renderCfgBar` (1447) builds select, name input (placeholder `save as name`) and a `save as` button calling `saveDomainConfigAs(domain, name)` (2075), which today prompts when the name is empty. `crosshairSaveAs` (1047) answers "enter a name first" for an empty name. The server refuses a write to `default` (`config_server.cpp` 1423, 1465).
  - The player domain has no bar (`domainForm.player` is `form-tutorial`, there is no `cfg-player`); its one row is `tutorial_completed`.
  - Tutorial lock: `refreshPlayButtons` (2007) reads `document.getElementById('k_tutorial_completed').value !== '1'`; `refreshFromDisk` (1423) sets that input's `.value = '1'`.
  - Crosshair row (195 to 197): `label` elements are `flex:0 0 11em` (CSS line 37), so the zoom select sits 11em from its label and directly against `#crosshair-resolved`.
  - Model tab: `<select id="model-mesh-armor">` with `on`/`off` (228), read by `modelSpecText` as `field('model-mesh-armor')` (2642). No other reader.
- Page contract text: the `GET /` paragraph in `src/unbound/serve/config_server.hpp` (lines 60 to 122); `config_server_test.cc` checks the served page for the markers that paragraph names.
- Existing tests this plan's behaviour change breaks (the coder updates them to the new contract, keeping their intent): `config/game_config_test.cc` `GameConfigTest.ExactlyTheListedKeysAreAdvanced` (the key set) and `FlagScoreConfigTest.TheKeysAreVisibleServerIntFieldsRangedZeroToAThousand` (`EXPECT_FALSE(it->advanced)`; the three flag keys become advanced).
- STATUS "Config, front end, server browser" describes the panel. No open issue covers this work; ISSUE 26-10-28-03 (page script never parsed) is related and stays open.

## Design

Modules: `config` (data and one predicate), `serve` (page and its contract text), `configs/default.server.cfg`. New edge: `//src/unbound/config:config` -> `//unbound/game:round_roster` (package edge `config -> game` is already in `scripts/dependency_rules.txt`). No sim, wire, thread or map-format change. No KEYS.md impact.

### 1. Help text and mode predicate (config)

- `FieldDescriptor` gets a last member `std::string_view help{}` (appended after `advanced`, so the positional `{"player_uid", ..., true}` row still compiles).
- Help texts live in `game_config_fields.cpp` as a `k_field_help` array of `{key, text}` pairs next to `k_advanced_keys`, applied in the same static pass that marks `advanced`. Texts are plain ASCII, one line, no preset numbers (the presets are the source of those):

| key | help |
|---|---|
| `server_name` | Name shown to players who query this server. |
| `map_path` | Map the server starts on. |
| `game_mode` | Match mode the server starts with. /force mode or a passed vote changes it in game. |
| `max_players` | Player slots. A full server refuses further joins. |
| `score_limit` | What ends a match, by mode. ffa: kills of one player. ctf: captures. duel, shootout, slice_wars: round wins. tdm: lives each team starts with. 0 keeps the mode's preset. Not read in roam. |
| `match_limit` | duel and slice_wars: matches (sets) played on a map before the map ends. 0 keeps the mode's preset, -1 means no limit. |
| `map_time_limit_s` | duel and slice_wars: seconds a map runs before the map verdict decides it. 0 keeps the mode's preset, -1 means no map clock. |
| `time_limit_s` | Seconds of the live clock. ffa, tdm, ctf: length of a match. duel, slice_wars: length of a round, which then ends as a draw. shootout: the bout clock, after which both fighters lose armor. 0 keeps the mode's preset. |
| `friendly_fire` | Damage to teammates lands. Unticked keeps the mode's preset. |
| `warmup_s` | Shortest warmup before a match goes live, in seconds; with players present it then waits for /ready. 0 keeps the mode's preset. |
| `intermission_s` | Pause after a round or a match, in seconds. 0 keeps the mode's preset. |
| `record_replays` | Record a replay of every map from its start. /record starts and stops recording either way. |
| `team_count` | Team count override. 0 keeps the mode's own number of teams. Shootout always runs two. |
| `bots` | Test bots added at start; their suits cycle light, medium, heavy. 0 means none. |
| `bot_team` | Team the bots join when the mode has that team; otherwise they are teamless. |
| `respawn_delay_s` | Seconds a fresh spawn is held before it can move, fire or take damage. 0 means live at once. |
| `spawn_reservation_distance_m` | Closest a spawn pick may be to a teammate's chosen spot, in metres. |
| `suit_cap_light` | Share of a team that may field the light suit, in thirds: 0 closes it, 3 means no cap, -1 keeps the mode's preset. |
| `suit_cap_medium` | Share of a team that may field the medium suit, in thirds: 0 closes it, 3 means no cap, -1 keeps the mode's preset. |
| `suit_cap_heavy` | Share of a team that may field the heavy suit, in thirds: 0 closes it, 3 means no cap, -1 keeps the mode's preset. |
| `flag_return_s` | Seconds a dropped or flying flag waits before it returns home on its own. 0 keeps the default. |
| `ctf_overtime_min` | ctf: minutes of sudden death after the clock runs out on a tie. 0 means none, -1 means no end. |
| `flag_kill_holder` | What a kill by a flag carrier is worth: points in ffa, lives taken in tdm. |
| `flag_kill_others` | What a kill by anyone not carrying a flag is worth. 0 means only the carrier scores. |
| `flag_hold_score` | ffa: points per second for carrying a flag. 0 means none. |
| `replay_fidelity` | Detail of the replays this server records: low or high. |
| `net_port` | Port the server listens on. |
| `upnp` | Try a UPnP port forward for net_port on start; released on a clean stop. |
| `server_clamp` | none: free heading. y0: every client is clamped to the shared y=0 slice. no_slice: free heading, and clients may not use the 2D slice view. |

- `fieldAppliesToMode(key, kind)` in `game_config_fields.hpp`/`.cpp`, judged on the mode's preset. The implementation is this function:

```cpp
bool fieldAppliesToMode(std::string_view key, ModeKind kind) {
    ModeRules const preset = rulesFor(kind);
    bool const kills = preset.scoring == ScoringKind::k_kills;
    if (key == "score_limit") return preset.scoring != ScoringKind::k_none;
    if (key == "match_limit" || key == "map_time_limit_s") {
        return usesLadder(preset.kind, preset.life);
    }
    if (key == "friendly_fire" || key == "bot_team") return preset.team_count > 0;
    if (key == "ctf_overtime_min") return kind == ModeKind::k_ctf;
    if (key == "flag_hold_score") return preset.team_count == 0 && kills;
    if (key == "flag_kill_holder" || key == "flag_kill_others") {
        return kills || preset.scoring == ScoringKind::k_lives;
    }
    return true;
}
```

  With today's presets this gives: `score_limit` every mode but roam; `match_limit`, `map_time_limit_s` duel and slice_wars; `friendly_fire`, `bot_team` every mode but roam and ffa; `ctf_overtime_min` ctf; `flag_hold_score` ffa; `flag_kill_holder`, `flag_kill_others` ffa, tdm, control. Every other key, `time_limit_s` included, applies everywhere.
- `fieldSchemaJson` appends, after `"advanced"`: `,"modes":[...]` only when the predicate is false for at least one kind of `k_all_mode_kinds` (the `modeName` tokens of the kinds it is true for, in `k_all_mode_kinds` order), then `,"help":"..."` only when `help` is non-empty (through the file's `jsonString`).

### 2. Server order and advanced set (config, configs)

Server rows in `mutableFieldDescriptors()` are reordered to (other sections untouched):

1. Visible, in this order: `server_name, map_path, game_mode, max_players, score_limit, match_limit, map_time_limit_s, time_limit_s, friendly_fire, warmup_s, intermission_s, record_replays` (12).
2. Advanced, in this order: `team_count, bots, bot_team, respawn_delay_s, spawn_reservation_distance_m, suit_cap_light, suit_cap_medium, suit_cap_heavy, flag_return_s, ctf_overtime_min, flag_kill_holder, flag_kill_others, flag_hold_score, replay_fidelity, net_port, upnp, server_clamp` (17).

`k_advanced_keys` gains eleven keys: `team_count, bots, respawn_delay_s, suit_cap_light, suit_cap_medium, suit_cap_heavy, flag_return_s, flag_kill_holder, flag_kill_others, flag_hold_score, replay_fidelity` (43 + 11 = 54; the member comment in `game_config_fields.hpp` lists all 54 and says 54).
`configs/default.server.cfg`: the same 29 lines with unchanged values, in the new order.
The in-game settings menu reads the same table, so it shows the same order and hides the same keys without its advanced tick.

### 3. Page: one row dispatch, tooltips, mode rows

- `markAdvanced(row, field)` becomes `decorateRow(row, field, key)`: sets `row.dataset.key = key`, adds class `advanced` when `field.advanced`, and when `field.help` is set puts it in `row.title` and adds class `has-help`. All five row builders below call it.
- One dispatch `makeFieldRow(parent, field, key, value)` replaces both copies (in `loadConfigState` and `renderDomainForm`): `keybind` -> `makeBindRow`; key `map_path` -> `makeMapRow`; `checkTokens(field)` non-null -> `makeCheckRow`; `enum` -> `makeSelectRow`; section `hud` -> `makeHudRow`; else `makeRow`. `field` may be undefined (a key the schema does not know): it falls to `makeRow` as today.
- Mode rows: `applyModeRows()` walks every `.row[data-key]`, and toggles class `off-mode` on a row whose schema field has `modes` and whose `modes` does not include `values.game_mode`. It runs at the end of `loadConfigState`'s row loop, at the end of `renderDomainForm`, and from the `game_mode` select's change handler after `values.game_mode` is set. A hidden row keeps its value in `values` and is saved unchanged; the rules do not read it in that mode.
- CSS, after the two `.advanced` rules: `.row.off-mode, body.show-advanced .row.off-mode { display:none; }` (the second selector has the specificity of `body.show-advanced .row.advanced` and comes later, so an off-mode advanced row stays hidden with the tick on); `.row.has-help > label { cursor:help; text-decoration:underline dotted; }`.

Rows visible on the host tab with the advanced tick off, per offered mode: duel 12; shootout, tdm, ctf 10 (no `match_limit`, `map_time_limit_s`); ffa 9 (also no `friendly_fire`); roam 8 (also no `score_limit`).

### 4. Page: checkboxes

- `checkTokens(field)` returns `[on, off]` or `null`: kind `bool` -> `['true', 'false']`; kind `int` with `min === 0 && max === 1` -> `['1', '0']`; kind `enum` with exactly two choices that are `on` and `off` (either order) -> `['on', 'off']`; anything else, or no field, `null`.
- `makeCheckRow(parent, field, key, value)`: label (the key) plus `<input type="checkbox" id="k_<key>">`, checked when `value === on`. Its change listener is installed with `addEventListener` at creation and sets `values[key]` to `on` or `off`. A value that is neither token shows unchecked and stays in `values` until the first click.
- CSS: `.row input[type=checkbox] { flex:0 0 auto; }` (the general `.row input { flex:1 }` would stretch it).
- Tutorial lock: `refreshPlayButtons` reads `values.tutorial_completed !== '1'` instead of the input's `.value`; `refreshFromDisk` sets `field.checked = true` (and `values.tutorial_completed = '1'` as today). `hookTutorialLock` keeps listening on `k_tutorial_completed`; the row's own listener was installed first, so `values` is current when `refreshPlayButtons` runs.
- Model tab: `<select id="model-mesh-armor">` becomes `<input type="checkbox" id="model-mesh-armor" checked>`; `modelSpecText` writes `['mesh_armor', document.getElementById('model-mesh-armor').checked ? 'on' : 'off']`.

### 5. Page: save from the bar

- The Save button is removed from `#actions`; `setup-resume` stays there, and `showPage` keeps hiding `#actions` on home and info.
- `save()` stays as a function: `start(mode)` still calls it, so every launch writes all domains first (the launched process reads the files). This is also how a player-domain edit (`tutorial_completed`, which has no bar) reaches disk.
- `renderCfgBar`: button text `save`, name placeholder `new name`, button `title` "save under the typed name, or over the selected config when the name is empty".
- `saveDomainConfigAs(domain, name)`: an empty `name` becomes `activeSelection[domain]`; then, as today, the name `default` asks `promptReadOnlyName([domain])` and stops on cancel. The rest is unchanged (post, `active.cfg`, list reload, bar re-render, which also clears the name field).
- `renderCrosshairCfgBar` and `crosshairSaveAs(name)`: the same button text, placeholder and title; an empty name becomes `crosshairName`; the name `default` asks `promptReadOnlyName(['crosshair'])` and stops on cancel.

### 6. Page: crosshair zoom spacing

Line 196 becomes `<label id="crosshair-zoom-label" for="crosshair-zoom">zoom</label>` followed by the unchanged select. CSS: `#crosshair-zoom-label { flex:0 0 auto; margin:0 0.5em 0 1.5em; }` and `#crosshair-resolved { margin-left:2em; }`. These three lengths are engineering choices; P-CFG-39 judges them.

### Public API sketch

`src/unbound/config/game_config_fields.hpp`:

```cpp
struct FieldDescriptor {
    std::string_view key;
    ConfigSection section;
    FieldSpec spec;
    bool hidden = false;
    /// True for a field both editors show only while their "advanced options" tick is on.
    /// Exactly these 54 keys, no others: <the 43 keys listed today, then> team_count, bots,
    /// respawn_delay_s, suit_cap_light, suit_cap_medium, suit_cap_heavy, flag_return_s,
    /// flag_kill_holder, flag_kill_others, flag_hold_score, replay_fidelity.
    /// Parsing, serialization and the files are unaffected; configSchemaJson marks it
    /// "advanced":true.
    bool advanced = false;
    /// What the field does, for an editor's tooltip: one line of plain text without a line
    /// break; empty when the field has none. Every field of ConfigSection::k_server has one.
    /// Parsing and serialization never read it; configSchemaJson emits it as "help".
    std::string_view help{};
};

/// \brief One row per `GameConfig` field, in the order the config file groups them.
/// \detail The rows of ConfigSection::k_server come in this order: server_name, map_path,
///   game_mode, max_players, score_limit, match_limit, map_time_limit_s, time_limit_s,
///   friendly_fire, warmup_s, intermission_s, record_replays (none of them advanced), then the
///   section's advanced rows, of which server_clamp is the last.
std::vector<FieldDescriptor> const& fieldDescriptors();

/// \brief Whether a server started in mode `kind` reads the config key `key`.
/// \detail Judged on the mode's preset `rulesFor(kind)`; a `team_count` override in the same
///   config is not considered. Per key:
///   - score_limit: the preset's scoring is not ScoringKind::k_none.
///   - match_limit, map_time_limit_s: `usesLadder(preset.kind, preset.life)`.
///   - friendly_fire, bot_team: the preset has teams (team_count > 0).
///   - ctf_overtime_min: `kind` is ModeKind::k_ctf.
///   - flag_hold_score: the preset is teamless (team_count == 0) with ScoringKind::k_kills.
///   - flag_kill_holder, flag_kill_others: the preset's scoring is k_kills or k_lives.
///   - every other key, including one no descriptor has: true.
///   Pure; total over both arguments.
[[nodiscard]] bool fieldAppliesToMode(std::string_view key, ModeKind kind);
```

`src/unbound/config/game_config.hpp`:

```cpp
/// \brief A machine-readable description of every field (key/section/kind/constraints/default) as
///   JSON.
/// \detail Generated from the same descriptor table `parseGameConfig` and `serializeGameConfig`
///   use, one object per descriptor in table order. Served at GET /schema so the browser UI can
///   render itself instead of hardcoding field lists. After "default" an object carries, in this
///   order and each only when it applies: "hidden":true for a `hidden` field; "advanced":true for
///   an `advanced` field; "modes":[...] when `fieldAppliesToMode(key, kind)` is false for at least
///   one kind of `k_all_mode_kinds`, listing the `modeName` of every kind it is true for, in
///   `k_all_mode_kinds` order (a field every mode reads has no "modes" key); "help":"<text>" when
///   the descriptor's `help` is not empty, the text JSON-escaped (`"`, `\` and line breaks).
std::string configSchemaJson();
```

`src/unbound/serve/config_server.hpp`, `GET /` paragraph. Replace the sentence "The tutorial_completed row renders in `form-tutorial`; ... are disabled until it reads 1." and add the rest, as comment text in the paragraph's style:

```
The tutorial_completed row renders in `form-tutorial` as a checkbox; `btn-play-local`,
`btn-play-host` and `btn-play-connect` are disabled until it is ticked.
Field rows: a field of kind bool, a field of kind int whose schema range is exactly 0..1, and a
field of kind enum whose choices are exactly "on" and "off" render as
<input type="checkbox" id="k_<key>">, writing true/false, 1/0 and on/off; the file text is
unchanged by the widget. A row whose schema entry has "help" carries that text as its `title`
and the class `has-help`. A row whose schema entry has "modes" carries the class `off-mode`
and is not shown while the selected game_mode is not in that list, with or without the advanced
tick; its value stays and is saved unchanged. The page's CSS has a `.off-mode` class selector.
Saving: the page has no global save control (it contains no `onclick="save()"`). Each config
bar (`cfg-<domain>`, `cfg-crosshair`) holds a name field and one button labelled "save": with a
name it saves the shown values under that name and selects it; with an empty name it saves over
the selected config; when that name is `default` it asks for a new name first and saves nothing
on cancel. Every launch (Play local, Play host, dedicated server, Connect, Start tutorial) first
writes all domains, as before. The `actions` element holds only `setup-resume`.
Crosshair kind: the zoom select `crosshair-zoom` follows its label `crosshair-zoom-label`.
Model tab: `model-mesh-armor` is an <input type="checkbox">, ticked by default; ticked sends
mesh_armor on, unticked off.
```

### Blast radius

| Changed file | Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`, of 1324 targets) |
|---|---|---|
| `config/game_config_fields.hpp`, `game_config.hpp` (comment only), `game_config_fields.cpp`, `game_config.cpp`, `config/BUILD.bazel` | `//src/unbound/config:config` | 89 |
| `serve/config_page/config_page.html` | `//src/unbound/serve:config_page` | 10 |
| `serve/config_server.hpp` (comment only) | `//src/unbound/serve:serve` | 8 |
| `configs/default.server.cfg` | data of `config:default_config_files_test`, `dist`, both binaries | not compiled |

`game_config.hpp` and `game_config_fields.hpp` are the shared headers (89 dependents, app and session among them). Both header edits are in sequencing step 1 and are not touched again; steps 2 to 4 change `.cpp`, the page and one comment in `serve`. `unbound/game/game_mode.hpp` (743 dependents) is not touched.
Size: 8 changed files plus the two existing tests named above, 2 modules, about 70 coder turns.

### Derived data

- `configs/default.server.cfg` line order: in scope (step 2). `rabbit.server.cfg`, `ftdm.server.cfg`: out of scope, still valid.
- Personal `*.server.cfg` files: still parse; the page and the next save write them in the new order. No value is lost.
- The advanced-key count in the `FieldDescriptor::advanced` comment and in `game_config_test.cc`'s comment (it says 41, the header 43): becomes 54 in the header; the existing test's set follows.
- STATUS "Config, front end, server browser" bullet on the browser panel, and PLAYTEST P-CFG-37 (its "Pick `cave`, Save" now means the bar's save button): the orchestrator rewrites both when the plan lands.
- Snapshot version, kernel hash, replay format, maps, hold tables, KEYS.md: none (checked: no sim, wire or binding change).

## Acceptance criteria

1. `fieldDescriptors()` lists the server section in the order of Design 2; exactly the 54 keys of the `advanced` comment are advanced; no other section's order or flags changed.
2. Every server-section descriptor has a non-empty single-line `help`, equal to the table in Design 1; no descriptor of another section has one.
3. `fieldAppliesToMode` is the function quoted in Design 1, declared with the Doxygen of the API sketch.
4. `configSchemaJson()` emits `"modes"` and `"help"` as the API sketch states; `score_limit`'s object lists every mode but roam, `match_limit`'s lists duel and slice_wars, `time_limit_s`'s has no `"modes"`.
5. `configs/default.server.cfg` holds the 29 server keys once each, values unchanged, in table order; `bazel test //src/unbound/config/...` passes.
6. The served page contains no `onclick="save()"`; `#actions` holds only `setup-resume`; `save()` is still defined and still called by `start`.
7. Both bar builders create a button with text `save`; `saveDomainConfigAs` and `crosshairSaveAs` map an empty name to the selected name and ask through `promptReadOnlyName` only when the resulting name is `default`.
8. The page has one field-row dispatch (`makeFieldRow`) used by `loadConfigState` and `renderDomainForm`; `checkTokens` implements the three cases of Design 4 and no other.
9. `refreshPlayButtons` reads `values.tutorial_completed`; no code reads or writes `.value` of `k_tutorial_completed`.
10. `applyModeRows` runs after both form renders and on a `game_mode` change; the CSS hides `.row.off-mode` also under `body.show-advanced`.
11. `model-mesh-armor` is a checkbox and `modelSpecText` sends `on` or `off` from `.checked`.
12. The zoom label has id `crosshair-zoom-label` and the two CSS rules of Design 6 exist; no `id` occurs twice in the page.
13. The `GET /` paragraph of `config_server.hpp` carries the text of the API sketch; `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`fieldAppliesToMode(key, kind)`, for every kind of `k_all_mode_kinds`:
- A restricted key: the result equals the relation the Doxygen states, computed by the test from `rulesFor(kind)` and `usesLadder` (not from a literal mode list). Cover each of the six rules.
- An unrestricted server key (`time_limit_s`, `warmup_s`, `team_count`), a key of another section, an unknown key and the empty key: true for every kind.
- No precondition; nothing is undefined.

`fieldDescriptors()`:
- Server order: the twelve named keys are the section's first twelve, in the documented order, none advanced; every later server row is advanced; the last is `server_clamp`.
- The advanced set equals the 54 keys of the comment (this list is the documented contract).
- Every server-section row has a non-empty `help` without a line break.

`configSchemaJson()`:
- `"modes"` is present exactly for the fields where `fieldAppliesToMode` is false for some kind; its tokens are the `modeName`s of the true kinds in `k_all_mode_kinds` order.
- `"help"` is present exactly for the fields with a non-empty `help` and carries that text; a `"` or `\` in a help text would be escaped (check the escaping rule on what the table holds; do not require such a character to exist).
- Order inside one object: `"hidden"`, `"advanced"`, `"modes"`, `"help"` after `"default"`, for an object that has several of them.
- The existing parse, serialize and default-file suites still hold: the default server file lists every server key once and round-trips.

Served page (`GET /`, substring checks as in `config_server_test.cc`; there is no script engine, so behaviour is not testable): the markers the `GET /` paragraph names: no `onclick="save()"`; `off-mode` as a CSS class selector; `has-help`; `crosshair-zoom-label` before `crosshair-zoom` in the markup; `model-mesh-armor` inside an `<input type="checkbox"` tag; no duplicate `id`.

Smoke: start the panel on a temp config dir (the suite's `withPanel`), `GET /schema`, find the `score_limit` and `match_limit` objects and check their `"modes"` against `fieldAppliesToMode`; `POST /configs/server/<name>` with `serializeGameConfigDomain(k_server, GameConfig{})` and read it back unchanged in the new key order.

Must not be tested: the wording of any help text; which modes a key applies to as literals; preset numbers; CSS lengths; button texts beyond what the `GET /` paragraph states; anything the page's script does at run time; that sections other than server have no help.

## Playtest steps

- P-CFG-39 Configure page (unphotographed: browser panel). `./play --configure` with a named (non-default) server and game config selected.
  - Save: no Save button at the bottom of any page. settings > game: change `fov_deg`, press the bar's `save` with the name field empty, reload the page: the value is kept and the same config is selected. Type `probe` and press `save`: `configs/probe.game.cfg` exists and is selected. Select `default`, change a value, press `save` with an empty name: a prompt asks for a name; Cancel writes nothing. Correct: as described. Wrong: "enter a name" on an empty field; a write to `default.*.cfg`; edits lost after `save`.
  - Host order: play > host, advanced off, mode duel. Correct: exactly `server_name, map_path, game_mode, max_players, score_limit, match_limit, map_time_limit_s, time_limit_s, friendly_fire, warmup_s, intermission_s, record_replays`, top to bottom. Tick advanced: `team_count` is the first new row, `server_clamp` the last.
  - Mode rows: switch `game_mode` to ffa: `match_limit`, `map_time_limit_s` and `friendly_fire` disappear at once; to roam: `score_limit` too; back to duel: all return with their values. With advanced on and mode ffa, `ctf_overtime_min` and `bot_team` are absent and `flag_hold_score` is present. Wrong: a row that needs a reload to appear; a hidden row's value reset after `save`.
  - Tooltips: hover each host row's label: a one-line explanation appears; `score_limit`'s names what it counts per mode. Wrong: no tooltip, or raw markup in it.
  - Checkboxes: `friendly_fire`, `record_replays`, `upnp` (advanced), settings > graphics `vsync`, `body_motion`, `death_debris`, settings > input `jet_down_enabled`, play > tutorial `tutorial_completed` (advanced) are checkboxes at the left of the value column, not stretched. Tick `friendly_fire`, `save`: the file holds `friendly_fire = 1`; `body_motion` unticked writes `off`, `vsync` ticked writes `true`. Untick `tutorial_completed`: the Play buttons grey out at once; tick it: they return. loadouts > model: "mesh armour" is a ticked checkbox; Render with it unticked draws the suit without mesh armour.
  - Launch still saves: change `bots` (advanced) without pressing `save`, press Play local: the game starts with that bot count.
  - Crosshair zoom: settings > hud > crosshairs. Correct: the zoom dropdown sits right after the word "zoom", with a clear gap before "resolved: ...". Wrong: the dropdown glued to "resolved"; over-corrected: "zoom" glued to the preview-weapon dropdown.

Orchestrator: P-CFG-37's "Pick `cave`, Save" becomes "press the bar's `save`".

## Sequencing

Each step builds and passes `bazel test //src/unbound/config/... //src/unbound/serve/...` on its own.

1. Shared headers, once. `config/BUILD.bazel`: add `//unbound/game:round_roster` to `:config`. `game_config_fields.hpp`: include `unbound/game/game_mode.hpp`, add `FieldDescriptor::help`, the new `advanced` comment text, the `fieldDescriptors()` detail and the `fieldAppliesToMode` declaration. `game_config_fields.cpp`: include `unbound/game/round_roster.hpp`, define `fieldAppliesToMode`. `game_config.hpp`: the `configSchemaJson` Doxygen. (The comments describe step 2's table; the step still builds and passes.)
2. Table and schema. `game_config_fields.cpp`: reorder the server rows, extend `k_advanced_keys`, add `k_field_help` and apply it in the marking pass. `game_config.cpp` `fieldSchemaJson`: emit `"modes"` and `"help"`. `configs/default.server.cfg`: reorder. Update the two existing tests named in "Current state" to the new contract.
3. Page rows. `config_page.html`: `decorateRow`, `makeFieldRow`, `checkTokens`, `makeCheckRow`, `applyModeRows`, the CSS of Design 3 and 4, the tutorial-lock reads, the model checkbox.
4. Page save and spacing. `config_page.html`: remove the Save button, the two bars and their save functions, the zoom label and CSS. `config_server.hpp`: the `GET /` paragraph.

After steps 3 and 4 re-read the whole `<script>` diff for balanced braces and parentheses: nothing in the build parses it (ISSUE 26-10-28-03).
Steps 3 and 4 touch only `serve` and can run beside any plan that does not edit `config_page.html` or `config_server.hpp`; steps 1 and 2 rebuild 89 targets and should not overlap another plan that edits `game_config*.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none is: the predicate is total).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (29 server keys = 12 visible + 17 advanced; 43 + 11 = 54 advanced; rows per mode 12 / 10 / 9 / 8 from the predicate over the presets).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises: none; no probe needed. Derived data is listed.
- [x] Playtest and issue IDs are free or exist (P-CFG-39 free, ISSUE 26-10-28-03 exists); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (`config -> game` is in the rules file); no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (nothing in the sim is touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
