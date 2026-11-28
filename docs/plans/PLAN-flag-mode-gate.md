# PLAN-flag-mode-gate: a mode spawns the flags it plays with and is refused on a map without them

Status: ready
Pair: normal
Backlog source: developer request in the planning session (no backlog file), part c: "changing mode only works if the number of flags is right (no ctf on drop, no rabbit on arx_novena atm); maps should be able to support both and dependent on the mode spawn 1 or 2 flags => ftdm and rabbit spawn team 0 flags, ctf spawns team 1 and 2 flags". Developer decision in the session: roam keeps the team flags (the tutorial and free practice need them), and duel, shootout, ffa and plain tdm spawn no flag.
Concept sources: none.
Owner of the plan: planner + developer.

## Goal

Today every team flag spawns in every mode and team-0 flags only under flag scoring, so ctf can be started on drop (no team flags) and rabbit on a ctf map (no team-0 flag).
After this plan:
- a mode spawns exactly the flags it plays with;
- a mode change or map change that would leave a flag mode without its flags is refused with a reason;
- a map that authors both a team-0 stand and team-1/2 stands can host both rabbit/ftdm and ctf.

## Scope

- In:
  - `flagModeNeed` and `flagSeedFor` (server/flag_presence), and the new `seededFlags` rule.
  - `GameServer::setModeRules` re-seeds when the seed kind changes.
  - The shared refusal predicate `flagModeRefusal` (session/command_rules).
  - Both command executors refuse `/map` and `/mode` changes (bare, `/force`, a passed vote) whose resulting rules need a flag mode the target map does not offer.
  - `--host`/`--serve` (`app/main.cpp`) and `server_main` refuse to start such a config.
- Out:
  - The chat-command parser (`server/chat_commands`) still answers "changing map to …" or "changing mode to …". The refusal comes from the executor as a private line right after it, because only the executor knows the exact resulting rules (`rulesForModeChange` keeps the configured flag values; `session/command_rules.hpp`).
  - Plain local play (no host) starts with any config and seeds whatever stands match, like the slice_wars precedent in `main.cpp`.
  - Authoring both stand sets on a map (a later map plan).
  - `/list maps` showing modes; the host-tab dropdown filtering.

## Current state

- `seededFlags(map, rules)` (`src/unbound/server/flag_presence.hpp`) is `initialFlags(map)` without team-0 flags when `!flagScoringOn(rules)`. Numbered-team flags are always kept. `flagScoringOn`: (k_kills or k_lives, with flag_kill_holder != flag_kill_others) or (k_kills, team_count 0, flag_hold_score > 0).
- `initialFlags` (`src/unbound/physics/flag.hpp:30`) gives one flag at home per `k_flag_stand` objective, in objective order.
- `GameServer` seeds at construction, at `resetWorld` (`game_server.cpp:55,73,81,119`) and in `resetFlags`. `setModeRules` (`game_server.cpp:1152-1154`, contract at `game_server.hpp:404`) re-seeds only when `flagScoringOn` flips.
- Presets (`unbound/game/rule_settings.hpp` `k_mode_presets`): `rabbit` = ffa + flag_kill_holder 10, flag_kill_others 0, flag_hold_score 1; `ftdm` = tdm + 2/1/0. Both are `flagScoringOn`. ctf scores `k_captures`, so `flagScoringOn` is false.
- The tutorial runs `rulesFor(k_roam)` with team_count 2 (`src/unbound/tutorial/course.hpp:52`) and needs the CORE (team 1) and DEEP (team 2) flags.
- Executors:
  - `executeHostCommand` (`src/unbound/session/host_commands.cpp:55`): ChangeMap loads the map, then sets `owned_map`/`active_map`/`map_stem` before computing rules; SetMode sets rules, rebuilds, resets teams, restarts the replay map.
  - `executeLocalCommand` (`src/unbound/session/local_commands.cpp`): same structure, with `changeLocalMode`; its lines go to `outcome.lines`. Local play knows the map by `target.loaded_map_name` (a path); `stemOfMapPath` (`session/session_world.hpp`) gives the stem.
  - `rulesForModeChange` (`session/command_rules.hpp`) computes a mode change's rules.
- Start checks: `app/main.cpp:699-705` (host/serve only, slice_wars) and `app/server_main.cpp:76-82` both print a line and `return 1`.
- `GameMap::flag_modes` (`MapFlagModes{one_flag, two_flag}`, `world/map_flag_modes.hpp`) exists after `PLAN-map-flag-modes`.

## Design

Rules (server/flag_presence, pure):
- `flagModeNeed(rules)`:
  - `kind` is k_ctf or k_slice_wars → `k_two_flag`;
  - else `flagScoringOn(rules)` → `k_one_flag`;
  - else `k_none`.
- `flagSeedFor(rules)`:
  - need two → `k_numbered`;
  - need one → `k_merc`;
  - need none and `kind == k_roam` → `k_numbered`;
  - else `k_none`.
- `seededFlags(map, rules)`: `initialFlags(map)` filtered by the seed:
  - `k_numbered` keeps the flags with team_id != 0;
  - `k_merc` keeps the team-0 flags;
  - `k_none` keeps nothing.
  - Order is kept.
- So per mode: ctf, slice_wars and roam (including the tutorial) seed the team flags; rabbit and ftdm (and any rules that turn flag scoring on) seed the team-0 flag; duel, shootout, plain ffa, plain tdm, control and roughball seed none.

`GameServer::setModeRules`: re-seed (`resetFlags()`) when `flagSeedFor` differs before and after, instead of `flagScoringOn`.

Refusal (session/command_rules, pure, one shared predicate for every caller):
- `flagModeRefusal(rules, mode_name, offered, map_stem)`:
  - need two and `!offered.two_flag` → `"<mode_name> needs a two-flag map; <map_stem> is not one"`;
  - need one and `!offered.one_flag` → `"<mode_name> needs a one-flag map; <map_stem> is not one"`;
  - else nullopt.

The mode name is the preset's name when one is running or chosen, else `modeName(rules.kind)`.

Executors (both):
- ChangeMap:
  1. Load into a local `GameMap candidate` (a load failure stays as today).
  2. Compute the candidate rules and preset exactly as today: with a mode, `rulesForModeChange(...)` and `preset.value_or("")`; without, `withRuleOverlay(mode_rules, rule_overlay)`, with the running preset kept.
  3. If `flagModeRefusal(candidate_rules, name, candidate.flag_modes, cmd.stem)` has a value, nothing changes: no map, rules, preset, rebuild, team reset or replay restart. Host prints `[<log_tag>] map '<stem>' refused: <line>` and delivers `{line}` privately to the sender. Local appends `line` to `outcome.lines`.
  4. Otherwise commit as today.
- SetMode:
  1. Compute the candidate rules and preset.
  2. Check them against `active_map->flag_modes` and the active stem (host: `map_stem`; local: `stemOfMapPath(loaded_map_name)`).
  3. On refusal, the same outputs as above with `[<log_tag>] mode '<name>' refused: <line>` on the host; nothing changes, and local play does not call `changeLocalMode`.

Start checks (`--host`/`--serve` in `main.cpp`, `server_main.cpp`): after the slice_wars check, if `flagModeRefusal(mode_rules, config.game_mode, map.flag_modes, stemOfMapPath(config.map_path))` has a value, print it and `return 1`. The tutorial runs roam, which needs nothing.

Dependencies: `session:command_rules` gains `//src/unbound/world:map_flag_modes` and `//src/unbound/server:flag_presence`; session → server and session → world are allowed (MAP.md). `app` already reaches session.

### Public API sketch

```cpp
// src/unbound/server/flag_presence.hpp

/// \brief Which flag layout a mode needs from its map.
enum class FlagModeNeed : std::uint8_t { k_none, k_one_flag, k_two_flag };

/// \brief Which of a map's flags a match seeds.
enum class FlagSeed : std::uint8_t { k_none, k_merc, k_numbered };

/// \brief The flag layout `rules` plays with: k_two_flag when `rules.kind` is ModeKind::k_ctf or
///   k_slice_wars; else k_one_flag when flagScoringOn(rules) (the rabbit and ftdm presets, or
///   any rules a setting turned that way); else k_none. Pure; total.
[[nodiscard]] FlagModeNeed flagModeNeed(ModeRules const& rules);

/// \brief Which flags a match under `rules` seeds: k_numbered for k_two_flag, k_merc for
///   k_one_flag; for k_none, k_numbered when `rules.kind` is ModeKind::k_roam (free play and the
///   tutorial keep the team flags), else k_none. Pure; total.
[[nodiscard]] FlagSeed flagSeedFor(ModeRules const& rules);

/// \brief The flags a match on `map` under `rules` starts with: initialFlags(map) filtered by
///   flagSeedFor(rules) -- k_numbered keeps flags whose team_id is not k_merc_team, k_merc keeps
///   only team-0 flags, k_none keeps none.
/// \detail Kept flags are at home, in initialFlags(map)'s order. A map with no stands gives an
///   empty vector. `map.flag_modes` is not consulted (a map without the mode's stands simply
///   seeds nothing of that kind). Pure.
[[nodiscard]] std::vector<FlagState> seededFlags(GameMap const& map, ModeRules const& rules);
```

```cpp
// src/unbound/session/command_rules.hpp

/// \brief Why a match under `rules` cannot run on a map offering `offered`, as the line the
///   sender (or the start-up console) reads; nullopt when it can.
/// \detail flagModeNeed(rules) == k_two_flag and !offered.two_flag: "<mode_name> needs a
///   two-flag map; <map_stem> is not one". k_one_flag and !offered.one_flag: "<mode_name> needs
///   a one-flag map; <map_stem> is not one". k_none, or the needed flag set offered: nullopt.
///   The other flag set being offered or not never matters. `mode_name` and `map_stem` are
///   copied unchanged. THE predicate both command executors and both start paths use. Pure.
[[nodiscard]] std::optional<std::string> flagModeRefusal(ModeRules const& rules,
                                                         std::string_view mode_name,
                                                         MapFlagModes offered,
                                                         std::string_view map_stem);
```

Doxygen changes on existing declarations (verbatim behaviour for the tester):
- `GameServer::setModeRules` (`game_server.hpp:404`): replace the flagScoringOn sentence with "When `flagSeedFor(rules)` differs from `flagSeedFor` of the rules before the call, the world's flags are replaced by `seededFlags(map(), rules)` and every agent whose arm item is `k_flag` gets its weapon's arm item back, as at a ResetFlags. When it is the same, the flags are untouched."
- `executeHostCommand` (`host_commands.hpp`), ChangeMapCommand and SetModeCommand bullets: add the refusal step as written in Design, including "nothing changes" and the console line formats.
- `executeLocalCommand` (`local_commands.hpp`): the same; the refusal line is the only entry `outcome.lines` gains, and no outcome flag is set.

### Blast radius

- `//src/unbound/server:flag_presence`: 97 rdeps.
- `//src/unbound/server:game_server`: 95 (Doxygen-only header edit).
- `//src/unbound/session:command_rules`: 25.
- `host_commands`: 19.
- `local_commands`: 10.
- No header the whole tree includes.
- Files: `flag_presence.hpp/.cpp`, `game_server.hpp/.cpp`, `command_rules.hpp/.cpp`, `host_commands.hpp/.cpp`, `local_commands.hpp/.cpp`, `app/main.cpp`, `app/server_main.cpp`, `session/BUILD.bazel`. That is 13 files in the modules server, session and app; just over the guideline in files, all small edits, about 60 coder turns. It is not split: the predicate without its callers would be dead code.

### Derived data

- No map, snapshot, wire or kernel change. `WorldState.flags` content changes for duel, shootout, ffa and tdm on maps with team stands (now empty).
- Existing tests that start duel or tdm on a map with team stands and expect flags: the coder retargets each to roam or ctf (keeping its intent) and lists them under "Tests I rewrote". `game_server_flag_presence_test.cc` pins the old team-0 filter; its cases follow the new rule.

## Acceptance criteria

- `flagModeNeed`, `flagSeedFor`, `seededFlags` and `flagModeRefusal` carry the Doxygen of the sketch.
- Under the shipped presets, the seeded flags have these team ids:
  - `ubd_rabbit_hole` with `rabbit` (and with `ftdm`): exactly one flag, team 0;
  - `raindance_ta` with `ctf`: two flags, teams 1 and 2;
  - `raindance_ta` with `tdm`, `duel` or `ffa`: none;
  - `ubd_tutorial` with `tutorialModeRules()`: two flags, teams 1 and 2.
- `/mode ctf` on `ubd_drop` (bare, as host) gives the sender exactly the refusal line `ctf needs a two-flag map; ubd_drop is not one`, and mode, map and world stay unchanged. `/mode rabbit` on `arx_novena_ta` gives `rabbit needs a one-flag map; arx_novena_ta is not one`.
- `/map ubd_drop ctf` and `/map arx_novena_ta rabbit` are refused the same way. `/map raindance_ta ctf` from `ubd_drop` under ffa is accepted.
- `server_main` with `game_mode = ctf` and `map_path = maps/ubd_drop.ubdmap` prints `ctf needs a two-flag map; ubd_drop is not one` and exits 1. The shipped `configs/*.server.cfg` all start.
- `tools/run_tests.sh` and the merge gate scripts are green.

## Test contract

- `flagModeNeed`:
  - `rulesFor(k)` for every ModeKind gives two for ctf and slice_wars and none for the rest;
  - the rabbit and ftdm presets (`withModePreset`) give one;
  - ctf with flag_kill_holder != flag_kill_others still gives two (kind first);
  - tdm with holder == others gives none.
- `flagSeedFor`: roam with team_count 0 and with 2 gives numbered; duel, shootout, plain ffa and plain tdm give none; ctf numbered; rabbit merc.
- `seededFlags`, on a hand-built map with stands for teams 0, 1 and 2 (in an order that is not sorted by team):
  - ctf → teams 1 and 2 in objective order;
  - rabbit → team 0;
  - roam → 1 and 2;
  - duel → empty;
  - a map without stands → empty for every mode.
- `flagModeRefusal`:
  - none-need with offered {false, false} → nullopt;
  - two-need with {true, false} → the two-flag line;
  - two-need with {false, true} → nullopt;
  - one-need with {false, true} → the one-flag line;
  - one-need with {true, true} → nullopt;
  - the name and stem copied byte for byte.
- `GameServer::setModeRules`:
  - roam → ctf on a map with team stands leaves the flags untouched (same seed), and a carried flag stays carried;
  - ctf → rabbit on a both-stand map re-seeds to the team-0 flag and frees a carrier's arm;
  - tdm → duel (none → none) touches nothing.
- Executors, `executeLocalCommand` (in-process, no network):
  - a SetModeCommand ctf on a one_flag map: outcome.lines == {refusal}, mode_rules, running_preset and the world's flags unchanged, mode_changed and world_rebuilt false;
  - a ChangeMapCommand to a one_flag map with mode ctf: the active map is unchanged;
  - an accepted change behaves as before.
  - `executeHostCommand`: the same refusal, delivered privately to the sender.
- Smoke: local play on `ubd_rabbit_hole` under the `rabbit` config, through the entry points the session uses.
  1. `/mode ctf` → refusal line, world still holds one team-0 flag.
  2. `/map raindance_ta ctf` → accepted, the world holds two flags, teams 1 and 2.
  3. `/mode duel` → accepted, no flags.
- Do not test: console `printf` text, preset tuning values, flag positions.

## Playtest steps

`P-MOD-85` Flag modes follow the map (`./play --host`, 1280x720, bots 0):
1. On `ubd_drop`: `/mode ctf` → a private line `ctf needs a two-flag map; ubd_drop is not one`, nothing changes.
2. `/mode rabbit` → the MERC flag stands on its tower.
3. `/map raindance_ta ctf` → two team flags at the bases, no MERC flag.
4. `/mode rabbit` → refused.
5. `/mode tdm` → no flags.
6. `/mode roam` → the two team flags are back.
7. Start the tutorial: the CORE and DEEP flags are where the course needs them.

- Wrong: a flag of the wrong kind, a refused change that still switched the map, or no line at all.

## Sequencing

1. `flag_presence`: enums, `flagModeNeed`, `flagSeedFor`, new `seededFlags`; `GameServer::setModeRules` switch to `flagSeedFor` (+ Doxygen); retarget the tests that break. Build + `bazel test //src/unbound/server/... //src/unbound/app/...`.
2. `command_rules`: `flagModeRefusal` + BUILD deps. Build.
3. `host_commands` and `local_commands`: refusal steps + Doxygen. Build + `bazel test //src/unbound/session/...`.
4. `main.cpp` and `server_main.cpp` start checks. `tools/run_tests.sh`.

Runs after `PLAN-map-flag-modes` (needs `GameMap::flag_modes` and the authored data).

## Out of scope / follow-ups

- Have `/map` and `/mode` refuse at parse time, before a vote is called. That needs the configured flag values in `CommandContext` and per-map modes in `MapCatalog`.
- Author a team-0 stand on a ctf map (or team stands on drop) so one map hosts both flag modes.
- Filter the host tab's map and mode pair by `flag_modes`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new function has `\brief`/`\detail`; changed contracts are given verbatim.
- [x] Every rule has a source (developer decisions, `rulesFor`, `k_mode_presets`, `flagScoringOn`); the criteria were recomputed per preset (ctf: captures → not flag scoring → kind rule; rabbit/ftdm: flag scoring → one).
- [x] Current-state claims cited from `flag_presence`, `flag.hpp`, `game_server.hpp/.cpp`, `host_commands.cpp`, `local_commands.cpp`, `command_rules.hpp`, `main.cpp`, `server_main.cpp`, `course.hpp`.
- [x] No geometry premise.
- [x] P-MOD-85 is free; no scene shots.
- [x] Edges session → server and session → world exist in MAP.md's direction.
- [x] Blast radius filled; 13 small edits, justified.
- [x] Simulation invariants: `stepWorld` untouched; seeding is server-side setup.
- [x] Criteria and test contract cover every "In" line; the client mirrors no server rule here (flags arrive in snapshots).
- [x] Open questions empty.
