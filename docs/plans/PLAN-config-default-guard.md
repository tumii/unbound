# PLAN-config-default-guard: --config selects everywhere, and the default config is read-only

Status: ready
High pair: no
Backlog source: the developer's request of 2026-10-01 in the planning conversation: "make sure if you run with --config you set a config as default and the active config is also the selected one in each category (not default => maybe ensure that the default config cannto be overwritten by accident, it can be selected, but not changed, if the user wants to change it, he is asked for a config name (and that config will be set active)".
Closes ISSUES "Playtest 2026-09-30" → "Config save goes to the default configs" and the older "`configs/default.loadouts.cfg` keeps turning up modified on main after playtests".
Concept sources: `csvs/unbound - menus.csv` not changed (no row on config naming).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

- `--config <name>` makes `<name>` the active config of all six domains on disk (it already writes `active.cfg`), makes its six files exist, and every selector (in-game settings, browser panel) shows it.
- The shipped `default` config (`configs/default.*.cfg`, checked into git) can be loaded and edited in memory, but never written by the game or the panel. Saving a change made on top of `default` asks for a name, writes there and makes that name active.
- This ends the "my edits landed in the repo's default files" accidents.

## Scope

- In:
  - `config`: the protected name, a content comparison, `ensureNamedConfigFiles`.
  - `main.cpp`: `--config` seeding, the window-mode write-back guard, the HUD file watch re-resolving the active name.
  - `serve`: `GET /configs/active`, write refusals for `default`, page load and save flows.
  - `app/config_menu`: Save / save-as prompt.
  - `app/loadout_screen`: Save prompt.
- Out:
  - The first-launch `player_uid` mint into `default.player.cfg` (`loadGameConfigFromDomains`) stays as is. It is identity plumbing, not a user edit (ISSUES "first-launch setup" item).
  - Crosshair files (`default.crosshair.cfg`) are not protected; the HUD line's `file=` would need renaming too. Follow-up.
  - `ensureConfigDir`'s own seeding of missing default files is unchanged (it is the one writer allowed to create them).

## Current state

- `src/unbound/config/game_config.hpp`: `isValidConfigName`, `domainFileName`, `discoverConfigNames` (existing files plus "default"), `readActiveSelection` / `writeActiveSelection`, `writeActiveSelectionForName(dir, name)` (the `--config` write-through), `loadGameConfigFromDomains` (a missing `<name>.<domain>.cfg` falls back to `default.<domain>.cfg`; the player domain then mints a fresh uid into `<name>.player.cfg`), `loadGameConfigNamedSet(dir, name)`, `serializeGameConfigDomain`, `parseGameConfigDomain`.
- `src/unbound/app/main.cpp`:
  - l. ~488: `--config` → `writeActiveSelectionForName`; no file is created, so `<name>` is missing from every selector list until something saves it.
  - l. ~2008: window-mode changes are written to the active graphics file (`saveConfigDomain(... graphics_name ...)`), `default` included.
  - l. ~560: `hud_active_name` is resolved once at launch for the HUD file watch.
- `src/unbound/app/config_menu.{hpp,cpp}`:
  - `ConfigMenuState`;
  - `drawDomainBar`: load combo, save-as text, "save as" (`resolveSaveAsName`: empty text → the active name, so a plain click overwrites `default`);
  - top-level Save → `saveActiveDomains` writes all six domains to their active files, `default` included.
- `src/unbound/app/loadout_screen.cpp` `saveLoadoutScreen` (l. ~540): writes the active loadouts file, `default` included.
- `src/unbound/serve/config_server.cpp`:
  - JS `activeSelection` is never read from the server: `load()` sets every domain to `'default'`.
  - `save()` POSTs `/config` (the server writes the six files named by `active.cfg`), **then** POSTs `/configs/active` with the page's all-`default` selection. So after one Save in a `--config tester` session, `active.cfg` points at `default` and the next saves overwrite `configs/default.*.cfg`. This is the recorded defect.
  - `saveDomainConfigAs(domain, name)` → `POST /configs/<domain>/<name>`, any name including `default`.
  - Routes: `GET/POST /configs/<domain>/<name>`, `POST /configs/active`, `POST /config`.

## Design

### Protected name and content comparison (`config`)

- `k_protected_config_name = "default"`, `isProtectedConfigName(name)`.
- `domainDiffers(domain, a, b)`: `serializeGameConfigDomain(domain, a) != serializeGameConfigDomain(domain, b)`. Comparing the canonical serializations means formatting and comments in the file never count as a change.
- The reference for "changed relative to default" is always `loadGameConfigNamedSet(dir, "default")` read at save time. It writes nothing.

### `--config <name>`

- `ensureNamedConfigFiles(dir, name)`: for each domain whose `<name>.<domain>.cfg` does not exist, write it from `default.<domain>.cfg`'s parsed content (schema defaults when that is missing too), re-serialized with `serializeGameConfigDomain`.
- The player domain gets a fresh `generatePlayerUid()` instead of default's uid.
- Existing files are never touched. A protected or invalid `name` writes nothing. Returns the number of files written.
- `main.cpp` calls it right after a successful `writeActiveSelectionForName` and prints `[config] --config <name>: created N missing domain files`.
- Result: `discoverConfigNames` lists `<name>` for every domain, so both UIs can select it.

### Browser panel (`serve`)

- `GET /configs/active` → JSON `{"graphics":"…","input":"…","player":"…","server":"…","hud":"…","loadouts":"…"}` from `readActiveSelection` (all six keys always; a missing entry reads "default").
- `POST /configs/<domain>/default` → `403 Forbidden`, body `default is read-only; save under another name\n`. Nothing is written.
- `POST /config` (merged save):
  - for each domain whose active name is protected, compare `parsed` with the default file's parsed content (`domainDiffers`);
  - if any differs → `409 Conflict`, body `default is read-only: <domain>[, <domain>…] changed; save under another name\n`, and **nothing** is written;
  - otherwise unchanged protected domains are skipped (not rewritten) and the rest written as today.
- Page JS:
  - `load()` fetches `/configs/active` into `activeSelection` before rendering the config bars.
  - `loadedText[domain] = serializeDomain(domain)` is kept after `load()`, after `loadDomainConfig` and after each successful save.
  - `renderCfgBar` adds the active name as an option when the discovered list lacks it.
  - `save()`:
    1. `protectedChanged` = domains with `activeSelection[d] === 'default'` and `serializeDomain(d) !== loadedText[d]`;
    2. if non-empty: `prompt('The default config is read-only. Save your changes to <domains> as:')`; cancel or empty → status `not saved`, stop; else `POST /configs/<d>/<name>` for each (any non-2xx: show the response text, stop), and `activeSelection[d] = name`;
    3. `POST /configs/active` (**before** `/config`, so the server resolves the new names);
    4. `POST /config`;
    5. refresh `loadConfigsList()` and every cfg bar.
  - `saveDomainConfigAs(domain, name)` with `name` empty or `default` runs the same prompt for that one domain.

### In-game settings (`app/config_menu`)

- `DomainSaveVerdict domainSaveVerdict(active_name, domain, config, default_config)`: `k_write` for a non-protected name; for the protected name `k_skip_unchanged` when `!domainDiffers`, else `k_needs_name`.
- `changedProtectedDomains(active_selection, config, default_config)`: the domains whose verdict is `k_needs_name`, in `allConfigSections()` order.
- `ConfigMenuState::save_prompt : std::optional<SaveAsPrompt>` with `SaveAsPrompt {std::vector<ConfigSection> domains; std::string name; std::string error;}`.
- Top-level Save:
  - `changedProtectedDomains` non-empty → open the prompt with those domains; nothing is written yet.
  - Otherwise write every `k_write` domain, skip the rest, and write `active.cfg`.
- The prompt: an ImGui modal "Save as new config". Text: "The default config is read-only. Name for your changes to: <domains>", a name field, OK, Cancel.
  - OK → `commitSaveAsPrompt(menu, config, default_config)`: the name must be `isValidConfigName` and not protected (else set `error`, keep the prompt open). Write each prompt domain to `<name>.<domain>.cfg`, set it active, then do the ordinary Save for the remaining domains, write `active.cfg`, refresh `discovered_names`, close the prompt.
  - Cancel closes it with nothing written.
- Domain bar "save as": when `resolveSaveAsName(...)` is protected, open the prompt for that one domain instead of writing.
- Loading `default` from the combo stays allowed.

### Loadout screen

- `LoadoutScreen::save_prompt : std::optional<std::string>` (the name being typed) and `save_error`.
- Save while the active loadouts name is protected and the sanitized rows (through `loadoutToConfig`) differ from the default file's loadouts domain → open an ImGui modal "Save loadouts as" (name, OK, Cancel).
  - OK with a valid, non-protected name writes `<name>.loadouts.cfg`, makes it the active loadouts config (`writeActiveSelection`), clears `dirty`.
  - Cancel keeps `dirty`.
- Unchanged rows over `default` → Save only clears `dirty`.

### Shell (`main.cpp`)

- Window-mode write-back: when the active graphics name is protected, do not write. Print `[window] mode not saved: the default config is read-only`; the mode still applies for the session.
- HUD file watch: resolve the active hud name from `active.cfg` at each poll (the existing once-a-second mtime poll) instead of once at launch. An in-game or browser save-as that switches the hud domain to a new name is then followed.

### Public API sketch

```cpp
// config/game_config.hpp
/// \brief The saved-config name the game and the panel never write: "default" (the shipped
///   configs/default.*.cfg, checked into git).
inline constexpr std::string_view k_protected_config_name = "default";

/// \brief Whether `name` is k_protected_config_name. Pure.
[[nodiscard]] bool isProtectedConfigName(std::string_view name);

/// \brief Whether `a` and `b` differ in `domain`'s fields: serializeGameConfigDomain(domain, a)
///   != serializeGameConfigDomain(domain, b). Fields of other domains are ignored. Pure.
[[nodiscard]] bool domainDiffers(ConfigSection domain, GameConfig const& a, GameConfig const& b);

/// \brief Makes every domain file of `name` exist in `dir`: each missing `<name>.<domain>.cfg` is
///   written from default.<domain>.cfg's content (parsed onto the schema defaults, schema
///   defaults alone when that file is missing), serialized with serializeGameConfigDomain; the
///   player domain's player_uid is a fresh generatePlayerUid() instead of default's. Existing
///   files are never touched. Returns the number of files written.
/// \detail A protected name or one failing isValidConfigName writes nothing and returns 0. After
///   it, discoverConfigNames(dir, d) contains `name` for every domain d.
int ensureNamedConfigFiles(std::string const& dir, std::string const& name);

// app/config_menu.hpp
/// \brief What a save of `domain` against the active name `active_name` does.
enum class DomainSaveVerdict { k_write, k_skip_unchanged, k_needs_name };

/// \brief k_write when !isProtectedConfigName(active_name); otherwise k_skip_unchanged when
///   !domainDiffers(domain, config, default_config), else k_needs_name. Pure.
[[nodiscard]] DomainSaveVerdict domainSaveVerdict(std::string_view active_name,
                                                  ConfigSection domain, GameConfig const& config,
                                                  GameConfig const& default_config);

/// \brief The domains, in allConfigSections() order, whose active name (a domain missing from
///   `active_selection` counts as "default") gives k_needs_name. Pure.
[[nodiscard]] std::vector<ConfigSection> changedProtectedDomains(
    std::map<ConfigSection, std::string> const& active_selection, GameConfig const& config,
    GameConfig const& default_config);

/// \brief The open "save as new config" prompt: which domains it saves, the typed name, and the
///   last rejection message (empty when none).
struct SaveAsPrompt {
    std::vector<ConfigSection> domains;
    std::string name;
    std::string error;
};
// ConfigMenuState gains: std::optional<SaveAsPrompt> save_prompt;

/// \brief Commits `menu->save_prompt`: rejects (sets its `error`, writes nothing, returns false)
///   a name that fails isValidConfigName or is protected; otherwise writes each prompt domain of
///   `config` to `<name>.<domain>.cfg` under menu->config_dir, makes `name` those domains' active
///   selection, then writes every other domain whose domainSaveVerdict is k_write to its active
///   file (k_skip_unchanged ones are not written), writes active.cfg, refreshes
///   discovered_names, clears save_prompt and returns true.
/// \pre menu->save_prompt has a value.
bool commitSaveAsPrompt(ConfigMenuState* menu, GameConfig const& config,
                        GameConfig const& default_config);

/// drawConfigMenu \detail gains: "Save: when changedProtectedDomains(...) against
///   loadGameConfigNamedSet(config_dir, "default") is non-empty it opens save_prompt for them and
///   writes nothing; otherwise it writes every k_write domain and active.cfg. A domain bar's
///   'save as' whose resolved name is protected opens save_prompt for that domain. The prompt is
///   a modal (name field, OK -> commitSaveAsPrompt, Cancel -> close); an error shows under it."
/// saveConfigDomain \pre gains: !isProtectedConfigName(name) (debug assert).

// app/loadout_screen.hpp, LoadoutScreen gains:
std::optional<std::string> save_prompt;  ///< the name being typed in "Save loadouts as"
std::string save_error;                  ///< why the last OK was rejected, empty when none
/// drawLoadoutScreen \detail gains: "Save, while the active loadouts name is protected and the
///   sanitized rows differ from the default loadouts (domainDiffers against
///   loadGameConfigNamedSet(config_dir, "default")), opens the 'Save loadouts as' modal instead
///   of writing; OK with a valid, unprotected name writes <name>.loadouts.cfg, makes it the
///   active loadouts selection and clears dirty; Cancel keeps dirty. Unchanged rows over the
///   protected name clear dirty without writing."
```

`serve/config_server.hpp` endpoint comment:
- adds `GET /configs/active` (JSON, six keys, from `readActiveSelection`);
- `POST /configs/<domain>/default`: 403, body `default is read-only; save under another name\n`, nothing written;
- `POST /config`: "domains whose active name is protected are compared with `default.<domain>.cfg` (`domainDiffers`): any difference answers 409 with body `default is read-only: <domains> changed; save under another name\n` (domains comma-separated in `allConfigSections()` order) and writes nothing; unchanged ones are skipped."

## Acceptance criteria

1. After `./play --config foo` on a config dir without `foo.*`, all six `foo.<domain>.cfg` files exist; the in-game settings and the browser panel show `foo` selected in every domain; `foo.player.cfg`'s uid differs from default's.
2. No path in the game or the panel writes a `default.<domain>.cfg` except `ensureConfigDir`'s first-run seeding and the first-launch uid mint (unchanged). This covers: in-game Save, in-game save-as, loadout screen Save, window-mode switch, browser Save, browser save-as, `POST /configs/*/default`, `POST /config`.
3. Editing on top of `default` and saving (either UI) asks for a name; the edits land in `<name>.*` for exactly the changed domains, those domains become active, and unchanged domains stay on `default`.
4. Cancel writes nothing; the in-memory edits stay.
5. `--config foo`, then a browser Save, leaves `active.cfg` on `foo` (the recorded defect).
6. A save-as that switches the hud domain to a new name keeps the live HUD reload working for browser edits of the new file.

## Test contract

- `isProtectedConfigName`: "default" true; "Default", "default2", "" false.
- `domainDiffers`: equal configs → false for every domain; a change in one domain's field → true for that domain only; a file text with comments/odd spacing parsed to the same values → false.
- `ensureNamedConfigFiles` (temp dir):
  - no `foo` files → 6 written and `discoverConfigNames` lists `foo` per domain;
  - one `foo` file pre-existing with custom content → untouched and 5 written;
  - `default` / invalid name → 0 written;
  - `foo.player.cfg`'s uid non-empty and different from `default.player.cfg`'s (when default has one).
- `domainSaveVerdict` / `changedProtectedDomains`: every verdict class; a domain missing from the map counts as default.
- `commitSaveAsPrompt` (temp dir):
  - invalid name and "default" rejected with nothing written;
  - a valid name writes exactly the prompt domains and the other `k_write` domains, updates `active.cfg`, and does not write unchanged default domains (their mtime/content unchanged).
- Serve (`config_server_test.cc`, the existing request harness):
  - `GET /configs/active` after `writeActiveSelectionForName(dir, "foo")` answers `foo` for all six;
  - `POST /configs/hud/default` → 403 and the file unchanged;
  - `POST /config` with a changed hud field while hud is active on default → 409 naming `hud`, and no file changed (including the non-default domains);
  - `POST /config` with only non-default domains changed → 200 and default files unchanged.
- Loadout screen: the prompt logic is ImGui; covered by the playtest. `saveLoadoutScreen` is file-local, so no unit test beyond the pure helpers above.
- Smoke: `main.cpp`'s `--config` path is exercised by `app` startup code; a smoke is not required beyond `ensureNamedConfigFiles` tests.
- Do not test: prompt wording beyond the documented response bodies, ImGui layout.

## Playtest steps

1. Fresh clone state (`git status` clean). `./play --config foo`, Esc:
   - every domain shows `foo`;
   - change `glow_percent`, Save. Correct: `configs/foo.graphics.cfg` changed, `git status` shows no `configs/default.*` change.
2. `./play` with `active.cfg` all default (delete `configs/active.cfg`), Esc:
   - change the mouse cm/360, Save. Correct: a "Save as new config" prompt names `input`.
   - Type `me`, OK. Correct: `configs/me.input.cfg` exists, the input combo shows `me`, `git status` clean for `default.*`.
   - Cancel instead: nothing written.
3. N (loadout screen) on `default`: change loadout 1, Save → prompt. Name it, OK. Correct: `<name>.loadouts.cfg` written, `default.loadouts.cfg` unchanged.
4. F11 while graphics is `default`. Correct: the mode switches, the console says it was not saved, `default.graphics.cfg` unchanged.
5. `./play --configure` after step 1:
   - every tab's config bar shows `foo`;
   - edit, Save: `foo` files change;
   - select `default` in the hud bar, edit a line, Save. Correct: a browser prompt asks for a name.
6. In game on `default` hud: save-as the hud domain to `myhud`, click "Edit in browser", drag an element, Save in the browser. Correct: the running game's HUD updates within a second or two.

## Sequencing

1. `config`: `k_protected_config_name`, `isProtectedConfigName`, `domainDiffers`, `ensureNamedConfigFiles` plus tests.
2. `main.cpp`: `--config` calls `ensureNamedConfigFiles`; window-mode guard; HUD watch re-resolve.
3. `serve`: `GET /configs/active`, 403 and 409 rules plus tests.
4. Page JS: load `activeSelection`, `loadedText`, save order and prompt, save-as prompt, cfg-bar option.
5. `app/config_menu`: verdict helpers, `SaveAsPrompt`, `commitSaveAsPrompt`, `drawConfigMenu` wiring plus tests.
6. `app/loadout_screen`: prompt.

Each step builds and passes alone.
Runs after PLAN-config-panel-fixes and PLAN-fov-sensitivity-and-spawn-key (shared `config_server.cpp`, `main.cpp`, config files) and before PLAN-advanced-options (shared `config_menu.cpp`, page JS). Parallel with PLAN-marker-turret-fixes, PLAN-mortar-arming and PLAN-ski-dish-and-disc-glow.
Orchestrator: close the two ISSUES entries named at the top; STATUS "Per-domain named configs" gains the read-only default rule.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (none new; HTTP status codes are the documented contract).
- [x] No new dependency edge (`app -> config`, `serve -> config` exist).
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
