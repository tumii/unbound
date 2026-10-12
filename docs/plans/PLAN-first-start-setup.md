# PLAN-first-start-setup: first-start setup wizard and player switch in the config panel

Status: ready
High pair: no
Backlog source: docs/backlog/fortify-first-startup.md
Concept sources: guidance/unbound - menus.csv rows "why web-based?,convenience...", "profile,manage your account, and what information you share. E.g. your config, your loadouts, your custom crosshair, your rig,...", "modability,almost all elements can be activated/deactivated, positioned, scaled,... from menus." (no deviation file touches these rows)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When `./play` starts with no configuration, it opens the browser panel on a setup wizard and does not start the game silently with `default`. The wizard asks, in order: name and colours, then resolution, window mode and detail, then key scheme, then tutorial or skip. Every answer goes into the player's own six-domain config set, which is made active. The panel also gets a top-right player nameplate, which switches all six domains to another known player in one click. This is item (a) of issue 26-08-04-05 and the "profile" row of the menus concept: every player owns a set, and `default` stays the read-only template.

Backlog draft, quoted:

> add guard to default "play" script -> if no active config, assume no config -> dialog page opens (landing page for configure setup), ask for name and colors first, generates configs and set active -> ask for resolution, mode (window/borderless/fullscreen), details - adapt hud config accordingly (e.g., compass to span almost the whole space between weapons and armor), length of speed bars etc. (no overlap, filler sizes can be derived) -> dialog for key setup - simplified: no down jet, up+jet one key, ski+attach one key - advanced: current default - wizard: (currently empty/grayed out ...) - manual: go to input config rider -> asks to do tutorial or skip -> either way, settings are saved to the current players settings. * there shall be a main switch in the configure html page to set the active "player" (which loads all their configs at once) -> player selection should be a top-right corner nameplate field (with the players name in their color, bordered in their secondary color) -> clicking on it lets one select known players, or to add a new one (which starts the wizard workflow), if they click on the current, they can reconfigure name and colors directly, no further wizards called

## Scope

- In:
  1. Guard. A bare client launch (no explicit mode flag) whose config dir has no `active.cfg` opens the `--configure` launcher instead of the game, with the panel landing on the wizard.
  2. Wizard step 1 (identity): name, suit colour and effect colour. It creates a fresh set from `default` (fresh `player_uid`) under a unique slug and makes it active for all six domains.
  3. Wizard step 2 (display): resolution, window mode and detail level (low/medium/high). It writes the graphics domain and a HUD layout fitted to that resolution.
  4. HUD fit (pure): the compass spans the free width between the status and weapons groups; both speed bars take the free height between the minimap and the status/weapons groups; chat and event log shift inward to clear the bars.
  5. Wizard step 3 (keys). There are four buttons: simplified, advanced (default bindings), wizard (rendered disabled) and manual (opens the bindings tab on the new set).
  6. Wizard step 4: "tutorial" starts the tutorial child; "skip" writes `tutorial_completed = 1`.
  7. Player nameplate, top right of the panel. It shows the name in `player_color` with a border in `effect_color`. Clicking it opens a menu: the known players (selecting one makes it active for all six domains), "new player" (starts the wizard), and editing the current player's name and colours inline (no wizard).
  8. Tutorial: when the active player set is not `default`, the in-game WELCOME name dialog is skipped and the tutorial adopts that set. No second set is installed.
- Out (non-goals and follow-ups):
  - The guided key wizard (the button is present but disabled). The draft says it comes later and is re-used by the tutorial.
  - Live/per-frame HUD fitting, a HUD-fit config key, and fitting the spectator layout (`spectator_element_*`).
  - Issue 26-08-04-05 (b) (loadout save writes `default.loadouts.cfg`) and (c) (uid mint on `default` via an explicit `--play`). Both stay open.
  - Issue 26-09-22-01 (WELCOME dialog swallows Escape). It is untouched, though it now matters less.
  - Renaming a set's slug when the player changes their display name. The slug is fixed at creation.
  - Deleting players.

## Current state

- `src/unbound/app/main.cpp:434-505`. Bootstrap `parseNetConfig`, then `applyPortableDefaults` (the `unbound.portable` marker makes a bare launch open the panel), then `ensureConfigDir`, then the `--config <name>` write-through, then the `--configure` branch (`ConfigServer::servePanel` with `launchGameProcess`). After that, `loadGameConfigFromDomains` runs and the session starts. Today a fresh checkout has `configs/` (tracked defaults) but no `active.cfg` (gitignored), so it resolves `default` for every domain and goes straight into the tutorial (`tutorial_completed = 0`, `main.cpp:761`).
- `src/unbound/app/cli_args.hpp`: `NetConfig` (`explicit_mode`, `configure_first`), `applyPortableDefaults(NetConfig, bool)`. Its pattern is the one the guard copies.
- `src/unbound/app/player_config.hpp` (`unbound::app`): `configNameFromPlayerName`, `uniqueConfigName`, `installPlayerConfig`. These depend only on `config`, but `serve` cannot reach `app`. They move to `config` (see Design).
- `src/unbound/config/game_config.hpp`: `readActiveSelection`, `writeActiveSelectionForName`, `ensureNamedConfigFiles`, `loadGameConfigNamedSet`, `generatePlayerUid`, `isValidConfigName`, `isProtectedConfigName`, `discoverConfigNames`, `serializeGameConfigDomain`. The relevant fields:
  - graphics: `window_width/height`, `window_mode` ("borderless"|"fullscreen"|"windowed", `config/window_mode.hpp`), `render_mode`, `view_mode`, `suit_model` ("body"|"capsule"|"mesh"), `death_debris`, `glow_percent` (default 100).
  - input: `bind_*`, `jet_down_enabled`, `attach_with_ski`, `attach_mode`.
  - hud: `hud_element_1..64`.
- `src/unbound/render/hud_layout.hpp`: `HudElement` (`name`, `group`, `enabled`, `anchor`, `pivot`, `offset_x/y`, `width/height`), `parseHudElement`, `serializeHudElement` (round-trips), `parseHudLayout`, `resolveHudRect`. The schema-default layout (`GameConfig` `hud_element_1..19`, same as `configs/default.hud.cfg`) has these elements:
  - bottom left: `status_box`/`shield`/`health`/`energy`, group `status`;
  - bottom right: `weapons_box`/`weapons`, group `weapons`;
  - top left: `minimap`;
  - left/right edge: `speed_l`/`speed_r`, 28x144;
  - bottom centre: `compass`, 1024x36;
  - `chat` at (16,212), 520x240;
  - top right: `eventlog` at offset -16,88, 520x360.

  At 1280x720 the compass overlaps both boxes, chat covers `speed_l` and the event log covers `speed_r`.
- `src/unbound/serve/config_server.{hpp,cpp}`: the embedded page and its endpoint list in the header comment. `/start tutorial` maps to `StartAction::Mode::k_tutorial`; `POST /configs/<domain>/<name>` saves one domain; `POST /configs/active` writes `active.cfg`. Edges `serve -> config`, `serve -> render:hud_layout` already exist (`scripts/dependency_rules.txt:339-345`).
- `src/unbound/app/tutorial_shell.hpp`: `TutorialShell` latches `name_answered` only from an accepted `ShellEvents::name_confirmed`, which also fires `install_player_config`. `main.cpp:2262-2290` installs a fresh set under a unique slug and sets `tutorial_config_name`; key saves and completion go to that name.
- Issues: `docs/issues/low-26-08-04-05-default-cfg-untouched.md` (this plan does item (a)); `high-26-09-22-01-welcome-dialog-swallows-keys.md` (untouched).

## Design

### Module placement and edges

- **Move** `src/unbound/app/player_config.{hpp,cpp}` and its test to `src/unbound/config/player_set.{hpp,cpp}` and `player_set_test.cc`, as a new target `//src/unbound/config:player_set` (deps `:config`). The namespace changes from `unbound::app` to `unbound`. The contract (Doxygen) of the three functions is unchanged. Update `main.cpp` and every other includer, and remove `app:player_config`. No new edge: `app -> config` exists.
- **New** `src/unbound/serve/first_start.{hpp,cpp}`, target `//src/unbound/serve:first_start` (deps `//src/unbound/config`, `//src/unbound/config:player_set`, `//src/unbound/config:window_mode`, `//src/unbound/render:hud_layout`). It is pure apart from the documented file I/O in the config dir, has no sockets, and `ConfigServer` depends on it. It adds no new package edge (`serve -> config`, `serve -> render:hud_layout` exist).
- **Add** `fitHudLines` to `render/hud_layout.hpp` (same target; pure geometry over the existing grammar).
- **Add** `applyFirstStartGuard` to `app/cli_args.hpp`.
- **Add** `TutorialShell::adoptPlayer` to `app/tutorial_shell.hpp`.
- No sim, render-thread or net change. No wire or map format change. No new config key and no new binding (KEYS.md unchanged; the orchestrator adds a short note on the simplified scheme under the input-settings prose).

### Guard (main.cpp)

The guard runs after `ensureConfigDir` and after the `--config` write-through, and before the `if (early_net.configure_first)` branch:

```cpp
early_net = unbound::app::applyFirstStartGuard(std::move(early_net), unbound::firstStartNeeded(config_dir));
```

The full parse further down must apply the same guard result: it reuses the same boolean, the same way `apply_portable` is applied to both. When the guard fires, print `[config] no active.cfg in <dir> -- opening first-start setup` and take the existing `--configure` branch unchanged. The page decides by itself to open the wizard (`GET /setup`). `server_main` is not touched.

### Wizard flow (page) and endpoints (ConfigServer)

The page loads and calls `GET /setup`. When `needed` is true, it shows the full-page overlay `#setup-wizard` on step `#setup-step-player`. Steps advance only on a 200 answer, and each step writes immediately, so a browser closed mid-way leaves a usable set. The steps:

1. `#setup-step-player`: name text field (`#setup-name`), two `<input type=color>` (`#setup-suit`, default `#FFFFFF`; `#setup-effect`, default `#00FFFF`; these are the `default.player.cfg` values). Next posts `POST /setup/player`.
2. `#setup-step-display`:
   - Window mode select (`#setup-window-mode`): windowed, borderless (preselected, the schema default) or fullscreen.
   - Resolution select (`#setup-resolution`), enabled only for windowed, with 1280x720 (preselected), 1600x900, 1920x1080 and 2560x1440 (engineering choice: the common 16:9 sizes from 720p up). For borderless and fullscreen the page sends `Math.round(screen.width * devicePixelRatio)` by `Math.round(screen.height * devicePixelRatio)` and shows it read-only.
   - Detail select (`#setup-detail`): low, medium (preselected) or high.

   Next posts `POST /setup/display`.
3. `#setup-step-keys`: buttons `#setup-keys-simplified`, `#setup-keys-advanced`, `#setup-keys-wizard` (carries the `disabled` attribute, label "Guided setup (coming later)"), `#setup-keys-manual`. Simplified and advanced post `POST /setup/keys`, then go to step 4. Manual posts `POST /setup/keys` with `advanced`, closes the overlay, opens the bindings tab on the active set and shows a "Finish setup" button (`#setup-resume`) that reopens step 4.
4. `#setup-step-tutorial`: buttons `#setup-tutorial-start` and `#setup-tutorial-skip`, both posting `POST /setup/finish`. The overlay then closes; the panel stays open as the launcher.

The nameplate `#player-plate` sits fixed in the top-right corner on every tab and is filled from `GET /players`:
- The text is the active player's `name`, coloured with `color`, with a 2 px solid border in `effect`.
- With no active player (`active` null) it reads "no player" in white with a grey border.
- Clicking it opens `#player-menu`, which lists every entry of `players` except the active one; clicking an entry posts `POST /players/select` and reloads the page. The menu also holds "New player…", which opens the wizard at step 1 (`/setup/player` never overwrites an existing set), and "Edit…", which shows the name and two colour inputs inline.
- Saving the inline edit `GET`s `/configs/player/<active>`, replaces the `player_name`/`player_color`/`effect_color` lines, and `POST`s it back to `/configs/player/<active>` (existing endpoint). It runs no wizard and leaves the slug unchanged.

Every field-rendering tab already re-reads `/configs/active`. After a select, a full page reload is the decided way to refresh them.

### Detail presets (developer decision)

| field | low | medium | high |
|---|---|---|---|
| `render_mode` | 3d | 3d | 3d |
| `view_mode` | first | first | first |
| `glow_percent` | 0 | schema default (100) | schema default (100) |
| `suit_model` | capsule | body | mesh |
| `death_debris` | off | on | on |

All other graphics fields keep the set's current value. `body_motion` is untouched.

### Key schemes (developer decision)

- `advanced`: every input-domain field equals the corresponding field of `loadGameConfigNamedSet(dir, "default")`.
- `simplified`: the same as advanced, then these overrides:
  - `bind_up_jump_jet = Mouse Right`
  - `bind_ski = Space`
  - `bind_jet`, `bind_up_jump`, `bind_ski_down`, `bind_up` and `bind_down` set to `""`
  - `jet_down_enabled = false`, `attach_mode = hold`, `attach_with_ski = true`

  This only uses mapper behaviour that already exists (`input/keymap.hpp`): `up_jump_jet` jumps when grounded or attached and jets up otherwise; in `k_hold` the ski level engages attach when `attach_with_ski` is set.

### HUD fit (developer decisions: once at write time; chat and event log move inward)

`fitHudLines` works on the 64 `hud_element_N` strings. Every rect is `resolveHudRect(e, w, h, 0, 0)`. Gap `g = 16 px` (engineering choice: the default layout's own edge margin). Minimum fitted length `32 px` (engineering choice: below it a bar or compass is unreadable). Only enabled elements take part. "Group X" means every enabled element whose `group` is X.

1. Compass (element named `compass`). Let `L` be the max right edge (`x + w`) over group `status` (0 if none), `R` the min left edge over group `weapons` (`w` if none), and `cx` the compass anchor point's x. The new width is `2 * min(cx - L, R - cx) - 2g`. The height is unchanged.
2. Speed bars (`speed_l`, `speed_r`). Let `T` be the bottom edge of the element named `minimap` (0 if none), `B` the min top edge over groups `status` and `weapons` (`h` if none), and `cy` the anchor point's y of `speed_l` (of `speed_r` if `speed_l` is absent). The new height of both bars is `2 * min(cy - T, B - cy) - 2g`. The width is unchanged.
3. Chat (element named `chat`). Its `offset_x` changes so its rect's left edge equals the fitted `speed_l` rect's right edge plus `g`. Its size is unchanged. This applies only when `speed_l` is present and enabled.
4. Event log (element named `eventlog`). Its `offset_x` changes so its right edge equals the fitted `speed_r` rect's left edge minus `g`. This applies only when `speed_r` is present and enabled.

A computed length below 32 px leaves that element (and, for a bar, both bars) unchanged and adds the warning `"<name>: no room at <w>x<h>"`. Changed elements are written back with `serializeHudElement` at the same line index. Every other line, including unparsable and empty ones, passes through byte for byte. Steps 1 and 2 are computed from the input layout, so a second call with the same viewport changes nothing (idempotent).

Expected values for the schema-default layout (for the reviewer, not for tests):

| viewport | compass | bars | chat x | event log x |
|---|---|---|---|---|
| 1280x720 | 784 | 296 | 60 | 700 |
| 1920x1080 | 1424 | 656 | 60 | 1340 |

### Tutorial adoption (developer decision)

When the tutorial starts (`tutorial_active`) and the active player domain name (`readActiveSelection(config_dir)[k_player]`) is not protected, `main.cpp` does three things before the first `tutorial_shell.update`:
- calls `tutorial_shell.adoptPlayer(config.player_name)`;
- sets `tutorial_config_name` to that name;
- does not seed the name dialog.

Key saves and the completion write then go to the adopted set through the existing paths. With `default` active (an explicit `--tutorial` on a fresh dir), the behaviour is unchanged.

### Numbers

| constant | value | source | lives in |
|---|---|---|---|
| HUD fit gap | 16 px | engineering, default layout margin | `hud_layout.cpp` (file-local) |
| min fitted length | 32 px | engineering | `hud_layout.cpp` (file-local) |
| resolution list | 1280x720, 1600x900, 1920x1080, 2560x1440 | engineering | page |
| accepted display bounds | width 640..7680, height 480..4320 | engineering (VGA to 8K) | `first_start.cpp` |
| default colours | `#FFFFFF`, `#00FFFF` | `configs/default.player.cfg` | page |
| detail table, key overrides | see above | developer decisions | `first_start.cpp` |

### Public API sketch

`src/unbound/config/player_set.hpp` (moved; namespace `unbound`; Doxygen of `configNameFromPlayerName`, `uniqueConfigName` and `installPlayerConfig` carried over verbatim from `app/player_config.hpp`).

`src/unbound/render/hud_layout.hpp`, added:

```cpp
/// \brief A HUD layout re-fitted to a viewport, plus what could not be fitted.
struct HudFit {
    std::array<std::string, 64> lines;   ///< the input lines with only fitted elements rewritten
    std::vector<std::string> warnings;   ///< one "<name>: no room at <w>x<h>" per skipped fit
};

/// \brief Re-sizes and re-places the named elements of a player HUD layout so they fill the free
///   space of a `viewport_w` x `viewport_h` screen without overlapping their neighbours.
/// \detail Only enabled elements take part, and rects are `resolveHudRect(e, w, h, 0, 0)`.
///   "Group X" is every enabled element whose `group` is X; g = 16 px.
///   - `compass`: width = 2*min(cx - L, R - cx) - 2g, where cx is its anchor x, L the max right
///     edge of group `status` (0 if none) and R the min left edge of group `weapons`
///     (viewport_w if none).
///   - `speed_l` and `speed_r` both get height = 2*min(cy - T, B - cy) - 2g, where cy is
///     `speed_l`'s anchor y (`speed_r`'s if `speed_l` is absent), T the bottom edge of `minimap`
///     (0 if none) and B the min top edge of groups `status` and `weapons` (viewport_h if none).
///   - `chat`: offset_x moves so its left edge = fitted `speed_l` right edge + g.
///   - `eventlog`: offset_x moves so its right edge = fitted `speed_r` left edge - g.
///   Anything the rule names but the layout lacks or has disabled is skipped silently.
///   A computed length below 32 px leaves that element (both bars, for the bars) unchanged and
///   appends "<name>: no room at <w>x<h>" (w, h as integers). A rewritten element is
///   `serializeHudElement` of the changed element at its own line index; every other line,
///   including empty and unparsable ones, is returned byte for byte. Idempotent: fitting the
///   result again at the same viewport returns the same lines. Pure.
///   For the schema-default layout at any viewport of at least 1280x720 with aspect 16:9, no two
///   enabled sized elements that share no group intersect after the fit.
/// \pre viewport_w > 0 && viewport_h > 0.
[[nodiscard]] HudFit fitHudLines(std::array<std::string, 64> const& lines, float viewport_w,
                                 float viewport_h);
```

`src/unbound/app/cli_args.hpp`, added:

```cpp
/// \brief The launch a config dir without a player gets: a bare start opens the browser panel
///   (the first-start wizard) first.
/// \detail Returns `parsed` with `configure_first = true` when `setup_needed &&
///   !parsed.explicit_mode`; otherwise returns `parsed` unchanged. An explicit mode flag
///   (--host, --connect, --serve, --play, --tutorial, --replay, --configure) always wins.
///   Composes with applyPortableDefaults in either order. Pure.
[[nodiscard]] NetConfig applyFirstStartGuard(NetConfig parsed, bool setup_needed);
```

`src/unbound/serve/first_start.hpp` (namespace `unbound`):

```cpp
/// \brief The detail level of the setup wizard's display step.
enum class DetailLevel : std::uint8_t { k_low, k_medium, k_high };

/// \brief The key scheme of the setup wizard's key step.
enum class KeyScheme : std::uint8_t { k_simplified, k_advanced };

/// \brief One known player of a config dir.
struct PlayerEntry {
    std::string config_name;          ///< the set's slug (`<config_name>.player.cfg`)
    std::string player_name;          ///< that file's player_name
    std::array<int, 3> suit_rgb{};    ///< player_color channels 0..255
    std::array<int, 3> effect_rgb{};  ///< effect_color channels 0..255
};

/// \brief Whether `dir` has no player selection yet: true exactly when `dir`/active.cfg does not
///   exist (a missing dir counts as missing). An existing active.cfg, even one naming "default"
///   or empty, is false.
[[nodiscard]] bool firstStartNeeded(std::string const& dir);

/// \brief Creates a fresh player set and makes it active for all six domains.
/// \detail Starts from loadGameConfigNamedSet(dir, "default"), sets player_name = `name`
///   with surrounding whitespace trimmed, player_color/effect_color from the channels, and
///   player_uid = generatePlayerUid(). The slug is uniqueConfigName(dir,
///   configNameFromPlayerName(trimmed name)), so an existing set is never overwritten.
///   installPlayerConfig then writes it. Returns the slug, or nullopt when the trimmed name is
///   empty, a channel is outside 0..255, or installPlayerConfig fails (active.cfg is then left
///   as it was).
/// \post On success: readActiveSelection(dir) maps every domain to the slug, firstStartNeeded
///   is false, and the slug is a listPlayers entry.
[[nodiscard]] std::optional<std::string> createPlayerSet(std::string const& dir,
                                                         std::string const& name,
                                                         std::array<int, 3> suit_rgb,
                                                         std::array<int, 3> effect_rgb);

/// \brief `config` with the display step's answers applied (graphics and hud domains only).
/// \detail Sets window_width = `width`, window_height = `height` and window_mode =
///   windowModeToken(`mode`); for every level render_mode = "3d" and view_mode = "first".
///   Per level:
///   - k_low: glow_percent 0, suit_model "capsule", death_debris "off";
///   - k_medium: glow_percent = GameConfig{}.glow_percent, suit_model "body", death_debris "on";
///   - k_high: glow_percent = GameConfig{}.glow_percent, suit_model "mesh", death_debris "on".
///   The hud_element_1..64 fields are replaced by fitHudLines(their current values, width,
///   height).lines. Every other field is returned unchanged. Pure.
/// \pre 640 <= width <= 7680 && 480 <= height <= 4320.
[[nodiscard]] GameConfig applyDisplaySetup(GameConfig config, int width, int height, WindowMode mode,
                                           DetailLevel detail);

/// \brief `config` with its input domain replaced by a key scheme built on `defaults`.
/// \detail k_advanced: every input-domain field takes `defaults`' value. k_simplified: the same
///   as k_advanced, then bind_up_jump_jet = "Mouse Right", bind_ski = "Space", bind_jet,
///   bind_up_jump, bind_ski_down, bind_up and bind_down = "", jet_down_enabled = false,
///   attach_mode = "hold", attach_with_ski = true. Fields of the other five domains are
///   returned unchanged. Pure.
[[nodiscard]] GameConfig applyKeyScheme(GameConfig config, GameConfig const& defaults,
                                        KeyScheme scheme);

/// \brief Every player set in `dir`: each name of discoverConfigNames(dir, k_player) except the
///   protected "default" whose `<name>.player.cfg` exists, read with parseGameConfigDomain.
///   Sorted by config_name. A missing dir yields an empty list.
[[nodiscard]] std::vector<PlayerEntry> listPlayers(std::string const& dir);

/// \brief Makes `config_name` the active set for all six domains.
/// \detail Fills in missing domain files first (ensureNamedConfigFiles), then
///   writeActiveSelectionForName. Returns false, writing nothing, when `config_name` is invalid
///   (isValidConfigName), protected, or has no `<config_name>.player.cfg` in `dir`.
[[nodiscard]] bool selectPlayer(std::string const& dir, std::string const& config_name);
```

`src/unbound/serve/config_server.hpp`, endpoint comment block, added:

```
//   GET  /setup                  JSON {"needed":true|false} = firstStartNeeded(config_dir)
//   GET  /players                JSON {"active":"<slug>"|null,"players":[{"config","name",
//                                 "color":"#RRGGBB","effect":"#RRGGBB"}...]} from listPlayers
//                                 in its order (hex upper-case); "active" is the player domain's
//                                 readActiveSelection name, null when it is protected
//   POST /setup/player           body lines "name=<text>", "suit=#RRGGBB", "effect=#RRGGBB"
//                                 (any order, all three required) -> createPlayerSet; 200 body
//                                 "<slug>\n"; 400 "bad setup\n" on a missing/malformed line or
//                                 a nullopt result
//   POST /setup/display          body lines "width=<int>", "height=<int>",
//                                 "window_mode=windowed|borderless|fullscreen",
//                                 "detail=low|medium|high" -> applyDisplaySetup on the active
//                                 set, graphics and hud domains saved to it; 200 "saved\n";
//                                 400 "bad setup\n" on a malformed body or out-of-range size;
//                                 409 "no player selected\n" when the active player name is
//                                 protected; nothing written on any non-200
//   POST /setup/keys             body "simplified" | "advanced" -> applyKeyScheme(active set,
//                                 loadGameConfigNamedSet(config_dir,"default")), input domain
//                                 saved; 200 / 400 / 409 as /setup/display
//   POST /setup/finish           body "tutorial" -> the k_tutorial start action (like /start
//                                 tutorial), 200 with the launcher's status line; body "skip"
//                                 -> tutorial_completed = 1 written to the active set's player
//                                 domain, 200 "saved\n"; 400 / 409 as /setup/display
//   POST /players/select         body "<slug>" -> selectPlayer; 200 "selected <slug>\n";
//                                 404 "unknown player\n" on false
//   GET  /                       (added to the existing page contract) carries elements with
//                                 ids setup-wizard, setup-step-player, setup-step-display,
//                                 setup-step-keys, setup-step-tutorial, setup-keys-simplified,
//                                 setup-keys-advanced, setup-keys-manual, setup-keys-wizard (the
//                                 last with the `disabled` attribute), setup-tutorial-start,
//                                 setup-tutorial-skip, player-plate, player-menu
```

`src/unbound/app/tutorial_shell.hpp`, added to `TutorialShell`:

```cpp
/// \brief Takes an existing player set's name as the tutorial's answered name, so the name
///   dialog never opens.
/// \detail Latches name_answered with player_name = `player_name`. From then on,
///   nameDialogOpen() is false and install_player_config never fires in this run (a later
///   name_confirmed is ignored); appState() reports name_answered and the name. Every other
///   action (key walkthrough, save_keys, write_completion, popups) is unaffected. Calling it after
///   a confirm was already accepted changes nothing.
void adoptPlayer(std::string player_name);
```

## Acceptance criteria

1. A bare `./play` with `--config-dir` pointing at a dir that holds the default files but no `active.cfg` opens the browser panel, shows the wizard at step 1 and starts no game window.
2. The same launch with `active.cfg` present starts the game exactly as before. With `--host`, `--connect`, `--serve`, `--play`, `--tutorial` or `--replay` it does too, even without `active.cfg`.
3. After step 1, the dir holds six `<slug>.<domain>.cfg`, `active.cfg` names the slug for all six domains, `player_uid` is non-empty and differs from `default.player.cfg`'s, and no `default.*.cfg` byte changed.
4. After step 2 at each detail level, the graphics domain matches the detail table for that level, and the hud domain is `fitHudLines` of the previous lines at the chosen size.
5. For the schema-default layout fitted at 1280x720, 1600x900, 1920x1080 and 2560x1440: no two enabled sized elements that share no group intersect; the compass is wider than at 1024 px whenever the free span allows it; and both bars have equal height.
6. After step 3, the input domain equals `default`'s for advanced, and equals it plus exactly the listed overrides for simplified. The key-wizard button is visible and disabled.
7. "skip" leaves `tutorial_completed = 1` in the active set. "tutorial" spawns the tutorial child, which shows no WELCOME name dialog and greets the wizard's name. Its key save and completion land in the wizard's set, and no second set is created.
8. The nameplate shows the active player's name in their suit colour with an effect-colour border. Selecting another player switches all six `active.cfg` entries, and the page reloads showing that player. "New player…" runs the wizard and adds a set. "Edit…" changes `player_name`/colours of the active set without changing its slug or running the wizard.
9. `app:player_config` no longer exists; `config:player_set` carries the same three functions, and `main.cpp` builds against it.
10. `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests come from the headers above. Do not pin the detail-table numbers beyond what the Doxygen states, the HUD gap or minimum, pixel results of the fit, the resolution list or page styling.

- `fitHudLines` (`render/hud_layout_test.cc`):
  - Classes:
    - schema-default lines (from `GameConfig{}`'s `hud_element_*`);
    - a layout without `compass`, without `minimap`, without groups `status`/`weapons`;
    - `speed_l` disabled (chat untouched);
    - an unparsable line and empty lines (passed through byte for byte);
    - a viewport so small that a computed length falls below the minimum (that element unchanged, one warning naming it).
  - Relations to assert:
    - Pairwise non-intersection of enabled sized elements that share no group, at each of the four 16:9 sizes in criterion 5.
    - Both bars equal height.
    - The compass's left and right gaps to the `status`/`weapons` groups are equal when its anchor is centred.
    - Chat's left edge is to the right of `speed_l`'s right edge; the event log's right edge is to the left of `speed_r`'s left edge.
    - Idempotence: fitting the output again at the same viewport returns equal lines.
    - Lines of elements the rule does not name are equal to the input.
  - Precondition violation (`viewport_w <= 0`) is undefined; do not test it.
- `applyFirstStartGuard` (`app/cli_args_test.cc`): {setup_needed true/false} × {explicit_mode true/false}. Only (true, false) sets `configure_first`; every other combination returns the input unchanged. Composition with `applyPortableDefaults` in both orders gives the same result.
- `firstStartNeeded`: missing dir → true; dir without `active.cfg` → true; `active.cfg` present (empty file, naming default, naming a set) → false.
- `createPlayerSet` (temp dir seeded by `ensureConfigDir`):
  - Valid input: the post-conditions, a uid that is fresh and differs from default's, and every `default.*.cfg` byte-identical before and after.
  - The same name twice gives two distinct slugs, and the first set is untouched.
  - An empty or whitespace-only name, or a channel of -1 or 256, gives nullopt with `active.cfg` unchanged (and still absent if it was).
  - A name with non-ASCII or punctuation still yields a slug that passes `isValidConfigName`.
- `applyDisplaySetup`:
  - For each `DetailLevel` × each `WindowMode`: the fields named in its Doxygen, and serialization of every non-graphics, non-hud domain equal to the input's (`domainDiffers` false).
  - The hud fields equal `fitHudLines(...)` of the input at the same size.
  - Boundary sizes 640x480 and 7680x4320 are accepted. Out-of-range sizes are a precondition violation (the endpoint test covers the 400).
- `applyKeyScheme`:
  - Advanced: `domainDiffers(k_input, result, defaults)` is false.
  - Simplified: each listed override holds, and every other `bind_*` equals `defaults`.
  - Both: the other five domains are unchanged from `config`.
- `listPlayers`: an empty dir gives an empty list; default only gives an empty list; two sets come back sorted with their names and colours; a name whose player file is absent (other domains only) is excluded.
- `selectPlayer`: a valid set switches all six domains and creates missing domain files. Invalid, `default` or unknown names return false with `active.cfg` unchanged.
- `ConfigServer` (`serve/config_server_test.cc`, against a temp dir and a real loopback server like the existing tests):
  - every new endpoint's 200/400/404/409 cases as documented;
  - `GET /` contains each listed id, and `setup-keys-wizard` carries `disabled`;
  - `/setup/finish tutorial` reaches the launch callback with `k_tutorial`.
- `TutorialShell::adoptPlayer`:
  - After adopt, `nameDialogOpen()` is false on an awaiting-name view.
  - A later `name_confirmed` yields no `install_player_config`.
  - `appState()` carries the adopted name and `name_answered`.
  - `open_key_picker`/`save_keys`/`write_completion` still fire once each.
  - Adopt after an accepted confirm changes nothing.
- Smoke (one test in `serve/`): on a temp dir with seeded defaults, the HTTP sequence `GET /setup` (needed) → `POST /setup/player` → `POST /setup/display` (1920x1080 windowed high) → `POST /setup/keys simplified` → `POST /setup/finish skip` → `GET /setup` (not needed) → `GET /players` (one entry, active). The resulting set loads through `loadGameConfigFromDomains` without warnings and satisfies criteria 3, 4, 6 and the skip case of 7.

## Playtest steps

- P-SETUP-01 (first start):
  - Steps: `mkdir -p /tmp/ub && cp configs/default.*.cfg /tmp/ub/`, then `./play --config-dir /tmp/ub`.
  - Correct: the browser opens on the wizard, and no game window appears.
  - Wrong: the game starts, or the normal tabs show with no wizard.
- P-SETUP-02 (display, 720p): pick windowed 1280x720, low, simplified, then skip. Start Play local from the panel.
  - Correct: a 3D first-person game with no glow and capsule suits. The compass sits between the status and weapons boxes without touching them. Both speed bars are clearly longer than before and don't touch the minimap, chat, status or weapons boxes. The event log stays clear of the right bar.
  - Wrong: any overlap.
  - Over-corrected: the bars or compass shrank below the old size.
- P-SETUP-03 (display, 1080p borderless): add a new player via the nameplate with borderless, high.
  - Correct: the same no-overlap rules on a 1920x1080 desktop, the compass nearly spanning the gap, mesh suits with glow.
- P-SETUP-04 (simplified keys): in game,
  - Right mouse on the ground jumps; held in the air it jets upward.
  - Space skis, and against a steep wall Space holds the attach.
  - Nothing thrusts downward.
  - Wrong: a key does nothing, or a down-jet happens.
- P-SETUP-05 (tutorial from wizard): new player → … → "tutorial".
  - Correct: the 2D tutorial opens with no WELCOME name dialog, the tutor greets you by the wizard name, and after completion `ls /tmp/ub` shows no extra set.
- P-SETUP-06 (nameplate): with two players, the plate shows the name in suit colour with an effect-colour border.
  - Switching changes the hud/graphics/loadouts tabs to the other player's values.
  - "Edit…" recolours the plate after save.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. Move `app/player_config.*` to `config/player_set.*` (target `//src/unbound/config:player_set`), with its test. Switch the namespace to `unbound`, update `main.cpp` and the `app` BUILD deps, and delete `app:player_config`.
2. Add `HudFit`/`fitHudLines` to `render/hud_layout.{hpp,cpp}`.
3. Add `applyFirstStartGuard` to `app/cli_args.*`.
4. Add `serve/first_start.{hpp,cpp}` and its BUILD target (no ConfigServer use yet).
5. Wire the `ConfigServer` endpoints, the `config_server.hpp` comment block, the page (wizard overlay and nameplate), and `serve:config_server` → `:first_start`.
6. In `main.cpp`, wire the guard (both parses). This lands after 5 so the guard never opens a panel without a wizard.
7. Add `TutorialShell::adoptPlayer` and the `main.cpp` tutorial-start adoption.

Steps 2, 3 and 7 touch disjoint files from 4–5 and can run in parallel with them. Main.cpp edits (1, 6, 7) are serial. This plan conflicts with any plan editing `serve/config_server.cpp` or `main.cpp` startup (`434-505`) or the tutorial shell.

On landing, the orchestrator:
- rewrites `docs/issues/low-26-08-04-05-default-cfg-untouched.md` to drop item (a);
- adds the guard and wizard to STATUS "Config, front end";
- adds `config:player_set` and `serve:first_start` to MAP;
- copies the P-SETUP steps to PLAYTEST.md.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`serve -> config`, `serve -> render:hud_layout`, `app -> config` exist).
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
