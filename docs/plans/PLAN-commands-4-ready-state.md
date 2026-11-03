# PLAN-commands-4-ready-state: who is ready, as match state

Status: ready
Pair: low (two `MatchState` fields, two match actions, four pure queries and four `GameServer` wrappers, every rule written down; no gate, no wire, no sim change)
Backlog source: docs/backlog/commands-and-voting.md, verbatim:

> * add logic to keep warmup mode until READY
>    - everyone can click READY in M panel or type /ready
>    - /force ready forces all to state ready

Developer, in the planning session: "Warmup s is the minimum overall, after vote passed countdown 3, 2, 1 as announcment". "For ready, simple majority from both teams' human players." Asked to clarify, the developer chose: each team separately.

Concept sources: none (no `guidance/` row covers warmup or ready-up). No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 4 of the commands series (`PLAN-commands-1-force.md` lists it). The ready-up is cut into layers so `main` stays playable after each one:
- **4 ready state** (this): the bookkeeping. Nothing reads it yet, so behaviour is unchanged.
- 5 ready commands: `/ready`, `/force ready` and the broadcast tally.
- 6 countdown event: the `k_countdown` announcement kind and its banner (a shared header, so a plan of its own).
- 7 ready gate: warmup waits for the ready majority, then the 3-2-1 countdown.
- 8 ready panel: READY on the M screen and the tally there (not yet planned).

Decisions taken with the developer:
- Ready passes when, for every team that has human players, more than half of that team's humans are ready ("simple majority": 1 of 1, 2 of 2, 2 of 3, 3 of 4). Teams are counted separately. A team with no humans does not block. In a teamless mode the MERC humans form the one team.
- `/force ready` makes the warmup count as ready, whoever is ready.

Decisions taken by the planner (the developer may veto at review):
- "Human" is a ladder entrant (`MatchState::queue`). `GameHost` registers the host ego and every joiner there, and never a bot (`GameServer::joinQueue`'s `\detail`). Local play registers nobody, so local play has no humans to count.
- A human counts for team t when its team record (`teamOf`) is t and t is a counted team: 0 when `team_count == 0`, else 1..team_count. Spectators and humans without a team never count.
- Ready is per warmup. Entering warmup (a mode change, or the warmup after a match) clears it, and so do leaving the ladder and spectating. A team change keeps it, so the human counts on the new team.

## Goal

The match knows, as pure data, who has declared ready and whether the warmup counts as ready. Plans 5 and 7 then only add the command and the gate on top. This plan also fixes the counting rule in one pure function that the server, the chat tally and the M panel all read.

## Scope

- In: `MatchState::ready`, `MatchState::ready_forced`; `SetReady`, `ForceReady` match actions; `isReady`, `readyCounts`, `readyTally`, `readyPassed`; the clearing rules; `GameServer::setReady`, `forceReady`, `isReady`, `readyTally`.
- Out: any command (plan 5), any change to when warmup ends (plan 7), the wire (`MatchStateData` gains nothing here; plan 8), local-play humans.

## Current state

- `unbound/state/match.hpp` (`//unbound/state:match`, 74 rdeps): `MatchState`, with `queue` (the ladder, "humans only") and `teams` (agent -> team, `k_spectator_team` included).
- `src/unbound/rules/match.hpp/.cpp` (`//src/unbound/rules:match`, 73 rdeps): `MatchAction` variant (`SetModeRules … Forfeit`); `applyMatchAction` per action; `stepMatch`. Internals: `MatchCall::setModeRules` (phase warmup unless roam), `MatchCall::assignSpectator`, the intermission end that calls `enterPhase(MatchPhase::k_warmup)` (`match.cpp:716`), `LeaveQueue`.
- `src/unbound/server/game_server.hpp/.cpp`: `actOnMatch(MatchAction)` (private, `:808`); `forfeit` (`:443`) is the pattern for a refusable action; `match()` (`:657`); `joinQueue`'s `\detail` (`:560`): bots are never registered.
- STATUS "Game modes, match flow": `MatchState` stepped by `rules/match.hpp`, warmup -> live -> intermission.

## Design

Modules: `state` (two fields), `rules` (actions and queries), `server` (`game_server` wrappers). No new edges and no new files.

### Public API sketch

`unbound/state/match.hpp`, two new `MatchState` fields after `pending_events`:

```cpp
std::vector<std::uint64_t> ready;  ///< ladder entrants that declared ready this warmup, in order
bool ready_forced = false;         ///< `/force ready` ran this warmup
```

`src/unbound/rules/match.hpp`:

```cpp
/// \brief Match action: `agent_id` declares itself ready (`ready` true) or not ready.
struct SetReady {
    std::uint64_t agent_id = 0;
    bool ready = true;
};
/// \brief Match action: the warmup counts as ready whoever is ready (`/force ready`).
struct ForceReady {};

using MatchAction = std::variant<SetModeRules, AssignTeam, AssignSpectator, AssignAutoTeam,
                                 ChooseAutoTeam, JoinQueue, LeaveQueue, RecordTeam, ForgetAgent,
                                 Forfeit, SetReady, ForceReady>;
```

`applyMatchAction`'s `\detail` gains:

```cpp
///   - SetReady: accepted iff prev.phase is warmup and readyCounts(prev, agent_id). ready true
///     appends agent_id to `ready` unless it is there already; false erases it. Refused: accepted
///     false, next == prev. No events, no edits.
///   - ForceReady: accepted iff prev.phase is warmup; ready_forced = true. Refused as above.
```

and these clauses in existing bullets:
- SetModeRules: `ready` cleared, `ready_forced` false.
- AssignSpectator: the agent is erased from `ready`.
- LeaveQueue: the agent is erased from `ready`.

`stepMatch`'s `\detail`, in the intermission bullet's "That transition" sentence: entering warmup also clears `ready` and sets `ready_forced` false.

New free functions:

```cpp
/// \brief Whether `agent_id` is in `match.ready`. Pure.
[[nodiscard]] bool isReady(MatchState const& match, std::uint64_t agent_id);

/// \brief Whether `agent_id` is a human whose readiness counts: on the ladder (`match.queue`) and
///   teamOf(match, agent_id) is a counted team, i.e. 0 when rules.team_count == 0, else in
///   [1, team_count]. A spectator (k_spectator_team) or a human without a team record in a team
///   mode never counts. Pure.
[[nodiscard]] bool readyCounts(MatchState const& match, std::uint64_t agent_id);

/// \brief One counted team's ready standing.
struct ReadyTally {
    std::uint8_t team_id = 0;
    std::uint32_t humans = 0;  ///< ladder entrants with readyCounts on this team
    std::uint32_t ready = 0;   ///< of those, the ones isReady
    [[nodiscard]] bool operator==(ReadyTally const&) const = default;
};

/// \brief One row per counted team that has at least one counting human, ascending team id
///   (only team 0 in a teamless mode). A team without humans has no row. Pure.
[[nodiscard]] std::vector<ReadyTally> readyTally(MatchState const& match);

/// \brief Whether the warmup counts as ready: ready_forced, or every readyTally row has
///   2 * ready > humans (a strict majority per team). True when there is no row (no counting
///   human at all). Pure. Says nothing about the phase.
[[nodiscard]] bool readyPassed(MatchState const& match);
```

`src/unbound/server/game_server.hpp`:

```cpp
/// \brief applyMatchAction(SetReady{agent_id, ready}); true when accepted.
/// \pre Between ticks.
[[nodiscard]] bool setReady(std::uint64_t agent_id, bool ready);
/// \brief applyMatchAction(ForceReady{}); true when accepted (phase is warmup).
/// \pre Between ticks.
[[nodiscard]] bool forceReady();
/// \brief unbound::isReady(match(), agent_id).
[[nodiscard]] bool isReady(std::uint64_t agent_id) const;
/// \brief unbound::readyTally(match()).
[[nodiscard]] std::vector<ReadyTally> readyTally() const;
```

Numbers: the majority is strict (`2 * ready > humans`), from the developer's "simple majority". No other constant.

### Blast radius

| Header | Target | rdeps (of 1105) |
|---|---|---|
| `unbound/state/match.hpp` | `//unbound/state:match` | 74 |
| `src/unbound/rules/match.hpp` | `//src/unbound/rules:match` | 73 |
| `src/unbound/server/game_server.hpp` | `//src/unbound/server:game_server` | 67 |

No tree-wide header. Size: 5 files (`state/match.hpp`, `rules/match.hpp/.cpp`, `server/game_server.hpp/.cpp`), modules state, rules, server; the state edit is two fields. About 40–60 coder turns.

### Derived data

None. `MatchState` is never in `WorldState` or a snapshot (its own `\brief`), so there is no kernel hash or snapshot version change. `MatchStateData` is unchanged.

## Acceptance criteria

1. `SetReady` is accepted only in warmup and only for an agent `readyCounts` admits. It is idempotent for ready true, and false erases the agent.
2. `ForceReady` is accepted only in warmup and makes `readyPassed` true.
3. `readyPassed` is a strict majority per counted team with humans, for `team_count` 0 (MERC), 2 and 4. It is true with no counting humans.
4. Entering warmup by `SetModeRules` or after a match clears `ready` and `ready_forced`; `LeaveQueue` and `AssignSpectator` erase the agent; `AssignTeam` keeps it.
5. No existing test changes (behaviour unchanged: no step reads the new state yet).
6. The four merge-gate checks pass.

## Test contract

- `readyCounts`: a ladder entrant on a counted team (team mode, and team 0 in a teamless mode); a ladder entrant spectating; an entrant without a team record in a team mode; a bot (in the world, not on the ladder); an entrant on team 0 while `team_count == 2`.
- `SetReady`: in warmup, live and intermission (refused outside warmup); counting and non-counting agents; true twice gives one entry; false of an agent that is not ready is accepted and changes nothing; refused actions leave `next == prev`.
- `ForceReady`: warmup accepted, live refused.
- `readyTally`, `readyPassed`, per team with humans h and ready r: (h, r) = (1, 0) false, (1, 1) true, (2, 1) false, (2, 2) true, (3, 2) true, (4, 2) false. Two teams where one passes and one does not: false. A team with only bots has no row. No humans at all: empty tally, passed. `ready_forced`: passed whatever the tally. The order of rows is ascending team id.
- Clearing: `SetModeRules` in warmup with ready entries clears them; a full match (warmup -> live -> intermission -> warmup through `stepMatch`) ends with `ready` empty and `ready_forced` false; `LeaveQueue` and `AssignSpectator` erase; `AssignTeam` from 1 to 2 keeps the entry, which then counts on team 2.
- `GameServer` wrappers: each forwards (one test per wrapper through a real `GameServer` with `joinQueue`'d humans).
- Smoke: through `GameServer`, two humans joinQueue'd on teams 1 and 2 in tdm warmup: setReady for one, `readyPassed` false; for both, true.
- Do not test: the order of `ready` beyond membership, any phase timing (unchanged).

## Playtest steps

None: nothing a player can see changes. Plans 5 and 7 carry the playtests.

## Sequencing

1. `state/match.hpp` fields; `rules/match.hpp/.cpp` actions, clauses and queries. It builds on its own (the `MatchAction` visitor in `match.cpp` gains the two cases).
2. `server/game_server.hpp/.cpp` wrappers.

Runs after or in parallel with plans 1 and 2 (disjoint files). Must merge before plan 5 and plan 7.

## Out of scope / follow-ups

- Plans 5–8 (above); local-play humans on the ladder (ISSUE 26-08-04-12 covers the local-play spawn path; not touched).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; `\pre` on the between-ticks wrappers.
- [x] The one number (strict majority) comes from the developer.
- [x] Current state cited from `state/match.hpp`, `rules/match.hpp/.cpp`, `game_server.hpp`.
- [x] No geometric premises; derived data: none (checked: `MatchState` not in snapshots).
- [x] No playtest IDs needed.
- [x] No new edge.
- [x] Blast radius filled in; 5 files.
- [x] Simulation invariants untouched (`stepWorld` not touched; the match stays pure).
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
