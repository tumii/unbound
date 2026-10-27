# PLAN-config-domain-split: game, sound and recording config domains

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-html-pages.md ("also split the config files accordingly (i.e., the player config is mainly the name, colors and unique id, game/sound/recording are new sub configs)"); series 2 of 3, after PLAN-configure-page-extract, before PLAN-configure-navigation
Concept sources: guidance/unbound - menus.csv rows ",options,\"set your graphic config (separate for pub/comp/spectating), store them, share them. same applies for hud (...) and input config\"" and ",profile,\"manage your account, and what information you share. E.g. your config, your loadouts, your custom crosshair, your rig,...\"". No deviation touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Today the `player` domain mixes identity with game preferences and replay settings, and `graphics` holds volumes, cameras and spectator flight.
After this plan the player file holds only identity, and three new domains each get their own file and selector: `game` (colours, units, kill-cam, FOV, cameras, spectator flight), `sound` (volumes) and `recording` (client replay settings). The menus row asks to store and share configs by kind.
PLAN-configure-navigation then gives each domain its own page in the browser panel.

## Scope

- In:
  - three new `ConfigSection`s, `k_game`, `k_sound` and `k_recording`, and a new canonical domain order;
  - moving each key in the table below to its domain;
  - three new shipped default files; the moved lines are removed from `default.player.cfg` and `default.graphics.cfg`;
  - `loadGameConfigNamedSet` keeps the rest of a domain when a file carries a key of another domain;
  - `fieldAppliesLive` and `sectionAppliesLive` keep every key's live/restart status;
  - `applyDisplaySetup` stops writing `view_mode`;
  - the browser page gets interim forms and selectors for the new domains, so it keeps loading and saving correctly until PLAN-configure-navigation;
  - docs that say "six" domains say "nine".
- Out:
  - migrating existing personal sets: the developer decided against it. An old personal file that still carries a moved key warns on load and drops that line on its next save; selecting the player in the panel's player card (`POST /players/select`, `ensureNamedConfigFiles`) writes the missing new-domain files from the defaults.
  - the page navigation restructure (PLAN-configure-navigation);
  - the in-game menu's layout beyond what the new sections produce on their own;
  - moving the server's `record_replays`/`replay_fidelity`: they stay in `server` (developer decision);
  - any value change: every moved key keeps today's default value and today's range.

## Current state

- `src/unbound/config/config_section.hpp`: `enum class ConfigSection { k_graphics, k_input, k_player, k_server, k_hud, k_loadouts }`.
- `src/unbound/config/game_config.cpp`: `configSectionName` (switch), `allConfigSections()` (static vector in enum order), `sectionComment` (switch, about line 249, one `-- X --` comment per domain in serialized text), `loadGameConfigNamedSet` (about line 888; on `!result.ok()` it warns and `continue`s, which drops the whole domain), `loadGameConfigFromDomains` (already applies `result.config` despite errors), `ensureConfigDir`, `ensureNamedConfigFiles`.
- `parseGameConfigDomain` already applies every in-domain line even when another line is a cross-domain error. Only the caller decides to drop. It stays unchanged: `POST /configs/<domain>/<name>` keeps answering 400 on a cross-domain key.
- `src/unbound/config/game_config_fields.cpp`: one `FieldDescriptor{key, ConfigSection::k_..., spec}` per key. The moved keys today sit in `k_player` (colour scheme, overrides, speed unit, kill cam, replay keys) and `k_graphics` (volumes, view mode, tilt, FOV, third-person, spectator flight).
- `src/unbound/app/config_menu.cpp`: `fieldAppliesLive` (line 49, live = whole input/player/hud domains plus a key list), file-local `sectionAppliesLive` (line 120: input, player, hud). Its header `config_menu.hpp` lines 39-58 document the rule.
- `src/unbound/serve/first_start.cpp` `applyDisplaySetup` sets `view_mode = "first"` (doc in `first_start.hpp` line 68, test in `first_start_test.cc` line 308). `POST /setup/display` writes only the graphics and hud domains (`config_server.cpp` about line 3786), so after the move `view_mode` would be set but never saved.
- Browser page (after PLAN-configure-page-extract: `src/unbound/serve/config_page/config_page.html`): `domainTab` maps domain to tab; `load()` places rows into a per-tab `forms` map; `renderDomainForm` has a per-domain `formId` map; `save()`, `activeSelectionText()` and the cfgbar loop iterate `domainTab`. A domain missing from `domainTab` is neither saved nor written to `active.cfg`.
- `configs/BUILD.bazel` `:default_cfgs` globs `default.*.cfg`, so the dist zip and tests pick up new files on their own. `config/default_config_files_test.cc` is parametrized over `allConfigSections()`.
- Issue `low-26-09-19-11-config-loader-schema-cleanups.md` item (b) asks the developer to decide whether a bad or foreign key drops the whole domain. Decision: keep the rest of the domain in every case. This plan resolves item (b); the orchestrator ticks it.
- STATUS "Config, front end, server browser" lists the six domains (orchestrator updates it).

## Design

### Domains and order

`ConfigSection` becomes, in this order (the enum order and `allConfigSections()` order are the same):

```
k_player, k_game, k_graphics, k_sound, k_hud, k_input, k_loadouts, k_recording, k_server
```

Tokens (`configSectionName`): `player`, `game`, `graphics`, `sound`, `hud`, `input`, `loadouts`, `recording`, `server`.
`sectionComment`: `-- Game --`, `-- Sound --`, `-- Recording --` for the new ones; the old texts stay.
The order is an engineering choice. It follows the panel after PLAN-configure-navigation: identity, then the settings pages, loadouts, record, host. It sets the order of `active.cfg` lines, of the in-game menu's sections and of the domain list in the 409 message.

### Key table (the contract)

| Domain | Keys |
|---|---|
| player | `player_name`, `player_color`, `effect_color`, `player_uid` (hidden), `tutorial_completed` (advanced) |
| game | `color_scheme`, the 16 `color_own_*`/`color_enemy_*` overrides (`team`, `player`, `effect`, `projectile`, each with `_percent`), `speed_unit`, `kill_cam`, `view_mode`, `first_person_tilt_percent`, `fov_min_deg`, `fov_deg`, `fov_max_deg`, `fov_step_deg`, `fov_transition_ms`, `third_{1,2,3}_{enabled,distance_m,height_m,side_m}` (12), `spectator_fly_speed_mps`, `spectator_fly_boost`, `spectator_flyto_max_speed_mps`, `spectator_flyto_accel_mps2`, `spectator_flyto_turn_dps` |
| graphics | `window_width`, `window_height`, `max_render_fps`, `render_mode`, `suit_model`, `body_motion`, `death_debris`, `glow_percent`, `self_view`, `window_mode`, `screenshot_dir` |
| sound | `master_volume_percent`, `hit_sound_percent`, `hit_confirm_sound_percent`, `getting_hit_sound_percent`, `voice_line_sound_percent` |
| recording | `client_record_replays`, `client_replay_fidelity`, `replay_ring`, `spectator_rewind_buffer` |
| server, input, hud, loadouts | unchanged (`record_replays`, `replay_fidelity` stay in server) |

Only the `section` member of each moved descriptor changes. Key, spec, range, `hidden` and `advanced` stay. Descriptor order in `fieldDescriptors()` stays as it is, so each domain serializes its keys in their current relative order.

### Files

- `configs/default.game.cfg`, `configs/default.sound.cfg`, `configs/default.recording.cfg`: first line `# unbound <domain> configuration -- edited by hand or via the browser config UI.`, the same form as the existing defaults. Then each moved key's line moved verbatim, value unchanged, from `default.player.cfg`/`default.graphics.cfg`, in descriptor order.
- Remove those lines from `default.player.cfg` and `default.graphics.cfg`. The `# ISSUE 26-08-04-05 ...` comment above `player_uid` stays.
- No back-compat reader, no migration code, no script (developer decision).

### Loader

`loadGameConfigNamedSet`: when `parseGameConfigDomain` returns errors (cross-domain keys), append each error to `warnings` and still adopt `result.config`, the same as `loadGameConfigFromDomains`. A missing domain file keeps today's behaviour: schema defaults plus a warning.

### Live rule (app/config_menu)

`fieldAppliesLive(field)` is true exactly for:
- every field of `k_input`, `k_player`, `k_hud`, `k_sound` and `k_recording`;
- in `k_game`: `color_scheme`, all 16 `color_own_*`/`color_enemy_*` keys, `speed_unit`, `kill_cam`, `first_person_tilt_percent` and the five `fov_*` keys. `view_mode`, `third_*` and `spectator_*` are restart-only.
- in `k_graphics`: `window_mode`, `suit_model`, `body_motion`, `death_debris`, `glow_percent`, `self_view`;
- in `k_server`: `respawn_delay_s`, `spawn_reservation_distance_m`.

The result is exactly today's per-key answer, so no key changes liveness. `sectionAppliesLive` (file-local) is true for `k_input`, `k_player`, `k_hud`, `k_sound` and `k_recording`. The menu's explanatory text ("input, player identity and volume apply immediately; ...") stays.

### First start

`applyDisplaySetup` no longer touches `view_mode` (it is a game preference now). It still sets `render_mode = "3d"`. `POST /setup/display` keeps writing graphics and hud only.

### Browser page interim (`config_page/config_page.html`)

- `domainTab` adds `game: 'settings'`, `sound: 'settings'`, `recording: 'replays'`, and lists the domains in the canonical order above.
- Introduce one map `const domainForm = { player: 'form-player', game: 'form-game', graphics: 'form-settings', sound: 'form-sound', hud: 'form-hud', input: 'form-bindings', loadouts: 'form-loadouts', recording: 'form-recording', server: 'form-serve' }`. `load()` places each row into `domainForm[section]` (unknown keys go to `form-settings`), and `renderDomainForm` uses the same map. Both previous ad-hoc maps go.
- `#tab-settings`: `cfg-game`/`form-game` before the graphics bar, `cfg-sound`/`form-sound` after `form-settings`. `#tab-replays`: `cfg-recording`/`form-recording` after `#replay-preview`.
- `savePlayerEdit()` re-posts the fetched player file with three lines replaced. Before posting, it drops every `key = value` line whose key has a schema entry (`fieldsByKey[key]`) with `section !== 'player'`; comment lines and unknown keys stay. Without this, an old personal player file that still carries `color_scheme` would answer 400 to every card edit.

### Docs in code

Every "six" domain count in `game_config.hpp`, `config_section.hpp`, `config_server.hpp` (POST /config, GET /configs/active), `config_menu.hpp` and `first_start.hpp` becomes nine (or "every domain"). `ensureNamedConfigFiles` returns 0..9. The `configSectionName` token list in its `\brief` names all nine. `fieldAppliesLive`'s `\detail` is rewritten to the rule above. `ConfigSection`'s `\detail` names what `k_game`, `k_sound` and `k_recording` hold.

### Dependencies, threads, wire

No new edge. No thread change. No wire, snapshot or replay change. KEYS.md is unaffected.

### Public API sketch

```cpp
// config_section.hpp
/// \brief One named-config domain (configs/<name>.<domain>.cfg): a field belongs to exactly one.
/// \detail Enum order is the canonical domain order (allConfigSections()). `k_player` holds
///   identity (name, player and effect colour, uid, tutorial flag); `k_game` colour scheme and
///   overrides, speed unit, kill-cam, FOV, view mode, first-person tilt, third-person cameras and
///   spectator flight; `k_graphics` window, renderer and drawing detail; `k_sound` the volumes;
///   `k_recording` the client's replay recording, replay ring and spectator rewind buffer;
///   `k_server` the hosted session's map, rules, net and server-side recording; `k_input`
///   bindings and mouse; `k_hud` and `k_loadouts` the HUD layout lines and the nine loadouts.
enum class ConfigSection { k_player, k_game, k_graphics, k_sound, k_hud, k_input, k_loadouts,
                           k_recording, k_server };

// game_config.hpp
/// \brief The domain token `section` serializes as in the schema, file suffixes and active.cfg
///   keys: "player", "game", "graphics", "sound", "hud", "input", "loadouts", "recording",
///   "server".
std::string_view configSectionName(ConfigSection section);

/// \brief All nine sections in canonical order (player, game, graphics, sound, hud, input,
///   loadouts, recording, server).
/// \detail What a full load, seed or migration iterates over; also the order of active.cfg lines.
std::vector<ConfigSection> const& allConfigSections();

/// \brief Loads every domain of the saved set `name` from `dir` (`<name>.<domain>.cfg`),
///   ignoring active.cfg.
/// \detail Each domain is parsed onto the schema defaults with parseGameConfigDomain. A missing
///   domain file yields that domain's schema defaults (no fallback to default.<domain>.cfg) and
///   warns. An unknown key, a bad value or a key of another domain warns (each
///   parseGameConfigDomain warning and error is appended to `warnings` when non-null) and only
///   that line is skipped: the rest of the domain's lines apply. Writes nothing; `player_uid` is
///   whatever the player file holds (empty when absent).
/// \pre isValidConfigName(name).
[[nodiscard]] GameConfig loadGameConfigNamedSet(std::string const& dir, std::string const& name,
                                                std::vector<std::string>* warnings = nullptr);

// app/config_menu.hpp
/// \brief Whether an edit to this field takes effect in the running session or sound thread
///   with no restart.
/// \detail True for every field of the input, player, hud, sound and recording domains; in game
///   for color_scheme, the sixteen color_own_* / color_enemy_* keys, speed_unit, kill_cam,
///   first_person_tilt_percent and the five fov_* keys (view_mode, third_* and spectator_* need a
///   relaunch); in graphics for window_mode, suit_model, body_motion, death_debris, glow_percent
///   and self_view (window size, render backend and max_render_fps need a relaunch); in server for
///   respawn_delay_s and spawn_reservation_distance_m (local play and hosting; a joined client
///   uses the host's value). Everything else is restart-only. Pure.
[[nodiscard]] bool fieldAppliesLive(FieldDescriptor const& field);

// serve/first_start.hpp (applyDisplaySetup: only the changed sentence)
///   ... for every level render_mode = "3d"; view_mode and every other field outside the
///   graphics domain's window and detail keys are left as they were.
```

`configSectionFromName`, `parseGameConfigDomain`, `serializeGameConfigDomain`, `readActiveSelection` (a domain missing from active.cfg still reads "default"), `writeActiveSelection`, `ensureConfigDir`, `loadGameConfigFromDomains` and `ensureNamedConfigFiles` keep their signatures. Their docs only get the count and domain list updated.

## Acceptance criteria

- `ConfigSection` and `allConfigSections()` hold the nine domains in the order above. `configSectionFromName(configSectionName(s)) == s` for all nine.
- Every key in the key table reports the listed domain in `fieldDescriptors()` and in `GET /schema` (`"section":"<token>"`). No other key changed domain.
- `configs/default.{game,sound,recording}.cfg` exist. Every one of the nine default files lists exactly its domain's keys (`default_config_files_test` passes over all nine). Each moved key's value equals today's value in `default.player.cfg`/`default.graphics.cfg`.
- A fresh config dir (`ensureConfigDir`) gets nine `default.<domain>.cfg` files.
- `loadGameConfigNamedSet` on a set whose player file also carries `color_scheme` and `kill_cam`: the player name, colours and uid load from the file, and the warnings name both foreign keys.
- `POST /configs/player/<name>` with a body containing `speed_unit = ms` still answers 400.
- `GET /configs/active` has nine keys. `POST /configs/game/<name>` writes `<name>.game.cfg`. `POST /config` writes all nine active domain files and answers 409 for a changed protected new domain, as for the old ones.
- `fieldAppliesLive` matches the rule above for every descriptor. In the in-game menu (Escape) the sound and recording headers carry no "(restart to apply)", and game and graphics do.
- `applyDisplaySetup` leaves `view_mode` at its input value.
- Browser panel: the settings tab shows a `game config` bar and form, then graphics, then a `sound config` bar and form. The replays tab shows a `recording config` bar and form. Editing a game field, pressing Save over the default, entering a name: `<name>.game.cfg` is written and `active.cfg` names it for `game`.
- Player card Edit on a set whose player file still carries `color_scheme`: the save answers 200, and the written player file no longer holds `color_scheme`.
- `bazel build //...`, `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `configSectionName`/`configSectionFromName`: every enumerator round-trips; an unknown token (`"audio"`, `""`) gives `nullopt`; `allConfigSections()` has nine distinct entries in the documented order.
- `fieldDescriptors()`: for each key in the key table, the descriptor's section is the documented one. Assert the table's relation (key to domain); do not assert ranges or defaults.
- `parseGameConfigDomain`: a game key in player text gives an error naming the key and both domain tokens, and the in-domain lines of the same text still apply (already true; pin it for `k_game` and `k_sound`).
- `loadGameConfigNamedSet`:
  - a foreign key in one domain file keeps the other lines of that file and warns once per foreign line;
  - a missing new-domain file gives schema defaults for that domain plus a warning;
  - the `\pre` (invalid name) is not tested.
- `ensureNamedConfigFiles`: on a dir holding only the six old files for `name`, it writes the three missing ones and returns 3; on a full set it returns 0.
- `ensureConfigDir` on a missing dir seeds nine domain files plus the crosshair file.
- Default files: the parametrized `default_config_files_test` covers all nine. Values in the files are not pinned.
- `fieldAppliesLive`:
  - the five equivalence classes: a whole-live domain (one key from each of input, player, hud, sound, recording);
  - a live game key and a restart game key (`view_mode`, `third_2_side_m`, `spectator_fly_boost`);
  - a live and a restart graphics key (`render_mode`, `window_width`);
  - the two live server keys and one restart server key.
- `applyDisplaySetup`: `view_mode` set to `"third"` on input stays `"third"` for every detail level. Drop the old `view_mode == "first"` expectation.
- Server (`config_server_test`): `GET /configs/active` has the nine tokens; `POST /configs/recording/x` round-trips through `GET /configs/recording/x`; a 409 body lists changed protected domains in canonical order (take the order from `allConfigSections()`, do not spell it out); a cross-domain key on a per-domain POST is 400.
- Smoke: a fresh temp config dir, `ensureConfigDir`, then `loadGameConfigFromDomains`. The result's moved keys equal the shipped defaults' values (read the shipped files, compare relations, no literals).
- Do not test: field ranges, default values, descriptor order within a domain, the exact `sectionComment` texts, page markup beyond the ids named in Acceptance.

## Playtest steps

- P-CFG: with a personal set from before the split (e.g. `tester`) active, start `./play`. The console lists one warning per moved key in the old player and graphics files; the game runs with the default game, sound and recording values. Open `./play --configure`, open the player card, select the same player: `tester.game.cfg`, `tester.sound.cfg`, `tester.recording.cfg` appear and `active.cfg` lists nine lines naming `tester`. Wrong: name or colours lost, or a crash.
- P-CFG: with the same old set, before selecting it again, open the player card, Edit, change the name, save. Status shows a save, not a 400; the name changes on the plate.
- P-CFG: in game (Escape), the menu shows nine sections in the canonical order; change `master_volume_percent`: the volume changes at once. Change `speed_unit`: the HUD unit changes at once.

## Sequencing

1. `config_section.hpp`, `configSectionName`, `allConfigSections`, `sectionComment` (nine domains, new order). Build green (no field uses the new domains yet, and the default-file test then wants three files with zero keys, so add the three files with only their header line in this step).
2. Move the descriptors' sections, and move the lines between the default files in the same commit. `default_config_files_test` is green.
3. `loadGameConfigNamedSet` behaviour and doc; doc counts in `game_config.hpp`.
4. `config_menu` live rule and doc.
5. `applyDisplaySetup` and its doc and test.
6. `config_page.html` interim (`domainTab`, `domainForm`, the three bar/form pairs); `config_server.hpp` count docs.
7. Tests per the contract.

Each step builds on its own. Depends on PLAN-configure-page-extract (step 6 edits `config_page.html`). It must land before PLAN-configure-navigation. It runs in parallel with the tidbit plans (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no new numbers; values move unchanged).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
