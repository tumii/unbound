# PLAN-session-split-3-world-replay: the bot-world, command-rule and replay helpers of `session.cpp` into three session leaves

Status: ready (starts after PLAN-session-split-2-sounds is merged)
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main". Series and developer decisions: PLAN-session-split-0-package.md "Series"; current numbering in PLAN-runway.md.
Concept sources: none (architecture only, no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Series

The old plan 3 ("world and commands": bot world, both command executors, the dedicated server) is cut again after reading the code:

- The local executor (`execute_local_command`, a lambda in `runPhysicsThread`) captures about a dozen of the thread's locals and lambdas, so it moves with the local thread (plan 6).
- The host executor and the dedicated server need the helpers this plan moves first.

The series is now:

| # | Plan | Content |
|---|---|---|
| 0-2 | (merged or ready) | package, feeds, sounds |
| 3 | session-split-3-world-replay (this) | `session_world`, `command_rules`, `session_replay` leaves |
| 4 | session-split-4-host-commands | `executeHostCommand` and `HostCommandTarget`, `runDedicatedServer`, `ServeSettings`, `printHostingBanner`, `host_port_mapping`, `k_snapshot_hz` |
| 5 | session-split-5-request-intake | one request-intake helper for the three roles |
| 6 | session-split-6-local | `runPhysicsThread` with its local command executor |
| 7 | session-split-7-host | `live_spool`, `runHostThread` |
| 8 | session-split-8-client-move | `runClientThread`, `replay_thread`; `app/session.*` deleted |
| 9 | session-split-9-client-receive | the client's message dispatch as state plus function |

This plan is a pure move: bodies keep their text, and the only test-file change is one include line.

## Goal

Three groups of helpers in `src/unbound/app/session.cpp` serve several thread mains but are visible to none of the tests. This plan makes each group its own leaf in `//src/unbound/session`, with the Doxygen the helpers already carry:

- **`session_world`**: placing the bot roster and building worlds from it. Four of these are public in `session.hpp` today, four are private.
- **`command_rules`**: the rules both command executors share (`/mode` rules, `/bot spawn` entries and cap, roster lookup, the slice-wars map fact).
- **`session_replay`**: the replay key and map-start helpers of the recording threads.

Plan 4 (host executor, dedicated server) then moves without dragging private helpers along.

## Scope

- In:
  - New `src/unbound/session/session_world.{hpp,cpp}` (target `:session_world`). Moved:
    - from `session.hpp`/`.cpp`: `resolveBotTeam`, `k_bot_spawn_separation_mm`, `spawnBots`, `makeWorld`;
    - from `session.cpp`'s anonymous namespace: `stemOfMapPath`, `botsOnlyWorld`, `occupiedBy`, `resolvedRoster`, `requestedBotTeam`.
  - New `src/unbound/session/command_rules.{hpp,cpp}` (`:command_rules`). Moved: `mapHostsSliceWars`, `newBotEntries`, `rulesForCommandedMode`, `botLimitLine`, `withinBotCap`, `rosterEntry`.
  - New `src/unbound/session/session_replay.{hpp,cpp}` (`:session_replay`). Moved: `nowUnixSeconds`, `runReplayRequest`, `setClientReplayViewer`, `beginReplayMap`.
  - `session.cpp` and `session.hpp` lose the moved code and include the three headers.
  - BUILD deps; one include line in `session_test.cc`; rules lines `session -> rules`, `session -> server`.
- Out:
  - `executeHostCommand`, `HostCommandTarget`, `HostCommandOutcome`, `addRosterBots`, `rebuildOnActiveMap`, `printHostingBanner`, `runDedicatedServer`, `ServeSettings` (plan 4).
  - `localCommandPlayers` and the local executor (plan 6).
  - `connectRefusalFor`, `joinRefusalText`, `spawnRequestFor`, `worldHasAgent`, `duelSpawnState` (plans 8 and 9).
  - `tutorScoreRow` (plan 6).
  - Any body change, rename or behaviour change.
  - Docs (orchestrator).

## Current state

At `main` bd27cd2, with PLAN-session-split-2-sounds' specified result assumed. Plan 2 deletes `session.cpp` l.107-111 and l.1036-1249, so lines after l.107 shift; the coder finds each block by content.

- `src/unbound/app/session.cpp`, first anonymous namespace (l.82-559):
  - l.213-219 `nowUnixSeconds()`;
  - l.221-245 `runReplayRequest(replay::RecordingSession&, ReplayRequestKind)`, with `\pre replay.beginMap was called`. It calls `sanitizeChatText` (`world/chat.hpp`).
  - l.247-255 `setClientReplayViewer(replay::RecordingSession&, std::uint64_t)`. It compares against `k_unspawned_agent_id` (`net/messages.hpp`).
  - l.257-266 `beginReplayMap(replay::RecordingSession&, std::string const&, char const*)`.
  - Each carries a `\brief`.
- Namespace scope, declared in `session.hpp`:
  - l.565-570 `resolveBotTeam`;
  - l.572-597 `spawnBots`, which uses `selectSpawn` (`rules/spawn_select.hpp`, `rules:spawn_select`), `makeSpawnState` (`rules/spawn_state.hpp`, `rules:spawn_state`), `defaultLoadout` (`unbound/game/loadout.hpp`) and `k_bot_spawn_separation_mm`;
  - l.599-614 `makeWorld`.
  - `session.hpp` l.127-174 declares `resolveBotTeam`, `k_bot_spawn_separation_mm`, `spawnBots`, `makeWorld` with Doxygen.
- Second anonymous namespace (l.616-877), each with a `\brief`:
  - l.635 `stemOfMapPath` (`std::filesystem`);
  - l.640 `mapHostsSliceWars` (`sliceWarsLayoutError`, `rules/slice_wars.hpp`, `rules:slice_wars`);
  - l.644 `botsOnlyWorld`; l.658 `occupiedBy`;
  - l.670 `newBotEntries` (`SpawnBotsCommand`, `server/server_command.hpp`, `server:server_command`; `rotatedBotSuit`, `server/bot_roster.hpp`, `server:bot_roster`);
  - l.682 `rulesForCommandedMode` (`rulesFor`, `unbound/game/game_mode.hpp`);
  - l.694 `resolvedRoster`;
  - l.701 `requestedBotTeam` (`k_max_teams`);
  - l.706 `botLimitLine` (`k_max_bots`, `server/bot_roster.hpp`);
  - l.713 `withinBotCap(entries, present, bool* truncated)`;
  - l.722 `rosterEntry(std::vector<BotEntry>*, agent_id)`.
  - The same namespace keeps `printHostingBanner` (l.621) and l.726-876 (plan 4).
- Use sites (line numbers at bd27cd2):

  | Name | Used at |
  |---|---|
  | `stemOfMapPath` | 931, 2097, 2459 |
  | `mapHostsSliceWars` | 873, 930, 1717, 2096 |
  | `botsOnlyWorld` | 769, 1474 |
  | `occupiedBy` | 756, 1491 |
  | `newBotEntries` | 822, 1542 |
  | `rulesForCommandedMode` | 790, 812, 1515, 1532 |
  | `resolvedRoster` | 770, 906, 1363, 1475, 2077 |
  | `requestedBotTeam` | 903, 1328, 2074 |
  | `botLimitLine` | 824, 1543 |
  | `withinBotCap` | 822, 1542 |
  | `rosterEntry` | 829, 837, 1545, 1557 |
  | `nowUnixSeconds` | 231, 239, 262, 852 |
  | `runReplayRequest` | 2292, 3248 |
  | `setClientReplayViewer` | 2609, 2924 |
  | `beginReplayMap` | 801, 942, 2102, 2459 |

  `resolveBotTeam`, `spawnBots`, `makeWorld` and `k_bot_spawn_separation_mm` are used only in `session.cpp` and `session_test.cc`.
- Tests in `src/unbound/app/session_test.cc`: `MakeWorldTest` (2, l.300-330), `SpawnBotsTest` (8, l.331-513), `ResolveBotTeamTest` (2, l.514-525). No test reaches the private helpers.
- Rules: the `session` block has no `rules` or `server` line; plan 2 adds `physics`. `rules` and `server` reach no `session` label.
- No `docs/issues` file names a moved helper.

## Design

- **Three leaves** in `src/unbound/session/BUILD.bazel`, each `visibility = ["//visibility:public"]`, deps exactly the targets their files include (plus what the compiler or `unused_deps.py` adds):
  - `session_world`: `//src/unbound/rules:spawn_select`, `:spawn_state`; `//src/unbound/server:bot_roster`; `//src/unbound/world`; `//unbound/common:types`, `:units`; `//unbound/game:loadout`, `:game_mode` (`k_max_teams`, if declared there); `//unbound/state:agent`, `:rules`, `:world`.
    - BUILD comment: "# The bodies and worlds a session builds from its bot roster: placement, the ego's first world, the bots-only rebuild shape, and the map stem."
  - `command_rules`: `//src/unbound/rules:slice_wars`; `//src/unbound/server:bot_roster`, `:server_command`; `//src/unbound/world`; `//unbound/game:game_mode`.
    - BUILD comment: "# What both server-command executors (local play, GameHost sessions) share: the /mode rules, /bot spawn entries and cap, roster lookup and the slice-wars map fact."
  - `session_replay`: `//src/unbound/replay:recording_session`; `//src/unbound/shell:session_datums` (`ReplayRequestKind`); `//src/unbound/world:chat`; `//src/unbound/net:messages` (`k_unspawned_agent_id`).
    - BUILD comment: "# The recording threads' replay helpers: the replay key action, the map start, the client viewer and the Unix-seconds stamp."
- **Moved text:**
  - Each moved definition keeps its body text.
  - Each moved declaration keeps its Doxygen, with the additions the sketch marks.
  - The four `session.hpp` declarations move with their Doxygen unchanged.
  - Definitions go in the .cpp, in their `session.cpp` order.
- **`session.cpp`:** delete the moved definitions; include the three headers; no other line changes.
- **`session.hpp`:** delete l.127-174 (the four declarations), and the includes only they used (`rules/spawn_select.hpp` with its "SpawnPoint (spawnBots' initial_occupied)" comment, and others clang-tidy names).
- **BUILD and tests:**
  - `app/BUILD.bazel`: `:session` and `:session_test` gain `//src/unbound/session:session_world`; `:session` also gains `:command_rules` and `:session_replay`. Drop deps `unused_deps.py --check` then reports.
  - `src/unbound/app/session_test.cc`: one added line, `#include "src/unbound/session/session_world.hpp"`.
- **Rules:** `scripts/dependency_rules.txt`, `session` block: `session -> rules`, `session -> server`.

### Public API sketch

```cpp
// src/unbound/session/session_world.hpp
// The bodies and worlds a session builds from its bot roster.

/// (moved from app/session.hpp, Doxygen unchanged)
[[nodiscard]] std::uint8_t resolveBotTeam(int bot_team, std::uint8_t team_count);
/// (moved from app/session.hpp, Doxygen unchanged)
inline constexpr double k_bot_spawn_separation_mm = 2000.0;
/// (moved from app/session.hpp, Doxygen unchanged)
[[nodiscard]] std::vector<PlayerState> spawnBots(GameMap const& map, Slice const& slice,
                                                 MovementConstraint const& constraint,
                                                 std::mt19937& rng,
                                                 std::span<BotEntry const> roster,
                                                 NanosecondI64 spawn_hold,
                                                 std::span<SpawnPoint const> initial_occupied = {});
/// (moved from app/session.hpp, Doxygen unchanged)
[[nodiscard]] WorldState makeWorld(PlayerState const& ego, Slice const& slice,
                                   MovementConstraint const& constraint, GameMap const& map,
                                   std::mt19937& bot_rng, std::span<BotEntry const> roster,
                                   NanosecondI64 spawn_hold);

/// \brief The catalogue stem of a map path: "maps/cave.fpsmap" -> "cave".
/// \detail `std::filesystem::path(path).stem()`: the file name without its last extension; ""
///   for an empty path.
[[nodiscard]] std::string stemOfMapPath(std::string const& path);

/// \brief A bots-only world on `map` for the session's `roster`: the shape every server-side
///   rebuild (`/map`, `/restart`, `/mode`) hands GameHost::changeMap or GameServer::resetWorld.
/// \detail The default Slice, `rules.constraint = constraint`, and spawnBots(map, that slice,
///   constraint, bot_rng, roster, spawn_hold) as its agents, in roster order.
[[nodiscard]] WorldState botsOnlyWorld(GameMap const& map, MovementConstraint const& constraint,
                                       std::mt19937& bot_rng, std::span<BotEntry const> roster,
                                       NanosecondI64 spawn_hold);

/// \brief Every body in `world` as a spawn reservation, so bots added mid-match keep clear of it.
/// \detail One SpawnPoint per agent, in agent order: its position in whole mm and its team.
[[nodiscard]] std::vector<SpawnPoint> occupiedBy(WorldState const& world);

/// \brief `roster` with every entry's requested team resolved against `team_count`
///   (resolveBotTeam): the teams its bodies are placed on. The roster itself keeps the requested
///   teams.
[[nodiscard]] std::vector<BotEntry> resolvedRoster(std::span<BotEntry const> roster,
                                                   std::uint8_t team_count);

/// \brief The config `bot_team` as a requested roster team, clamped to [0, k_max_teams].
[[nodiscard]] std::uint8_t requestedBotTeam(int bot_team);
```

```cpp
// src/unbound/session/command_rules.hpp
// What both server-command executors share.

/// \brief Whether `map` passes the slice-wars layout rule (what `/mode slice_wars` needs):
///   `!sliceWarsLayoutError(map)`.
[[nodiscard]] bool mapHostsSliceWars(GameMap const& map);

/// \brief The roster entries a `/bot spawn` adds, ids still unset: `command.count` entries on
///   `command.team`, each with `command.suit`, or rotatedBotSuit(i) for entry i when it named
///   none. Empty for a count of 0 or less.
[[nodiscard]] std::vector<BotEntry> newBotEntries(SpawnBotsCommand const& command);

/// \brief The rules `/mode` applies: rulesFor(kind) with the configured friendly_fire and
///   flag_return_s kept, and overtime_min = ctf_overtime_min (GameConfig) when kind is k_ctf.
[[nodiscard]] ModeRules rulesForCommandedMode(ModeKind kind, ModeRules const& configured,
                                              std::int32_t ctf_overtime_min);

/// \brief The cap refusal line runChatCommand also uses, for a spawn cut short on execution:
///   "bot limit is <k_max_bots> (<present> present)".
[[nodiscard]] std::string botLimitLine(std::size_t present);

/// \brief `entries` cut to what still fits under k_max_bots beside `present` bots (none when
///   `present >= k_max_bots`); `*truncated` is set to whether any were dropped.
/// \pre truncated is non-null.
[[nodiscard]] std::vector<BotEntry> withinBotCap(std::vector<BotEntry> entries,
                                                 std::size_t present, bool* truncated);

/// \brief The first roster entry whose agent_id is `agent_id`, or `roster->end()`.
/// \pre roster is non-null.
[[nodiscard]] std::vector<BotEntry>::iterator rosterEntry(std::vector<BotEntry>* roster,
                                                          std::uint64_t agent_id);
```

```cpp
// src/unbound/session/session_replay.hpp
// The recording threads' replay helpers.

/// \brief Whole seconds since the Unix epoch (UTC), the wall-clock stamp a replay file's header and
///   name carry; the only clock the replay code sees.
[[nodiscard]] std::int64_t nowUnixSeconds();

/// (moved, Doxygen unchanged, including its \pre)
[[nodiscard]] std::string runReplayRequest(replay::RecordingSession& replay,
                                           ReplayRequestKind kind);

/// (moved, Doxygen unchanged)
void setClientReplayViewer(replay::RecordingSession& replay, std::uint64_t local_id);

/// \brief `replay.beginMap(stem, nowUnixSeconds())`, logging an auto-record file that cannot be
///   created as "[<log_tag>] recording failed: <what>" instead of throwing.
/// \pre log_tag is a non-null, NUL-terminated string.
void beginReplayMap(replay::RecordingSession& replay, std::string const& stem,
                    char const* log_tag);
```

`[[nodiscard]]` is added on the moved private functions that return a value. That is a declaration-only change; their bodies are unchanged.

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `app/session.hpp` (four declarations removed) | `app:session` | 6 |
| three new session headers | new targets | `app:session` (6) plus their tests |

- Size: 12 files: 6 new, `session/BUILD.bazel`, `app/session.cpp`, `app/session.hpp`, `app/BUILD.bazel`, `app/session_test.cc` (one line), `scripts/dependency_rules.txt`. Modules: `session`, `app`. About 35 to 50 coder turns.

### Derived data

None.

### Docs (orchestrator, on landing)

MAP.md `### session`: add `session_world.hpp`, `command_rules.hpp`, `session_replay.hpp` with one-line gists (the BUILD comments).

## Acceptance criteria

- The three headers declare the names of the sketch with its Doxygen. `withinBotCap`, `rosterEntry` and `beginReplayMap` carry their `\pre`.
- No definition of a moved name remains in `src/unbound/app/session.cpp`, and none of the four `session.hpp` declarations remains in `src/unbound/app/session.hpp`. Check with `grep -n` for each name; only call sites appear.
- Each moved body matches its original in `git show main:src/unbound/app/session.cpp` character for character, apart from indentation of the enclosing namespace.
- `scripts/dependency_rules.txt` has `session -> rules` and `session -> server`.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- In the coder's commits, `session_test.cc` changes by exactly the one include line.

## Test contract

Three new test targets in `src/unbound/session/BUILD.bazel`: `session_world_test`, `command_rules_test`, `session_replay_test`.
- None may depend on `//src/unbound/app:*` (assertion 20).
- A `link:` allowlist line is added when a test links `physics:sim`, in the existing pattern.

**Moved suites.**
- `MakeWorldTest`, `SpawnBotsTest` and `ResolveBotTeamTest` move out of `app/session_test.cc` into `session_world_test.cc`, bodies unchanged.
- Copy the helpers they use.
- Drop the include line the coder added to `session_test.cc` once nothing there needs it.

**`session_world`:**
- `stemOfMapPath`:
  - a path with directories and an extension gives the bare name;
  - a bare name without an extension is returned unchanged;
  - only the last extension is removed (`"a.b.fpsmap"` gives `"a.b"`);
  - an empty path gives `""`.
- `botsOnlyWorld`:
  - the world's constraint equals the argument and its slice is the default Slice;
  - the agent count equals the roster size, with no ego;
  - each agent's id and team are its roster entry's;
  - an empty roster gives no agents.
- `occupiedBy`: one point per agent in order, each with the agent's team and its position rounded to whole mm; an empty world gives none.
- `resolvedRoster`:
  - an entry whose team is in [1, team_count] keeps it;
  - team 0 and a team above team_count become 0;
  - the input roster is unchanged;
  - order and ids are kept.
- `requestedBotTeam`: negative gives 0; in range is kept; above `k_max_teams` gives `k_max_teams`. Boundaries: -1, 0, `k_max_teams`, `k_max_teams + 1`.

**`command_rules`:**
- `newBotEntries`:
  - a count of n gives n entries on the command's team with agent_id 0;
  - with a suit, every entry has it;
  - without one, entry i has `rotatedBotSuit(i)`;
  - a count of 0 gives none.
- `rulesForCommandedMode`:
  - for every ModeKind, the result equals `rulesFor(kind)` except friendly_fire and flag_return_s, which are the configured ones;
  - overtime_min is `ctf_overtime_min` for k_ctf and `rulesFor(kind).overtime_min` otherwise.
- `botLimitLine`: the text contains `k_max_bots` and `present` as decimal numbers, in the documented format.
- `withinBotCap`:
  - `present + entries.size() <= k_max_bots` keeps all entries, truncated false;
  - one over keeps `k_max_bots − present`, truncated true;
  - `present == k_max_bots` and `present > k_max_bots` give none, truncated true when entries were non-empty;
  - empty entries give none, truncated false.
- `rosterEntry`: finds the entry with that id; gives `end()` for an absent id and for an empty roster; with duplicate ids, the first.
- `mapHostsSliceWars`:
  - true for a map built to pass `sliceWarsLayoutError` and false for one that fails it;
  - build them the way the existing slice-wars tests do (`rules/slice_wars_test.cc` or the map fixtures);
  - equals `!sliceWarsLayoutError(map).has_value()` for both.

**`session_replay`** (each test on a `replay::RecordingSession` writing to a fresh temporary directory):
- `runReplayRequest(k_toggle_recording)`:
  - when idle, returns a line starting "recording to ", and the session is recording;
  - a second call returns a line starting "saved ", and it is not recording.
- `runReplayRequest(k_save_ring)` with the ring off returns the RecordingSession's own refusal text, unprefixed.
- Every returned line has no control bytes and is at most `k_max_chat_text_bytes` long.
- `beginReplayMap` with `record_on_start` and a directory that cannot be created does not throw, and the session is not recording.
- `setClientReplayViewer`: test only if `RecordingSession` exposes the client viewer publicly; otherwise leave it to the existing client-thread tests and say so in the hand-off.
- `nowUnixSeconds`: not tested (wall clock).

**Do not test:** `k_bot_spawn_separation_mm`'s value, `k_max_bots`'s or `k_max_teams`' values, or the exact random placements.

## Playtest steps

None (no behaviour change).

## Sequencing

Each step builds and passes `tools/run_tests.sh` and `scripts/dependency-graph.sh --check`.

1. **`session_replay`.** New leaf and target; delete the four definitions from `session.cpp`; include the header; `app:session` dep.
2. **`session_world`.**
   - New leaf and target.
   - Delete the four public definitions and the five private ones from `session.cpp`, and the four declarations from `session.hpp`.
   - Add the includes and the `app:session`/`app:session_test` deps, and the `session_test.cc` include line.
   - Rules: `session -> rules`, `session -> server`.
3. **`command_rules`.** New leaf and target; delete the six private definitions; include the header; `app:session` dep.
4. **Tidy.** Drop includes and deps that `session.hpp`, `session.cpp` and `app:session` no longer use.

Parallel runs:
- Runs alongside the step-split series (`physics/` only).
- Not alongside another session-split plan, or any plan editing `session.cpp` l.200-724 or `session.hpp` l.127-174.

## Out of scope / follow-ups

- Plans 4 to 9 (table under "Series").
- `requestedBotTeam` clamps to `k_max_teams`, while `resolveBotTeam` resolves to the running `team_count`. Both exist on purpose (requested versus placed team); no change here.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (`withinBotCap`, `rosterEntry`, `beginReplayMap` gain theirs; `runReplayRequest` keeps its own.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (The added `\detail` sentences were read against the bodies at l.635-724 and l.213-266.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. (`std::filesystem::path::stem` removes only the last extension, the C++ standard's definition.)
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (None of the first kind.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle. (`session -> rules`, `session -> server`; neither reaches `session`.)
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (12 files.)
- [x] Simulation invariants in GUIDELINES.md hold. (No sim code.)
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
