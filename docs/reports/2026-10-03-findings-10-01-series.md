# Run log 2026-10-03: playtest findings 10-01 series

Next: D4, O2

Started on the developer's word ("Start orchestrating the just landed plans"): the four ready plans from `docs/backlog/playtesting-findings-10-01.md`.
Order from the plans' own parallel-safety notes: the sim lane runs PLAN-landing-and-dash-balance, PLAN-ski-lock-lean-and-laser-range, PLAN-weapon-readiness one after another (all touch `physics/` and the kernel hash); PLAN-spawn-loop-and-death-camera runs in parallel as the second lane.
Where a plan says "the second to merge rebases", the branch instead merges `main` (no history rewrite).

## Decisions (D)

- D1. Contract gaps for a table constant (dash cost 4/5 of the pool, dash strength light < medium < heavy) accepted as Doxygen plus `static_assert` instead of gtests (tester and reviewer_high agreed).
- D2. Spawn-loop: the K/M death prompt shows "ready" whenever the held body is ready (as SPAWN NOW did), not "spawning in …" for any positive hold; the plan's `deathPromptTimerText` contract could never reach "ready" because a ready held body keeps a one-tick hold (reviewer_high F1).
- D3. Spawn-loop: K on the spawn screen with a body waiting returns to play and requests the release instead of confirming the spot (coder's choice, reviewer_high agreed; the plan text said confirm, which would restart the hold).

## Open points (O)

- O1. Landing-and-dash consequences for you to judge (PLAYTEST 1104): a heavy's dash head-on into a wall costs about 13-19 % armor; every dash now overcharges 1.6 / 2.13 / 3.2 s, the arm is inert meanwhile and a carrier drops the flag. Also the armors CSV row "energy/dash" to 800,1600,3200.

## Plans

### PLAN-landing-and-dash-balance
Surface landings now keep energy by angle (1 − σ⁴) with no 15 m/s dead zone and cost the same armor share on every suit; every dash costs 4/5 of the pool. One fix round (merge-gate allowlist, two contract gaps closed by Doxygen + static_assert, a weakened test re-tightened); reviewer_high: mergeable, no art critic (nothing drawn).
MERGED `93cf2f0`, suite 322/322 + smoke green on main, unused deps clean (582).
- touched: STATUS "Damage from momentum" (new "Landings by angle" paragraph) and the dash-balance numbers
- touched: ISSUES "Landing-and-dash leftovers" (Physics); closes nothing
- touched: PLAYTEST §HA 1099-1104; 944 overcharge 0.6 → 1.6 s
- touched: KEYS dash overcharge timings
- touched: MAP `impact_damage.hpp` entry (`surfaceImpactSpeed` gone, landing names); `physics_world.hpp`/`units.hpp` additions are not itemised in MAP
- plan file: deleted (fully landed)
- worktree and branch: removed
- journals: none

## Points of attention
