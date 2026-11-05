# PLAN-session-split-4-host-commands: the GameHost command executor and the dedicated server into `//src/unbound/session`

Status: ready (starts after PLAN-session-split-3-world-replay is merged)
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main". Series and developer decisions: PLAN-session-split-0-package.md "Series"; current numbering (0 to 9) in PLAN-runway.md.
Concept sources: none (architecture only, no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The two GameHost-backed sessions share one command executor (`executeHostCommand`), and the dedicated server (`runDedicatedServer`) is the whole `--serve` runnable. Both sit in `src/unbound/app/session.cpp`, so `server_main`, which runs nothing else, links the whole session layer. The executor is private, so no test reaches the commands it runs; issue 26-11-03-14 names its vote-with-mode path.

This plan moves them into the session package:
- `host_commands` gets the executor, with a contract per command;
- `dedicated_server` gets `runDedicatedServer`;
- `hosting` gets what both hosting threads print and advertise;
- `session_tuning` gets the snapshot rate;
- `host_port_mapping` moves.

After it, `server_main` depends on `session:dedicated_server`, not `app:session`, and the host executor's mode path is testable. Plan 4 of the session split (series 0 to 9 in PLAN-runway.md).

## Scope

- In:
  - `git mv src/unbound/app/host_port_mapping.{hpp,cpp}` and `host_port_mapping_test.cc` into `src/unbound/session/`, with targets `:host_port_mapping` and `:host_port_mapping_test`. The namespace stays `unbound::app`, as `shell` kept it for the types it took from `app`.
  - New `src/unbound/session/session_tuning.hpp` (`:session_tuning`, header-only): `k_snapshot_hz` and its `static_assert` move from `session.cpp`.
  - New `src/unbound/session/hosting.{hpp,cpp}` (`:hosting`): `ServeSettings` (from `session.hpp`) and `printHostingBanner` (from `session.cpp`).
  - New `src/unbound/session/host_commands.{hpp,cpp}` (`:host_commands`): `HostCommandTarget`, `HostCommandOutcome`, `executeHostCommand`; `addRosterBots` and `rebuildOnActiveMap` stay file-local.
  - New `src/unbound/session/dedicated_server.{hpp,cpp}` (`:dedicated_server`): `runDedicatedServer` with its Doxygen.
  - Include and dep rewrites in `session.cpp`, `session.hpp`, `main.cpp`, `server_main.cpp`; BUILD; rules `session -> overview`, `session -> platform`.
  - The `// ISSUE 26-11-03-14` line moves from `executeHostCommand` to the local executor's mode branch (see Design).
- Out:
  - `runHostThread` (plan 7) and the local executor (plan 6).
  - Any body change except the one tick constant.
  - Renaming any type, function or namespace.
  - Behaviour, wire or config changes; folding `k_snapshot_hz` into config (issue 26-07-03-00 stays open).
  - The docs (orchestrator).

## Current state

At `main` 00cc30f, with PLAN-session-split-2-sounds and -3-world-replay's specified results assumed:
- `session_sounds`, `session_world`, `command_rules`, `session_replay` exist in the session package;
- `stemOfMapPath`, `botsOnlyWorld`, `occupiedBy`, `resolvedRoster`, `requestedBotTeam`, `mapHostsSliceWars`, `newBotEntries`, `rulesForCommandedMode`, `botLimitLine`, `withinBotCap`, `rosterEntry`, `nowUnixSeconds`, `beginReplayMap` are declared there;
- `session.cpp` has `static_assert(k_tick_ns == k_physics_tick_ns);`;
- rules `session -> physics, rules, server` exist.

Line numbers are at 00cc30f; plans 2 and 3 shift them, so find each block by content.

- `src/unbound/app/session.cpp`:
  - l.104-105: `constexpr int k_snapshot_hz = 20;  // server -> client snapshot cadence` and `static_assert(toNanos(app::k_killcam_round_end_slack_ns) == 1'000'000'000 / k_snapshot_hz);` (`app::k_killcam_round_end_slack_ns` is in `shell/killcam.hpp`).
  - `k_snapshot_hz` is used at l.911 (dedicated), 1345 (local), 2055 (host), each as `constexpr int k_snapshot_period_ticks = 100 / k_snapshot_hz;`.
  - The tuning comment l.84-85 carries `ISSUE 26-07-03-00`.
  - l.617-632 `printHostingBanner(std::uint16_t port)` (second anonymous namespace, with `\brief` and `\detail`). It uses `platform::localIpv4Addresses()` (`platform/socket.hpp`, target `//src/unbound/platform:socket`). Used at l.888 (dedicated) and 2049 (host).
  - l.726-743 `struct HostCommandTarget` (14 reference or value members); l.745-751 `struct HostCommandOutcome` (`world_rebuilt`, `mode_changed`, `ego_forced`, `ego_spectated`).
  - l.753-764 `addRosterBots`; l.766-772 `rebuildOnActiveMap`; l.774-876 `executeHostCommand`, with `// ISSUE 26-11-03-14 Session executors' vote paths have no test` at l.788.
    - It calls `loadMap` (`world/map_data.hpp`), `platform::resolveRuntimePath` (`platform/paths.hpp`, `platform:paths`) and `mapPathForStem` (`session/session_feed.hpp`).
    - It also calls the plan-3 helpers, `GameHost` members, `sanitizeChatText`, and `std::visit` over `ServerCommand`.
    - `ServerCommand` (`server/server_command.hpp` l.91-94) has 13 alternatives; `CallVoteCommand` and `CastVoteCommand` have no branch, because GameHost runs votes itself.
  - l.879-1002 `runDedicatedServer`. Its loop paces with `next_tick += std::chrono::nanoseconds(k_tick_ns)` (l.999). It uses `UdpChannel`, `app::HostPortMapping`, `seedBotRoster`, `spawnBots`, `makeSpawnState`, `spawnHoldFromDelay`, `GameHost`, `discoverMapCatalog`, `replay::RecordingSession`, `buildOverviewTerrain`/`encodeOverviewTerrain`/`buildOverviewFrame`/`encodeOverview`, `encodeServerInfo`, `executeHostCommand`.
  - `HostCommandTarget` is also built in `runHostThread` (l.2106), and `executeHostCommand` is called at l.2306; `app::HostPortMapping` at l.889 and 2050.
- `src/unbound/app/session.hpp`:
  - l.66-78 `struct ServeSettings` (its `replay` member is `replay::Settings`);
  - l.176-224: `runDedicatedServer`'s Doxygen and declaration;
  - l.45-51 header comment: "Session tuning constants (k_simulated_ping_ms, k_snapshot_hz, client lead, ...) live at the top of session.cpp";
  - l.263, 345, 351 say "as runDedicatedServer describes".
- `src/unbound/app/host_port_mapping.{hpp,cpp}` (45 + 73 lines), namespace `unbound::app`, target `app:host_port_mapping`, deps `//src/unbound/net:port_mapping`. It carries `\todo ISSUE 26-09-21-11` (hpp l.32) and `\todo ISSUE 26-09-21-07` (cpp l.36). `app:host_port_mapping_test` with a BUILD comment (l.643-645). Its only user is `session.cpp`.
- `src/unbound/app/server_main.cpp` includes `app/cli_args.hpp` and `app/session.hpp`, and uses only `runDedicatedServer` and `ServeSettings` from it (l.91-93). Target `app:server_main` deps include `:session` (l.1286).
- `main.cpp` uses `ServeSettings` (l.681, 917) and `runDedicatedServer` (l.679), besides the three thread mains.
- `rdeps(//..., //src/unbound/app:session)`: 6 targets (`main`, `server_main`, `session`, `session_test`, `//dist:windows_bin`, `//dist:unbound_windows_zip`).
- Rules: the `session` block has no `overview` or `platform` line; neither package reaches `session`.
- Issue 26-11-03-14 ("Done when the executors' mode branch and the local vote handling are reachable from a test ..."): this plan makes the host executor's half reachable; the local half is plan 6.

## Design

- **Targets** in `src/unbound/session/BUILD.bazel`, each public, with deps exactly the targets their files include (plus what the compiler or `unused_deps.py` adds):
  - `host_port_mapping` and `host_port_mapping_test`, moved as they are, with the test's BUILD comment.
  - `session_tuning` (`hdrs = ["session_tuning.hpp"]`, deps `//src/unbound/shell:killcam`, `//unbound/common:units`).
  - `hosting`: deps `//src/unbound/platform:socket`, `//src/unbound/replay:recording_session` (for `replay::Settings`; use the target that owns that header).
  - `host_commands`: deps `:command_rules`, `:session_feed` (`mapPathForStem`), `:session_replay`, `:session_world`, `//src/unbound/platform:paths`, `//src/unbound/replay:recording_session`, `//src/unbound/server:bot_roster`, `:game_host`, `:server_command`, `//src/unbound/world`, `//src/unbound/world:chat`, `//unbound/game:game_mode`, `//unbound/state:world`.
  - `dedicated_server`: deps `:command_rules`, `:host_commands`, `:host_port_mapping`, `:hosting`, `:session_replay`, `:session_tuning`, `:session_world`, `//src/unbound/net`, `//src/unbound/net:messages`, `//src/unbound/overview`, `//src/unbound/platform:paths`, `//src/unbound/replay:recording_session`, `//src/unbound/rules:spawn_state`, `//src/unbound/server:bot_roster`, `:game_host`, `//src/unbound/shell:spawn_hold`, `//src/unbound/world`, `:map_catalog`, `:overview_terrain`, `//unbound/kinematics:tuning`.
- **`session_tuning.hpp`:**
  - It holds `inline constexpr int k_snapshot_hz = 20;` with the `\brief` "How often a server sends a snapshot to each client, in Hz: every 100 / k_snapshot_hz ticks."
  - The moved `static_assert` follows it, preceded by `// ISSUE 26-07-03-00 Move session tuning constants into GameConfig`.
  - `session.cpp` deletes its two lines and includes the header.
- **Moved text:**
  - Each moved body keeps its text, except one line: `k_tick_ns` in `runDedicatedServer`'s pacing becomes `k_physics_tick_ns`, value-equal by plan 2's `static_assert`.
  - The `// ISSUE 26-11-03-14` line is not copied into `executeHostCommand`. It goes, unchanged, above the local executor's `if (command.mode) {` in `session.cpp`'s `execute_local_command` (the `ChangeMapCommand` branch), the half of the issue that stays untested until plan 6.
- **`session.hpp`:**
  - Delete `ServeSettings` and `runDedicatedServer` (with its Doxygen); include `session/hosting.hpp` (for `runHostThread`'s `ServeSettings` parameter).
  - In l.263, 345 and 351, "runDedicatedServer" becomes "runDedicatedServer (session/dedicated_server.hpp)".
  - The header comment l.45-51 becomes: "... Session tuning constants (k_simulated_ping_ms, client lead, ...) live at the top of session.cpp and k_snapshot_hz in session/session_tuning.hpp; folding them into GameConfig is tracked in ISSUE 26-07-03-00."
- **`session.cpp`:** delete the moved definitions; include `session/host_commands.hpp`, `session/hosting.hpp`, `session/host_port_mapping.hpp`, `session/session_tuning.hpp`. No other line changes besides the ISSUE line placement.
- **`main.cpp`:** include `session/dedicated_server.hpp` and `session/hosting.hpp`.
- **`server_main.cpp`:** `#include "src/unbound/app/session.hpp"` becomes `session/dedicated_server.hpp` and `session/hosting.hpp`.
- **`app/BUILD.bazel`:**
  - delete `:host_port_mapping` and its test;
  - `:session` gains `//src/unbound/session:host_commands`, `:hosting`, `:host_port_mapping`, `:session_tuning` (each as included);
  - `:main` gains `//src/unbound/session:dedicated_server` and `:hosting`;
  - `:server_main` replaces `:session` with those two;
  - drop deps `unused_deps.py --check` then reports.
- **Rules** (`session` block): `session -> overview`, `session -> platform`.

### Public API sketch

```cpp
// src/unbound/session/session_tuning.hpp
/// \brief How often a server sends a snapshot to each client, in Hz: every 100 / k_snapshot_hz
///   ticks.
inline constexpr int k_snapshot_hz = 20;
```

```cpp
// src/unbound/session/hosting.hpp
// What a hosting session (listen host or dedicated server) advertises and prints.

/// (ServeSettings moved from app/session.hpp, Doxygen unchanged)
struct ServeSettings { /* ... */ };

/// \brief Prints the one-line "[net] hosting on udp/<port>; LAN addresses: a, b" banner, for both
///   host paths (--host and --serve).
/// \detail "none found" when platform::localIpv4Addresses() is empty (a sandbox, or an
///   unreachable OS query): the port still listens, this is diagnostic only.
void printHostingBanner(std::uint16_t port);
```

```cpp
// src/unbound/session/host_commands.hpp
// The server-command executor of the GameHost-backed sessions (dedicated server, listen host).

/// \brief Everything a GameHost-backed session thread owns that a server command may read or
///   change. Every reference member outlives the call; `active_map` points at `*owned_map` or at
///   the map the thread was started on.
struct HostCommandTarget {
    GameHost& host;
    std::vector<BotEntry>& roster;          ///< the session's bot roster, requested teams
    std::optional<GameMap>& owned_map;      ///< the copy a `/map` loaded, if any
    GameMap const*& active_map;             ///< the map bodies are placed on
    std::string& map_stem;                  ///< the active map's catalogue stem
    ModeRules& mode_rules;                  ///< the running rules
    ModeRules const& configured_rules;      ///< the rules the session was started with
    std::int32_t ctf_overtime_min;          ///< GameConfig::ctf_overtime_min
    MovementConstraint const& constraint;   ///< the session clamp bots are placed under
    std::mt19937& bot_rng;
    NanosecondI64 spawn_hold;               ///< every new bot's spawn hold
    char const* log_tag;                    ///< console prefix, e.g. "serve" or "net"
    replay::RecordingSession& replay;
    replay::Fidelity replay_fidelity;       ///< the configured fidelity, reported in the status
};

/// \brief What executing one command did that the calling thread must react to.
struct HostCommandOutcome {
    bool world_rebuilt = false;  ///< the world was replaced (map, restart, mode)
    bool mode_changed = false;   ///< the mode rules changed and teams were reset
    bool ego_forced = false;     ///< k_ego_agent_id was moved by a /spec or /team
    bool ego_spectated = false;  ///< that move was to spectators
};

/// \brief Executes one drained command against a GameHost session, then refreshes
///   `host.setCommandSessionFacts(roster.size(), mapHostsSliceWars(*active_map))` and
///   `host.setRecordingStatus(replay.status().recording, replay_fidelity)`.
/// \pre target.active_map is non-null.
/// \detail By command; "rebuild" means `host.changeMap(map_stem, *active_map,
///   botsOnlyWorld(*active_map, constraint, bot_rng, resolvedRoster(roster,
///   mode_rules.team_count), spawn_hold))`, and "add bots" means placing them with
///   spawnBots(*active_map, Slice{}, constraint, bot_rng, entries, spawn_hold,
///   occupiedBy(host.state())), then `host.addBot` for each body, the minted id written to its
///   entry, and the entry appended to `roster`.
///   - ChangeMapCommand{stem, mode}: loads `resolveRuntimePath(mapPathForStem(stem))`.
///     - On success: `owned_map` holds it, `active_map` points at it, and `map_stem = stem`.
///       With a mode, `mode_rules = rulesForCommandedMode(*mode, configured_rules,
///       ctf_overtime_min)` and `host.setModeRules(mode_rules)`, before the rebuild. Then
///       rebuild. With a mode, `host.resetTeamsForNewMode()` follows and `mode_changed` is
///       set. `world_rebuilt` is set; "[<log_tag>] map changed to <stem>" is printed; then
///       `beginReplayMap(replay, stem, log_tag)`.
///     - On a load failure: "[<log_tag>] map '<stem>' failed to load: <what>" is printed and
///       the private line "failed to load <stem>" goes to `pending.from_agent`
///       (`host.deliverPrivateChat`). Nothing in the target changes, no flag is set.
///   - RestartCommand: rebuild; `world_rebuilt`.
///   - SetModeCommand{kind}: `mode_rules` and `setModeRules` as above, rebuild,
///     `resetTeamsForNewMode()`; `world_rebuilt` and `mode_changed`.
///   - SpawnBotsCommand: add bots for `withinBotCap(newBotEntries(command), roster.size())`.
///     When that cut any entry, the private line `botLimitLine(<roster size before>)` goes to
///     the sender.
///   - KickCommand{agent_id}: `host.kickAgent(agent_id)`. When it returns true, the agent's
///     roster entry (if any) is erased.
///   - SpectateCommand{agent_id}: `ego_forced = ego_spectated = host.forceSpectate(agent_id) &&
///     agent_id == k_ego_agent_id`.
///   - MoveTeamCommand{agent_id, team}:
///     - for an agent without a roster entry, `ego_forced = host.forceTeam(agent_id, team) &&
///       agent_id == k_ego_agent_id`;
///     - for a bot, its entry is erased, `host.kickAgent(agent_id)` runs, and one bot of the
///       same suit is added on `team`.
///   - RecordCommand{action, fidelity}:
///     - k_start gives "recording to <name>" (`replay.start(fidelity, nowUnixSeconds())`), or
///       "recording failed: <what>" when that throws;
///     - k_stop gives "saved <name>" when `replay.stop()` returned a name, else no line.
///     A line is printed as "[<log_tag>] <line>" and sent privately (chat-sanitized) to the
///     sender.
///   - ForfeitCommand: `host.requestForfeit(agent_id)` (result ignored). ReadyCommand:
///     `host.toggleReady(agent_id)`. ForceReadyCommand: `host.forceReady(agent_id)`.
///   - CallVoteCommand, CastVoteCommand: nothing (GameHost runs votes before queuing what they
///     decide).
HostCommandOutcome executeHostCommand(HostCommandTarget& target, PendingCommand const& pending);
```

```cpp
// src/unbound/session/dedicated_server.hpp
/// (runDedicatedServer moved from app/session.hpp, Doxygen unchanged)
void runDedicatedServer(GameMap const* map, ServeSettings serve_settings, std::uint16_t port,
                        MovementConstraint session_constraint, ModeRules mode_rules,
                        std::int32_t ctf_overtime_min, double respawn_delay_s,
                        double spawn_reservation_distance_m, int bots, int bot_team,
                        bool upnp_enabled);
```

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `app/session.hpp` (declarations removed, two comment edits) | `app:session` | 6 today, 5 after (`server_main` drops it) |
| new session headers | new targets | `app:session`, `app:main`, `app:server_main` |
| `host_port_mapping.hpp` (moved) | `app:host_port_mapping` becomes `session:host_port_mapping` | its users are `session.cpp` and `dedicated_server.cpp` |

- Size: 17 files.
  - 3 `git mv`.
  - 7 new: `session_tuning.hpp`, `hosting.{hpp,cpp}`, `host_commands.{hpp,cpp}`, `dedicated_server.{hpp,cpp}`.
  - Edits: `session.cpp`, `session.hpp`, `main.cpp`, `server_main.cpp`, `app/BUILD.bazel`, `session/BUILD.bazel`, `scripts/dependency_rules.txt`.
- This is above the dozen-file guide, because the three renames and the 5-line `session_tuning.hpp` cost almost nothing; the authored work is the `executeHostCommand` contract and two moves.
- Modules: `session`, `app`. About 45 to 60 coder turns.
- `main.cpp` is a large TU, but this plan only adds two include lines there.

### Derived data

None.

### Docs (orchestrator, on landing)

- MAP.md `### session`: add `host_commands.hpp`, `dedicated_server.hpp`, `hosting.hpp`, `session_tuning.hpp`, `host_port_mapping.hpp`.
- MAP.md `app`: the Session bullet drops `host_port_mapping.hpp`. `server_main` is described as `session:dedicated_server` plus `cli_args`.
- Issues `low-26-09-21-11` and `low-26-09-21-07`: "Where" paths `app/host_port_mapping.*` become `session/host_port_mapping.*`.
- Issue 26-11-03-14 is trimmed to the local half (the local executor's mode branch and the local vote answers), its code link now at the local executor, once the tester's `executeHostCommand` mode-path tests land.

## Acceptance criteria

- `src/unbound/session/host_port_mapping.{hpp,cpp}` and `host_port_mapping_test.cc` exist and `src/unbound/app/host_port_mapping*` do not. `git diff -M main` of those three shows only include lines.
- `src/unbound/session/host_commands.hpp` declares `HostCommandTarget`, `HostCommandOutcome` and `executeHostCommand` with the sketch's Doxygen. `addRosterBots` and `rebuildOnActiveMap` are not in the header.
- `src/unbound/session/dedicated_server.hpp` declares `runDedicatedServer`; `src/unbound/session/hosting.hpp` declares `ServeSettings` and `printHostingBanner`; `src/unbound/session/session_tuning.hpp` defines `k_snapshot_hz` and the `static_assert`.
- None of these names is defined in `src/unbound/app/session.cpp` or `session.hpp`.
- `grep -rn 'ISSUE 26-11-03-14' src` prints exactly one line, in `session.cpp`, directly above the local executor's `if (command.mode) {`.
- `bazel query 'rdeps(//..., //src/unbound/app:session)'` no longer lists `//src/unbound/app:server_main`.
- `server_main.cpp` includes no `src/unbound/app/session.hpp`.
- `scripts/dependency_rules.txt` has `session -> overview` and `session -> platform`.
- Each moved body equals its original in `git show main:src/unbound/app/session.cpp`, except the one `k_tick_ns` becoming `k_physics_tick_ns`.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

New `src/unbound/session/host_commands_test.cc`, `cc_test(name = "host_commands_test")` in `src/unbound/session/BUILD.bazel`.
- It needs `data` with the map files for a `ChangeMapCommand` stem (`//maps:all_fpsmaps`, as `server_main` uses).
- It must not depend on `//src/unbound/app:*`.

The harness:
- A `GameHost` on a flat map (`testing:map_fixtures`) with a test-local `Channel` that drops everything (the four virtuals of `net/channel.hpp`), or a `UdpChannel(0)` with the joined-client tests' skip pattern.
- A `replay::RecordingSession` on a fresh temporary directory, `beginMap` called.
- A `HostCommandTarget` over the test's own locals.

Cases:
- **ChangeMapCommand** to a catalogue stem:
  - Without a mode: `world_rebuilt`, not `mode_changed`; `map_stem` equals the stem; `active_map` points at `*owned_map`; the host's world has one body per roster entry.
  - With a mode differing from the running one (the vote path of issue 26-11-03-14): `world_rebuilt` and `mode_changed`. `target.mode_rules` equals `rulesForCommandedMode(mode, configured_rules, ctf_overtime_min)`, and the host's `match().rules` carries that kind.
  - With an unknown stem: no flag set, `map_stem`, `active_map` and `owned_map` unchanged.
- **RestartCommand:** `world_rebuilt` only; `map_stem` unchanged.
- **SetModeCommand:** `world_rebuilt` and `mode_changed`; `mode_rules` as for the map vote.
- **SpawnBotsCommand:**
  - with room for all: the roster grows by `count`, each new entry has a non-zero id that is a body in the host's world;
  - with `roster.size() + count` one over `k_max_bots`: the roster ends at `k_max_bots`;
  - at the cap: unchanged.
- **KickCommand** of a roster bot: its entry is gone and its body is gone. For an id that is not an agent: the roster is unchanged.
- **MoveTeamCommand** of a roster bot to another team: the roster size is unchanged, the old id is gone, one entry with the same suit is on the new team, and that body exists.
- **SpectateCommand** and **MoveTeamCommand** naming an id that is neither `k_ego_agent_id` nor any agent of the host: `ego_forced` and `ego_spectated` are false and the roster is unchanged.
- **RecordCommand:**
  - k_start: the replay session is recording afterwards;
  - k_stop: it is not recording;
  - k_stop when idle: unchanged and no crash.
- **CallVoteCommand / CastVoteCommand:** all flags false, target unchanged.
- After every command, the facts refresh: assert one observable effect of `setCommandSessionFacts` (e.g. a `/bot spawn` past the cap is refused by `runChatCommand` with the updated count, if reachable through GameHost's public API). Otherwise state in the hand-off that it is left to review.

Not tested:
- `printHostingBanner` (console output);
- `runDedicatedServer` (it blocks forever; covered by playtest and the binaries);
- `k_snapshot_hz`'s value;
- the private chat lines' delivery to remote peers.

The moved `host_port_mapping_test` runs unchanged.

## Playtest steps

None (no behaviour change). P-MOD-48 (votes) stays as the check of the local half.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and `scripts/dependency-graph.sh --check`.

1. **`host_port_mapping` and `session_tuning`.**
   - `git mv` the three files, add the two targets, delete the `app` ones.
   - Delete `k_snapshot_hz` and its `static_assert` from `session.cpp`; include both headers.
   - `app:session` deps.
2. **`hosting`.**
   - Move `ServeSettings` and `printHostingBanner`.
   - `session.hpp` includes `session/hosting.hpp`; `session.cpp` includes it.
   - Rules: `session -> platform`.
3. **`host_commands`.**
   - Move the two structs, the two file-local helpers and `executeHostCommand`.
   - Place the ISSUE line at the local executor.
   - `app:session` dep.
4. **`dedicated_server`.**
   - Move `runDedicatedServer` with its Doxygen, the `k_physics_tick_ns` substitution included.
   - Rewrite the `main.cpp` and `server_main.cpp` includes and deps.
   - Edit the `session.hpp` comments.
   - Rules: `session -> overview`.
5. **Tidy.** Drop the includes and deps that are now unused.

Parallel runs:
- Runs alongside the step-split series.
- Not alongside another session-split plan or any plan that edits `session.cpp`, `session.hpp`, `main.cpp`'s include block or `server_main.cpp`.

## Out of scope / follow-ups

- Plans 5 to 9 (PLAN-runway.md).
- `HostCommandTarget` has 14 members, nine of them references into one thread's locals. Plan 7 (host thread) turns the host thread's state into a struct; `HostCommandTarget` could then be a view of it. Decide in plan 7, not here.
- `host_port_mapping` keeps the `unbound::app` namespace. A namespace pass over the session package is a separate, later cleanup (every type `shell` and `session` took from `app` keeps `app::`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (`executeHostCommand` gains its `\pre` and a per-command `\detail`, read against l.776-876.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (None of the first kind.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps. (26-11-03-14, 26-07-03-00, 26-09-21-07, 26-09-21-11 exist; P-MOD-48 exists.)
- [x] No new dependency edge violates MAP.md; no include cycle. (`session -> overview`, `session -> platform`; neither reaches `session`.)
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (17 files, justified above.)
- [x] Simulation invariants in GUIDELINES.md hold. (No sim code.)
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
