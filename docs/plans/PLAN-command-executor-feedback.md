# PLAN-command-executor-feedback: no silent command failures, one feed line per bot batch, bots on teams the mode has

Status: ready
Pair: low
Backlog source: docs/reports/2026-12-06-debt-critic.md cluster A5 (developer: "plan the cluster A fixes"; on ISSUE 26-09-28-22 (b), developer decision "Fold into one line"). A5 is split in three: `PLAN-chat-commands-skip-cooldown.md`, `PLAN-bot-cap-one-source.md`, this plan; disjoint files, any order.
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Three small gaps in what a command does after the parser accepted it:
a `/kick` or `/team` whose target left between parse and execution says nothing after "kicking X";
`/bot spawn 1 16` floods the event feed with 16 "joined" lines;
and a bot command drained after a `/mode` in the same batch can seat a bot on a team the new mode lacks.
After this plan the sender hears about a failed kick or move, a batch of bots joining one team reads as one feed line, and every bot add resolves its team against the running mode as every rebuild already does.
The two executor headers' docs are corrected (ISSUE 26-11-24-03).

## Scope

- In:
  - Host executor (`session/host_commands.cpp`): a `KickCommand` whose `host.kickAgent` returns false, and a human `MoveTeamCommand` whose `host.forceTeam` returns false, send the sender one private line.
  - Local executor (`session/local_commands.cpp`): a `KickCommand` of an id that is neither the ego nor in the roster, and a `MoveTeamCommand` of an id that is neither in the roster nor an accepted ego move, push the same lines.
  - Both executors' "add bots" place every entry on `resolveBotTeam(entry.team, mode_rules.team_count)` (through `resolvedRoster`) while the roster keeps the requested team (ISSUE 26-11-05-10).
  - Event log (`ui::eventLogFrom`): adjacent `k_team_joined` events of bots, with the same `received_at_ns` and the same destination team, two or more, fold into one line "<N> bots joined <TEAM>".
  - Doc fixes of ISSUE 26-11-24-03 (a) and (b).
  - Closes ISSUE 26-09-28-22 item (b), ISSUE 26-11-05-10, ISSUE 26-11-24-03.
- Out:
  - Items (a) and (c) of 26-09-28-22: `PLAN-bot-cap-one-source.md`.
  - Folding human team joins, or folding across frames (`received_at_ns` differs): not wanted.
  - Any change to the match events themselves or to replays.

## Current state

- `src/unbound/session/host_commands.cpp` (`executeHostCommand`, lines ~144-177): `KickCommand`: `if (host.kickAgent(id))` erase the roster entry, else nothing. `MoveTeamCommand`: a roster bot is erased, kicked and re-added through `addRosterBots(target, {BotEntry{0, team, suit}})`; otherwise `outcome.ego_forced = host.forceTeam(id, team) && id == k_ego_agent_id`, and a false `forceTeam` sends nothing. `addRosterBots` (line 36) calls `spawnBots(..., entries, ...)` with the entries' teams as given. Carries `// ISSUE 26-11-05-10` (line 32). `GameHost::kickAgent` (`server/game_host.hpp:524-529`): false for `k_ego_agent_id` or an unknown id. `GameHost::forceTeam` (lines 564-571): false for a bot, an unknown id, or a team `assignTeam` refuses; it already sends the moved human "you were moved to <name>".
- `src/unbound/session/host_commands.hpp`: contract per command; "add bots" is defined at lines 63-67 as "on their entries' teams as given (not resolved against mode_rules.team_count)"; KickCommand bullet: "when it returns false (no such agent), nothing changes". The ChangeMap paragraph (lines 82-86) has the misplaced parenthetical "(also when the mode equals the running one)" after the no-mode branch and a line break splitting "[<log_tag>]" from "map changed to <stem>". `\todo ISSUE 26-11-24-03` at line 141.
- `src/unbound/session/local_commands.cpp` (lines ~139-170): `KickCommand`: removes a non-ego roster bot, else nothing. `MoveTeamCommand`: roster bot re-added through `addLocalBots`; ego: `server.assignTeam(ego, team)` and on success `ego_forced`, "you were moved to " + `teamDisplayName(team)`; else nothing. `addLocalBots` (line 35) calls `spawnBots` with the entries' teams and `server.assignTeam(id, entry.team)` for a non-zero team. Carries `// ISSUE 26-11-05-10` (line 31). `LocalCommandOutcome::lines` are the server lines for the chat overlay.
- `src/unbound/session/local_commands.hpp:120`: `localCommandReply`'s CallVoteCommand bullet lists "ChangeMap, Kick, Spectate, MoveTeam or SetRuleSetting"; `VoteProposal` (`server/server_command.hpp:109-111`) is `ChangeMapCommand, SetModeCommand, RestartCommand, KickCommand, SpectateCommand, MoveTeamCommand, KickBanCommand, MuteCommand, SetRuleSettingCommand`.
- `src/unbound/session/session_world.hpp`: `resolveBotTeam(int bot_team, team_count)` ("in range means that real team, otherwise teamless"); `resolvedRoster(roster, team_count)` (the roster with every team resolved; the roster itself keeps the requested teams); `spawnBots`'s `\pre` "Every entry's team is already resolved against the running mode". Every rebuild already passes `resolvedRoster(roster, mode_rules.team_count)`.
- `HostCommandTarget::mode_rules` / `LocalCommandTarget::mode_rules` are references the `/mode` branch writes before a later command of the same batch runs (`host_commands.cpp:96-136`), so resolving at add time against `target.mode_rules.team_count` uses the rules in force at execution.
- `src/unbound/ui/session_derivations.hpp:119` `eventLogFrom(events, roster, others, bot_suit_memory, stats, viewer_agent, viewer_team, speed_unit, now_ns, palette)`: one line per event through `ui::eventLogLineFor`; a bot is an agent with no `roster` entry (`session_derivations.hpp:63`: "`others` is this frame's live bots (agents with no roster entry)"). `MatchEventTag{event, received_at_ns}` (`render/session_types.hpp:82`). `k_team_joined`'s single line: [subject], " joined " + team name (`k_team_names`, team 0 "MERC"), k_blank glyph, neutral tone (`ui/event_log.hpp:163-164`). At most `k_event_log_max_visible` (8) lines are shown.
- `MatchEventData` (`unbound/game/match_event.hpp:115`) has no tick; the bots of one `/bot spawn` are added in one executor call and their `k_team_joined` events reach the client together.

## Design

- Host executor:
  - `KickCommand`: `host.kickAgent(id)` false: private line "kick failed: that player has left" to `pending.from_agent`.
  - `MoveTeamCommand`, not a roster bot: `host.forceTeam(id, team)` false: private line "could not move that player to <TEAM>" with `<TEAM>` = `teamDisplayName(team)` (`world/team_palette.hpp`, the same name local play's "you were moved to" line uses).
- Local executor: `KickCommand` of `k_ego_agent_id` or an id not in the roster: `outcome.lines` gets "kick failed: that player has left". `MoveTeamCommand` of an id neither in the roster nor an ego move `assignTeam` accepted: "could not move that player to <TEAM>".
  The two strings are one pair of `inline constexpr std::string_view` constants in `session/command_rules.hpp` (`k_kick_gone_line`) and a function `moveRefusedLine(team)` there, which both executors share (MAP: "command_rules.hpp: what both server-command executors share").
- Both "add bots": place `resolvedRoster(entries, target.mode_rules.team_count)` (bodies and, in local play, the `assignTeam` call use the resolved team); append the entries with their requested teams to the roster.
- Event-log fold in `ui::eventLogFrom` (implementation in `session_derivations.cpp`): walk `events` in their given order; a run of adjacent `MatchEventTag`s that are all `k_team_joined`, all with `winner_team` equal and not `k_spectator_team`, all with one `received_at_ns`, and all with a subject that has no `roster` entry, of length N >= 2, yields one line instead of N: segments `"<N> bots joined <TEAM>"` (one text segment, untinted; TEAM as the single line's team name) and a `k_blank` glyph; tone neutral; aged like the run's first event. A run of 1 stays the ordinary line. Folding happens before the `k_event_log_max_visible` cut, so the folded line takes one slot.
- No wire, replay, snapshot or config change. No new dependency edge (`session -> world`, `session -> server` already exist; `ui` change is inside one target).

### Public API sketch

```cpp
// src/unbound/session/command_rules.hpp  (namespace unbound)

/// \brief The line a kick's sender gets when the target is gone at execution (the host's
///   kickAgent returned false; in local play, an id that is neither the ego nor a roster bot).
inline constexpr std::string_view k_kick_gone_line = "kick failed: that player has left";

/// \brief "could not move that player to <teamDisplayName(team)>": the line a `/team` sender
///   gets when the move fails at execution (the host's forceTeam returned false; in local play, an
///   id that is neither a roster bot nor an ego move assignTeam accepted). Pure.
[[nodiscard]] std::string moveRefusedLine(std::uint8_t team);
```

Changed contracts (Doxygen text written in place):

- `host_commands.hpp`, "add bots": "placing `resolvedRoster(entries, mode_rules.team_count)` with spawnBots(...) (each body on its entry's team resolved against the running mode, as a rebuild does), then `host.addBot` for each body, the minted id written to its entry, and the entry, with its requested team, appended to `roster`".
- `host_commands.hpp`, KickCommand: "...when it returns false (no such agent), nothing changes and the private line `k_kick_gone_line` goes to the sender."
- `host_commands.hpp`, MoveTeamCommand, human branch: "...when forceTeam returns false, the private line `moveRefusedLine(team)` goes to the sender."
- `host_commands.hpp`, ChangeMap paragraph: "With a mode (also when it equals the running one), or without one when the overlay changed `mode_rules.team_count`, `host.resetTeamsForNewMode()` follows and `mode_changed` is set. `world_rebuilt` is set; "[<log_tag>] map changed to <stem>" is printed; then ..." (one line for the printed text).
- `local_commands.hpp`, "Add bots": same resolved-team wording; the ego `assignTeam` call uses the resolved team; KickCommand and MoveTeamCommand bullets gain the line as above (in `outcome.lines`).
- `local_commands.hpp`, `localCommandReply` CallVoteCommand bullet: "the command becomes the vote's proposal (any `VoteProposal` alternative: ChangeMap, SetMode, Restart, Kick, KickBan, Mute, Spectate, MoveTeam or SetRuleSetting)".
- `session_derivations.hpp`, `eventLogFrom` gains the paragraph: "A run of N >= 2 adjacent events in `events` that are all `k_team_joined` with one `winner_team` other than `k_spectator_team`, one `received_at_ns`, and subjects with no `roster` entry (bots) yields one line: the text segment "<N> bots joined <name>" (name as the single k_team_joined line's, `k_team_names`, team 0 "MERC"), untinted, then a k_blank glyph, tone neutral, aged by the run's `received_at_ns`. Such a run of 1, a run mixing humans, teams or arrival times, and every other kind keep one line each. The fold runs before the `k_event_log_max_visible` cut."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `session/command_rules.hpp` (two declarations added) | `//src/unbound/session:command_rules` | 26 |
| `session/host_commands.hpp` (Doxygen) | `//src/unbound/session:host_commands` | 19 |
| `session/local_commands.hpp` (Doxygen) | `//src/unbound/session:local_commands` | 11 |
| `ui/session_derivations.hpp` (Doxygen) | `//src/unbound/ui:session_derivations` | 17 |

Size: 8 changed files (`command_rules.{hpp,cpp}`, `host_commands.{hpp,cpp}`, `local_commands.{hpp,cpp}`, `session_derivations.{hpp,cpp}`) plus `session/BUILD.bazel` if `:command_rules` needs `//src/unbound/world:team_palette`; modules session, ui; about 40 coder turns.

### Derived data

None (no wire, replay, snapshot, config; the match event stream is unchanged).

## Acceptance criteria

- Host: a `KickCommand` of an id with no agent sends the sender exactly `k_kick_gone_line`; a successful kick sends no such line (host_commands test).
- Host: a `MoveTeamCommand` of an unknown id, or of a joiner to a team `assignTeam` refuses, sends the sender `moveRefusedLine(team)`; a roster-bot move and an accepted human move send no such line.
- Local: the same two lines appear in `outcome.lines` for the same classes (ego kick, unknown kick, unknown move, refused ego move); a roster-bot kick and move add none.
- Both executors: `SetModeCommand` to a mode with fewer teams followed, in the same target, by `SpawnBotsCommand{team = a team the new mode lacks}` gives a body on `resolveBotTeam(team, new team_count)` and a roster entry with the requested team; the same for a bot `MoveTeamCommand`.
- `eventLogFrom` folds a same-arrival run of N >= 2 bot joins of one team into one "<N> bots joined <name>" line and keeps every case the paragraph excludes as single lines.
- The four contract texts read as in "Changed contracts"; the `// ISSUE 26-11-05-10` lines and the `\todo ISSUE 26-11-24-03` line are gone; `docs/issues/low-26-11-05-10-...md` and `docs/issues/nit-26-11-24-03-...md` are deleted; item (b) is removed from `docs/issues/low-26-09-28-22-chat-command-polish.md` (the file is deleted when items (a) and (c) are already gone, see `PLAN-bot-cap-one-source.md`).
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

`moveRefusedLine` (`session/command_rules_test.cc`): numbered team: contains `teamDisplayName(team)`; team 0: contains "MERC"'s display name; equals "could not move that player to " + `teamDisplayName(team)`.

Host executor (`session/host_commands_test.cc`, existing fixture):
- Kick of an id that is no agent: one private line to the sender, `k_kick_gone_line` (the existing `KickOfAnIdThatIsNoAgentChangesNothing` changes: still no roster or world change, now one line).
- Kick of a roster bot: no line (keep `KickOfARosterBotRemovesItsEntryAndBody`, add "no line").
- MoveTeam of an id that is no agent: `moveRefusedLine(team)` (update `MoveTeamOfAnIdThatIsNoAgentForcesNothing`).
- Batch: `SetModeCommand` to a mode whose `team_count` is below the requested team, then `SpawnBotsCommand{team}`: the new body's team is `resolveBotTeam(team, team_count)` and the roster entry's team is `team`. Same for a roster bot's `MoveTeamCommand` after the mode change.

Local executor (`session/local_commands_test.cc`): the same classes; `KickOfTheEgoOrAnUnknownIdChangesNothing` and `MoveTeamOfAnUnknownIdDoesNothing` / `MoveTeamOfTheEgoToATeamTheModeLacksDoesNothing` gain the expected line (world and roster still unchanged).

`eventLogFrom` (`ui/session_derivations_test.cc`):
- 16 bot joins of team 1, one `received_at_ns`: one line, text "16 bots joined <name>", last segment a k_blank glyph, tone neutral.
- 2 bot joins: folded ("2 bots joined ..."); 1 bot join: the ordinary line.
- A human (roster entry) between two bot joins: three lines.
- Two bot runs of different teams, adjacent: two folded lines.
- Same team, different `received_at_ns`: not folded.
- Bot joins to `k_spectator_team`: not folded ("spectating" lines).
- 12 bot joins plus 3 kills: 4 lines (the fold takes one slot under the visible cap).

Smoke: `HostCommandsSmokeTest`-style: a `GameHost` with one joiner; queue `/bot spawn 1 4` through the chat path and execute it; the joiner's published event log (through the same `eventLogFrom` the shell calls) shows one "4 bots joined ..." line.

Do not test: the exact wording beyond the documented strings; the order of segments other than the documented one.

## Playtest steps

`P-HUD-59` (next free HUD id; orchestrator copies it):
1. `./play` local play in `ctf`, `/bot spawn 1 16`. Correct: one event-feed line "16 bots joined <team 1's name>". Wrong: 16 lines. Over-corrected: no line.
2. `/bot spawn 2 1`. Correct: the ordinary single "bot_<suit> joined <team 2's name>" line.

The failure lines need a target that leaves between parse and execution, which a human cannot time; the executor tests pin them.

## Sequencing

1. `session/command_rules.{hpp,cpp}`: `k_kick_gone_line`, `moveRefusedLine`; BUILD dep on `//src/unbound/world:team_palette` if not present.
2. `host_commands.cpp`: lines for kick and move; `addRosterBots` resolves; `host_commands.hpp` contract texts (including the ChangeMap paragraph); remove the ISSUE comment and `\todo`.
3. `local_commands.cpp` and `.hpp`: the same; the CallVote bullet; remove the ISSUE comment.
4. `ui/session_derivations.{hpp,cpp}`: the fold.
5. Issue files as in the acceptance criteria.

Each step builds alone. Disjoint from the other two A5 plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`.
- [x] Every number has a source.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; derived data: none.
- [x] Playtest ID free; issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
