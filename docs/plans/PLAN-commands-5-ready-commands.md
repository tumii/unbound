# PLAN-commands-5-ready-commands: `/ready`, `/force ready` and the ready tally line

Status: ready (starts after `PLAN-commands-1-force` and `PLAN-commands-4-ready-state` merge)
Pair: low (two command variants, two parser branches, two `GameHost` entry points with one line format, two executor branches; no wire, sim or threading change)
Backlog source: docs/backlog/commands-and-voting.md, verbatim:

> * add logic to keep warmup mode until READY
>    - everyone can click READY in M panel or type /ready
>    - /force ready forces all to state ready

Concept sources: none. No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 5 of the commands series (`PLAN-commands-1-force.md`; the ready layers are listed in `PLAN-commands-4-ready-state.md`). After this plan players can ready up and see the tally in chat. Warmup still ends on its timer until plan 7.

Decisions taken by the planner (the developer may veto at review):
- `/ready` toggles: ready if not ready, else not ready. The M panel button (plan 8) will send the same command, so one press toggles.
- Every accepted change is announced to everyone as one server chat line with the full tally: `<name> is ready (CORE 1/2, DEEP 0/1)` / `<name> is not ready (…)`. `/force ready` announces `<name> forced ready`. A refusal goes privately to the sender.
- Local play has no humans on the ladder (plan 4), so `/ready` and `/force ready` there answer "local play starts without ready", as `/record` answers "local play does not record".

## Goal

Players declare ready and everyone sees who is. Plan 7's gate then has an input, and the M panel (plan 8) a command to send.

## Scope

- In: `ReadyCommand`, `ForceReadyCommand`; `/ready`, `/force ready` in `runChatCommand`; `CommandContext::phase`; two lines added to `k_chat_command_help`; `GameHost::toggleReady`, `GameHost::forceReady`, the tally line format; the executor branches in `app/session.cpp` (host/dedicated and local).
- Out: the warmup gate and countdown (plans 6, 7); the M panel (plan 8); ready on the wire.

## Current state

- After plan 1: `runChatCommand` dispatches `help map mode record forfeit force`. `/force`'s reserved first words are `map mode restart bot`. `k_chat_command_help` has 11 lines. `ForfeitCommand` is the one command whose accepted reply has empty `lines` (its executor answers).
- After plan 4: `GameServer::setReady`, `forceReady`, `isReady`, `readyTally`; `ReadyTally{team_id, humans, ready}`.
- `src/unbound/server/game_host.hpp`: `deliverChat(ChatLine)` broadcasts to every recipient `chatVisibleTo` admits and feeds the record feed; `deliverPrivateChat`; `commandPlayers()` gives each human its display name (a joiner's identity name, else `nameOf`); `requestForfeit` and `k_forfeit_refused_line` (`:63`) are the pattern for an executor-answered command.
- `src/unbound/app/session.cpp`: `executeHostCommand` (`:770`, host and dedicated) handles `ForfeitCommand` with `target.host.requestForfeit(command.agent_id)`. The local loop (`:1733`) replaces a `RecordCommand` reply with "local play does not record" and drops the command.
- `//unbound/game:match_phase` holds `MatchPhase`.

## Design

Modules: `server` (`server_command`, `chat_commands`, `game_host`) and `app` (`session.cpp`, two branches). New edge: `//src/unbound/server:chat_commands -> //unbound/game:match_phase` (allowed: `server -> game`).

`k_chat_command_help` grows to 13 lines (under `k_max_chat_backlog` 16). After `/forfeit  give up your duel slot in warmup` insert `/ready  toggle your ready in warmup` (35 bytes). After `/force restart` insert `/force ready` (12 bytes).

Tally text `<tally>`: the `readyTally` rows in order, each `<TEAM> <ready>/<humans>` with `<TEAM> = teamDisplayName(team_id)`, joined by ", ". With no row it is `no players on teams`. The longest case, four teams, is about 50 bytes plus the name, which is under the 128-byte bound once the name is clamped by the line clamp.

### Public API sketch

`src/unbound/server/server_command.hpp`:

```cpp
/// \brief Toggle the sender's ready in warmup (`/ready`).
struct ReadyCommand {
    std::uint64_t agent_id = 0;  ///< the sender
};
/// \brief Count the warmup as ready (`/force ready`).
struct ForceReadyCommand {
    std::uint64_t agent_id = 0;  ///< the sender, named in the announcement
};
using ServerCommand = std::variant<ChangeMapCommand, SetModeCommand, RestartCommand,
                                   SpawnBotsCommand, KickCommand, SpectateCommand,
                                   MoveTeamCommand, RecordCommand, ForfeitCommand, ReadyCommand,
                                   ForceReadyCommand>;
```

`src/unbound/server/chat_commands.hpp`, `CommandContext` gains (after `rules`):

```cpp
MatchPhase phase = MatchPhase::k_live;  ///< the match phase when the line arrived
```

`runChatCommand`'s `\detail` gains:

```cpp
///   - "ready": args ignored. phase != k_warmup: "ready is only in warmup", no command. Else
///     ReadyCommand{context.sender} and no reply lines (the executor answers).
///   - "force" "ready" (a reserved first word like map/mode/restart/bot; later args ignored):
///     phase != k_warmup: "ready is only in warmup", no command. Else
///     ForceReadyCommand{context.sender} and no reply lines.
```

The "no args" `/force` usage gains `"usage: /force ready"` after `"usage: /force restart"`. The closing sentence becomes "… or (forfeit, ready, force ready only) an empty `lines` with a command".

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief Toggles `agent`'s ready: GameServer::setReady(agent, !isReady(agent)).
/// \detail Accepted: one broadcast server line (deliverChat, ChatScope::k_all, sender
///   k_server_chat_agent_id) "<name> is ready (<tally>)" or "<name> is not ready (<tally>)",
///   <name> being the name commandPlayers() lists for `agent` and <tally> the readyTally rows
///   after the change, "<TEAM> <ready>/<humans>" joined by ", " in row order, <TEAM> =
///   teamDisplayName(team_id); "no players on teams" with no row. Refused: the private line
///   "ready is only in warmup" when the phase is not warmup, else "only players on a team ready
///   up". Every line is clamped to k_max_chat_text_bytes.
/// \pre Between ticks.
void toggleReady(std::uint64_t agent);

/// \brief GameServer::forceReady(): accepted broadcasts "<name> forced ready" (<name> as above,
///   for `agent`); refused answers `agent` privately with "ready is only in warmup".
/// \pre Between ticks.
void forceReady(std::uint64_t agent);
```

`routeChatOrCommand` fills `phase` from `m_server.match().phase`.

`app/session.cpp`:
- `executeHostCommand`: `ReadyCommand` -> `target.host.toggleReady(command.agent_id)`; `ForceReadyCommand` -> `target.host.forceReady(command.agent_id)`.
- Local loop: it fills `CommandContext::phase` from `server.match().phase`. A `ReadyCommand` or `ForceReadyCommand` reply becomes the single line "local play starts without ready" with no command (next to the `RecordCommand` rule). The local executor gets no new branch.

### Blast radius

| Header | Target | rdeps (of 1105) |
|---|---|---|
| `server/server_command.hpp` | `//src/unbound/server:server_command` | 45 |
| `server/chat_commands.hpp` | `//src/unbound/server:chat_commands` | 44 |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 42 |

Server/app subtree only. Size: 8 files (`server_command.hpp`, `chat_commands.hpp/.cpp`, `game_host.hpp/.cpp`, `server/BUILD.bazel`, `app/session.cpp`, and one existing test helper if it builds `CommandContext` positionally), modules server and app. About 50–80 coder turns.

### Derived data

None. KEYS.md's "Chat commands" section mirrors `k_chat_command_help` (orchestrator).

## Acceptance criteria

1. `/ready` and `/force ready` yield their command with empty lines in warmup, and "ready is only in warmup" with no command in live and intermission.
2. Over `GameHost`, a joiner's `/ready` in tdm warmup broadcasts "<name> is ready (CORE 1/1)" (relation: built from `readyTally`) to every joiner and the host; a second `/ready` broadcasts "is not ready".
3. A spectating joiner's `/ready` is answered privately "only players on a team ready up" and changes nothing.
4. `/force ready` in warmup broadcasts "<name> forced ready", and `GameServer`'s `readyPassed(match())` is then true.
5. Local play answers both commands with "local play starts without ready".
6. `k_chat_command_help` has 13 lines, each at most 48 bytes, including `/ready` and `/force ready`.
7. The four merge-gate checks pass.

## Test contract

- `runChatCommand` "ready" and "force ready": per phase (warmup, live, intermission); args ignored; sender carried into the command; empty lines when accepted; `/force ready` is not taken as a player named "ready" (`/force ready kick` is still `ForceReadyCommand`).
- `GameHost::toggleReady`: accepted on and off (the line text built from `readyTally` after the change, team names from `teamDisplayName`); refused outside warmup; refused for a spectator; the line reaches every joiner and the local chat; the record feed carries it (as `deliverChat` does).
- `GameHost::forceReady`: accepted in warmup, refused in live (private line only).
- `k_chat_command_help`: size and the per-line bound (plan 1's relation tests extend automatically).
- Smoke (through `GameHost`, two joiners on CORE and DEEP in tdm warmup): both send `/ready`; `readyPassed` is true; both received two tally lines each.
- Do not test: the order of tally rows beyond "ascending team id" (plan 4's contract), timing.

## Playtest steps

- P-MOD-46 Ready tally (host + joiner, `game_mode = tdm`, `warmup_s = 60`; host on CORE, joiner on DEEP): host `/ready`: both see "<host> is ready (CORE 1/1, DEEP 0/1)". `!ready` again: "is not ready". Joiner F8 (spectate) then `/ready`: private "only players on a team ready up". After warmup ends: `/ready` answers "ready is only in warmup". Local play (`./play`, local): `/ready` answers "local play starts without ready". Wrong: a tally that counts bots or spectators; the line seen by one side only.

## Sequencing

1. `server_command.hpp` variants; `chat_commands.hpp/.cpp` (`phase`, the two branches, help lines, usage line); `server/BUILD.bazel` edge; every positional `CommandContext{…}` in `game_host.cpp`, `app/session.cpp` and tests gains `phase` (`grep -rn 'CommandContext' src`). The executors compile unchanged (their `if constexpr` chains ignore new types).
2. `game_host.hpp/.cpp` `toggleReady`, `forceReady`; `executeHostCommand` branches; the local-play line.

Runs after plans 1 and 4. Plans 2 and 5 both edit `chat_commands.*` and `CommandContext`: run them in sequence (either order); the second rebases on the first.

## Out of scope / follow-ups

- Plan 7 makes the tally decide the warmup; plan 8 shows it on the M screen.
- A toggle-free `/unready`: not asked.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief` and `\pre`.
- [x] Numbers: help lines measured (35 and 12 bytes); backlog 16 from `world/chat.hpp`.
- [x] Current state cited (`game_host.hpp:63`, `session.cpp:770,1733`; plans 1 and 4 as their contracts).
- [x] No geometric premises; derived data: none.
- [x] Playtest ID P-MOD-46 free.
- [x] Edge `server -> game` allowed.
- [x] Blast radius filled in; 8 files, 2 modules.
- [x] Simulation invariants untouched.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
