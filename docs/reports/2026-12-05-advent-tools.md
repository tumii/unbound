# Advent tools series (2026-12-05)

Next: D3, O1

Plans, in the developer's order ("alphabetical"): PLAN-clip-edit-cards, PLAN-replay-pov-knowledge, PLAN-scene-replay-route-agent, PLAN-track-chase-pov.

## Decisions

- D1: PLAN-replay-pov-knowledge runs last, after PLAN-track-chase-pov, because its plan says it starts only after that one merges (both touch the shell's replay-camera code); the rest keeps the alphabetical order.
- D2: PLAN-clip-edit-cards and PLAN-scene-replay-route-agent run as two parallel lanes (disjoint file sets, neither bumps the snapshot version or the kernel hash).

## Open points

## Plans
