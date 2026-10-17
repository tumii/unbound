# 2026-10-17 dependency cleanup series

Next: D6, O2

Scope: PLAN-state-datums (phases 1-4, one coder run and merge per phase), then PLAN-shell-orchestrator, then PLAN-rules-module.

## Decisions (taken without the developer)

- D1: PLAN-hold-aim-fire and PLAN-core-tube-arms wait until this series has landed (the state-datums plan forbids them running alongside phases 1 and 3; the developer named this series to run).
- D2: each state-datums phase is its own coder/tester/reviewer loop and its own merge into main (the plan's "phases merge one by one").
- D3: the two follow-up plans are `draft` only because their API sketches wait for the final datum names; after state-datums lands, the planner agent rewrites those names against main and the orchestrator sets them `ready` (no design decision is reopened).
- D4: state-datums phase 1 keeps `AgentSpawn::loadout` as the weapons-only `AgentLoadout` instead of the sketch's `game::Loadout` (which also holds the suit and would duplicate `suit_type`).
- D5: `AgentIdentity::uid` stays `std::uint64_t` instead of the sketch's `std::string`, so the wire bytes stay unchanged as phase 1 requires.

## Open points (for the developer)

- O1: no `docs/reports/` file records a debt-critic run; one is offered (say the word and it runs alongside the series).

## Plans
