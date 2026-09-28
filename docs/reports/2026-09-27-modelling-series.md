# 2026-09-27 modelling series (PLAN-modelling-firing-positions, PLAN-suit-body-model), attended

Next: D6, O3

Order: serial, because suit-body-model depends on modelling-firing-positions. Firing-positions runs on the High pair (the plan asks for it); body-model runs on the normal pair. Both change what a player sees, so the art critic runs on both.

## Decisions (D)

- D1: modelling-firing-positions keeps `chaingunBarrelCount` = 4 as the per-cluster count and fixes the header and test instead (the large chaingun has two clusters, 8 spinning parts); the plan's API sketch and test contract carried the error.
- D2: the reviewer's same-tick switch-away-and-back hole (an admitted late A->B plus an in-time B->A restamps the swap but applies no gate, against `step`'s Doxygen) is fixed in round 1 by keying the gate on "a switch happened this tick", not left to the planner, because the plan's pseudocode was the cause and the Doxygen is the contract.
- D3: the developer decided (asked, 2026-09-28) to merge modelling-firing-positions despite the art critic's blocker (camera inside the held chaingun L in first person) and fix it with PLAN-suit-body-model; the critic's first- and third-person held-weapon findings are ISSUES "Modelling-firing-positions leftovers" (a) and go into that plan's coder brief.
- D4: suit-body-model keeps the coder's `k_flag` idle keyframe retune (outside the letter of Scope 9: it was `flag_pose_test`'s framing band that failed, not an arm invariant) and the replaced arm-clearance invariant (the root now sits inside the capsule, so capsule clearance cannot hold); the tester extends the clearance check from head/chest/abdomen to every body part except the backpack, and the flag framing bands move into `flag_pose.hpp`'s Doxygen. The heavy's framing margin (0.031 vs 0.03) goes to ISSUES.
- D5: the developer approved a third round for suit-body-model (asked, 2026-09-28): round 2's own-body flame clip is removed (it left the art critic's case unchanged, since the cut sphere is the other shin's thruster housing; the reviewer found it untested render geometry with a mismatched header and a likely boot-flame on/off switch); the far-shin flame through the other shin's thruster is accepted into ISSUES.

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

### PLAN-suit-body-model

Suits now draw as a 26-part primitive body (capsule kept as the live `graphics` option `suit_model`), with thrusters, arm root and idle positions derived from the body proportions. Two fix rounds (Doxygen and one shared tone rule; then a flame clip) and a developer-approved third round that removed the clip again (D5); reviewer mergeable, art critic mergeable apart from the accepted flame-through-limb artifact.

MERGED `98bdca8`, `bazel test //...` 226/226 on main.

- STATUS: touched: new "Suits drawn as a primitive body" above the modelling entry.
- ISSUES: touched: new "Suit-body-model leftovers"; updated "Modelling-firing-positions leftovers" (a) and (b).
- PLAYTEST: touched: §EE, steps 710-715.
- KEYS: unchanged: `suit_model` is a settings field, not a key.
- MAP: touched: dependency block (`render:entity_visual_tuning -> modelling`), modelling `suit/body.hpp`, pose `:body_frame`/`:body`, render `:suit_model`.
- Plan file: deleted (design in git history).
- Worktree and branch: removed.
- Journals: `.handover/suit-body-model.md` (arm root inside the capsule, flag keyframe retune) folded into D4 and ISSUES (d); deleted with the worktree.

## Points of attention

- Plans: both plans carried a wrong fact in their API sketches or pseudocode (barrel count, switch-gate slot comparison), and the firing table was approved without checking what it does in first person. A plan that places visible geometry should name its first-person worst case.
- Orchestration: I recommended "merge, fix with the body plan" without reading the body plan's scope, and it did not cover the first-person case (O2). Read the follow-up plan before routing a finding to it.
- Fix rounds: a presentation fix that the critic's evidence did not motivate precisely (round-2 flame clip) cost a round and was removed. For a critic blocker, I should state the exact geometry at fault before briefing a fix.
- Tools: the scene viewer aims at the feet (crosshair checks impossible), spawns on the largest slot (`switch:<largest>` is a no-op), and `dash@0` alone shows no dash. Worth a small tool plan.
