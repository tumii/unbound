# Run log 2026-10-04: thruster-housings series

Next: D3, O2

Started on the developer's word ("start orchestrating in unattended mode (one subagent at a time). there should be at least one ready plan atm, at least one other is in the making and should be picked up after."). One subagent at a time. Ready at start: PLAN-thruster-housings (High pair: yes). The second plan gets picked up once it carries `Status: ready`.

## Decisions (D)

- D1 (PLAN-thruster-housings): `podKeepOuts` radius is the pod's ball radius `r`, not `k_housing_collar_share * r` (criterion 10, Part D), with a new `podScaleKeepOuts` (√2 r at the lip) for the scale mail and a strip-by-strip tube cut. The plan's value left a dark undersuit band between shin plates and collar (art blocker B1); the critic confirmed the fix closes it.
- D2 (PLAN-thruster-housings): the shoulder pods going dark in forward flight under the new yoke (art S1) is not sent to a fix round; the plan's Out list makes shoulder-pod clearance a follow-up. Filed as O1.

## Open points (O)

- O1 (PLAN-thruster-housings, art S1): under the yoke's fore and aft bosses the light and medium shoulder pods cannot fire within about 65° of backward, so in forward flight they sit dark and the mains tilt only about 40° back. The light at full forward thrust shows one visible flame (`/tmp/unbound_sv/thruster-housings/pods_a/light_1920x1080_forward/side/300.png` against main's `/tmp/unbound_sv/plate-redesign-second-pass/pods/light_1920x1080_forward/side/300.png`). Accept, or write a backlog item (yoke pivot axis or boss shape) for the shoulder pods to trail back.

## Plans

### PLAN-thruster-housings

Pods now ride the aim's torso, so they no longer drift against the pack in third person. Every pod sits in a surface-nets housing in armour tone (a collar or one fused pan for mains and boot pods, a yoke for shoulder pods), and the clearance rule treats housings as solid. Two fix rounds: the art critic's shin-gap blocker (D1), then a false closure claim in the housing header that the tester caught. reviewer_high mergeable; the art critic mergeable with O1 left to the developer.

MERGED `e38e08b` (High pair, two fix rounds); `tools/run_tests.sh` 327/327 + smoke 1/1 on main; `unused_deps.py --check` clean (592 targets).

- STATUS: touched: suit-model paragraph (housings, orb tone, attachment fix, `exhaustClearsBody`).
- ISSUES: touched: new "Thruster-housings leftovers"; closed "Body-motion leftovers" (f) `addThrusters` heading, "Ski-board-visuals leftovers" (g) pods turned 90° in the viewer, "Plate-second-pass leftovers" taste item "cups and orbs share a tone".
- PLAYTEST: touched: new §HE (1121–1124); §GX heading points to §HE.
- KEYS: unchanged: no binding added or changed.
- MAP: touched: `render:surface_nets` added; `render:suit_mesh` (dep, housing API, keep-outs); `animation:thruster_firing` (`thruster_housing.hpp`, `exhaustClearsBody` rule).
- Plan file: deleted (design via `git show e38e08b^2:docs/plans/PLAN-thruster-housings.md`).
- Worktree and branch: removed (`.claude/worktrees/agent-a11e30c9dcbc34d1b`, `worktree-agent-a11e30c9dcbc34d1b`).
- Journals: unchanged: none in `.handover/`.
