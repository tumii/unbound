# PLAN-clear-arm-ready-paths: no gun or arm through the drawn pack, body or a thruster on a ready path

Status: draft (refreshed findings only; not planned. The sections from Scope onwards are still to be written with the developer.)
Pair: normal (to confirm when planned)
Backlog source: docs/backlog/clear-arm-ready-paths.md (draft from the bookkeeping audit, docs/reports/2026-10-31-debt-critic.md; this plan carries its refreshed findings)
Concept sources: none yet (presentation only; no concept number changes expected)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

No gun or arm (past its root) passes through the drawn pack ridge, the body or a thruster on a ready or draw path, and the heavy's large-arm exemption is fixed. Each of these is asserted, not just logged.

## Current state

Numbers re-measured by probe `probes/clear-arm-ready-paths-1/` (BASE 09e8079). The probe ran the existing measuring tests at HEAD (`pack_shell_measure_test`, `arm_ready_layout_test`, `large_arm_pose_test`, `tube_switch_test`, `tube_layout_test`, `rail_arm_test`; all pass). It also added ridge columns to `pack_shell_measure_test`; the existing body and wings values were unchanged, so the sanity check held.

### Absorbed issues

- 26-10-06-05 (Arm firing/ready pose clip violations and clearance promise). Still live: the heavy's impaler M/L and imploder M/L touch the large arm (side -1, `k_arm_gun`) at every look, 72 exempt violations in `arm_ready_layout_test`'s A6 log (`[measured] A6 ready heavy: ... [-1 arm_gun: 72]`). The exemption sits in `armReadyViolationAsserted` (`src/unbound/animation/arm_layout.cpp`, the `heavy_limbs` clause). The light's helmet touch (`light_head` clause) stays accepted (developer decision recorded on the issue).
- 26-10-04-00 (Rail arm: gun path, no-snap, test nits). (a) and (b) carry figures from early October, and no current test measures them again (`rail_arm_test` logs nothing). The only current snap figure: `large_arm_pose_test` gives every large-arm gun a largest drawn turn of 8.18 degrees per 1/100 of the draw (limit 10). That list has no shuriken launcher L, and neither the heavy railgun nor the heavy grapple is measured. Re-measure before planning on (a) or (b).

### Ready paths against the drawn ridge (new; no test measures this)

The pack draws as the ridge (`render3d::packRidgeOutsideMm` on faceted-plate armour, `render3d::spineRidgeOutsideMm` elsewhere; `src/unbound/render/pack_ridge.hpp`, chosen in `render/suit_mesh.cpp`). `tests/render_sim/pack_shell_measure_test.cc` measures the arms and guns only against `packBodyOutsideMm`, `packWingsOutsideMm` and the old shell. Probe values, mm, ready path tau 0..1 at pitch 0:
- Ready-path guns clear both ridges on every suit, side and gun. Least: packRidge 64.70 (heavy side -1, guns 23 and 26); spineRidge 59.43 (light side +1, guns 21 and 24).
- Ready-path arm past the root (more than two radii from it) clears both. Least 8.68 (light), 23.10 (medium), 9.20 (heavy, both sides).
- The arm including its root ball dips in: -9.97 (light, medium) and -0.65 (heavy). These are the same values as the resting arm's, because the root sits in its socket. A rule therefore excludes the root, as the measure test's `past_root` does.
- Against the pack body (`packBodyOutsideMm`): no value is floored, and nothing past the root is negative. Heavy guns 18 and 21 (side +1) clear it by 385.00 mm and 250.28 mm. That is why 26-10-20-04 closes (PLAN-close-stale-arm-issues); its assertion belongs to this plan.

### Unasserted row violations (not yet in any issue)

`ArmReadyPromiseTest.RowsReadyViolationsAreLogged` (`src/unbound/animation/arm_ready_layout_test.cc`) logs, per line, every row violation in the asserted set, and nothing asserts them (`armReadyViolations(suitArmLayout(suit), suit)`, all pitches, tau 0). Counts per suit: light arm_gun 72, arm_orb 72, arm_body 16, gun_body 8, gun_head 18; medium gun_head 24, arm_head 16, gun_body 6, arm_gun 1; heavy gun_head 10. Every suit also has hint_chord, uneven and unreached lines. These are the real "gun or arm through the body" cases on the shipped ready rows.

### Dropped from the backlog draft

- 26-10-20-03 and 26-10-20-05 (bracket and wing grazes): measured against `packBrackets` and `packWingsOutsideMm`, which nothing draws any more; closed by PLAN-close-stale-arm-issues (the code itself retires with issue 26-11-02-13).
- 26-10-20-04: closed by PLAN-close-stale-arm-issues (see the ridge section above).
- 26-10-19-02 (tube residuals): a different motion; moved to PLAN-tube-clearance-residuals.
- PLAYTEST P-REN-23 and P-ARM-05: DROP-SUPERSEDED in docs/reports/2026-12-11-playtest-triage-tables.md; removed by PLAN-close-stale-arm-issues.

## Open questions

1. Is clearance a hard asserted rule on every path (`k_pack_clear_mm`), or is there an accepted depth below which a graze stays measured only?
2. Do the unasserted row violations (light arm_gun 72, gun_body 8, ...) belong to this plan, or to a plan of their own?
3. Heavy large-arm fix: gun mount or a re-search of the large arm's ready path?
4. 26-10-04-00 (a)/(b): re-measure first (a probe on the frozen draw path and the utility-arm snap) before deciding scope.
