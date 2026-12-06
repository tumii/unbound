# PLAN-tutorial-loadouts: newcomer loadouts for fresh player sets, the veteran keeps the default ones

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, RUNWAY > next > tutorial > "tutorial loadouts"
Concept sources: none (`guidance/unbound - loadout.csv` defines what a loadout may hold, not which ones ship).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Sibling: PLAN-tutorial-course-tweaks (the revolver as the course's start gun; disjoint files, can run in parallel).

## Goal

> * tutorial loadouts
>   - add tutorial.loadouts.config (only 3, simple default simple L/M/H, rest LMHLMH with numbered names (Loadout4,...))
>   - if players saves, they do by default on their player config => if they start with tutorial that's ther starting point, if they start with skip/vet option, they have the default default.loadouts.cfg , which is aimed at vets.

A newcomer's nine loadouts start as three plain ones (light, medium, heavy) repeated, instead of the veteran set in `default.loadouts.cfg`, so the loadout screen the tutorial teaches is readable. A player who takes the veteran option in the setup wizard gets the default set as today.

## Decisions taken with the developer (planning session)

- **Contents.** Slots 1-3 are `game::defaultLoadout(light / medium / heavy)` with the revolver in place of the pistol, named `Light`, `Medium`, `Heavy`. Slots 4-9 repeat slots 1, 2, 3, 1, 2, 3, named `Loadout4` .. `Loadout9`. Every slot: grenade chassis `bouncy`, payload `explosive`, arm item `grenade`, arm weapon `none`.
- **Seeding.** Every new player set starts with the tutorial loadouts: the wizard's player step, the nameplate's new player (both `createPlayerSet`) and the tutorial's own name dialog (`app/tutorial_front.cpp`). The wizard's veteran choice swaps the loadouts domain to `default`'s, but only while the set's loadouts still equal the tutorial file's (a player who edited them keeps the edits).

## Scope

- In: the shipped file `configs/tutorial.loadouts.cfg`; shipping it (filegroup, `.gitignore`, dist layout lists); `withLoadoutsOf` and `freshPlayerConfig` in `config/player_set`; `uniqueConfigName` treating a name as taken when any of its nine domain files exists (so a player called "Tutorial", "Rabbit" or "Video" never overwrites a shipped file); `createPlayerSet` and the tutorial name dialog starting from `freshPlayerConfig`; `applyVeteranSetup` in `serve/first_start` and the veteran choice writing the player and loadouts domains.
- Out: protecting "tutorial" from writers that take a hand-picked name (`--config tutorial`, selecting `tutorial` for the loadouts domain in the panel and saving): follow-up below. Sets made by `ensureNamedConfigFiles` / `selectPlayer` for a hand-made name keep filling from `default`. The code defaults in `GameConfig` (`loadout_N_*`) and `game::defaultLoadout` are unchanged. `default.loadouts.cfg` is unchanged. The course's weapons are PLAN-tutorial-course-tweaks.

## Current state

- Config sets: `<name>.<domain>.cfg` in the config dir (`configs/` in the repo and in the shipped folder; `app/main.cpp:453-466`: `--config-dir` > `UNBOUND_CONFIG_DIR` > `resolveRuntimePath("configs")`), selected per domain by `active.cfg` (`config/game_config.hpp:1110-1127`). `loadGameConfigNamedSet(dir, name)` (`game_config.hpp:1140-1151`) parses each domain file onto the schema defaults; a missing file gives that domain's schema defaults and a warning, writes nothing. `parseGameConfigDomain(section, text, base)` (`:1043-1062`) applies only `section`'s lines onto `base`; `serializeGameConfigDomain` (`:1064-1066`) writes every field of one domain; `domainDiffers` (`:1165-1169`) compares those serializations. `isProtectedConfigName` is "default" only (`:1153-1163`).
- `src/unbound/config/player_set.hpp/.cpp` (`:player_set`, deps `:config`): `uniqueConfigName(dir, base)` probes only `<name>.player.cfg` (`player_set.cpp:52-55`); `installPlayerConfig` writes all nine domain files of `name` and selects it (`:71-82`).
- `src/unbound/serve/first_start.hpp/.cpp` (`:first_start`, deps include `config:player_set`): `createPlayerSet` starts from `loadGameConfigNamedSet(dir, "default")` (`first_start.cpp:100`), sets name, colours and a fresh uid, refuses when `<slug>.player.cfg` exists, then `installPlayerConfig`. `applyKeyScheme(config, defaults, scheme)` is the pure precedent for a wizard step.
- `src/unbound/serve/config_server.cpp`: `setupSkipTutorial` (`:1262-1267`) loads the active set, sets `tutorial_completed = true`, writes only `k_player` through `writeSetDomains` (`:1176`). `POST /setup/finish` routes "tutorial" to the tutorial start and "skip" to it (`:1583-1597`); the route table comment is `config_server.hpp:395-399`. The wizard's last step (`config_page.html:167-171`) offers "Tutorial" and "I am a veteran, give me the gist"; its player step creates the set before that choice.
- `src/unbound/app/tutorial_front.cpp:46-65`: when the tutorial's name dialog confirms, `fresh = loadGameConfigNamedSet(config_dir, "default")`, then name, colours, uid, `uniqueConfigName`, `installPlayerConfig`; `*config = fresh` either way.
- Shipping: `configs/BUILD.bazel` `:default_cfgs` = `glob(["default.*.cfg"]) + ["rabbit.server.cfg", "ftdm.server.cfg"]`; `.gitignore` ignores `configs/*.cfg` except the listed ones; `dist/BUILD.bazel` packs `:default_cfgs` into both folders; `dist/layout_test.py:28-31`, `dist/linux_layout_test.py:32-35`, `dist/server_layout_test.py:30` list the shipped names (`default.*` plus the two presets).
- Loadout tokens: `config/game_config.hpp:813-860` (fields `loadout_N_name/suit/melee/weapon_1..4/grenade_chassis/grenade_payload/arm_item/arm_weapon`); `game::defaultLoadout` (`unbound/game/loadout.hpp:639-663`): light {sword, pistol, disc_launcher_s}, medium {sword, pistol, chaingun_s, disc_launcher_m}, heavy {sword, shotgun, chaingun_s, disc_launcher_m, mortar}. Pistol and revolver are both `k_side_arm` (`unbound/common/weapon/weapons.hpp:89-114`), so the revolver variants pass `validateLoadout` wherever the pistol ones do.
- STATUS: `docs/status/config.md` browser-panel bullet (wizard, veteran option). Issues in the area: none touched (`ls docs/issues | grep -i loadout` lists screen and panel items only).

## Design

- Modules: `configs` (data), `config` (`player_set`), `serve` (`first_start`, `config_server`), `app` (`tutorial_front.cpp`), `dist` (three expected-name lists). No new BUILD dependency edge: `serve:first_start -> config:player_set` and `app:tutorial_front -> config:player_set` exist.
- **The file** `configs/tutorial.loadouts.cfg`: first line `# unbound newcomer loadouts -- a fresh player set starts with these; edited by hand or via the browser config UI.`, then every loadouts key exactly once in `serializeGameConfigDomain(k_loadouts, …)` order (as `default.loadouts.cfg`). Values:

  | N | name | suit | melee | weapon_1 | weapon_2 | weapon_3 | weapon_4 |
  |---|---|---|---|---|---|---|---|
  | 1, 4, 7 | Light, Loadout4, Loadout7 | light | sword | revolver | disc_launcher_s | none | none |
  | 2, 5, 8 | Medium, Loadout5, Loadout8 | medium | sword | revolver | chaingun_s | disc_launcher_m | none |
  | 3, 6, 9 | Heavy, Loadout6, Loadout9 | heavy | sword | shotgun | chaingun_s | disc_launcher_m | mortar |

  All nine: `grenade_chassis = bouncy`, `grenade_payload = explosive`, `arm_item = grenade`, `arm_weapon = none`.
- **Shipping:** add `"tutorial.loadouts.cfg"` to `:default_cfgs`' explicit list (comment: the newcomer loadouts, read by `config:player_set`'s `freshPlayerConfig`); add `!configs/tutorial.loadouts.cfg` to `.gitignore`; add `"tutorial.loadouts.cfg"` to the name tuple in each of the three dist layout tests (they mirror the filegroup's literal list; without it they fail).
- **`config/player_set`:** `k_tutorial_loadouts_name`, `withLoadoutsOf`, `freshPlayerConfig` (sketch below). `withLoadoutsOf` is `parseGameConfigDomain(k_loadouts, serializeGameConfigDomain(k_loadouts, loadGameConfigNamedSet(dir, set_name)), config).config` (the serialization names every loadouts key, so the parse replaces the whole domain). `uniqueConfigName`'s `taken` becomes "any `allConfigSections()` domain file of the name exists".
- **`serve/first_start`:** `createPlayerSet` starts from `freshPlayerConfig(dir)`. New pure `applyVeteranSetup`, same domain copy as above for the swap.
- **`serve/config_server.cpp`:** `setupSkipTutorial` becomes `applyVeteranSetup(loadGameConfigNamedSet(dir, name), loadGameConfigNamedSet(dir, k_tutorial_loadouts_name), loadGameConfigNamedSet(dir, "default"))` written with `writeSetDomains(…, {k_player, k_loadouts})`; reply unchanged ("saved\n" / failures as today). Route table comment (`config_server.hpp:395-399`): "skip" -> `applyVeteranSetup` on the active set, player and loadouts domains saved.
- **`app/tutorial_front.cpp`:** `GameConfig fresh = freshPlayerConfig(config_dir);` replaces the `"default"` load; the rest of the block stays.
- Threads: all paths run on the panel's HTTP thread or the main thread, as today. No sim, wire, snapshot or key change (KEYS.md untouched).

### Public API sketch

`src/unbound/config/player_set.hpp`:

```cpp
/// \brief The saved-config name of the shipped newcomer loadouts, configs/tutorial.loadouts.cfg.
///   Only its loadouts domain exists; no other domain file of this name ships.
inline constexpr std::string_view k_tutorial_loadouts_name = "tutorial";

/// \brief A config name in `dir` that no saved set occupies yet.
/// \detail A name is taken when any of its nine domain files `<name>.<domain>.cfg`
///   (allConfigSections()) exists in `dir` -- so the shipped tutorial.loadouts.cfg,
///   rabbit.server.cfg and the HUD presets count, not only player files. `base` itself when it is
///   not taken; otherwise the first free `<base>-<n>` for n = 2..99, `base` truncated (and
///   re-trimmed of trailing '-'/'_') so the suffixed name still fits the grammar's 32 bytes. With
///   all 99 taken it returns `<base>-99`, which the caller will overwrite. A missing `dir` takes
///   nothing.
/// \pre `isValidConfigName(base)`.
[[nodiscard]] std::string uniqueConfigName(std::string const& dir, std::string const& base);

/// \brief `config` with its loadouts domain replaced by the saved set `set_name`'s in `dir`.
/// \detail Every loadouts-domain field takes the value loadGameConfigNamedSet(dir, set_name)
///   holds: the line of `dir`/`<set_name>`.loadouts.cfg naming it, the schema default otherwise
///   (a missing file: the schema defaults for the whole domain). Every field of the other eight
///   domains keeps `config`'s value. Reads at most one file, writes nothing.
/// \post !domainDiffers(ConfigSection::k_loadouts, result, loadGameConfigNamedSet(dir, set_name))
///   and !domainDiffers(d, result, config) for every other domain d.
/// \pre isValidConfigName(set_name).
[[nodiscard]] GameConfig withLoadoutsOf(GameConfig config, std::string const& dir,
                                        std::string const& set_name);

/// \brief The config a fresh player set starts from: the shipped "default" set with the
///   newcomer loadouts.
/// \detail withLoadoutsOf(loadGameConfigNamedSet(dir, "default"), dir,
///   k_tutorial_loadouts_name). player_name, the colours and player_uid are default's; the
///   caller replaces them. Writes nothing.
[[nodiscard]] GameConfig freshPlayerConfig(std::string const& dir);
```

`src/unbound/serve/first_start.hpp`:

```cpp
/// \brief Creates a fresh player set and makes it active for all nine domains.
/// \detail Starts from freshPlayerConfig(dir) (default's domains, the tutorial loadouts), sets
///   player_name = `name` ... (rest of today's \detail unchanged).
[[nodiscard]] std::optional<std::string> createPlayerSet(std::string const& dir,
                                                         std::string const& name,
                                                         std::array<int, 3> suit_rgb,
                                                         std::array<int, 3> effect_rgb);

/// \brief `config` after the setup wizard's veteran choice ("I am a veteran, give me the gist").
/// \detail tutorial_completed = true. When `config`'s loadouts domain equals `tutorial`'s
///   (!domainDiffers(k_loadouts, config, tutorial)) -- the set still holds the newcomer
///   loadouts it was created with -- every loadouts field takes `defaults`' value; otherwise the
///   loadouts are kept. Every field outside tutorial_completed and the loadouts domain is
///   returned unchanged. Pure.
[[nodiscard]] GameConfig applyVeteranSetup(GameConfig config, GameConfig const& tutorial,
                                           GameConfig const& defaults);
```

HTTP contract (`config_server.hpp` route table): `POST /setup/finish` body "skip" -> the active set becomes `applyVeteranSetup(set, tutorial set, default set)`, its player and loadouts domain files written, 200 "saved\n"; 400 / 409 unchanged.

### Blast radius

- `//src/unbound/config:player_set`: 17 dependents. `//src/unbound/serve:first_start`: 13. `//configs:default_cfgs`: 19 (data only; adding a file re-runs those tests, recompiles nothing). `config_server.cpp` and `tutorial_front.cpp` are `.cpp` edits.
- No header the whole tree includes is touched (`config/game_config.hpp` is read, not changed).
- Size: 13 files (1 new data file, `configs/BUILD.bazel`, `.gitignore`, 3 dist tests, `player_set.hpp/.cpp`, `first_start.hpp/.cpp`, `config_server.hpp/.cpp`, `tutorial_front.cpp`), modules config, serve, app (+ data and dist lists), about 50 coder turns. Slightly over the file guideline, but 5 of the 13 are one-line list entries; not split.

### Derived data

- Kernel hash, snapshot version, replay and map formats: untouched.
- The shipped folders gain `configs/tutorial.loadouts.cfg` (dist layout tests updated in this plan).
- Existing player sets on disk are not migrated: only sets created after this lands start with the newcomer loadouts.
- `docs/status/config.md` (browser-panel bullet): the orchestrator adds that a new player set starts with `tutorial.loadouts.cfg`'s loadouts and the veteran option swaps unedited ones for `default`'s.

## Acceptance criteria

1. `configs/tutorial.loadouts.cfg` exists, is tracked (not ignored), names every loadouts key exactly once, parses with no warning and no error, and holds the table in Design: slots N and N+3 and N+6 are equal apart from the name; slot 1-3 suits light, medium, heavy; no slot holds the pistol.
2. Every one of its nine loadouts, read through `loadoutFromConfig`, passes `validateLoadout` and equals the loadout its tokens name (nothing repaired).
3. `//configs:default_cfgs` contains it, and the dist layout tests expect it in both shipped folders.
4. `uniqueConfigName(dir, "tutorial")` is not "tutorial" in a dir holding `tutorial.loadouts.cfg`; the same for any name with only a non-player domain file.
5. A set made by `createPlayerSet`, and one made by the tutorial's name dialog (both through `freshPlayerConfig`), has the loadouts domain of `tutorial.loadouts.cfg` and every other domain as `default`'s apart from name, colours and uid.
6. `POST /setup/finish skip` on a set still holding the tutorial loadouts leaves it with `default.loadouts.cfg`'s loadouts and `tutorial_completed = true`; on a set whose loadouts differ, the loadouts file is byte-identical before and after.
7. `POST /setup/finish tutorial` changes no file (unchanged behaviour).

## Test contract

- `withLoadoutsOf`: classes: set file present / absent (absent → schema loadouts); `config` with non-default values in every other domain (kept); a set file missing some keys (those take schema defaults, not `config`'s). Assert through `domainDiffers` per domain, never field literals.
- `freshPlayerConfig`: equals `withLoadoutsOf(loadGameConfigNamedSet(dir, "default"), dir, "tutorial")` per domain; in a dir with both shipped files, its loadouts differ from default's (premise).
- `uniqueConfigName`: base free → base; only `<base>.player.cfg` → `<base>-2` (unchanged); only `<base>.loadouts.cfg` → `<base>-2`; only `<base>.hud.cfg` → `<base>-2`; the 99-taken boundary as today. Rewrite any existing test that pins "only the player file counts".
- `createPlayerSet`: the new set's loadouts file round-trips equal (`domainDiffers` false) to the dir's tutorial file; other domains as before.
- `applyVeteranSetup`: classes: loadouts equal tutorial → equal defaults; loadouts differ in one field → unchanged; in both, `tutorial_completed` true and every other domain unchanged (`domainDiffers` false). Boundary: `tutorial` and `defaults` with equal loadouts → no visible change but `tutorial_completed`.
- Shipped file: parameterize `default_config_files_test`'s "every descriptor key exactly once, parses cleanly" and "serialize-parse fixed point" over `tutorial.loadouts.cfg` (loadouts domain only); the slot relations of criterion 1 and the validate/round-trip of criterion 2 (with `installLoadoutChoices()` first, as the existing loadout tests do). The test needs `//configs:default_cfgs` (already a data dep there) and `config:loadout_config` for criterion 2.
- HTTP (`config_server` tests in `serve`): the two "skip" cases of criterion 6 in a scratch config dir that holds copies of the shipped default and tutorial files.
- Smoke: in a scratch dir with the shipped files: `createPlayerSet` → `applyVeteranSetup` path via `POST /setup/finish skip` → the set's loadouts equal default's; a second player created and not skipped keeps the tutorial loadouts.
- Do not test: the weapon choices of individual slots as literals beyond the stated relations, loadout names other than the `Loadout4`..`Loadout9` pattern, the comment line.

## Playtest steps

- P-CFG-50 Newcomer loadouts (fresh config dir: `UNBOUND_CONFIG_DIR=$(mktemp -d) ./play --configure`, 1280x720, then the same at 1920x1080 for the loadout screen):
  - Wizard to the last step, "Tutorial": in the tutorial's loadout step (L) the screen shows Light, Medium, Heavy, Loadout4..Loadout9, light and medium with the revolver. Correct: three plain sets, readable at a glance. Wrong: the veteran names (LD, MD, HoF, Bounce Cap …).
  - Second fresh dir, "I am a veteran, give me the gist": the panel's loadouts tab shows the default set (LD, MD, HoF …).
  - Third fresh dir: player step, close the wizard, edit loadout 1 in the loadouts tab and save, reopen with "Finish setup", then "I am a veteran": loadout 1 keeps your edit.
  - `./play --tutorial` in a fresh dir (no wizard): name yourself in the dialog, open L at the loadout step: the newcomer set as above.

## Sequencing

1. `configs/tutorial.loadouts.cfg`, `configs/BUILD.bazel`, `.gitignore`, the three dist layout tests' name lists. Builds and stays green alone (nothing reads the file yet).
2. `config/player_set.hpp/.cpp`: `k_tutorial_loadouts_name`, `withLoadoutsOf`, `freshPlayerConfig`, the `uniqueConfigName` probe and its Doxygen.
3. `serve/first_start.hpp/.cpp`: `createPlayerSet` from `freshPlayerConfig`, `applyVeteranSetup`.
4. `serve/config_server.cpp` (`setupSkipTutorial`) and the route-table comment in `config_server.hpp`.
5. `app/tutorial_front.cpp`: `freshPlayerConfig`.
Each step builds on its own. Disjoint from PLAN-tutorial-course-tweaks.

## Out of scope / follow-ups

- Protect "tutorial" from hand-picked writers (`--config tutorial`, `ensureNamedConfigFiles("tutorial")`, saving the loadouts domain while it is selected as `tutorial`), the way `isProtectedConfigName` guards "default". That touches `config/game_config.hpp`, which most of the tree includes; a plan of its own if the developer wants it.
- Sets created by `selectPlayer`/`ensureNamedConfigFiles` for hand-made names still fill from `default`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
