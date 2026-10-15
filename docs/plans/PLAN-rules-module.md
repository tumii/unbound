# PLAN-rules-module: match rules as a module that steps a MatchState datum from step events and time, out of GameServer

Status: draft (decisions of 2026-10-15 recorded; refined into a ready plan after PLAN-state-datums has landed)
High pair: no
Backlog source: none (the developer, 2026-10-15: "rules module influences world (flag captures, returns, round ends, warmup or not,...) -> I guess those datums are also state-full and can be stepped by events (and time limits) => this module would also manage the join funnel etc. Changing of spawn location..."; "timestamps shall in general be all relative to round start ... anyway, on the wire, we need the stamps").
Concept sources: `guidance/unbound - gametypes.csv` (modes, scoring, rounds; no row is changed).
Owner of the plan: planner + developer.

Plan 3 of the dependency cleanup series; runs after PLAN-state-datums (it may run in parallel with PLAN-shell-orchestrator: disjoint files except main.cpp's match view).

## Goal

The match rules live inside `GameServer` (`server/game_server.cpp`) as private members and run between steps: phase, phase ticks, round index, team scores, overtime, the ladder queue, eliminations, zone owners, slice wars, match over/winner. `advanceMatchPhase` mutates the world directly (`m_world.phase`, resetting flags and deployables, removing bodies, refilling pouches). Clients see this only through ad hoc messages: `k_match_state` every 200 ticks, `k_sim_rules`, and `k_match_event`. This plan makes the match an explicit datum, `MatchState` in `//unbound/state`, with a pure rules module. That module takes the step's events, the elapsed time and the server's admin actions, and returns the next `MatchState` plus a list of world edits for the server to apply between steps. `GameServer` becomes orchestration: step the world, step the rules, apply the edits.

## Scope (direction; finalised in the ready plan)

- In:
  - `MatchState` datum: mode rules (`ModeRules`), phase, `phase_start_tick`, `round_start_tick`, round index, team scores, overtime state, queue, eliminated, zone owners, match over/winner. Round-relative time is derived from `round_start_tick` (developer: one session tick everywhere).
  - `//src/unbound/rules` (new; deps: state, game, world, common, core): `stepMatch(MatchState, WorldStepEvents const&, TickPoint now, std::span<AdminAction const>) -> MatchStep { MatchState next; std::vector<WorldEdit> edits; std::vector<MatchEventData> events; }`, with the overtime and slice-wars rules moved in.
  - `WorldEdit` datums: reset flags, reset deployables, remove body, refill pouches, set phase, set friendly fire. The server applies them between steps exactly as today.
  - Spawn selection (`server/spawn_select`) and the join-funnel server side (team assignment, queue) as rules functions over `MatchState`.
  - `MatchStateData` on the wire becomes the `MatchState` projection (codec unchanged in shape; `phase_ends_ns` derived from `phase_start_tick` plus the rules).
- Out: wire redesign (the netcode plan), client-side funnel UI (PLAN-shell-orchestrator), new modes.

## Decisions (developer, 2026-10-15)

- One monotonic session tick; `MatchState` carries `round_start_tick` and `phase_start_tick`; "time in round" is derived. No clock change on the wire.

## Open questions (for the ready plan)

1. Does `phase` move from `WorldState` into `MatchState` with the sim reading a `bool live` (or the phase) from `SessionRules`, or does `WorldState` keep a copy the rules write through a `WorldEdit`?
2. Stats (`m_stats`, kills, midairs): part of the rules module or a separate stats fold over the same events?
3. Admin commands (`/mode`, `/map`, bots): rules inputs (`AdminAction`) or host-only?
