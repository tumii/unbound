# PLAN-flag-score-config: server keys for the flag score and the shipped rabbit and ftdm presets

Status: ready
Pair: low
Backlog source: docs/backlog/MINOR1-enable-rabbit.md (part 3 of 4)
Concept sources: guidance/unbound - gametypes.csv row "tdm / general": "each team as n lifes + every player has 2 spare ones (after team lifes are used up); there is a flag, who holds it scores double". No `guidance/deviation-*.md` or `under-playtest-*.md` touches modes or config.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Needs PLAN-flag-score-rules landed (it reads `ModeRules::flag_kill_holder`, `flag_kill_others`, `flag_hold_score`). The rabbit playtest also needs PLAN-merc-flag-grab.

## Goal

The draft: "add a server config settings: flag kill modifier, flag hold score ... add server configs that is shipped by default: rabbit (map rabbit_hole, mode ffa, flag kill modifier 10:0, flag hold modifier 1, score limit 300), ftdm (map rabbit_hole (for now), mode tdm, flag kill modifier 2:1, flag hold modifier 0, score limit 50)".
This plan adds the three server keys, carries them through `/force mode`, and ships the two presets as named server configs, so a host starts a rabbit or flag-tdm server by picking a config.

## Scope

- In: server keys `flag_kill_holder`, `flag_kill_others`, `flag_hold_score` (decided with the developer: two int keys for the tuple, whole points per second).
- In: `modeRulesFromConfig` and `rulesForCommandedMode` carry them into `ModeRules`.
- In: a load warning when `flag_hold_score` is set with `game_mode = tdm` (the rules ignore it there).
- In: `configs/rabbit.server.cfg` and `configs/ftdm.server.cfg`, tracked, in the `//configs:default_cfgs` filegroup and so in the portable zip.
- Out: any change to the rules (`rules/`), a tuple field type, a map vote or rotation, preset files for other domains, protecting the two names from being overwritten by a save (only "default" is protected; a save over `rabbit` shows up in `git status`).
- Out: a browser or menu page for presets beyond what the descriptor table gives (the keys appear in both editors by themselves).

## Current state

- `src/unbound/config/game_config.hpp`: `GameConfig` server fields (`game_mode`, `team_count`, `score_limit`, ..., `flag_return_s = 60`, `ctf_overtime_min = 5`); `modeRulesFromConfig` (0 keeps the preset for most keys; `ctf_overtime_min` is always applied because 0 is meaningful).
- `src/unbound/config/game_config_fields.cpp`: the server rows of `fieldDescriptors()`, `{"flag_return_s", ...}`, `{"ctf_overtime_min", ...}`, then `bots`. `FieldSpec` has `IntField{member, min, max}`; one descriptor row drives parse, serialize, `GET /schema` and both editors (STATUS.md "Config").
- `loadGameConfigFromDomains(dir, warnings)` and `loadGameConfigNamedSet(dir, name, warnings)` (`game_config.cpp`) collect warnings that `app/main.cpp` and `app/server_main.cpp` print.
- `src/unbound/session/command_rules.cpp` `rulesForCommandedMode`: `rulesFor(kind)` with the configured `friendly_fire` and `flag_return_s` kept.
- `configs/default.server.cfg` lists every server key (`config/default_config_files_test` pins that); it has `team_count = 2`, `score_limit = 5`, `warmup_s = 5`, `intermission_s = 2` for the default duel.
- `.gitignore`: `configs/*.cfg` ignored, `!configs/default.*.cfg` kept. `configs/BUILD.bazel`: `default_cfgs = glob(["default.*.cfg"])`. `dist/BUILD.bazel` `data_configs` packs that filegroup; `dist/layout_test.py` expects exactly the `default.*.cfg` files of `configs/` in the zip.
- A named config is selected per domain in `configs/active.cfg` (`server = <name>`); `--config <name>` selects one name for all nine domains (`writeActiveSelectionForName`), and a domain file that is missing falls back to `default.<domain>.cfg`.
- `maps/rabbit_hole.fpsmap` is a build product of `//maps`; it has one team 0 flag stand.
- `docs/KEYS.md` lists no server config key, so it is not touched.

## Design

- Modules: `//src/unbound/config` (fields, descriptors, two functions), `//src/unbound/session` (one function body), `configs/` and `dist/` (data). No new dependency edge.
- Keys, all in the server domain, placed after `ctf_overtime_min` in `GameConfig`, the descriptor table and the files:

| key | type and range | default | meaning |
|---|---|---|---|
| `flag_kill_holder` | int 0..1000 | 1 | `ModeRules::flag_kill_holder` |
| `flag_kill_others` | int 0..1000 | 1 | `ModeRules::flag_kill_others` |
| `flag_hold_score` | int 0..1000 | 0 | `ModeRules::flag_hold_score` |

- The three are always copied into the rules, for every `game_mode`, because 0 is a real value for each (no "0 keeps the preset"). The rules decide where they act: kill scoring and lives scoring read the kill pair, teamless kill scoring reads the hold score. So ffa and tdm are covered as the draft asks, and ctf, duel and the other modes ignore them.
- Range 0..1000 is an engineering bound: far above the draft's largest value (10) and far below any overflow of the 64-bit scores.
- `/force mode <kind>` keeps the configured three, like `friendly_fire`.
- The warning is one pure function called by both loaders after the server domain is parsed, so it reaches the user through the existing warning printing with no app change.
- Preset files: each lists every server key (the same contract as `default.server.cfg`) and differs from `default.server.cfg` only in the lines below. `team_count`, `warmup_s`, `intermission_s` are set to 0 so the mode's own preset applies (ffa must have 0 teams; the default file's `team_count = 2` would turn it into a team mode).

| key | `rabbit.server.cfg` | `ftdm.server.cfg` |
|---|---|---|
| `map_path` | `maps/rabbit_hole.fpsmap` | `maps/rabbit_hole.fpsmap` |
| `game_mode` | `ffa` | `tdm` |
| `team_count` | 0 | 0 |
| `score_limit` | 300 | 50 |
| `warmup_s` | 0 | 0 |
| `intermission_s` | 0 | 0 |
| `flag_kill_holder` | 10 | 2 |
| `flag_kill_others` | 0 | 1 |
| `flag_hold_score` | 1 | 0 |

- Resulting rules: rabbit is `rulesFor(k_ffa)` with limit 300 and 10 : 0 : 1; ftdm is `rulesFor(k_tdm)` (2 teams, 50 lives) with 2 : 1 : 0.
- `default.server.cfg` gets the three keys at their defaults.

### Public API sketch

`src/unbound/config/game_config.hpp`, `GameConfig` (server domain, after `ctf_overtime_min`):

```cpp
    // ModeRules::flag_kill_holder: what a kill by a flag carrier is worth (points in ffa, lives
    // taken in tdm). Always applied; 0 is meaningful. Range 0..1000.
    int flag_kill_holder = 1;
    // ModeRules::flag_kill_others: what a kill by anyone else is worth; 0 means only the flag
    // carrier scores. Always applied. Range 0..1000.
    int flag_kill_others = 1;
    // ModeRules::flag_hold_score: points per second for carrying a flag, ffa only; 0 = none.
    // Always applied. Range 0..1000.
    int flag_hold_score = 0;
```

```cpp
/// \brief The match rules a server starts with: the named preset for `config.game_mode`, with
///   every explicitly-set option applied on top.
/// \detail (existing text kept) ... flag_kill_holder, flag_kill_others and flag_hold_score are
///   copied into the rules of the same name for every game_mode, whatever their value (0 is
///   meaningful and never "keep the preset").
[[nodiscard]] ModeRules modeRulesFromConfig(GameConfig const& config);

/// \brief The warning a server config earns for a flag hold score that does nothing: when
///   `config.game_mode` is "tdm" and `config.flag_hold_score > 0`, the one line
///   "flag_hold_score is ignored in tdm (it scores in ffa only)"; nullopt in every other case.
/// \detail Pure. loadGameConfigFromDomains and loadGameConfigNamedSet append it to `warnings`
///   (when non-null) after the server domain is parsed; the loaded config is not changed.
[[nodiscard]] std::optional<std::string> flagHoldScoreWarning(GameConfig const& config);
```

`src/unbound/session/command_rules.hpp`:

```cpp
/// \brief The rules `/mode` applies: rulesFor(kind) with the configured friendly_fire,
///   flag_return_s, flag_kill_holder, flag_kill_others and flag_hold_score kept, and
///   overtime_min = ctf_overtime_min (GameConfig) when kind is k_ctf.
[[nodiscard]] ModeRules rulesForCommandedMode(ModeKind kind, ModeRules const& configured,
                                              std::int32_t ctf_overtime_min);
```

Shipped files (the shape a test may pin): `configs/rabbit.server.cfg` and `configs/ftdm.server.cfg` each contain every server descriptor key exactly once, parse with no warning, and `modeRulesFromConfig` of the parsed config equals the "Resulting rules" above.

### Blast radius

- `src/unbound/config/game_config.hpp`, `//src/unbound/config:config`: 88 dependents of 1275 targets; step 1 holds every edit to it.
- `src/unbound/session/command_rules.hpp`: comment-only.
- Size: 12 files (`game_config.hpp`, `game_config.cpp`, `game_config_fields.cpp`, `command_rules.hpp`, `command_rules.cpp`, `default.server.cfg`, `rabbit.server.cfg`, `ftdm.server.cfg`, `configs/BUILD.bazel`, `.gitignore`, `dist/BUILD.bazel`, `dist/layout_test.py`), 2 code modules plus data, about 40 coder turns.

### Derived data

- `configs/default.server.cfg` must list the new keys or `default_config_files_test` fails: in step 1.
- Personal `*.server.cfg` files lack the keys; a missing key reads as its default, so nothing breaks.
- The portable zip gains two files; `dist/layout_test.py`'s expected set changes in the same step as the filegroup.
- Kernel hash, snapshot version, wire, replays, baked maps: untouched.

## Acceptance criteria

- `fieldDescriptors()` has the three keys in the server section with range 0..1000, not hidden, not advanced, after `ctf_overtime_min`; `GET /schema` and both editors show them through the table with no editor code change.
- `modeRulesFromConfig` copies the three keys for every `ModeKind` in `k_all_mode_kinds`; a default `GameConfig` yields `rulesFor(kind)`'s 1, 1, 0.
- `rulesForCommandedMode(kind, configured, x)` returns the configured three for every `kind`.
- `flagHoldScoreWarning` returns its line exactly for tdm with a positive hold score, and both loaders pass it on.
- `configs/default.server.cfg`, `configs/rabbit.server.cfg` and `configs/ftdm.server.cfg` each list every server key once; the two presets differ from the default file in exactly the nine lines of the table; both are tracked (`git ls-files configs`) and in `//configs:default_cfgs`.
- `modeRulesFromConfig` on the parsed rabbit file gives ffa with `team_count 0`, `score_limit 300`, 10 : 0 : 1; on the ftdm file tdm with `team_count 2`, `score_limit 50`, 2 : 1 : 0; neither file earns a warning.
- `//dist:layout_test` passes with the two files in the zip, and `dist/BUILD.bazel`'s comment on `data_configs` names the shipped presets.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

Config fields (`parseGameConfigDomain`, `serializeGameConfigDomain`):
- Each key: default when absent, a value inside the range, the bounds 0 and 1000 accepted, -1 and 1001 warned and defaulted, a non-number warned; serialize then parse is a fixed point.

`modeRulesFromConfig`:
- The three copied for each `ModeKind`; 0 copied as 0 (not "keep"); the other fields of the result unchanged by them.

`flagHoldScoreWarning`:
- tdm with hold 0 (none), tdm with hold 1 (the line), ffa with hold 1 (none), another mode with hold 1 (none), an unknown `game_mode` string (none).
- Through `loadGameConfigNamedSet` on a temp dir: the warning appears once and the loaded `flag_hold_score` keeps its value.

`rulesForCommandedMode`:
- Configured non-default three kept for ffa, tdm and ctf; `friendly_fire`, `flag_return_s` and the ctf overtime as before.

Shipped files:
- Each of the three server files lists exactly the server descriptor keys and parses clean; the rabbit and ftdm rules equal the table (the numbers here are the documented contract of the presets).
- Smoke: load `rabbit` with `loadGameConfigNamedSet("configs", "rabbit")`, build the rules with `modeRulesFromConfig`, hand them to a `GameServer` on `maps/rabbit_hole.fpsmap` and tick into live: the match is teamless kill scoring with the preset's limit and multipliers.

Do not test: the order of keys in a file, comment lines, the wording of other warnings, the 0..1000 bound beyond the boundary cases above.

## Playtest steps

Both need PLAN-merc-flag-grab and PLAN-flag-score-rules landed. Set the server line in `configs/active.cfg` by hand, then start; the SCORE column only shows rabbit points once PLAN-ffa-score-column landed.

- P-MOD-67 Rabbit: `server = rabbit` in `configs/active.cfg`, `./play --host`, `/force bot spawn 0 3`, ready up.
  - Correct: free-for-all on Rabbit Hole; killing a bot without the flag never ends the match however often; with the flag the match ends after 30 kills, or after 5 minutes of carrying, or sooner with both; the end banner names the carrier who reached the limit.
  - Wrong: two teams appear, the match ends at 30 kills without the flag, or holding the flag alone never ends it.
  - Over-corrected: points keep a dead carrier ahead (a carrier that dies must stop earning until it holds the flag again).
- P-MOD-68 Flag tdm: `server = ftdm` in `configs/active.cfg`, `./play --host`, `/force bot spawn 2 3`, ready up.
  - Correct: two teams with 50 lives each; an enemy killed by the flag carrier costs its team 2 lives, by anyone else 1; your own suicide costs your team 1.
  - Wrong: every kill costs 1, or carrying the flag changes the lives by itself.
  - Over-corrected: a team kill or suicide by the carrier costs 2.

## Sequencing

1. `src/unbound/config/game_config.hpp`: the three fields, `flagHoldScoreWarning`, the `modeRulesFromConfig` Doxygen. `game_config_fields.cpp`: three `IntField` rows after `ctf_overtime_min`. `game_config.cpp`: the copies in `modeRulesFromConfig`, `flagHoldScoreWarning`, its call in both loaders. `configs/default.server.cfg`: the three keys at 1, 1, 0 after `ctf_overtime_min`. One commit; the tree is green.
2. `src/unbound/session/command_rules.cpp` and `.hpp`: keep the three in `rulesForCommandedMode`.
3. `configs/rabbit.server.cfg`, `configs/ftdm.server.cfg` (copies of `default.server.cfg` with the nine lines of the table); `.gitignore`: `!configs/rabbit.server.cfg` and `!configs/ftdm.server.cfg` after the `default` exception; `configs/BUILD.bazel`: `default_cfgs` = the `default.*.cfg` glob plus the two files; `dist/layout_test.py`: the expected config set includes them; `dist/BUILD.bazel`: the `data_configs` comment. One commit.

Step 2 and step 3 are independent of each other. This plan and PLAN-ffa-score-column touch disjoint files and can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data listed.
- [x] P-MOD-67 and P-MOD-68 are free once P-MOD-66 is taken by PLAN-merc-flag-grab; no issue IDs named; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the `game_config.hpp` edit is in step 1; the plan is at the size limit (12 files, most of them one-line data edits).
- [x] Simulation invariants hold (sim untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
