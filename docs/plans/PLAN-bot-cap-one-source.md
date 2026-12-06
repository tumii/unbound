# PLAN-bot-cap-one-source: one bot cap, one team-playable rule, honest command wording

Status: ready
Pair: low
Backlog source: docs/reports/2026-12-06-debt-critic.md cluster A5 (developer: "plan the cluster A fixes"; on ISSUE 26-09-28-22 (a), developer decision "Unify in game/"). A5 is split in three: `PLAN-chat-commands-skip-cooldown.md`, this plan, `PLAN-command-executor-feedback.md`; disjoint files, any order.
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The bot cap has two sources today (`k_max_bots` in `server/bot_roster.hpp` and the literal 32 in the config `bots` range), and the rule "may a player be on this team under this mode" has two copies (`ui/join_flow.hpp` `teamPlayable`, `server/chat_commands.cpp` `teamPlayableUnder`).
After this plan each lives once, in a `game/` leaf every consumer may read, and the bot-cap refusal no longer calls queued bots "present".
The help line's "10 min" is tied to the kickban constant by a compile-time check.

## Scope

- In:
  - New leaf `unbound/game/bot_limit.hpp` holding `k_max_bots`; `server/bot_roster.hpp` stops defining it and includes the leaf; the config `bots` range's upper bound reads it.
  - New leaf `unbound/game/team_playable.hpp` holding `teamPlayable`; `ui/join_flow.hpp` drops its copy and re-exports the shared one into `unbound::ui`; `server/chat_commands.cpp` drops `teamPlayableUnder` and calls the shared one.
  - The `/bot spawn` cap refusal text: "bot limit is <k_max_bots> (<bot_count> present or queued)".
  - `static_assert(k_kickban_duration_s == 600)` beside `k_chat_command_help` in `server/chat_commands.hpp` (ISSUE 26-11-24-02), moved from `chat_commands.cpp`.
  - Closes ISSUE 26-09-28-22 items (a) and (c); (c) is already met by existing tests (see Current state).
- Out:
  - Item (b) of 26-09-28-22 and ISSUE 26-11-05-10, 26-11-24-03: `PLAN-command-executor-feedback.md`.
  - `rules/match.cpp`'s own `AssignTeam` team check (the third copy of the rule, `rules/match.hpp` line ~391): follow-up, not touched here (it is the authoritative match rule and is reached by every session; moving it is its own small plan).
  - Changing the cap value or `k_max_bot_spawn_per_command`.

## Current state

- `src/unbound/server/bot_roster.hpp` (`//src/unbound/server:bot_roster`, 69 dependents), namespace `unbound`: `inline constexpr std::size_t k_max_bots = 32;` ("the `bots` config field's upper bound"), `k_max_bot_spawn_per_command = 16`, `BotEntry`. `k_max_bots` has 40 uses outside the header.
- `src/unbound/config/game_config_fields.cpp:597`: `{"bots", ConfigSection::k_server, IntField{&GameConfig::bots, 0, 32}}` (target `//src/unbound/config:config`). `config -> game` is allowed (`scripts/dependency_rules.txt:1034`); config may not depend on server.
- `src/unbound/ui/join_flow.hpp:64`: `[[nodiscard]] constexpr bool teamPlayable(std::uint8_t team_id, std::uint8_t team_count)` in `unbound::ui` (spectator sentinel never; team_count 0: only team 0; else 1..team_count). Callers: `ui/join_flow.hpp`, `ui/funnel_panels.hpp:185`, `shell/funnel.cpp:136, 356` (as `ui::teamPlayable`), 9 call sites outside join_flow.hpp in all.
- `src/unbound/server/chat_commands.cpp:81`: `bool teamPlayableUnder(std::uint32_t team, std::uint8_t team_count)`, same rule over a 32-bit team (a parsed `/bot spawn` or `/team` number may exceed 255). Called at line 308 and by the `/team` parse.
- `chat_commands.cpp:314-318`: `context.bot_count + *count > k_max_bots` refuses with "bot limit is 32 (<bot_count> present)". `context.bot_count` is `m_command_bot_count + latched_bots` (`game_host.cpp:395-411`: roster size plus the counts of queued, unexecuted `SpawnBotsCommand`s), so "present" overstates. Contract text in `chat_commands.hpp:226-229`. Carries `// ISSUE 26-09-28-22`.
- `src/unbound/server/chat_commands.hpp:84-85`: `/// \todo ISSUE 26-11-24-02 ...` above `k_chat_command_help` (23 entries; the kickban line reads "/kickban <player>  kick, banned 10 min"). `k_kickban_duration_s = 600` is in `server/server_command.hpp:48`, which `chat_commands.hpp` includes. The existing `static_assert(k_kickban_duration_s == 600)` sits in `chat_commands.cpp` next to the "kickbanning <name> for 10 min" reply.
- `unbound/game/game_mode.hpp:114`: `k_spectator_team = 255` (`//unbound/game:game_mode`, 1047 dependents, not edited). `//unbound/game` reaches nothing in `//src` and depends only on `//unbound/common` (`unbound/game/BUILD.bazel` header).
- ISSUE 26-09-28-22 (c) asks for tests of the session executor (roster persistence, `/team <bot>` replacement, kick removing a roster entry) and the client's same-map Welcome rule. They exist: `session/host_commands_test.cc` (`KickOfARosterBotRemovesItsEntryAndBody`, `MoveTeamOfARosterBotReplacesItOnTheNewTeam`, `SetModeKeepsEveryBotsRequestedTeam`, ...), `session/local_commands_test.cc` (the same set), `session/joiner_link_test.cc` (`KeepsWorldOnlyWithoutReconnectOrMapChange`, `NewerWelcomeOfSameGenerationKeepsWorld`, ...).

## Design

- `unbound/game/bot_limit.hpp`, `cc_library(name = "bot_limit", hdrs = ["bot_limit.hpp"])` in `unbound/game/BUILD.bazel`, no deps. Namespace `unbound`. The definition moves verbatim (same name, type and value), so the 40 users compile unchanged through `bot_roster.hpp`'s new include.
- `unbound/game/team_playable.hpp`, `cc_library(name = "team_playable", hdrs = ["team_playable.hpp"], deps = [":game_mode"])`. Namespace `unbound`.
- `ui/join_flow.hpp`: delete the `teamPlayable` definition, `#include "unbound/game/team_playable.hpp"`, and inside `namespace unbound::ui` add `using unbound::teamPlayable;` so every `ui::teamPlayable` caller compiles unchanged. `//src/unbound/ui:join_flow` gains the dep `//unbound/game:team_playable`.
- `server/chat_commands.cpp`: delete `teamPlayableUnder`, call `teamPlayable`; `//src/unbound/server:chat_commands` gains the dep.
- `config/game_config_fields.cpp`: `IntField{&GameConfig::bots, 0, static_cast<int>(k_max_bots)}`; `//src/unbound/config:config` gains `//unbound/game:bot_limit`.
- Wording: refusal "bot limit is <k_max_bots> (<bot_count> present or queued)". `CommandContext::bot_count`'s field comment (`chat_commands.hpp:40`) says "bots in the roster plus bots queued by commands not yet executed".
- New edges: config -> game (allowed), ui -> game (allowed, `dependency_rules.txt:728`), server -> game (allowed). No cycle: the game leaves depend on game/common only.

### Public API sketch

```cpp
// unbound/game/bot_limit.hpp  (namespace unbound)

/// \brief Most bots a session's roster may hold: the `bots` config field's upper bound, the
///   `/bot spawn` cap and the executors' withinBotCap bound.
inline constexpr std::size_t k_max_bots = 32;
```

```cpp
// unbound/game/team_playable.hpp  (namespace unbound)

/// \brief Whether a player may be played on `team` under a mode with `team_count` teams.
/// \detail The spectator sentinel (k_spectator_team) never; with team_count == 0 (a mode without
///   teams) team 0 only; otherwise exactly 1..team_count (team 0, MERC, is not a choice in a mode
///   with teams). `team` is 32-bit so a parsed command number above 255 is refused rather than
///   wrapped: teamPlayable(257, 2) is false. Pure.
[[nodiscard]] constexpr bool teamPlayable(std::uint32_t team, std::uint8_t team_count);
```

`chat_commands.hpp` bot bullet, changed text: "bot_count + count > k_max_bots: "bot limit is <k_max_bots> (<bot_count> present or queued)"".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/game/bot_limit.hpp` (new) | `//unbound/game:bot_limit` | 0 today |
| `unbound/game/team_playable.hpp` (new) | `//unbound/game:team_playable` | 0 today |
| `server/bot_roster.hpp` (definition moved, include added) | `//src/unbound/server:bot_roster` | 69 |
| `server/chat_commands.hpp` (Doxygen, static_assert) | `//src/unbound/server:chat_commands` | 63 |
| `ui/join_flow.hpp` (definition replaced by a using) | `//src/unbound/ui:join_flow` | 37 |

`game_mode.hpp` (1047) is not edited. `config/game_config_fields.cpp` is a source file (relinks `:config`'s users, no header change).
Size: 10 changed files (2 new headers, `unbound/game/BUILD.bazel`, `bot_roster.hpp`, `chat_commands.{hpp,cpp}`, `server/BUILD.bazel`, `game_config_fields.cpp`, `config/BUILD.bazel`, `join_flow.hpp`, `ui/BUILD.bazel`); modules game, server, config, ui; about 30 coder turns. Every edit is API-stable, so the step order below keeps the tree green.

### Derived data

None. The cap value, the config schema's `bots` range (0..32) and `GET /schema` output are unchanged.

## Acceptance criteria

- `k_max_bots` is defined once (`grep -rn "k_max_bots =" src unbound` shows only `unbound/game/bot_limit.hpp`); `game_config_fields.cpp` names `k_max_bots` for the `bots` range and contains no literal 32 for it.
- `teamPlayable` is defined once (`unbound/game/team_playable.hpp`); `teamPlayableUnder` no longer exists; `ui/join_flow.hpp` has a using-declaration, no definition.
- The `/bot spawn` cap refusal reads "bot limit is <k_max_bots> (<bot_count> present or queued)" (chat_commands test), and `chat_commands.hpp` says so.
- `chat_commands.hpp` has `static_assert(k_kickban_duration_s == 600)` directly beside `k_chat_command_help`, `chat_commands.cpp` no longer has it, and the `\todo ISSUE 26-11-24-02` line is gone.
- ISSUE 26-09-28-22's items (a) and (c) are removed from its file (the file stays while item (b) is open; whichever of this plan and `PLAN-command-executor-feedback.md` merges second deletes the file and its remaining links). `docs/issues/nit-26-11-24-02-kickban-help-duration.md` is deleted. The `// ISSUE 26-09-28-22` line at `chat_commands.cpp:314` is removed.
- `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check` pass.

## Test contract

`teamPlayable` (`unbound/game/team_playable_test.cc`, new, `cc_test` in `unbound/game/BUILD.bazel`):
- team_count 0: team 0 true; 1 false; `k_spectator_team` false.
- team_count 2: 0 false, 1 true, 2 true, 3 false, `k_spectator_team` false, 257 false (no wrap to 1).
- team_count `k_max_teams`: `k_max_teams` true, `k_max_teams + 1` false.
- `static_assert` usability: `teamPlayable` is usable in a constant expression.

Config: the `bots` field's maximum equals `k_max_bots` (read through the descriptor table or `GET /schema`'s bounds, whichever `config/game_config_test.cc` already uses for other ranges); a `bots = <k_max_bots + 1>` line is refused or clamped exactly as before (assert the existing outcome class, not a new one).

Chat parser (`server/chat_commands_test.cc`): with `bot_count = k_max_bots - 1` and count 2 the reply is "bot limit is <k_max_bots> (<k_max_bots - 1> present or queued)"; with `bot_count + count == k_max_bots` the spawn is accepted. A `/bot spawn` on team 257 in a two-team mode is refused with the no-team line (no wrap).

ui (`ui/join_flow_test.cc` or wherever `teamPlayable` is tested today): keep the existing cases passing through `ui::teamPlayable`; do not duplicate the `game/` test.

Smoke: none beyond the parser test; the change is a move.

Do not test: the value 32 itself; that a header includes another.

## Playtest steps

None (no visible change besides one refusal line's wording, pinned by a test).

## Sequencing

1. `unbound/game/bot_limit.hpp`, `unbound/game/team_playable.hpp` and their `cc_library` rules. Builds alone.
2. `server/bot_roster.hpp`: delete the `k_max_bots` definition, include `unbound/game/bot_limit.hpp`; `//src/unbound/server:bot_roster` dep `//unbound/game:bot_limit`. Builds (same name, same namespace).
3. `config/game_config_fields.cpp` `bots` range; `//src/unbound/config:config` dep.
4. `ui/join_flow.hpp` using-declaration; `//src/unbound/ui:join_flow` dep.
5. `server/chat_commands.cpp` (drop `teamPlayableUnder`, refusal wording, remove the `static_assert` and the ISSUE line), `chat_commands.hpp` (bot bullet text, `bot_count` comment, `static_assert` beside the help array, drop the `\todo`); `//src/unbound/server:chat_commands` dep `//unbound/game:team_playable`.
6. Issue files: remove items (a) and (c) from `docs/issues/low-26-09-28-22-chat-command-polish.md` (delete the file if (b) is already gone), delete `docs/issues/nit-26-11-24-02-kickban-help-duration.md`.

Disjoint from the other two A5 plans (no shared file; the 26-09-28-22 issue file is shared, see the acceptance criterion).

## Open questions

None.

## Out of scope / follow-ups

- `rules/match.cpp`'s `AssignTeam` check is the third copy of the team rule; moving it onto `teamPlayable` is a small follow-up plan (rules -> game is allowed).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none).
- [x] Every number has a source.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; derived data: none.
- [x] No playtest step; issue IDs exist; no "with tests" in coder steps.
- [x] New edges allowed (config/ui/server -> game); no cycle.
- [x] Blast radius filled in; edits are API-stable; fits the size limit.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
