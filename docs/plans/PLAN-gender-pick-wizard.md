# PLAN-gender-pick-wizard: a gender pick in the first-start wizard (FB-9a)

Status: ready
Pair: low
Backlog source: none; the developer's series request of 26-12-17 ("Add option per player config male/female"), runway `docs/plans/PLAN-RUNWAY-female.md` "FB-9 Front-end picks".
Concept sources: none (`guidance/` has no row on gender).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Branch: `feature/female`. Runs in parallel with FB-9b (`PLAN-gender-pick-tutorial.md`); the two share no file.

## Goal

A new player picks male or female on the first-start wizard's player step, next to name and colours, and the new set is written with that `player_gender`.
Today gender is only reachable in the settings tab's player domain, so a new player who never opens it plays male.

## Scope

- In:
  - a gender `<select>` on the wizard's player step;
  - an optional `gender=` line in POST /setup/player;
  - a `gender` parameter on `createPlayerSet`.
- Out:
  - the nameplate "Edit…" form and the GET /players JSON. They stay name and colours; the settings tab already edits `player_gender`.
  - The tutorial WELCOME dialog (FB-9b).
  - Any change to what a gender draws or voices.

## Current state

- `unbound/common/gender.hpp` (`//unbound/common:gender`) has:
  - `enum class Gender : std::uint8_t { k_male = 0, k_female = 1 }`;
  - `genderName(Gender)`, which gives "male" / "female";
  - `genderFromName(std::string_view)`, which is exact and case-sensitive and gives `std::nullopt` for anything else.
- `src/unbound/config/game_config.hpp:205`: `std::string player_gender = "male";`. It is an `EnumField` of the player domain (`game_config_fields.cpp:542`) and applies live.
- `src/unbound/serve/first_start.hpp:64`: `createPlayerSet(dir, name, suit_rgb, effect_rgb)`.
  - It starts from `freshPlayerConfig(dir)`, sets name, colours and uid, and writes the set (`first_start.cpp:90`).
  - Its target is `//src/unbound/serve:first_start`. Today its deps include no `//unbound/common:gender`.
- `src/unbound/serve/config_server.cpp:1236` `setupPlayer` parses the body with `parseSetupBody(body, {"name", "suit", "effect"})` (`:1162`):
  - one `key=value` per line;
  - a trailing `\r` is stripped and empty lines are skipped;
  - a line without `=` or with a key outside the list gives nullopt;
  - when a key repeats, the last value wins;
  - values are not trimmed.

  It then calls `createPlayerSet`. The route's contract is the comment block in `config_server.hpp:402-408`. The target is `//src/unbound/serve:serve`.
- `src/unbound/serve/config_page/config_page.html` (embedded by the `:config_page` genrule):
  - The player step is `#setup-step-player` (`:127-133`): name input `#setup-name`, colours `#setup-suit` and `#setup-effect`.
  - `setupPlayerNext()` (`:3478`) builds the body.
  - `openSetupWizard()` (`:3467`) clears the name.
  - Page ids are pinned by `config_server.hpp:441-449` and by the test `SetupRoutesTest.PageCarriesTheWizardAndNameplateIdsWithTheKeyWizardDisabled` (`config_server_test.cc:3414`).
- Every client already applies the ego's gender from `config.player_gender` (`app/main.cpp:415`, and the live identity diff at `:2198`). Nothing beyond the written file is needed for the game to use the pick.

## Design

Touches the module `serve` only. The one new edge is `serve -> //unbound/common:gender`, allowed by `scripts/dependency_rules.txt:14` (`* -> common`). No sim, wire, threading or key change.

1. **`createPlayerSet`** gains a trailing `Gender gender = Gender::k_male` and sets `config.player_gender = std::string(genderName(gender))` beside the colours.
   - The default keeps the 25 existing test call sites and every caller that has no pick compiling, with today's behaviour.
   - Add `//unbound/common:gender` to `:first_start`'s deps.
2. **POST /setup/player** accepts an optional fourth key `gender`.
   - `setupPlayer` calls `parseSetupBody(body, {"name", "suit", "effect", "gender"})`.
   - With no `gender` key it passes `Gender::k_male`.
   - With the key, the value goes through `genderFromName`. A nullopt answers `badSetup()` and writes nothing. That covers "", "Female", "FEMALE", "f" and "female " with a trailing space; a trailing `\r` is already stripped by the line rule.
   - Add `//unbound/common:gender` to `:serve`'s deps.
3. **The page:**
   - Insert after the name row of `#setup-step-player`:
     `<div class="row"><label>gender</label><select id="setup-gender"><option value="male" selected>male</option><option value="female">female</option></select></div>`
   - The step's lead line becomes "Who are you? Your name, gender and colours go into your own config set."
   - `setupPlayerNext()` appends `'\ngender=' + document.getElementById('setup-gender').value` after the effect line, keeping the final `'\n'`.
   - `openSetupWizard()` also sets `#setup-gender` back to `male`, as it clears the name.
4. **The route comment** in `config_server.hpp` takes the new body grammar (API sketch). The GET / id list adds `setup-gender (a <select> in setup-step-player with options male and female)`.

Decision: the wizard's default is male, the schema default. No forced choice: the wizard's other selects all start on a default.

### Public API sketch

```cpp
// src/unbound/serve/first_start.hpp
/// \brief Creates a fresh player set and makes it active for all nine domains.
/// \detail (today's text unchanged, plus:) player_gender = genderName(`gender`); a call without
///   `gender` writes "male".
/// \pre `gender` is a declared enumerator.
/// \post (today's text unchanged)
[[nodiscard]] std::optional<std::string> createPlayerSet(std::string const& dir,
                                                         std::string const& name,
                                                         std::array<int, 3> suit_rgb,
                                                         std::array<int, 3> effect_rgb,
                                                         Gender gender = Gender::k_male);
```

```
// src/unbound/serve/config_server.hpp, the route table
//   POST /setup/player           body lines "name=<text>", "suit=#RRGGBB", "effect=#RRGGBB"
//                                 and optionally "gender=male|female" (any order; name, suit
//                                 and effect required; hex digits of either case; a
//                                 trailing '\r' per line and empty lines are ignored; a line
//                                 without '=' or with another key is malformed; the gender
//                                 value must equal genderName of a Gender exactly, no
//                                 trimming or case folding; a repeated key keeps its last
//                                 value) -> createPlayerSet with genderFromName(value), or
//                                 k_male without a gender line; 200 body "<slug>\n"; 400
//                                 "bad setup\n" on a missing/malformed line, a gender value
//                                 genderFromName rejects, or a nullopt result (which
//                                 includes a set that cannot be written and every candidate
//                                 slug taken); nothing is written on a 400
//   GET  /                       (in addition to the above) carries elements with ids ...,
//                                 setup-ui-scale (a <select> in setup-step-display),
//                                 setup-gender (a <select> in setup-step-player whose
//                                 options have the values male and female, male selected).
```

### Blast radius

| Changed file | Target | rdeps |
|---|---|---|
| `serve/first_start.hpp` | `//src/unbound/serve:first_start` | 16 |
| `serve/config_server.hpp` | `//src/unbound/serve:serve` | 14 |

Six files change: `first_start.hpp`, `first_start.cpp`, `config_server.hpp`, `config_server.cpp`, `config_page/config_page.html` and `serve/BUILD.bazel`. That is one module and about 20 coder turns. No header the whole tree includes is touched.

### Derived data

None. Config files written before this plan keep their `player_gender` (or the schema default). No snapshot, wire, kernel hash or table changes.

## Acceptance criteria

- `createPlayerSet(dir, name, suit, effect, Gender::k_female)` writes a set whose player domain parses to `player_gender == "female"`. The four-argument call writes "male". Both are tested in `first_start_test.cc`.
- POST /setup/player with `gender=female` creates a female set. Without a gender line it creates a male set. With a gender value `genderFromName` rejects, it answers 400 "bad setup\n" and `firstStartNeeded(dir)` stays true. All three are tested in `config_server_test.cc`.
- GET / carries `id="setup-gender"` on a `<select>` with the option values male and female. This is tested in `config_server_test.cc`.
- `config_server.hpp`'s route comment matches the sketch.
- `serve/BUILD.bazel`: `:first_start` and `:serve` list `//unbound/common:gender`.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

- **`createPlayerSet` with a gender:**
  - Classes: `k_male`, `k_female`, and the argument omitted.
  - Assert `loadGameConfigNamedSet(dir, *slug).player_gender == genderName(gender)` (or read the player domain file), and "male" for the omitted argument.
  - The existing classes (empty name, bad channel, taken slug) still give nullopt with any gender, writing nothing. Assert one with `k_female`.
- **POST /setup/player:**
  - Valid gender values: "male" and "female". Each gives 200, and the written set's `player_gender` equals the value.
  - No gender line gives 200 and "male".
  - A gender line ending in `\r` gives 200 (the line rule).
  - Rejected values, each giving 400 "bad setup\n" with no set written (`listPlayers(dir)` empty, `firstStartNeeded(dir)` true): "", "Female", "FEMALE", "f", "female " (trailing space) and " female".
  - Repeated `gender=male` then `gender=female` gives "female", because the last value wins.
  - The gender line is order-independent: first, middle and last positions all succeed.
- **GET /:** the id `setup-gender` is on a `<select>` (the `rfind('<')` pattern of the existing `setup-ui-scale` test), and the page contains `value="male"` and `value="female"` after that id.
- **Smoke:**
  1. A fresh dir and the panel test server (`withPanel`).
  2. POST /setup/player `"name=Ada\nsuit=#FF0000\neffect=#00FFFF\ngender=female\n"` gives 200 `"<slug>\n"`.
  3. `genderFromName(loadGameConfigNamedSet(dir, slug).player_gender) == Gender::k_female`.
  4. GET /setup gives `{"needed":false}`.
- **Do not test:** the page's JavaScript and layout, or the option text. There is no browser in the suite.

## Playtest steps

New step `P-CFG-62`, which supersedes `P-CFG-09`:
- P-CFG-62 First start with a gender: `rm -rf /tmp/ub && mkdir -p /tmp/ub && cp configs/default.*.cfg /tmp/ub/`, then `./play --config-dir /tmp/ub`.
  - Correct: the browser opens on the setup wizard (name, gender, two colours), and no game window opens. Pick female, go through display and keys with the defaults, then "skip". Play local from the panel and press the third-person view key: your suit has the female body (breasts, narrow waist). `grep player_gender /tmp/ub/*.player.cfg` shows `female` on the new set.
  - Wrong: the game starts, or the normal tabs show without the wizard; a male body; `male` in the file.
  - With `active.cfg` present, or with `--host`/`--play`/`--tutorial`, the game window opens straight into local play, the hosted game or the tutorial, with no browser panel.

## Sequencing

1. `serve/BUILD.bazel` dep plus `createPlayerSet`'s parameter and its Doxygen (`first_start.hpp/.cpp`). This builds on its own; every caller compiles unchanged.
2. `setupPlayer`'s fourth key, the `:serve` dep, and the route comment in `config_server.hpp`.
3. `config_page.html`: the select, the lead line, the body line and the reset; plus the GET / id line in `config_server.hpp`.

Each step leaves `bazel build //...` and `tools/run_tests.sh` green.

## Open questions

None.

## For the orchestrator at merge

- `docs/status/config.md`, the `player_gender` line: "Nothing draws or voices it yet" is stale since FB-3/FB-2. Add that the first-start wizard sets it.
- PLAYTEST: add P-CFG-62 and delete P-CFG-09.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (none beyond the enum), and the criteria were recomputed.
- [x] The "Current state" claims are cited from code read on 26-12-19.
- [x] No geometric premise; derived data: none.
- [x] Playtest steps are absolute and name the superseded P-CFG-09.
- [x] P-CFG-62 is free (the highest existing is P-CFG-61); there are no scene shots; no "with tests".
- [x] The new edge `serve -> common` is allowed.
- [x] Blast radius filled in: one module, six files.
- [x] Simulation invariants are untouched.
- [x] Criteria and test contract cover every In line.
- [x] Open questions are empty.
