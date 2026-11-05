# PLAN-session-split-7b-local-commands: local play's command executor and vote answers as tested functions

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main"; issue `docs/issues/low-26-11-03-14-session-vote-paths-untested.md` ("Done when the local executor's mode branch and the local vote handling are reachable from a test"). Developer, 2026-11-05: plan 7 is a pure move; the local command executor becomes a tested function in this follow-up.
Concept sources: none (no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Local play executes server commands (`/map`, `/restart`, `/mode`, `/bot spawn`, `/kick`, `/spec`, `/team`, `/forfeit`) in a lambda inside `runPhysicsThread`. It answers `/record`, `/ready`, `/vote` and ballots with local-play lines in the middle of the chat block. Neither is reachable from a test, which is issue 26-11-03-14.

This plan gives local play what the GameHost sessions got in plan 4:
- `executeLocalCommand` over a `LocalCommandTarget`, which does the server-side work and returns a `LocalCommandOutcome` the thread reacts to;
- `localCommandReply`, the pure rewrite of a command reply for local play.

What the thread does with each command is unchanged.

## Scope

- In:
  - New `src/unbound/session/local_commands.{hpp,cpp}` (`:local_commands`):
    - `LocalCommandTarget`, `LocalCommandOutcome`, `executeLocalCommand`, `localCommandReply`;
    - file-local `addLocalBots`, the former `add_local_bots` lambda.
  - `src/unbound/session/local_session.cpp`:
    - `execute_local_command` becomes a thin lambda that applies the outcome;
    - `rebuild_local_world` keeps only its view, client and sound part (renamed `refresh_after_rebuild`);
    - `add_local_bots` and `force_local_move` go;
    - the chat block calls `localCommandReply`.
  - The `// ISSUE 26-11-03-14` line is deleted when the tester's tests land, and the orchestrator deletes the issue.
- Out:
  - Fixing issue 26-11-05-10 (see follow-ups).
  - The respawn, team, suicide and voice paths of the thread.
  - Any change to what a command does, to the lines' text, or to the order of server calls.
  - The host executor.

## Current state

At `main` 728dd9a (session-split 0 to 7 merged). `src/unbound/session/local_session.cpp` has 841 lines.

- **Locals the executor uses**, in `runPhysicsThread`:
  - `owned_map` (l.151), `active_map` (l.152), `loaded_map_name` (l.156);
  - `bot_rng` (l.171), `bot_roster` (l.172), `configured_rules` (l.174);
  - `forced_team_moves` and `mode_changes` (l.175-176), both used only by the executor;
  - `server` (l.205), `session_constraint` (l.223), `session_team` (l.233), `watching_by_choice` (l.239);
  - `bot_spawn_hold` (l.148) and the parameter `ctf_overtime_min`.
- **Lambdas:**
  - `local_server_line(text)` (l.312) publishes a `k_server_chat_agent_id` line. It is also used at l.483 and l.510 (respawn refusal, forfeit refusal on a team request).
  - `rebuild_local_world` (l.316-332), used only at l.369, 375, 384:
    - `server.resetWorld(*active_map, botsOnlyWorld(*active_map, session_constraint, bot_rng, resolvedRoster(bot_roster, mode_rules.team_count), bot_spawn_hold))`;
    - then `session_view.resetRounds()`, `clearMatchSummaries()`, `scheduled_explosions.clear()`, `kill_positions.clear()`, `if (k_networked) rebuild_client()`;
    - then `session_view.setWorld(rendered_world(), k_ego_agent_id, Vec3i{}, current_bodiless_kind(), session_team)`, `setPresentation(...)`, `setSession(SessionInfo{!session_constraint.clamped(), respawn_delay_s, 0.0, loaded_map_name}, mode_rules.team_count)`.
  - `add_local_bots(entries)` (l.333-342), used only at l.388, 408: spawnBots against `occupiedBy(server.state())`, `server.addAgent`, `assignTeam` when the team is not 0 (its result discarded), append to `bot_roster`.
  - `force_local_move(line)` (l.343-347), used only at l.400, 412: `session_team = server.teamOf(k_ego_agent_id)`, `setForcedTeamMoves(++forced_team_moves)`, `local_server_line(line)`.
  - `execute_local_command` (l.348-421), called once at l.605 for each drained `pending_commands` entry. Its branches:

    | Command | What it does |
    |---|---|
    | ChangeMap, success | load; set `owned_map`, `active_map`, `loaded_map_name = mapPathForStem(stem)`. With a mode, behind `// ISSUE 26-11-03-14` at l.359: `mode_rules = rulesForCommandedMode(...)`, `server.setModeRules`, `server.assignSpectator(ego)`, `session_team = k_spectator_team`, `watching_by_choice = false`, `setModeChanges(++mode_changes)`. Then `rebuild_local_world()` and `printf("[session] map changed to %s\n")`. |
    | ChangeMap, failure | the line "failed to load <stem>: <what>". The host executor's wording differs. |
    | Restart | rebuild. |
    | SetMode | the mode block, then rebuild. |
    | SpawnBots | add `withinBotCap(newBotEntries(c), roster size, &truncated)`; when truncated, the line `botLimitLine(present)`. |
    | Kick | a roster bot that is not the ego: `removeAgent`, erase its entry. |
    | Spectate | the ego only: `assignSpectator`, `watching_by_choice = true`, `force_local_move("you were moved to spectators")`. |
    | MoveTeam | a roster bot: erase its entry, `removeAgent`, add one bot of the same suit on the team. The ego: if `assignTeam` succeeds, `watching_by_choice = false`, `force_local_move("you were moved to " + teamDisplayName(team))`. |
    | Forfeit | when `server.forfeit` fails, the line `k_forfeit_refused_line`. |
    | Others | no branch. |

- **Chat block** (l.536-585). For a `CommandReply`, it rewrites `reply` before posting its lines and queuing its command:
  - Record: lines `{"local play does not record"}`, no command;
  - Ready and ForceReady: `{"local play starts without ready"}`, no command;
  - CallVote: `{"vote passed: " + question}`, and the command becomes the proposal (`std::visit` to `ServerCommand`);
  - CastVote: `{"no vote is running"}`, no command;
  - any other command, or none: unchanged.
- **Server contracts** (`server/game_server.hpp`):
  - `assignTeam` returns false on refusal, and a changed assignment removes the body (l.413-419);
  - `GameServer` is constructible directly from a map and a world (the local thread does).
- **Test precedent:** `session/host_commands_test.cc` uses `data = ["//maps:all_fpsmaps"]` and the stem `"cave"` for a loadable map.

## Design

- **`executeLocalCommand`** does every server- and target-side step, in the original order. The thread applies the outcome in a fixed order: mode effects, then the view rebuild, then the forced move, then the lines. That reproduces today's sequence:
  - in the mode branch, `session_team` and `watching_by_choice` change before `setWorld` reads them;
  - in a forced move, `watching_by_choice` and `session_team` change before the line is posted.
  - The only shift: "[session] map changed to <stem>" is printed before the view rebuild instead of after it (console only).
- **`local_session.cpp`:**
  - Add `LocalCommandTarget command_target{server, bot_roster, owned_map, active_map, loaded_map_name, mode_rules, configured_rules, ctf_overtime_min, session_constraint, bot_rng, bot_spawn_hold};` after `server` and every referenced local exist (after l.223).
  - `rebuild_local_world` becomes `refresh_after_rebuild`, its body without the `server.resetWorld(...)` statement.
  - Delete `add_local_bots` and `force_local_move`.
  - `execute_local_command` becomes:
    ```cpp
    auto const execute_local_command = [&](ServerCommand const& server_command) {
        LocalCommandOutcome const outcome = executeLocalCommand(command_target, server_command);
        if (outcome.mode_changed) {
            session_team = k_spectator_team;
            watching_by_choice = false;
            session_view.setModeChanges(++mode_changes);
        }
        if (outcome.world_rebuilt) refresh_after_rebuild();
        if (outcome.ego_forced) {
            watching_by_choice = outcome.ego_watching;
            session_team = server.teamOf(k_ego_agent_id);
            session_view.setForcedTeamMoves(++forced_team_moves);
        }
        for (std::string const& line : outcome.lines) local_server_line(line);
    };
    ```
  - The chat block's four-way rewrite becomes `CommandReply const local_reply = localCommandReply(std::move(*reply));`, followed by the same posting of `local_reply.lines` and queuing of `local_reply.command`.
  - The `// ISSUE 26-11-03-14` line is not copied into `local_commands.cpp`; the tester's commit deletes the issue file (the coder deletes the line).
- **`local_commands.cpp`:** the branch bodies keep their statements with the thread locals replaced by `target.` members. Statements on thread-only state become outcome fields, exactly as the table in the sketch states.
- **BUILD:** `local_commands`, deps exactly its includes:
  - `:command_rules`, `:session_feed` (`mapPathForStem`), `:session_world`;
  - `//src/unbound/platform:paths`;
  - `//src/unbound/server:bot_roster`, `:chat_commands`, `:game_server`, `:server_command`;
  - `//src/unbound/world`, `:team_palette` (`teamDisplayName`);
  - `//unbound/game:game_mode`, `//unbound/state:rules`, `:world`.
  - BUILD comment: "# Local play's server-command executor and its local answers to /record, /ready and votes."
  - `local_session` gains `:local_commands`. No new rules line.

### Public API sketch

```cpp
// src/unbound/session/local_commands.hpp
// Local play's server commands: the executor over the in-process GameServer, and the local
// answers to commands local play does not run.

/// \brief Everything of local play's thread that a server command may read or change. Every
///   reference member outlives the call; `active_map` points at `*owned_map` or at the map the
///   thread was started on.
struct LocalCommandTarget {
    GameServer& server;
    std::vector<BotEntry>& roster;          ///< the session's bot roster, requested teams
    std::optional<GameMap>& owned_map;      ///< the copy a `/map` loaded, if any
    GameMap const*& active_map;             ///< the map bodies are placed on
    std::string& loaded_map_name;           ///< the active map's catalogue path (SessionInfo)
    ModeRules& mode_rules;                  ///< the running rules
    ModeRules const& configured_rules;      ///< the rules the session was started with
    std::int32_t ctf_overtime_min;          ///< GameConfig::ctf_overtime_min
    MovementConstraint const& constraint;   ///< the session clamp bots are placed under
    std::mt19937& bot_rng;
    NanosecondI64 spawn_hold;               ///< every new bot's spawn hold
};

/// \brief What one local command did that the thread must react to, applied in field order.
struct LocalCommandOutcome {
    bool mode_changed = false;   ///< the mode rules changed and the ego was made a spectator
    bool world_rebuilt = false;  ///< `server.resetWorld` ran with a bots-only world
    bool ego_forced = false;     ///< `/spec` or `/team` moved k_ego_agent_id
    bool ego_watching = false;   ///< with ego_forced: the ego now watches by choice
    std::vector<std::string> lines;  ///< server lines for the chat overlay, in order
};

/// \brief Executes one command against local play's in-process server.
/// \pre target.active_map is non-null.
/// \detail "Rebuild" means `server.resetWorld(*active_map, botsOnlyWorld(*active_map,
///   constraint, bot_rng, resolvedRoster(roster, mode_rules.team_count), spawn_hold))` and
///   `world_rebuilt`. "Mode" means `mode_rules = rulesForCommandedMode(kind, configured_rules,
///   ctf_overtime_min)`, `server.setModeRules(mode_rules)`, `server.assignSpectator(
///   k_ego_agent_id)` and `mode_changed`. "Add bots" means placing `entries` with
///   spawnBots(*active_map, Slice{}, constraint, bot_rng, entries, spawn_hold,
///   occupiedBy(server.state())), then `server.addAgent` for each body, `server.assignTeam(id,
///   team)` when the entry's team is not 0 (its result ignored), and appending the entry with
///   its new id to `roster`.
///   - ChangeMapCommand{stem, mode}: loads `resolveRuntimePath(mapPathForStem(stem))`.
///     - On success: `owned_map` holds it, `active_map` points at it, `loaded_map_name =
///       mapPathForStem(stem)`. With a mode, the mode steps. Then rebuild, and "[session] map
///       changed to <stem>" is printed.
///     - On a load failure: only the line "failed to load <stem>: <what>"; nothing else changes.
///   - RestartCommand: rebuild.
///   - SetModeCommand{kind}: the mode steps, then rebuild.
///   - SpawnBotsCommand: add bots for `withinBotCap(newBotEntries(command), roster.size())`. When
///     any entry was cut, the line `botLimitLine(<roster size before>)`.
///   - KickCommand{agent_id}: for an id with a roster entry that is not k_ego_agent_id,
///     `server.removeAgent(agent_id)` and the entry is erased; otherwise nothing.
///   - SpectateCommand{agent_id}: for k_ego_agent_id, `server.assignSpectator`, and `ego_forced`
///     with `ego_watching` true and the line "you were moved to spectators"; otherwise nothing.
///   - MoveTeamCommand{agent_id, team}:
///     - for a roster bot, its entry is erased, `server.removeAgent(agent_id)` runs, and one bot
///       of the same suit is added on `team`;
///     - for k_ego_agent_id, when `server.assignTeam(k_ego_agent_id, team)` returns true,
///       `ego_forced` with `ego_watching` false and the line "you were moved to " +
///       teamDisplayName(team);
///     - otherwise nothing.
///   - ForfeitCommand{agent_id}: when `server.forfeit(agent_id)` returns false, the line
///     k_forfeit_refused_line.
///   - Every other command (record, ready, force ready, call vote, cast vote): nothing.
///     localCommandReply keeps them from being queued.
[[nodiscard]] LocalCommandOutcome executeLocalCommand(LocalCommandTarget& target,
                                                      ServerCommand const& command);

/// \brief `reply` as local play answers it. Local play has no recording, no ready check and no
///   other voter:
///   - RecordCommand: lines {"local play does not record"}, no command.
///   - ReadyCommand or ForceReadyCommand: lines {"local play starts without ready"}, no
///     command.
///   - CallVoteCommand: lines {"vote passed: " + question}, and the command becomes the vote's
///     proposal (the same ChangeMap, Kick, Spectate or MoveTeam command).
///   - CastVoteCommand: lines {"no vote is running"}, no command.
///   - Any other command, or none: `reply` unchanged.
///   Pure.
[[nodiscard]] CommandReply localCommandReply(CommandReply reply);
```

### Blast radius

- `local_commands.hpp` is new; its user is `session:local_session`, whose rdeps are `app:main`, `session:local_session_test` and the two `dist` targets.
- Size: 4 coder files (`local_commands.hpp`, `local_commands.cpp`, `local_session.cpp`, `src/unbound/session/BUILD.bazel`). Module: `session`. About 30 to 40 coder turns.

### Derived data

None.

### Docs (orchestrator, on landing)

- MAP.md `### session`: add `local_commands.hpp`.
- Delete issue 26-11-03-14 once the tests below land.
- Issue 26-11-05-10: add the local path (`addLocalBots` in `session/local_commands.cpp`) to its "Where".

## Acceptance criteria

- `local_commands.hpp` declares the sketch's names with its Doxygen.
- `local_session.cpp` has no `add_local_bots`, `force_local_move` or `rebuild_local_world`. Its `execute_local_command` is the lambda of the Design, and its chat block calls `localCommandReply` once.
- `grep -rn 'ISSUE 26-11-03-14' src` prints nothing, and `docs/issues/low-26-11-03-14-session-vote-paths-untested.md` is deleted.
- `executeLocalCommand`'s branches make the server and target calls of the original lambda in the same order. The reviewer compares with `git show main:src/unbound/session/local_session.cpp` l.348-421.
- `bazel build //...`, `tools/run_tests.sh` (`local_session_test` unchanged), `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

New `src/unbound/session/local_commands_test.cc`, `cc_test(name = "local_commands_test", data = ["//maps:all_fpsmaps"], ...)`, with the stem `"cave"` as in `host_commands_test`.

The harness: a `GameServer` built from a flat map (`testing:map_fixtures`) and `makeWorld` with a small roster, then `server.assignSpectator(k_ego_agent_id)` as the thread does; a `LocalCommandTarget` over the test's locals.

- **executeLocalCommand:**
  - ChangeMapCommand to `"cave"`, no mode:
    - `world_rebuilt` only;
    - `loaded_map_name == mapPathForStem("cave")`, `active_map == &*owned_map`;
    - the server's world has exactly the roster's bots;
    - no lines.
  - ChangeMapCommand to `"cave"` with a mode different from the running one (the vote-with-mode path of 26-11-03-14):
    - `mode_changed` and `world_rebuilt`;
    - `target.mode_rules` equals `rulesForCommandedMode(mode, configured_rules, ctf_overtime_min)`, and `server.modeRules().kind` is that mode;
    - the ego is a spectator (`server.teamOf(k_ego_agent_id) == k_spectator_team`).
  - ChangeMapCommand to an unknown stem: no flags; one line that starts "failed to load <stem>"; `owned_map`, `active_map`, `loaded_map_name` unchanged.
  - RestartCommand: `world_rebuilt` only.
  - SetModeCommand: `mode_changed` and `world_rebuilt`, with the rules as above.
  - SpawnBotsCommand:
    - with room: the roster grows by the count, each new entry's id is a body in the server's world;
    - one over `k_max_bots`: the roster ends at `k_max_bots`, and the one line is `botLimitLine(<size before>)`.
  - KickCommand: of a roster bot, its body and entry are gone; of k_ego_agent_id or an unknown id, nothing changes.
  - SpectateCommand of k_ego_agent_id: `ego_forced`, `ego_watching`, one line "you were moved to spectators", the ego a spectator. Of another id: nothing.
  - MoveTeamCommand:
    - of a roster bot: the roster size is unchanged, the old id is gone, one entry of the same suit is on the new team;
    - of k_ego_agent_id to a team the running mode has: `ego_forced`, not `ego_watching`, the line "you were moved to " + `teamDisplayName(team)`;
    - of k_ego_agent_id to a team the mode lacks (`assignTeam` refuses): nothing.
  - ForfeitCommand when not a duelist (`server.forfeit` refuses): the one line `k_forfeit_refused_line`.
  - RecordCommand, ReadyCommand, ForceReadyCommand, CallVoteCommand, CastVoteCommand: all flags false, no lines, target unchanged.
- **localCommandReply** (the local vote handling of 26-11-03-14):
  - Record: lines {"local play does not record"}, no command.
  - Ready and ForceReady: {"local play starts without ready"}, no command.
  - CallVote with a ChangeMapCommand proposal: one line "vote passed: " + question, and the command equals that proposal. Same for a KickCommand proposal.
  - CastVote: {"no vote is running"}, no command.
  - A reply with another command (e.g. RestartCommand) and lines: unchanged.
  - A reply with no command: unchanged.
- **Smoke:** the existing `local_session_test` suites must pass unchanged. One new thread-level case is not required; the reviewer checks the outcome-application order against the Design.
- Do not test: console output, `k_max_bots`'s value, random bot placements.

## Playtest steps

None new. P-MOD-48 (votes) stays as the end-to-end check.

## Sequencing

1. Add `local_commands.hpp`/`.cpp` and the target with `executeLocalCommand`, `localCommandReply` and `addLocalBots`. Builds; nothing uses them yet.
2. `local_session.cpp`:
   - construct `command_target`;
   - replace `execute_local_command`'s body, and reduce `rebuild_local_world` to `refresh_after_rebuild`;
   - delete `add_local_bots` and `force_local_move`;
   - the chat block uses `localCommandReply`;
   - delete the `ISSUE 26-11-03-14` line.
   - `tools/run_tests.sh`.

Parallel runs:
- Runs alongside PLAN-session-split-8-host, which edits only `app/session.cpp` and `session.hpp` and new host files.
- Not alongside any other plan that edits `local_session.cpp`.

## Out of scope / follow-ups

- **Issue 26-11-05-10** (after a `/mode` in the same drained batch, an added bot may sit on a team the new mode lacks). After this plan both add-bots paths are public-adjacent (`addRosterBots` in `host_commands.cpp`, `addLocalBots` in `local_commands.cpp`), so its fix is one small plan: resolve each entry's team with `resolveBotTeam(team, mode_rules.team_count)` in both, plus one test each. It is a behaviour change, so it is not folded in here.
- Plans 8 to 10 (PLAN-runway.md).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Branch table read at l.348-421 of 728dd9a; the outcome order was checked per command against the original statement order, see Design.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps. (26-11-03-14, 26-11-05-10 exist; P-MOD-48 exists.)
- [x] No new dependency edge violates MAP.md; no include cycle. (Intra-package; edges exist.)
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
