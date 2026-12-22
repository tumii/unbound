# PLAN-spectating-delay-picks: a team pick the mode has not got does not end the spectator delay

Status: ready
Branch: feature/spectating
Pair: low
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here): "pure spectators: shall get all the information, BUT have a configurable spectator delay (default: 0s, competitive server config: 60s)"
Concept sources: guidance/unbound - spectating.csv row "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters". Runway `PLAN-RUNWAY-spectating.md` decisions D3, D16.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A joiner without an agent id that asks for a team the running mode has not got (team 0, 3 or 4 in a two-team mode) is refused, as a joiner with an id already is. Today the host stores the pick. That ends the joiner's spectator delay, and it breaks the precondition of `GameServer::chooseAutoTeam`.

## Scope

- In: the check in `GameHost::applyTeamRequest`, through one predicate shared with the match rules.
- Out: a valid pick that never leads to a spawn (runway, "Open decisions for the developer" and piece L5); any rate limit on team requests.

## Current state (read at 6a34b7824 on `feature/spectating`)

- `GameHost::applyTeamRequest` (`src/unbound/server/game_host.cpp`, 1727): for a joiner without an id, a `k_join_team` stores `request.team_id` in `Joiner::pending_team` unchecked. `decodeTeamRequest` only bounds it by `k_max_teams`.
- `GameHost::joinerDelayed`: a joiner without an id is not delayed once `pending_team` has a value.
- The `k_auto_team` branch passes every other id-less joiner's `pending_team` as `reserved` to `chooseAutoTeam`, whose `\pre` is "every entry of `reserved` is in [1, team_count]".
- `MatchCall::assignTeam` (`src/unbound/rules/match.cpp`, 243) refuses `team_id > team_count`, and 0 while `team_count > 0`.
- `teamKeptAcrossModeChange` (`unbound/game/mode_change.hpp`) holds the same test inline, after its ladder and spectator tests.
- `placeSpawnRequest` answers a spawn request of a joiner without id and pick, in a mode with teams, with the "pick a team first" path.

## Design

1. A new predicate `teamPlayable(team_count, team)` in `unbound/game/mode_change.hpp` is the one rule. `teamKeptAcrossModeChange` ends in it and `MatchCall::assignTeam` refuses by it; neither changes behaviour.
2. In `applyTeamRequest`, a `k_join_team` from a joiner without an id whose team is not playable under `m_server.modeRules().team_count` changes nothing: `pending_team` and `pending_role` keep their values, and no message is sent. An earlier valid pick therefore stays. `k_spectate` and `k_auto_team` are unchanged.
3. In a teamless mode, team 0 is playable, so that pick is stored as today.

### Public API sketch

`unbound/game/mode_change.hpp`:

```cpp
/// \brief Whether `team` is one a player can be on in a mode of `team_count` teams.
/// \detail team_count 0: only k_merc_team. Otherwise 1..team_count. Never k_spectator_team.
///   Pure, constexpr.
[[nodiscard]] constexpr bool teamPlayable(std::uint8_t team_count, std::uint8_t team);
```

`GameHost`'s class Doxygen, entry "Team request role", gains: "A k_join_team from a joiner without an id naming a team that is not teamPlayable under modeRules().team_count is ignored: its pending team and role stay as they were, and nothing is sent."

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at 6a34b7824: `//unbound/game:mode_change` 108, `//src/unbound/rules:match` 175 (only its `.cpp` changes, plus a dep on `//unbound/game:mode_change`), `//src/unbound/server:game_host` 95. Files: `mode_change.hpp`, `match.cpp`, `rules/BUILD.bazel`, `game_host.hpp`, `game_host.cpp`. About 15 coder turns.

### Derived data

None.

## Acceptance criteria

1. With a delay above 0 in a two-team mode, an id-less joiner that sends `k_join_team` with team 0, 3 or 4 stays delayed, and its spawn request is answered as one without a pick.
2. After a valid pick, such a request leaves the joiner on its valid pick.
3. In a teamless mode a pick of team 0 counts and a pick of team 1 does not.
4. `teamKeptAcrossModeChange` and `AssignTeam` answer as before. `bazel test //...` is green.

## Test contract

- **`teamPlayable`:** `team_count` 0 with teams 0, 1 and `k_spectator_team`; `team_count` 2 with teams 0, 1, 2, 3 and `k_spectator_team`; `team_count` `k_max_teams` with its last team.
- **Id-less picks, through `GameHost`:** criteria 1 to 3, read from `joinerDelayed` and the team of the first body.
- **Auto pick:** a second id-less joiner's `k_auto_team`, after a first one's refused `k_join_team`, gets the team it would get if the first had sent nothing.
- **Smoke:** delay 60, tdm: Hello, a pick of team 3 (still delayed), a pick of team 1 (not delayed), a spawn on team 1.
- **Must not be tested:** private members of `GameHost`.

## Playtest steps

None: everything is asserted above, and the game's own team screen cannot send such a pick.

## Sequencing

1. `teamPlayable`, used by `teamKeptAcrossModeChange`. Test `//unbound/game/...`.
2. The dep in `rules/BUILD.bazel` and the use in `MatchCall::assignTeam`. Test `//src/unbound/rules/...`.
3. `applyTeamRequest` and the class Doxygen. Test `//src/unbound/server/...`.
4. `bazel test //...`. A test that picks a team before it sets the mode rules may fail here: report it in the hand-off, do not loosen the rule.

Each step builds on its own. It shares `game_host.cpp` with L2b, so the two do not run side by side; this one goes first.

## Out of scope / follow-ups

- A valid pick without a spawn: piece L5 of the runway.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new function has `\brief`.
- [x] No new number.
- [x] Every "Current state" claim is cited from code read at 6a34b7824.
- [x] No probe needed.
- [x] No playtest step.
- [x] New edge `//src/unbound/rules:match` to `//unbound/game:mode_change`; `rules` already depends on `unbound/game` targets.
- [x] Blast radius filled.
- [x] No sim change: `MatchCall::assignTeam` refuses the same teams.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
