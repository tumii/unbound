# PLAN-net-max-spectators: the server option max_spectators and its sanity check

Status: ready
Branch: feature/netcode-review
Pair: normal
Backlog source: none; piece NR-2 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, finding L1 of `docs/reports/2026-12-22-netcode-review.md` (untracked, main checkout) and the developer's decision 5 in the runway
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Needs `PLAN-net-peer-cap.md` merged: it brings the limits, `spectatorPlaces` and the host's rules.

## Goal

A server owner sets how many spectators fit beside the players: `max_spectators`, an advanced server option, 8 by default.
When `max_players` and `max_spectators` together exceed what a session can carry, the owner is told, and the server starts with numbers that work.

## Scope

- In:
  - the config key `max_spectators` in the server domain, marked advanced, in both editors;
  - the sanity check for both numbers, shown at start and when the panel saves;
  - the value reaches both hosts (`--host`, `--serve`) and the start line of the dedicated server;
  - the browser's server query shows the spectators;
  - the shipped server configs and the two-process test for a full server.
- Out:
  - a command-line flag, chat command or `/set` rule. `max_players` has none either; both keys are read at start only;
  - refusing to start on a bad pair;
  - a check in the in-game settings menu. It has no line for such warnings; the start prints the warning.

## Current state

**Schema.** `src/unbound/config/game_config.hpp`: `int max_players = 32;`. Its comment says "Range 1-64" and "spectators included"; the field accepts 1..`k_max_players_limit` (128). `src/unbound/config/game_config_fields.cpp` holds the row table, `k_advanced_keys` (57 keys) and `k_field_help` (37 entries, one for every key of the server domain). `FieldDescriptor::advanced`'s comment in `game_config_fields.hpp` lists the 57 keys, and the doc of `fieldDescriptors()` gives the order of the server rows. Both editors build their rows from this table, so a new row needs no page or menu code.
A single value out of range is reported and the default is kept.

**Precedents for checks across keys.** Both warn and repair; neither refuses.
- `flagHoldScoreWarning(GameConfig const&)`: appended to `warnings` by `readGameConfigFromDomains` and by `loadGameConfigNamedSet` (`game_config.cpp`) after the server domain is parsed. Both binaries print warnings as `[config] <line>`.
- `fovOrderWarning(min, rest, max)` in the leaf header `src/unbound/config/fov_order.hpp`: `POST /configs/game/<name>` appends it to the answer (`src/unbound/serve/config_server.cpp`); the file is saved anyway, status 200.

**From config to host.** `ServeSettings` (`src/unbound/session/hosting.hpp`) is built positionally in `src/unbound/app/server_main.cpp` (once) and `src/unbound/app/main.cpp` (`--serve` and `--host`), each ending with `config.spectator_delay_s`. `runHostThread` and `runDedicatedServer` call `host.configureServerInfo(...)`. `dedicated_server.cpp` prints `"[serve] '%s' on udp/%u -- map %s, max %d players, %s (Ctrl-C stops)\n"`.

**Browser text.** `serverInfoText` (`src/unbound/serve/config_server.cpp`, documented in the header) answers four lines; the last is `players: <p>/<P>`. The page shows the text and only looks at the first line's prefix.

**Test.** `tests/two_process/serve_full_test.sh` runs a server with `max_players = 1` and expects the second client to be refused, and `", max 1 players, "` in the start line. With 8 spectator places the second client would be admitted.

## Design

### The key

- Row `{"max_spectators", ConfigSection::k_server, IntField{&GameConfig::max_spectators, 0, k_max_players_limit}}`, directly after `record_replays`: it is the first of the section's advanced rows.
- Default `k_default_max_spectators` (8).
- Added to `k_advanced_keys` (58) and to the list in `FieldDescriptor::advanced`'s comment ("Exactly these 58 keys").
- `k_field_help` grows from 37 to 38 entries. Help: "Spectator places beside the player places. 0 means watchers use up player places. Players and spectators together can be at most 136." Build the number into the text by hand and hold it with a `static_assert(k_max_connections == 136)` beside the table, because the help is a string literal.
- Help of `max_players` becomes "Player places. When they are taken, further joiners can only watch; see max_spectators."
- The comment of `GameConfig::max_players` becomes: player places, the listen host's own included, bots not; range 1..`k_max_players_limit`.
- A config file without the key reads the default. No key is renamed.

### The sanity check

One rule: `max_players + max_spectators <= k_max_connections`. Every single value is already inside its range, and `PLAN-net-peer-cap.md` shows that no other limit of a session is met below that sum. Players win: the spectator places are lowered to `spectatorPlaces(max_players, max_spectators)`. The server always starts.

New leaf header `src/unbound/config/connection_limit.hpp` with `connectionLimitWarning(int, int)`, target `//src/unbound/config:connection_limit`, dependency `//unbound/game:player_limit`. It is shown:

- at start: `readGameConfigFromDomains` and `loadGameConfigNamedSet` append it to `warnings` directly after `flagHoldScoreWarning`. The loaded config keeps the configured value;
- on save in the panel: `POST /configs/server/<name>` appends it to the answer, as the game domain does with the FOV warning: checked on the posted file parsed over the defaults, file saved, 200.

The repair itself happens in `GameHost::configureServerInfo`, which already applies `spectatorPlaces`.

### Wiring

- `ServeSettings` gains `int max_spectators = k_default_max_spectators;` as its last member; the three positional initialisers add `config.max_spectators` at the end.
- Both session threads pass `serve_settings.max_spectators` as the last argument of `configureServerInfo`.
- The dedicated start line becomes `"... map %s, max %d players, %d spectators, %s (Ctrl-C stops)\n"` with `spectatorPlaces(max_players, max_spectators)`, the number that is really in force.
- `serverInfoText`: line 4 gains `, spectators: <s>/<S>` when `spectator_count` or `max_spectators` is above 0. An older server's answer keeps the old line.
- `configs/default.server.cfg`, `competitive.server.cfg`, `ftdm.server.cfg`, `rabbit.server.cfg`: `max_spectators = 8` in the place the serializer writes it, directly after `record_replays`.
- `serve_full_test.sh`: its server config gains `"max_spectators = 0"`. Nothing else in it changes.

Bindings, wire format, map format, threads: untouched.

### Public API sketch

```cpp
// src/unbound/config/connection_limit.hpp
/// \brief The warning a server config earns when its player and spectator places do not fit one
///   session: nullopt when `max_players + max_spectators <= k_max_connections`; else
///   "max_players + max_spectators is over <limit> (<P> + <S>): the server offers <F> spectator
///   places", with limit = k_max_connections, P and S the two arguments and
///   F = spectatorPlaces(P, S), all decimal, on one line.
/// \detail Pure.
/// \pre Both values are inside their config ranges (1..k_max_players_limit and
///   0..k_max_players_limit); otherwise the text is unspecified.
[[nodiscard]] inline std::optional<std::string> connectionLimitWarning(int max_players,
                                                                       int max_spectators);

// src/unbound/config/game_config.hpp
/// \brief Spectator places beside the player places (config key `max_spectators`, advanced,
///   0..k_max_players_limit).
/// \detail A joiner that has not picked a side counts as a spectator. When it does not fit beside
///   max_players, the loaders warn (connectionLimitWarning), this value stays as configured, and
///   the session offers spectatorPlaces(max_players, max_spectators).
int max_spectators = k_default_max_spectators;

// src/unbound/session/hosting.hpp, last member of ServeSettings
/// GameConfig::max_spectators; handed to GameHost::configureServerInfo, which lowers it to what
/// fits beside max_players.
int max_spectators = k_default_max_spectators;

// src/unbound/serve/config_server.hpp, serverInfoText, line 4
///   4. "players: <player_count>/<max_players>" (decimal), followed by
///      ", spectators: <spectator_count>/<max_spectators>" when either of these two is above 0.
```

The docs of `readGameConfigFromDomains`, `loadGameConfigNamedSet`, `fieldDescriptors()` ("max_spectators comes first of the advanced rows") and the `POST /configs/<domain>/<name>` comment in `config_server.hpp` ("a server save also warns when the places do not fit, connectionLimitWarning, checked on the posted file parsed over the defaults") follow.

### Blast radius

Files that include each header, from `grep` (Bazel was not run for this plan):

| Header | Including files |
|---|---|
| `config/game_config.hpp` | 98, 24 of them headers; one member and comments, in one step of its own |
| `config/game_config_fields.hpp` | 21; comments only |
| `session/hosting.hpp` | 12 |
| `serve/config_server.hpp` | 7; comments only |

The coder's step 1 runs `bazel query 'rdeps(//..., //src/unbound/config:<target of game_config.hpp>)' | wc -l` and puts the count in the commit message.

Size: 13 source and BUILD files with small edits (`connection_limit.hpp`, `game_config.{hpp,cpp}`, `game_config_fields.{hpp,cpp}`, `config/BUILD.bazel`, `config_server.{hpp,cpp}`, `serve/BUILD.bazel`, `hosting.hpp`, `host_session.cpp`, `dedicated_server.cpp`, `server_main.cpp`, `main.cpp`; `session/BUILD.bazel` for the new include), four configs, one test script. The files span config, serve, session and app, because a server option passes through all four; the edits in the last two are single lines. About 50 coder turns.

### Derived data

The existing cases in `game_config_test.cc` that pin the advanced key list and the row order follow the new row (coder, step 2; new cases are the tester's). No baked data, snapshot version or kernel hash. `docs/status/config.md` and `docs/status/network.md` are the orchestrator's.

## Acceptance criteria

1. `max_spectators` is in the server domain with range 0..`k_max_players_limit`, default `k_default_max_spectators`, marked advanced, with a help text; it is the first advanced row of the section.
2. The list of advanced keys in the header comment and in the `.cpp` are the same.
3. The rule for "does not fit" exists once: the warning and the host both use `spectatorPlaces` or `k_max_connections`, and no other file compares the sum.
4. A pair that does not fit never stops a server or a save.
5. All three `ServeSettings` initialisers pass the configured value; both session threads hand it to the host.
6. No code comment says "Range 1-64" for `max_players`.
7. The four shipped server configs contain the key.
8. `serve_full_test` passes with `max_spectators = 0` and still expects the refusal line it expects today.

## Test contract

**`connectionLimitWarning`.** Sum one below and exactly at `k_max_connections`: nullopt. One above: a line that contains both arguments and `spectatorPlaces` of them, without a line break. `max_players` at its limit with the default spectators: nullopt. At its limit with one more: a warning.

**Config.** The key parses, serializes and round-trips; missing: default; negative, above the range, not a number: a warning and the default. Both loaders: a pair that does not fit gives exactly one extra warning, equal to `connectionLimitWarning` of the pair, and leaves both values as written; a fitting pair gives none; the flag hold warning still appears beside it. The schema JSON marks the key advanced and has its help. Row order and advanced list as documented.

**Panel.** Saving a server file with a pair that does not fit: 200, file written as sent, the warning in the answer; a file that holds only `max_spectators` is checked against the default `max_players`; a fitting file: no such line; saving another domain: no such line.

**`serverInfoText`.** Both spectator fields 0: line 4 as today. `max_spectators` above 0, and only `spectator_count` above 0: the added part. "full:" follows `serverFull`.

**Smoke.** The two-process test above covers config file, process, host and client with 0 spectator places. Because of the default 8 it also fails when the configured value does not reach the host. Places above 0 are covered by the smoke scenario of `PLAN-net-peer-cap.md`.

Must not be tested: the help wording, the value 8, `ServeSettings` defaults, the start line beyond what the two-process test reads.

## Playtest steps

- P-NET-58 A full team list (two machines or two instances; `./play --serve` with `game_mode = tdm`, `bots = 0`, `max_players = 1`, `max_spectators = 1`; client A joins, picks a team and spawns; then client B joins).
  1. B picks a team. Correct: B lands in the spectator view within about half a second, the chat shows "all player places are taken, you can watch", and the team panel opens again on its key. Wrong: B sits on the loadout or spawn screen with nothing happening, or is disconnected. Over-corrected: the spectator view appears before B has picked anything.
  2. A asks to spectate; B picks a team again. Correct: B gets the loadout and spawn screens and a body.

Superseded: P-NET-14 (`max_players = 1` no longer refuses a second client by itself). Its replacement, same id: the old text with `max_players = 1`, `max_spectators = 0` in place of `max_players = 1`, and "Raise `max_spectators` to 1, restart, query: `online:`" in place of raising `max_players` to 2.

## Sequencing

Each step builds and leaves the tree green. `game_config_test.cc` pins the 57 advanced keys and the order of the server rows, so step 2 changes those existing cases in the same commit as the row.

1. `connection_limit.hpp` with its BUILD target.
2. `game_config.hpp`: the member, the corrected comment of `max_players`, loader docs. `game_config_fields.{hpp,cpp}`: row, advanced list, help. `game_config.cpp`: the warning in both loaders. One commit, the only one that touches `game_config.hpp`.
3. `hosting.hpp`, both session threads, the three initialisers, the start line; `serve_full_test.sh` in the same commit, because the default would break it.
4. `config_server.{hpp,cpp}`: the save warning and line 4.
5. The four shipped configs.

Can run beside `PLAN-net-input-lead-raise.md` and any plan that touches neither the config module nor `host_session.cpp`/`dedicated_server.cpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; no probe needed. Derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the step they supersede.
- [x] P-NET-58 is free; no "with tests" in coder steps.
- [x] No new dependency edge: `config -> game` exists already; no include cycle.
- [x] Blast radius from `grep`; the `rdeps` count is the coder's step 1. The plan passes four modules with one-line edits in two of them, and is a little over the dozen files.
- [x] Simulation invariants hold: the simulation is not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
