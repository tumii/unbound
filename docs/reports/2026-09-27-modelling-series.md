# 2026-09-27 modelling series (PLAN-modelling-firing-positions, PLAN-suit-body-model), attended

Next: D4, O3

Order: serial, because suit-body-model depends on modelling-firing-positions. Firing-positions runs on the High pair (the plan asks for it); body-model runs on the normal pair. Both change what a player sees, so the art critic runs on both.

## Decisions (D)

- D1: modelling-firing-positions keeps `chaingunBarrelCount` = 4 as the per-cluster count and fixes the header and test instead (the large chaingun has two clusters, 8 spinning parts); the plan's API sketch and test contract carried the error.
- D2: the reviewer's same-tick switch-away-and-back hole (an admitted late A->B plus an in-time B->A restamps the swap but applies no gate, against `step`'s Doxygen) is fixed in round 1 by keying the gate on "a switch happened this tick", not left to the planner, because the plan's pseudocode was the cause and the Doxygen is the contract.
- D3: the developer decided (asked, 2026-09-28) to merge modelling-firing-positions despite the art critic's blocker (camera inside the held chaingun L in first person) and fix it with PLAN-suit-body-model; the critic's first- and third-person held-weapon findings are ISSUES "Modelling-firing-positions leftovers" (a) and go into that plan's coder brief.

## Open points (O)

- O1: for the planner: PLAN-modelling-firing-positions' API sketch (chaingunBarrelCount == spinning parts) and its pseudocode for the switch gate (slot comparison) were both wrong; D1 and D2 fixed them on the branch.
- O2: the first-person half of ISSUES "Modelling-firing-positions leftovers" (a) (camera inside the held chaingun L, chaingun S/M chassis behind the eye, shoulder weapons covering the upper screen) is NOT covered by PLAN-suit-body-model after all: that plan keeps firing positions and eye height unchanged and keeps the own body hidden in first person. D3 was taken on my wrong premise; it needs a backlog item (developer's) or a line added to a later plan.

## Plans

### PLAN-modelling-firing-positions

`//unbound/modelling` now holds suit and weapon geometry as integer mm; rounds leave from per-suit firing positions near the head with the held box aligned to them, and a 150 ms switch gate holds fire on a newly selected slot. One fix round (barrel-count contract, same-tick switch-back gate, nits) plus contract-gap pins; reviewer_high mergeable; art critic not mergeable on first-person clipping, merged on the developer's word (D3).

MERGED `792bf57`, `bazel test //...` 223/223 on main.

- STATUS: touched: new "Modelling package, firing positions, switch gate" above "Weapon boxes and muzzle spawn".
- ISSUES: touched: new "Modelling-firing-positions leftovers" (Rendering); closed "A Heavy's held weapon floats ~1 m".
- PLAYTEST: touched: §ED, steps 702-709.
- KEYS: unchanged: no binding added or changed.
- MAP: touched: dependency block, leaves, new `unbound/modelling` package, physics (`weapon_shape.hpp`/`thruster_layout.hpp` deleted, `weapon_pose.hpp`), pose (`thruster_firing.hpp`, `slotSwitchProgress`, deps).
- Plan file: deleted (design in git history).
- Worktree and branch: removed; `git branch -d` done (a stale read-only `.git/config.lock` from 2026-09-26 made the config cleanup warn; left alone).
- Journals: `.handover/modelling-firing-positions.md` folded into ISSUES (d) and the leftovers entry; deleted with the worktree.
