# PLAN-mode-change-keeps-team: a mode change keeps each human's team where the new mode has it

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-18.md ("on mode reset, your team stays, but no loadout or spawn is picked")
Concept sources: guidance/unbound - gametypes.csv (modes; no row on team carry-over). No deviation file.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A mode change (`/force mode`, a mode vote, `/force map <stem> <mode>`) moves every human to spectators today, so everyone has to pick a team again. After this plan the server keeps a human's team when the new mode still has that team and is not a ladder mode, and the client funnel (PLAN-funnel-reset-on-map-mode-change, the second plan of this pair) mirrors the same predicate. This is the server half and the shared predicate.

## Scope

- In: a new pure predicate in `//unbound/game`; `GameHost::resetTeamsForNewMode` keeps the team of every joiner with an id, and of the host ego, when the predicate holds. Otherwise it moves them to spectators as today.
- Out: the client funnel (second plan). Bots (unchanged: they are rebuilt by the roster). Map changes without a mode (they already keep teams). Roles (a mode-kind change already resets them: `GameServer::setModeRules`, game_server.cpp:1137).

## Current state

- `session/host_commands.cpp:62-95`: `ChangeMapCommand` with a mode and `SetModeCommand` call `host.setModeRules(rules)`, then `rebuildOnActiveMap` (`changeMap` with a bots-only world, so every human is bodiless), then `host.resetTeamsForNewMode()`.
- `GameHost::resetTeamsForNewMode` (server/game_host.cpp:618-631, contract game_host.hpp:494-500) increments `m_mode_changes`. Then every joiner with an id goes to `k_spectator_team` (`m_server.assignSpectator`), with `pending_team` reset, `pending_role = k_flex`, spawn marker and last spawn request reset. The ego goes there too when `m_local_player_is_playing`, and its marker and request are reset.
- `SetModeRules` keeps teams, ladder and parity (rules/match.hpp:369-380). So a team survives up to `resetTeamsForNewMode`.
- `usesLadder(kind, life)` (unbound/game/round_roster.hpp:21): duel and slice wars queue entrants and promote them; a joiner there lands in spectators until promoted (`GameServer::joinQueue`).
- `k_spectator_team = 255`, `k_merc_team = 0`, `k_max_teams = 4` (unbound/game/game_mode.hpp:102-118). The client's playable-team rule is `ui::teamPlayable` (ui/join_flow.hpp:62): team_count 0 means only team 0; otherwise 1..team_count; never the spectator sentinel.
- Test: `server/game_host_commands_test.cc:385` calls `resetTeamsForNewMode`.

## Design

- New leaf `unbound/game/mode_change.hpp` (cc_library `//unbound/game:mode_change`, deps `:game_mode`, `:round_roster`), so `round_roster.hpp` (192 dependents) is not edited:
  `teamKeptAcrossModeChange(ModeKind kind, LifeKind life, std::uint8_t team_count, std::uint8_t team)`.
- `GameHost::resetTeamsForNewMode`, per joiner with an id and for the playing ego: `team = m_server.teamOf(id)`. If `teamKeptAcrossModeChange(rules.kind, rules.life, rules.team_count, team)` with `rules = m_server.modeRules()`, the team stays (no `assignSpectator`); otherwise `assignSpectator` as today. For every joiner, `pending_team` is kept when the predicate holds for it, else reset. `pending_role = k_flex`, spawn markers and last spawn requests are reset for everyone, as today. `m_mode_changes` increments as today.
- `//src/unbound/server:game_host` gains the dep `//unbound/game:mode_change` (server -> game is an allowed edge).
- Numbers: none.

### Public API sketch

```cpp
// unbound/game/mode_change.hpp
// What survives a change of game mode: the one rule the server's mode reset and the client's
// funnel share.
namespace unbound {
inline namespace game {

/// \brief Whether a player on `team` keeps it when the mode changes to one of kind `kind`, life
///   `life` and `team_count` teams: the mode does not run the ladder (`!usesLadder(kind, life)`)
///   and `team` is playable under `team_count` (team_count 0: only `k_merc_team`; otherwise
///   1..team_count). Never for `k_spectator_team`.
/// \detail A ladder mode (duel, slice wars) queues every entrant as a spectator until it is
///   promoted, so no team is kept there. Examples: ctf -> tdm (2 teams), team 2: kept; tdm ->
///   ffa (0 teams), team 1: not kept; ffa -> roam, team 0: kept; any -> duel: not kept. Pure,
///   constexpr.
[[nodiscard]] constexpr bool teamKeptAcrossModeChange(ModeKind kind, LifeKind life,
                                                      std::uint8_t team_count, std::uint8_t team);

}  // namespace game
}  // namespace unbound
```

`GameHost::resetTeamsForNewMode` Doxygen (server/game_host.hpp:494) becomes:

```cpp
/// \brief After a mode change: counts it (MatchStateData::mode_changes). Then every joiner with
///   an id and the playing host ego keep their team when `teamKeptAcrossModeChange(kind, life,
///   team_count, their team)` holds for the server's current ModeRules, and otherwise go to
///   k_spectator_team (bodiless). A joiner's pending team is kept under the same rule and reset
///   otherwise; every pending role becomes k_flex; every spawn marker and last spawn request
///   (joiners' and the ego's) is cleared. No forced notice is sent (the clients react to the mode
///   change itself).
/// \pre Between ticks, after setModeRules and changeMap.
void resetTeamsForNewMode();
```

### Blast radius

- New `//unbound/game:mode_change` (0 dependents before this plan).
- `server/game_host.hpp` (doc only) and `game_host.cpp`: `//src/unbound/server:game_host`, 48 dependents.
- Size: 4 files plus 2 BUILD edits, 2 modules (game, server), about 20 coder turns.

### Derived data

None: no sim, wire or map change. The kernel hash and snapshot version are untouched.

## Acceptance criteria

- `teamKeptAcrossModeChange` exists in `unbound/game/mode_change.hpp` with the Doxygen above.
- After `resetTeamsForNewMode` under tdm rules (2 teams, not a ladder), a joiner on team 2 is still on team 2 (`m_server.teamOf`), bodiless, with no spawn marker; under ffa rules a former team-1 joiner is on `k_spectator_team`. Under duel rules every joiner is on `k_spectator_team`.
- The host ego follows the same rule when `m_local_player_is_playing`.
- `mode_changes` still increments once per call.

## Test contract

`teamKeptAcrossModeChange` (game, beside round_roster_test):
- Classes: non-ladder with teams (tdm, ctf: team 1 and team_count kept; team 0 and team_count + 1 not); teamless non-ladder (ffa, roam: team 0 kept, team 1 not); ladder (duel and slice wars presets: every team not kept); `k_spectator_team` never kept, under every preset.
- Read the presets through `rulesFor(kind)` (`kind`, `life`, `team_count`); name no literal team counts beyond the preset's own.
- Boundary: team == team_count kept; team_count + 1 not.

`GameHost::resetTeamsForNewMode` (server, in `game_host_commands_test.cc`):
- Two joiners on teams 1 and 2 under ctf. `setModeRules(tdm)`, `changeMap`, `resetTeamsForNewMode`: both keep their teams, both are bodiless, and both spawn markers are cleared.
- The same with `setModeRules(ffa)`: both are spectators.
- The same with `setModeRules(duel)`: both are spectators (the ladder queue decides later).
- A joiner with a `pending_team` and no id: kept under tdm, reset under ffa (observable through its first spawn's team).
- `mode_changes` in the next match-state send is one higher per call.

Smoke: a hosted session runs `/force mode tdm` from ctf through `executeHostCommand` with a `SetModeCommand`. A joiner on team 2 then sends a SpawnRequest; it spawns on team 2 without a TeamRequest.

Do not test: chat line wording, bot placement.

## Playtest steps

- P-FUNNEL-20 lives in PLAN-funnel-reset-on-map-mode-change; this plan's effect is checked there (the server keeps the team, the funnel shows it picked).

## Sequencing

1. `unbound/game/mode_change.hpp` and its BUILD target (`game: teamKeptAcrossModeChange`). Green.
2. `GameHost::resetTeamsForNewMode` uses it, the Doxygen update and the `game_host` dep (`server: a mode change keeps each human's team where the new mode has it`).

Must land before PLAN-funnel-reset-on-map-mode-change (which uses the predicate). Disjoint from the other plans of this series.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; no probe needed.
- [x] Playtest ID free; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (server -> game, game -> game).
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
