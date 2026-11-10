# PLAN-config-bool-fields: boolean config values are `BoolField`s, in code and in the files

Status: ready
Pair: normal
Backlog source: docs/backlog/PAGE0-server-config-etc.md ("all true/false flags shall get a checkbox rather than a string"), plus the developer's word in the planning session: "boolean information shall be boolean also in the data", "does a BoolField exist? if so, we shall use it", "plan the follow up to unify it in the files", and for old files: "Strict, rewrite files".
Concept sources: docs/TARGET.md "Config as data" ("plain `key = value` data, editable by hand or through the browser UI, which round-trips the same text"); docs/GUIDELINES.md "On-disk formats are unversioned in dev ... Do not add ... backward-compat readers". No guidance CSV row, deviation or under-playtest file touches config value spelling.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

This is the first of two plans from the same draft; `PLAN-configure-page` lands after it and relies on it (a checkbox there is simply a field of kind `bool`).

## Goal

Six config keys that mean yes or no are stored as `0/1` integers or `on/off` words. They become `bool` members behind `BoolField`, written `true`/`false` like the twelve bool keys that already exist, so one rule ("kind bool") covers every editor and every file.

## Scope

- In:
  - `GameConfig` members and descriptors of `upnp`, `friendly_fire`, `record_replays`, `tutorial_completed` (today `int`, `IntField` 0..1) and `body_motion`, `death_debris` (today `std::string`, `EnumField` on/off) become `bool` and `BoolField`. Keys, defaults, sections, order, hidden and advanced flags are unchanged.
  - Every reader and writer of those members follows.
  - The tracked config files that hold these keys are rewritten to `true`/`false`.
  - The browser page's two script spots that compare `tutorial_completed` with `'1'`.
- Out (non-goals and follow-ups):
  - No lenient reader: `1`, `0`, `on`, `off` are bad values for these keys after this plan (warning, default kept), as for every `BoolField` today.
  - `attach_mode` (`hold|toggle`) and every other enum stay enums, two entries or not (developer: "If something is an enum (even if it has only two entries), leave it as drop-down").
  - The scene viewer's `--body-motion on|off` grammar, the model shot spec's `mesh_armor on|off` text and `ModeRules::friendly_fire` are not config keys and stay as they are.
  - No new page widget: until `PLAN-configure-page` lands, the six rows show in the panel as text inputs holding `true`/`false`, like `vsync` does today. The in-game menu draws them as checkboxes at once (`drawBoolField`).
  - Personal, gitignored config files are the developer's to rewrite (command under "Derived data").

## Current state

Cited from the code at `56e0ace`.

- `src/unbound/config/game_config_fields.hpp:25` `BoolField { bool GameConfig::* member; }`; `game_config.cpp` `parseBool` (140) accepts exactly `true` and `false`, `formatField` (264) writes those words, `kindName` gives `"bool"`, the schema default is the JSON literal `true`/`false` (363). Twelve keys use it today (`vsync`, `kill_cam`, ...).
- The six fields: `game_config.hpp` `body_motion = "on"` (88), `death_debris = "on"` (93), `tutorial_completed = 0` (232), `upnp = 1` (267), `friendly_fire = 0` (318), `record_replays = 1` (354); descriptors in `game_config_fields.cpp` at 367 to 370, 470, 487, 507, 523. The comments at `game_config.hpp` 262 and 315 say "no BoolField kind in the descriptor table yet"; that is no longer true.
- Readers and writers of the members (found by grep over `src`, `tools`, `tests`; nothing outside this list reads them):
  - `config/game_config.cpp:41` `if (config.friendly_fire != 0) rules.friendly_fire = true;`
  - `app/server_main.cpp` 91 (`record_replays != 0`), 98 (`upnp != 0`); `app/main.cpp` 551 (`tutorial_completed == 0`), 670 (`record_replays != 0`), 694 and 930 (`upnp != 0`), 660 (log text "set tutorial_completed = 1 in ...").
  - `app/tutorial_front.cpp:68` `config->tutorial_completed = 1;`; `serve/config_server.cpp:1193` `updated.tutorial_completed = 1;`.
  - `serve/first_start.cpp` 126, 131, 136 `config.death_debris = "off" | "on"`.
  - `shell/frame_assembly.cpp` 423, 424 `config.body_motion != "off"`, `config.death_debris != "off"`.
  - `app/config_menu.cpp:64` names `body_motion` and `death_debris` by key in its live-apply list (no change needed).
  - Page script, `serve/config_page/config_page.html`: `refreshFromDisk` (1416 to 1424) looks for the file line `tutorial_completed` with value `'1'` and sets `values.tutorial_completed = '1'` and the input's `.value = '1'`; `refreshPlayButtons` (2009) locks on `field.value !== '1'`.
- Comments that state the old spelling: `game_config.hpp` 262 to 267, 315 to 318, 350 to 354, 944 to 945; `serve/config_server.hpp:349` and the `GET /` paragraph's "disabled until it reads 1" (121); `serve/first_start.hpp` 70 to 72; `tutorial/shell_state.hpp:69`; `tutorial/director.hpp:241`; `app/tutorial_front.hpp:82`; `session/host_port_mapping.hpp:12`.
- Tracked files holding the keys: `configs/default.server.cfg`, `rabbit.server.cfg`, `ftdm.server.cfg` (`upnp`, `friendly_fire`, `record_replays`), `configs/default.graphics.cfg` (`body_motion`, `death_debris`), `configs/default.player.cfg` (`tutorial_completed`). `app/rabbit_preset_smoke_test.cc` loads the `rabbit` set; `config/default_config_files_test` requires the default files to parse without a warning. The coder's path guard denies only `docs/`, `guidance/`, `.claude/` and `configs/active.cfg`, so all five files are editable.
- Existing tests that state the old spelling (the coder updates them to the new contract, keeping their intent, and lists them in the report): `config/game_config_test.cc` (the `body_motion` and `death_debris` suites near 375 to 433, the `tutorial_completed` suite 2290 to 2330, `friendly_fire = 1` at 2086 and 3312), `app/config_menu_test.cc` (492 to 531), `serve/config_server_test.cc:2651`, `serve/first_start_test.cc:98`.
- STATUS "Config, front end, server browser": "play stays locked until `tutorial_completed`"; no open issue covers this.

## Design

Modules with code changes: `config`, `app`, `serve`, `shell` (two lines); comment-only edits in `tutorial` and `session`. No new dependency edge. No sim, wire, thread, binding or map-format change.
A member's type cannot change in one module and not in its readers, so this plan cannot be cut by module; it is kept small by changing nothing but the type and its spelling.

1. `GameConfig` (`game_config.hpp`), same positions, with their comments rewritten to say "whether ..." without "0/1" or the tokens:

   | member | new declaration |
   |---|---|
   | `body_motion` | `bool body_motion = true;` |
   | `death_debris` | `bool death_debris = true;` |
   | `tutorial_completed` | `bool tutorial_completed = false;` |
   | `upnp` | `bool upnp = true;` |
   | `friendly_fire` | `bool friendly_fire = false;` |
   | `record_replays` | `bool record_replays = true;` |

   `friendly_fire` keeps its one-way meaning: true turns same-team damage on, false leaves the mode's preset alone.
2. Descriptors (`game_config_fields.cpp`): each of the six rows becomes `BoolField{&GameConfig::<member>}` in place.
3. Readers and writers: the comparisons with `0`, `"off"` drop out (`config.upnp`, `!config.tutorial_completed`, `config.body_motion`, ...); the assignments become `true`/`false`; `main.cpp:660`'s text says `tutorial_completed = true`.
4. Page script: `refreshFromDisk` matches the value `'true'` and sets `values.tutorial_completed = 'true'` and the input's `.value = 'true'`; `refreshPlayButtons` locks on `field.value !== 'true'`.
5. Files: in the five tracked files, `= 1` and `= on` become `= true`, `= 0` and `= off` become `= false`, for these six keys only; no other line changes.
6. Comments listed in "Current state" are rewritten to the new spelling; the two "no BoolField kind" remarks are deleted.

### Public API sketch

No function is added or changed in signature. The contract changes are these declarations and sentences.

`src/unbound/config/game_config.hpp`, the six members of design item 1, and in `modeRulesFromConfig`'s Doxygen the sentence about `friendly_fire` becomes:

```cpp
///   friendly_fire reads one way: true turns same-team damage on, false leaves the preset alone.
```

`src/unbound/config/game_config_fields.hpp`:

```cpp
/// \brief A yes-or-no key: the value `true` or `false`, exactly those two words. Any other
///   value (`1`, `0`, `on`, `off`, `yes`, an empty value, another case) is a bad value, so the
///   parse keeps the default and adds one note. Serialized as `true` or `false`;
///   `configSchemaJson` gives it kind "bool" and a JSON boolean default.
/// \detail The bool keys are: vsync, third_1_enabled, third_2_enabled, third_3_enabled,
///   client_record_replays, replay_ring, spectator_rewind_buffer, kill_cam,
///   auto_close_spawn_screen, mouse_fov_scaling, trajectory_preview_toggle, marker_laser_toggle,
///   melee_deploy_toggle, jet_down_enabled, attach_with_ski, attach_with_direction,
///   dash_while_carrying, and body_motion, death_debris, tutorial_completed, upnp,
///   friendly_fire, record_replays.
struct BoolField {
    bool GameConfig::* member;
};
```

`src/unbound/serve/config_server.hpp`: in the `GET /` paragraph "are disabled until it reads 1" becomes "are disabled until it reads true"; at 349 "tutorial_completed = 1 written" becomes "tutorial_completed = true written".

### Blast radius

| Changed header | Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`, of 1324) |
|---|---|---|
| `config/game_config.hpp`, `game_config_fields.hpp` | `//src/unbound/config:config` | 89 |
| `serve/config_server.hpp`, `first_start.hpp` (comments) | `//src/unbound/serve:serve`, `:first_start` | 8 |
| `tutorial/*.hpp`, `session/host_port_mapping.hpp`, `app/tutorial_front.hpp` (one comment each) | their own targets | below 89 each |

`game_config.hpp` is the shared header. It changes once, in step 1, together with every reader, because the tree does not compile in between.
Size: 12 source files with code changes, 6 with comment-only changes, 5 config files, 4 existing test files; about 90 coder turns. Over the usual file count and not splittable (see Design).

### Derived data

- Tracked config files: in scope (design item 5).
- Personal, gitignored `configs/*.cfg` (today `tester*`, `le-testeur`, `mr_spec`): out of the coder's reach. The developer runs once, from the repo root, after the merge (idempotent; it only touches these six keys):

  ```sh
  sed -i -E \
    -e 's/^(upnp|friendly_fire|record_replays|tutorial_completed) *= *1 *$/\1 = true/' \
    -e 's/^(upnp|friendly_fire|record_replays|tutorial_completed) *= *0 *$/\1 = false/' \
    -e 's/^(body_motion|death_debris) *= *on *$/\1 = true/' \
    -e 's/^(body_motion|death_debris) *= *off *$/\1 = false/' \
    configs/*.cfg
  ```

  Without it a personal player set reads `tutorial_completed` as false (one warning) and the game starts the tutorial again.
- STATUS "Config, front end" (bool spelling of `tutorial_completed`), PLAYTEST steps that say `tutorial_completed = 1` or `friendly_fire = 1`: the orchestrator rewrites them when the plan lands.
- Snapshot version, kernel hash, replay format, maps, KEYS.md: none (no sim, wire or binding change; `ModeRules` and `SessionRules` already hold `bool friendly_fire`).

## Acceptance criteria

1. The six `GameConfig` members are `bool` with the defaults of design item 1, and their descriptors are `BoolField`; key, section, table position, `hidden` and `advanced` of each are unchanged.
2. `grep -rn -E '(upnp|record_replays|friendly_fire|tutorial_completed) *(!=|==) *0|(body_motion|death_debris) *(!=|==) *"' src tools tests` finds nothing.
3. `configs/default.server.cfg`, `default.graphics.cfg`, `default.player.cfg`, `rabbit.server.cfg` and `ftdm.server.cfg` spell the six keys `true`/`false` with their former meaning (`upnp = true`, `friendly_fire = false`, `record_replays = true`, `body_motion = true`, `death_debris = true`, `tutorial_completed = false`) and differ from before in those lines only.
4. No comment in `src/` says "no BoolField kind"; the comments listed in "Current state" use the new spelling.
5. The page script compares and writes `tutorial_completed` as `'true'` in `refreshFromDisk` and `refreshPlayButtons`; no `'1'` comparison of it remains.
6. `BoolField` carries the Doxygen of the API sketch.
7. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Parsing (`parseGameConfig`, `parseGameConfigDomain`), for each of the six keys:
- `true` and `false` set the member, with no warning.
- Each of `1`, `0`, `on`, `off`, `True`, an empty value: the member keeps its default and exactly one warning names the key.
- Absent key: the default of design item 1.

Serializing (`serializeGameConfigDomain`): each key appears once in its own domain as `<key> = true` or `<key> = false`; parse of the output gives the same config (both values of each key).

`configSchemaJson()`: each of the six entries has kind `bool` and a JSON boolean default equal to `GameConfig{}`'s member; no `min`, `max` or `choices`.

`modeRulesFromConfig`: `friendly_fire` true gives rules with friendly fire on in every mode; false gives the preset's value (`rulesFor(kind).friendly_fire`), whatever it is.

First start (`serve/first_start.hpp` detail presets): `death_debris` is false for the low preset and true for medium and high, as its Doxygen states.

Shipped files: every `default.<domain>.cfg` parses without a warning and round-trips (the existing parameterized suite); the `rabbit` and `ftdm` sets load without a warning.

Smoke: through the panel (`withPanel`), `POST /setup/finish` with `skip`, then `loadGameConfigNamedSet` of the active set has `tutorial_completed` true and its player file holds `tutorial_completed = true`.

Must not be tested: the wording of warnings beyond naming the key; comment text; the page script's behaviour (no script engine); that the old spellings were ever accepted.

## Playtest steps

- P-CFG-39 Boolean config keys (after running the `sed` of "Derived data" on personal files).
  - `./play` with a personal set that had finished the tutorial. Correct: the game starts normally, no tutorial, no config warning on the console. Wrong: the tutorial starts (the personal player file still says `tutorial_completed = 1`).
  - Esc > settings > graphics: `body_motion` and `death_debris` are checkboxes; untick `body_motion`: the own suit stops moving its body at once; save and restart: still off, and the graphics file holds `body_motion = false`.
  - `./play --configure`, play > host, advanced on: `upnp`, `friendly_fire`, `record_replays` read `true` or `false`. Set `friendly_fire` to `true`, Save, Play host in tdm with one bot on the own team: shooting it costs it health. Wrong: a value of `1` shown, or a warning line in the panel's status after Save.
  - First start on an empty config dir (`UNBOUND_CONFIG_DIR=$(mktemp -d) ./play --configure`), wizard with detail low, then "skip" the tutorial: the Play buttons unlock without a reload, and the new set's graphics file holds `death_debris = false`.

## Sequencing

1. One step, one commit, because the tree does not compile between its parts: `game_config.hpp` members and comments, `game_config_fields.hpp` Doxygen, `game_config_fields.cpp` descriptors, every reader and writer of design item 3, the page script of item 4, the five config files, the comments of item 6, and the existing tests named in "Current state" brought to the new contract. Build `//src/unbound/config/...` first, then `bazel build //...`, then `tools/run_tests.sh`.

Cannot run in parallel with any plan that edits `game_config.hpp`, `game_config_fields.*` or `config_page.html`; `PLAN-configure-page` starts after this one is merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has `\brief`; no real precondition exists.
- [x] Every number has a source (six keys: four int, two enum; defaults copied from `game_config.hpp`), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; no probe needed. Derived data is listed.
- [x] Playtest ID P-CFG-39 is free; no issue ID is named; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the shared-header edit is the single step. The file count is over the usual limit and the plan says why it cannot be split.
- [x] Simulation invariants in GUIDELINES.md hold (nothing in the sim is touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
