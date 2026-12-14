# PLAN-RUNWAY-sidearms: what is left of the side-arm work

Status: runway (not implementable; no coder reads this as a task)
Design rows: guidance/unbound - numbers - weapons.csv (pistol, heavy pistol), guidance/unbound - weapons - public summary.csv (side arms), guidance/unbound - armors - public summary.csv (side arm)
Owner: planner + developer.

Current state of the side arms: `docs/status/animation.md` (side-arm bullets), `docs/status/combat.md` and the Doxygen of the headers named there.
`PLAN-sidearm-support-clear.md` (SA-6b) waits for a replan; every other piece waits for a session with the developer.
A piece becomes its own `PLAN-<slug>.md` in the template's shape.

## Pieces to plan

### SA-6b Side-arm hand contacts

`PLAN-sidearm-support-clear.md` is back with the planner: its 15 mm palm drop breaks the hold search's 50 mm support-margin rule (finding in the plan).
It drops the settled support palm out of the gun body, records the accepted transient contacts (open thumb, left hand while the gun turns, reach through the resting gun, the heavy's put-away, the settled tube hold, the XS limbs) and closes ISSUE 26-11-29-06.
Left after it, each waiting for a session with the developer:
- A support finger shape: the closed left fist's fingers pass through the right hand (about 13 mm) and the left thumb through the grip (up to 15 mm) at every palm placement probed (`sidearm-contact-4`, `-5`); it needs per-digit curls that wrap the right fist. Filed as an issue when the plan merges.
- Not measured: the folded wrist crossbows' hand clearance, and the heavy's settle and straighten pointing the gun at the sky beside the head.
- Constraints: the arc ends in a straight open hand fixed to the forearm; every hand turn stays under `k_hand_follow_jump_rad_per_ms` (20 degrees/ms) and `hand_follow_test` passes unchanged; the put-away timing (arc back 3/10, hand leaves 7/30) keeps the palm out of a tube gun.

### SA-4c The heavy's side-arm stance

Not an issue; the developer kept today's heavy rows.
- The heavy has a support band -40..35 and no wrist rule (`holdWristRuled(heavy)` false). Outside the band its free arm points forward with an open hand (ISSUE 26-09-19-01 (h)); in the centred far stance its left hand falls up to 220 mm short of the support at -30 and its wrist breaks the bound at 35 samples (probe `sidearm-hold-6`).
- Method that worked for the medium: an analytic key grid per pitch, a bend direction changing at most 30 degrees between keys, then the search, then a hand repair of airborne A4/A7 cases, a 1.5-degree barrel clamp so the barrel is never traded for the wrist, the side-arm gun floor 0.3 % (`holdGunMin`).
- Touches ISSUE 26-11-04-04 (b), 26-11-28-22, 26-11-28-21, 26-11-30-10, 26-11-28-17, 26-11-28-02.
- Regenerates `k_hold_cover_residuals` and the steady intervals; kernel hash; run alone against `hold_table.hpp`, `steady_pitch.hpp` and `steady_hold`. Pair: high.

### Wrist angle of the small and medium tube guns

The developer wants more natural tube-gun wrists. No issue filed.
- Probe `tube-wrist-1` (BASE 0a2fd06), view pitch -60..60: deviation +49..+105 and flexion -63..-103 on every suit; level band (|pitch| <= 30) about 85 to 92 degrees; largest excess over the side-arm bound 111 to 118 degrees.
- Moving the grips forward (0 to 150 mm) and inward (0 to 120 mm) does not fix it: at most 14 % less excess, the level band stays at 80 to 90 degrees. The forearm meets the barrel at nearly a right angle.
- Next probe candidates: the elbow hint (closer to the body, lower), or the search with a wrist tier for the small and medium classes.
- Before either, the developer confirms the metric: it measures forearm against barrel, which suits a pistol at arm's length; a shouldered gun with a pistol grip may want a different neutral.

## Open decisions for the developer

- `weaponTriggerBox` and `weaponRail` stay sim-visible through `weaponGripPoint`, so a trigger or rail look change still rebuilds the sim.

## Open issues touching the side arms

Each has its own file in `docs/issues/`: 26-11-29-06 (closed by the support-clear plan), 26-12-01-08, 26-11-29-03, 26-11-28-21, 26-11-28-22, 26-11-28-17, 26-11-30-10, 26-11-28-02, 26-11-04-04, 26-10-26-08, 26-09-29-03, 26-09-19-01 (h).

## Probe rules

- A probe's sanity line proves the table data is compiled in (a `static_assert` on a row) and reproduces the previous round's numbers; state the base.
- Print rejection reasons per criterion from the first round of a search probe; measure the variant that isolates each factor.
- A plan that adds a fast hand turn checks it against `k_hand_follow_jump_rad_per_ms`; a hand-over plan measures the hand boxes against the gun's parts.
- A search never trades the barrel's aim for a softer rule: the wrist is its own tier after the unyielding failures.

## For the orchestrator

Run nothing from this file as a task. Wake the planner when the developer picks SA-6b, SA-4c or an item above.
