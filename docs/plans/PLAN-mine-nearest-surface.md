# PLAN-mine-nearest-surface: the mine measures to the agent's closest point; single-nearest tracking is the rule

Status: ready
High pair: no
Sequence: 4 of 12 from `polishing-and-overcharge.md` (after PLAN-chaingun-tracer).
Backlog source: docs/backlog/polishing-and-overcharge.md ("Decision regarding the mine nearest issues from the last series: if the placer remains nearest, another agent flies by without coming closer => no detonation. Note that nearest agent shall not be determined to the agents mid, but to its closest point")
Concept sources: csvs/unbound - weapons - public summary.csv mine chassis row ("explodes on contact"; no friend-or-foe, per the 2026-09-19 decision recorded in `stepMine`'s doc).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Two decisions from the developer close ISSUES "Mine-behaviour leftovers" (f): the mine keeps tracking ONE nearest agent (a nearer stationary agent does mask a farther agent's fly-by — accepted, no per-agent state, no wire bump), and "nearest" is measured to the closest point of each agent's capsule, not its axis, so a heavy and a light at the same surface distance are equally near.

## Scope

- In: `stepMine`'s distance becomes capsule-SURFACE distance for the nearest pick, the alert radius test, the retreat test and the contact test; a public pure helper for that distance; doc + ISSUES (f) closure note for the orchestrator.
- Out: per-agent tracking, friend-or-foe, ISSUES (e) (own mine alerts on the placer), arming indicator, any `DeployableState` field or wire change.

## Current state

- `physics/deployable_step.hpp` `stepMine(mine, agents, now, dt) -> MineTick` (doc L81-115): `d` = nearest qualifying agent's capsule-AXIS distance; contact per agent is `axis distance <= suitRadiusMm(agent) + k_mine_radius_mm`; alert when `d <= capture radius` (`grenade blast radius * k_mine_arm_fraction_percent / 100`); retreat detonation when `mine_alert && d > mine_nearest_mm`. Implementation in `physics/deployable_step.cpp` (`:sim`).
- `DeployableState::mine_nearest_mm` (int mm, on the wire) stores `d`. Its meaning changes to the surface distance; the type and range do not (always >= 0).
- `physics/suit.hpp` `suitRadiusMm`, `suitHeightMm`. Tests: `deployable_step_test` (or the mine test target beside it) pins the mixed-suit contact case only weakly (ISSUES (h)).

## Design

Module: `physics` only. No edge, no wire, no config.

- `mineSurfaceDistanceMm(mine_center, agent)`: distance from the mine's centre to the agent's capsule segment (feet + radius .. feet + height - radius on z, the same segment `stepMine` uses today), minus `suitRadiusMm(agent)`, clamped at 0, rounded to int mm the way `stepMine` rounds `d` today.
- `stepMine` rules, re-expressed on `ds` = surface distance: nearest = smallest `ds`, ties toward the lower agent index; contact (rule 3, still per agent): `ds_agent <= k_mine_radius_mm`; rule 4: `mine_alert && ds_nearest > mine_nearest_mm`; rule 5: `alert = ds_nearest <= capture radius`, `mine_nearest_mm = alert ? ds_nearest : 0`. Contact is mathematically the old test (axis <= radius + mine radius) — it must not change outcome; the nearest pick and the alert/retreat distances do.
- The accepted masking case is documented in the `\detail` as intended behaviour.

### Public API sketch

```cpp
/// \brief Distance in whole mm from `mine_center` to the closest point of `agent`'s capsule
///   surface: the distance to the capsule's axis segment minus `suitRadiusMm(agent.suit_type)`,
///   never below 0 (a centre inside the capsule gives 0). Pure.
[[nodiscard]] std::int32_t mineSurfaceDistanceMm(Vec3Point<ExactLength> const& mine_center,
                                                 PlayerState const& agent);

/// \brief (changed doc) ... `d` = the smallest `mineSurfaceDistanceMm` over the qualifying agents
///   (ties: lowest index). Rule 3 contact: any qualifying agent with `mineSurfaceDistanceMm <=
///   k_mine_radius_mm`. Rules 4/5 use `d`. Only the single nearest agent is tracked: while agent A
///   stays nearest and does not retreat, another agent B passing farther out than A neither
///   alerts nor detonates the mine, even if B approaches and leaves (developer decision
///   2026-09-19).
[[nodiscard]] MineTick stepMine(DeployableState const& mine, std::vector<PlayerState> const& agents,
                                TickPoint now, NanosecondI64 dt);
```

## Acceptance criteria

- A heavy and a light whose capsule surfaces are equally far from the mine: the lower index is nearest (tie), not the light (whose axis is nearer).
- A heavy whose surface is nearer than a light's surface is the tracked agent even though its axis is farther.
- Placer stationary nearest inside the capture radius, second agent flies past outside the placer's distance: no detonation over the whole pass.
- Contact outcomes identical to before for every suit (existing contact tests unchanged and green); a new test pins "touching heavy with a nearer-by-axis non-touching light" (closes ISSUES (h)).
- `replay_test` green (fixtures without mines are byte-identical).

## Test contract

- `mineSurfaceDistanceMm`: agent beside the mine at axis distance > radius (returns axis - radius); mine above the head / below the feet (cap region); mine inside the capsule -> 0; exactly on the surface -> 0; each suit.
- `stepMine`: the three acceptance scenarios; alert turns on exactly at `ds == capture radius` and not at `+1 mm`; retreat fires on `ds` rising by 1 mm after alert; unarmed mine ignores everything (unchanged); `\pre` violations undefined — not tested.
- Smoke: `stepWorld` scene — place mine, wait out `k_mine_arm_delay_ns`, walk a heavy in to alert distance and back out: explosion event emitted on the retreat tick.
- Do not test: `k_mine_radius_mm`, the capture fraction, literal distances (derive from the constants).

## Playtest steps

1. `./play --host`, second client heavy. Place a mine, stand 3 m from it (alert blinking). Second player jets past at 4.5 m: no detonation. You step back: detonation.
2. Heavy vs light approaching the same mine from opposite sides at the same visible gap: the alert starts at the same visible gap for both. Wrong: the heavy has to come visibly closer.

## Sequencing

1. `mineSurfaceDistanceMm` + tests.
2. `stepMine` switch + doc + tests (incl. ISSUES (h) case).

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief`; no real `\pre` beyond the existing ones.
- [x] Numbers: none new.
- [x] No dependency change.
- [x] `stepWorld` stays pure, fixed-point int mm.
- [x] Criteria and tests cover the "In" lines.
- [x] Open questions empty.
