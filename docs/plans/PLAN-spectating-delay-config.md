# PLAN-spectating-delay-config: the `spectator_delay_s` server key, the competitive preset and ctf as the default match

Status: ready
Branch: feature/spectating
Pair: low
Backlog source: docs/backlog/improve-spectating.md ("spectator: ... delay (configurable via server config)")
Concept sources: guidance/unbound - spectating.csv row "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters". Runway `docs/plans/PLAN-RUNWAY-spectating.md` decisions D3 and D8 (D8 as amended here, see "Decisions"). No `guidance/deviation-*.md` or `under-playtest-*.md` touches the row.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A server operator sets how late non-admin spectators watch the match with one server key, `spectator_delay_s`. Both hosting paths (the listen host and the dedicated server) hand that value to `GameHost::setSpectatorDelay`, which already exists. Until now nothing called it, so every server ran with a delay of 0.
The shipped presets change:
- a new `competitive.server.cfg` runs ctf on `katabatic_ta` with a 60 s delay;
- the default match (the compiled-in defaults and `default.server.cfg`) becomes ctf on `dangerous_crossing_ta`.
The old default, duel, never delays anyone (D3: every duel joiner is a queue entrant), so a preset built on it would delay no one.

## Decisions (developer, 2026-12-21)

- `competitive.server.cfg`: `game_mode = ctf`, `map_path = katabatic_ta`, `spectator_delay_s = 60`. Every other key is as in the new `default.server.cfg`.
- The default match becomes ctf on `dangerous_crossing_ta`, both compiled in (`GameConfig::game_mode`, `GameConfig::map_path`) and in `default.server.cfg`. Local play, `--host` and `--serve` all start it when no config says otherwise. This lands on the branch and reaches `main` with the merge.
- Planner's choices, both engineering choices:
  - In both files, `team_count`, `score_limit`, `warmup_s` and `intermission_s` are `0`, which keeps the ctf preset (`unbound/game/game_mode.hpp` `rulesFor(ModeKind::k_ctf)`: 2 teams, 5 captures, warmup 15 s). Today's duel values (2, 5, 5, 2) were tuned for duel.
  - `spectator_delay_s` is an advanced key. The config tests require every server row after the twelfth to be advanced (`GameConfigTest.ServerRowsAfterTheTwelfthAreAdvancedAndEndWithServerClamp`).

## Scope

- In:
  - The server key `spectator_delay_s` (integer seconds, 0..300, default 0). It is advanced, has a help text, and sits directly after `respawn_delay_s` in descriptor order.
  - `ServeSettings::spectator_delay_s`, filled at its three construction sites. Both hosting sessions call `host.setSpectatorDelay`.
  - `configs/competitive.server.cfg` is new; `default.server.cfg` is changed; `rabbit.server.cfg` and `ftdm.server.cfg` gain the new key line.
  - The compiled-in default match becomes ctf on `dangerous_crossing_ta`.
  - Existing tests and two-process scripts that relied on the old default match name it explicitly.
- Out:
  - What a delayed spectator sees: L2 and L3 deliver the delayed stream. Until then a delayed spectator still watches live, but cannot command or vote (L1, already merged).
  - Announcing the delay to clients (`SessionInfoData`): L2 or L3.
  - A live edit or chat command for the delay; it is captured once at host start, like `respawn_delay_s`.
  - A `[serve]` banner line for the delay.
  - The advent capture scripts (`tools/capture/advent/**`): they are finished capture tooling, and the branch end re-checks them (runway, "Branch end").
  - The docs (STATUS line 53 and `docs/status/modes.md` line 6 name "duel on drop" as the default; the orchestrator updates them at the merge).

## Current state (read at a74a940bb on `feature/spectating`)

- **`GameHost` (`src/unbound/server/game_host.hpp:686-700`):**
  - `setSpectatorDelay(int seconds)` takes `\pre seconds >= 0`. `spectatorDelay()` returns the stored value, 0 before any call.
  - `spectatorDelayed(agent_id)` is the D3 predicate. `routeChatOrCommand` refuses a delayed spectator's commands with `k_delayed_spectator_command_line` (`game_host.hpp:110`).
  - Nothing outside tests calls `setSpectatorDelay`.
- **`ServeSettings` (`src/unbound/session/hosting.hpp:19-32`):**
  - Fields in order: `server_name`, `map_name`, `max_players`, `slice_view_allowed`, `replay`, `admin_password`.
  - Built positionally at `src/unbound/app/main.cpp:945` (`--serve` in the client binary), `main.cpp:1318` (`--host`) and `src/unbound/app/server_main.cpp:109` (the dedicated binary).
  - Tests build it as `ServeSettings{"test", "test", 8}`: `session/host_session_test.cc`, `death_respawn_smoke_test.cc` and `poll_session_smoke_test.cc`.
- **The hosting sessions apply `ServeSettings` right after the `GameHost` is built:**
  - `src/unbound/session/host_session.cpp:149-153`: `setModeRules`, `setRespawnDelay`, `setSpawnReservationDistance`, `setSliceViewAllowed(serve_settings.slice_view_allowed)`, `setAdminPassword`;
  - `src/unbound/session/dedicated_server.cpp:101-105`: the same sequence.
- **Config (`src/unbound/config/`):**
  - `game_config.hpp:344-347`: `std::string game_mode = "duel";` with the comment "The default is the 1v1 duel on drop".
  - `game_config.hpp:301`: `std::string map_path = "ubd_drop";`.
  - Server descriptors are in `game_config_fields.cpp:604-647`, including `{"respawn_delay_s", ConfigSection::k_server, DoubleField{&GameConfig::respawn_delay_s, 0.0, 10.0}}`.
  - `k_advanced_keys` (`game_config_fields.cpp:277`) is `std::array<std::string_view, 56>`. It must stay in step with the list in the `FieldDescriptor::advanced` comment (`game_config_fields.hpp:93-107`, "Exactly these 56 keys") and with the test `ExactlyTheListedKeysAreAdvanced` (ISSUE 26-09-07-15 names these three places; this plan does not close it).
  - `k_field_help` (`game_config_fields.cpp:346`) is `std::array<..., 36>`, and every server row must have a one-line help (`GameConfigTest.EveryServerRowHasAOneLineHelpText`).
  - `IntField` handles an out-of-range or non-integer value as a bad value: the parse keeps the default and adds one note, `allowed [<min>, <max>]` (`game_config_fields.hpp:21-24`).
- **Shipped server files (`configs/`):**
  - `default.server.cfg`, `rabbit.server.cfg` and `ftdm.server.cfg` list every server key once, in descriptor order. `ShippedServerPresetTest` (`src/unbound/config/default_config_files_test.cc:273-323`, values `"default", "rabbit", "ftdm"`) checks this, a clean parse, a baked `map_path` and no admin password.
  - `configs/BUILD.bazel` `default_cfgs` names `rabbit.server.cfg` and `ftdm.server.cfg` explicitly; `default.*.cfg` is globbed.
  - `default.server.cfg` today: `map_path = ubd_drop`, `game_mode = duel`, `team_count = 2`, `score_limit = 5`, `warmup_s = 5`, `intermission_s = 2`.
- **Maps:**
  - `katabatic_ta` and `dangerous_crossing_ta` are baked maps whose manifests declare `"modes": ["two_flag"]` (`maps/katabatic_ta_source/katabatic_ta.json:2099`, `maps/dangerous_crossing_ta_source/dangerous_crossing_ta.json:1207`). Their targets are `//maps:katabatic_ta` and `//maps:dangerous_crossing_ta` (`maps/BUILD.bazel:208,244`), and both are in `//maps:all`.
  - ctf needs a two-flag map: `--host`/`--serve` exit 1 at start otherwise (`docs/status/modes.md`, flag presence).
  - `rulesFor(ModeKind::k_ctf)` (`unbound/game/game_mode.hpp:264-272`): `team_count = 2`, `score_limit = 5`, `time_limit_s = 1800`, `warmup_s = 15`.
  - `localPlayRunsMode` (`session/local_commands.hpp:126`) runs every mode except shootout, so local play runs ctf.
- **What relies on the old default match (duel on `ubd_drop`):**
  - `default_config_files_test.cc:257` `DefaultConfigFileTest.ServerFileHostsTheDefaultDuelOnDropWithNoBots` pins `default.server.cfg`'s `map_path`, `game_mode` and `bots` to `GameConfig{}`'s.
  - `game_config_test.cc:2167` `GameConfigTest.DefaultMatchIsTheDuelWithNoBots` pins `game_mode == "duel"`.
  - `game_config_test.cc:2676,2749,2756` compare against `GameConfig{}.game_mode` (they follow the change).
  - `src/unbound/app/map_path_resolution_smoke_test.cc:28` loads `GameConfig{}.map_path`; its BUILD `data` (`src/unbound/app/BUILD.bazel:2706-2710`) has `//maps:ubd_drop` but not `//maps:dangerous_crossing_ta`.
  - Two-process scripts (`tests/two_process/`, `tp_cfg` writes only the given lines, the rest is compiled default):
    - `serve_join_test.sh:14` gives `map_path = ubd_drop` without a mode, so ctf on a one-flag map would refuse to serve;
    - `start_errors_test.sh:53` (`local_load_lines`) gives `map_path = ubd_drop` without a mode;
    - `serve_full_test.sh:13` gives neither map nor mode.

## Design

Modules: `config` (key, files), `session` (`ServeSettings`, both hosting sessions), `app` (three construction sites and a test's BUILD data), `configs/`, `tests/two_process/`. No new dependency edge.

1. **Key.**
   - `GameConfig` gains `int spectator_delay_s = 0;` in the serving block, after `admin_password`, with the comment from the API sketch.
   - The descriptor `{"spectator_delay_s", ConfigSection::k_server, IntField{&GameConfig::spectator_delay_s, 0, 300}}` goes directly after the `respawn_delay_s` descriptor.
   - The range 0..300 is D8.
   - `"spectator_delay_s"` is appended to `k_advanced_keys` (size 57) and added to the comment list in `FieldDescriptor::advanced` ("Exactly these 57 keys").
   - `k_field_help` gains (size 37) `{"spectator_delay_s", "Seconds non-admin spectators watch the match late; they cannot use commands or vote. Duel and slice-wars spectators stay live. 0: no delay."}`.
2. **Default match.**
   - `GameConfig::game_mode = "ctf"` and `GameConfig::map_path = "dangerous_crossing_ta"`.
   - The comment at `game_config.hpp:344-346` says "The default is ctf on dangerous_crossing_ta".
3. **`ServeSettings`** gains a last field, `int spectator_delay_s = 0;`, so the `{"test", "test", 8}` initialisers stay valid. The three construction sites pass `config.spectator_delay_s` as the seventh positional value, after `config.admin_password`.
4. **Hosting sessions.** `host.setSpectatorDelay(serve_settings.spectator_delay_s);` goes directly after `host.setSliceViewAllowed(...)` in `host_session.cpp` and in `dedicated_server.cpp`. The key's range keeps the `\pre seconds >= 0`.
5. **Shipped files.**
   - `default.server.cfg`, `rabbit.server.cfg` and `ftdm.server.cfg` each gain `spectator_delay_s = 0` on the line after `respawn_delay_s`.
   - `default.server.cfg` changes to:
     - `map_path = dangerous_crossing_ta`
     - `game_mode = ctf`
     - `team_count = 0`
     - `score_limit = 0`
     - `warmup_s = 0`
     - `intermission_s = 0`
   - `competitive.server.cfg` is the new `default.server.cfg` with three changes: the header comment line `# unbound competitive server preset: ctf on katabatic_ta, spectators 60 s late.`, `map_path = katabatic_ta` and `spectator_delay_s = 60`.
   - `configs/BUILD.bazel` `default_cfgs` lists `"competitive.server.cfg"` after `"ftdm.server.cfg"`.
6. **Tests that pinned the old default** (the coder changes them, keeping their intent; list them under "Tests I rewrote or deleted"):
   - `GameConfigTest.DefaultMatchIsTheDuelWithNoBots` becomes `DefaultMatchIsCtfWithNoBots` (`game_mode == "ctf"`, `bots == 0`).
   - `DefaultConfigFileTest.ServerFileHostsTheDefaultDuelOnDropWithNoBots` becomes `ServerFileHostsTheDefaultMatchWithNoBots`; its body is unchanged.
   - `ShippedServerPresetTest` gains the value `"competitive"`.
   - `map_path_resolution_smoke_test`'s `data` gains `//maps:dangerous_crossing_ta`.
   - In `tests/two_process/`:
     - `serve_join_test.sh:14` and `start_errors_test.sh:53` gain `"game_mode = duel"` next to their `map_path = ubd_drop`;
     - `serve_full_test.sh:13` gains `"map_path = ubd_drop" "game_mode = duel"`.

     These scripts run in `//:smoke`, which the branch defers. They must still read right for the run at the branch end.

### Public API sketch

```cpp
// src/unbound/config/game_config.hpp, GameConfig, serving block
    // Seconds a spectator who is not an admin, not the listen host's ego and not a queue entrant
    // watches the match late (GameHost::spectatorDelayed); such a spectator cannot use commands
    // or vote. 0 = no delay. Range 0-300. Captured once at host start like respawn_delay_s.
    int spectator_delay_s = 0;

// src/unbound/session/hosting.hpp, ServeSettings, last field
    /// GameConfig::spectator_delay_s; handed to GameHost::setSpectatorDelay by runHostThread and
    /// runDedicatedServer before the first tick. Always in 0..300 (the key's range).
    int spectator_delay_s = 0;
```

No new function.
The contract the tester pins:
- **The key.** The server key `spectator_delay_s` parses integers 0..300 into `GameConfig::spectator_delay_s` and round-trips through `serializeGameConfigDomain(ConfigSection::k_server, ...)`. Any other value keeps 0 and adds one note (`IntField`). The key is advanced, has a one-line help, and its descriptor row comes directly after `respawn_delay_s`.
- **The listen host.** `runHostThread` with `serve_settings.spectator_delay_s = N` runs its `GameHost` with `spectatorDelay() == N`. This is observable through the delayed-spectator refusal line (smoke below).

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on `feature/spectating` at a74a940bb:

| Changed header | Target | Dependents |
|---|---|---|
| `config/game_config.hpp` | `//src/unbound/config:config` | 146 |
| `session/hosting.hpp` | `//src/unbound/session:hosting` | 27 |

Both edits only add a member or change a value; the API stays stable.
Size: about 16 files:
- 3 headers or sources in config;
- 2 session sources and 1 session header;
- 2 app sources and 1 app BUILD;
- 4 cfg files and 1 configs BUILD;
- 2 tests;
- 3 two-process scripts.

All edits are one-line or mechanical, across config, session and app: about 40 coder turns. It is over a dozen files only because of the cfg and script lines; there is no logic in them.

### Derived data

- `default.server.cfg`, `rabbit.server.cfg` and `ftdm.server.cfg` are in scope (one new line each; `default.server.cfg` also gets the new match).
- No kernel hash, snapshot version, map bake, layout or hold table changes.
- `ModePreset` rows (`rabbit`, `ftdm`, `EachPresetOverItsModeEqualsItsShippedServerFile`) are untouched: the new key is not a mode rule.
- The config page renders server rows from `configSchemaJson`, so the new key shows behind "advanced options" with no HTML edit.
- STATUS and `docs/status/modes.md` name the old default; the orchestrator updates them at the merge.

## Acceptance criteria

1. `GameConfig{}.spectator_delay_s == 0`, `GameConfig{}.game_mode == "ctf"` and `GameConfig{}.map_path == "dangerous_crossing_ta"`.
2. The server key `spectator_delay_s`:
   - parses 0, 60 and 300 cleanly;
   - for -1, 301 and `abc`, keeps 0 with exactly one note naming `allowed [0, 300]`;
   - is advanced, has a non-empty one-line help, and is the server row right after `respawn_delay_s`.
3. `k_advanced_keys`, the `FieldDescriptor::advanced` comment and `ExactlyTheListedKeysAreAdvanced` all list 57 keys including `spectator_delay_s`.
4. Every `configs/*.server.cfg` lists `spectator_delay_s` exactly once, in descriptor order, and `ShippedServerPresetTest` runs for `default`, `rabbit`, `ftdm` and `competitive`.
5. `competitive.server.cfg` parses to `game_mode == "ctf"`, `map_path == "katabatic_ta"` and `spectator_delay_s == 60`. `default.server.cfg` parses to `game_mode == "ctf"`, `map_path == "dangerous_crossing_ta"` and `spectator_delay_s == 0`.
6. `host_session.cpp` and `dedicated_server.cpp` each call `host.setSpectatorDelay(serve_settings.spectator_delay_s)` before the first tick, and all three `ServeSettings` construction sites pass `config.spectator_delay_s` (reviewer reads the diff).
7. The two-process scripts named in Design 6 name `game_mode = duel` with `map_path = ubd_drop`.
8. `bazel test //...` is green (the smoke stage stays deferred on the branch).

## Test contract

- **`spectator_delay_s` key** (`config/game_config_test.cc`):
  - Classes: in range (0, 1, 60, 299, 300), out of range (-1, 301), not an integer (`abc`, `1.5`).
  - In range: the value parses. Otherwise `GameConfig::spectator_delay_s` stays 0 and there is exactly one note naming the key.
  - Round trip through the server domain keeps the value.
  - Descriptor: advanced, one-line help, and the row index is one more than `respawn_delay_s`'s.
- **Default match:** `GameConfig{}` has `game_mode == "ctf"`, `bots == 0` and `map_path == "dangerous_crossing_ta"`. `modeRulesFromConfig(GameConfig{}).kind == ModeKind::k_ctf`.
- **Shipped presets** (`config/default_config_files_test.cc`):
  - `ShippedServerPresetTest` gains `"competitive"`.
  - `competitive` parses to ctf, `katabatic_ta` and delay 60.
  - `default` parses to delay 0.
  - `modeRulesFromConfig` of each of `default` and `competitive` equals `rulesFor(ModeKind::k_ctf)` apart from the flag-scoring copies and `friendly_fire`, which both files leave at the preset: assert `kind`, `team_count`, `score_limit` and `warmup_s` equal the ctf preset's.
- **Smoke, through the app's entry point:** extend the pattern of `session/poll_session_smoke_test.cc`.
  - Run `runHostThread` in tdm with `ServeSettings{"test", "test", 8}` and `spectator_delay_s = 60`.
  - A joiner that stays on `k_spectator_team` sends `/ready` and receives the private line `k_delayed_spectator_command_line`.
  - The same run with `spectator_delay_s = 0` gives no such line.
- **Must not be tested:** the help wording, the presets' values other than the ones named above (mode, map, delay, and the four "keep the preset" keys), and the 60 s choice as a tuning value beyond "`competitive` delays".

## Playtest steps

None. The delay has no visible effect before L2 and L3. The command refusal is covered by L1's tests and the smoke above. The new default map is covered by `map_path_resolution_smoke_test`.

## Sequencing

1. **Config:**
   - the `GameConfig` member and the default-match values;
   - the descriptor row;
   - `k_advanced_keys` (57) and its header comment;
   - `k_field_help` (37);
   - the four cfg files and the `configs/BUILD.bazel` filegroup;
   - the two pinned config tests renamed and updated, `"competitive"` added to `ShippedServerPresetTest`.

   Build `//src/unbound/config/...` and `//configs/...` and test `//src/unbound/config/...`.
2. **`map_path_resolution_smoke_test` data.** Add `//maps:dangerous_crossing_ta` and run that test.
3. **Hosting:**
   - the `ServeSettings` field;
   - the three construction sites;
   - the two `setSpectatorDelay` calls.

   Build `//src/unbound/app/...` and `//src/unbound/session/...`.
4. **Two-process scripts** (Design 6).
5. `bazel test //...`.

Each step leaves the tree building. Step 1 alone moves the default match: steps 2 and 4 then repair what relied on it.
The plan's files are disjoint from H1b's and K2's (`render`, `shell`, `visibility`, `app` scene code). The one exception is `src/unbound/app/BUILD.bazel`, touched in one data line; it may run in parallel with them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No new function; the two members carry their contract.)
- [x] Every number has a source: 0..300 from D8; 60 and the maps from the developer; the ctf preset values from `game_mode.hpp:264-272`.
- [x] Every "Current state" claim is cited from code read at a74a940bb.
- [x] No geometric premise; no probe needed. Derived data listed.
- [x] Playtest steps: none, with the reason.
- [x] No playtest or issue ID introduced; ISSUE 26-09-07-15 exists.
- [x] No new dependency edge.
- [x] Blast radius filled in; both header edits are additive.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
