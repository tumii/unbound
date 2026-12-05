# PLAN-RUNWAY-sidearms: what is left of the side-arm work

Status: runway (not implementable; no coder reads this as a task)
Design rows: guidance/unbound - numbers - weapons.csv (pistol, heavy pistol), guidance/unbound - weapons - public summary.csv (side arms), guidance/unbound - armors - public summary.csv (side arm)
Owner: planner + developer.

The series (light pistol, revolver, heavy bullet and its sound, support hand, envelopes, models, hold rows, reload pose and reloads, knee fork link, drawn-parts split) is merged; its current state is in `docs/status/animation.md` (side-arm bullets), `docs/status/combat.md` and the Doxygen of the headers named there.
One side-arm plan waits for a replan (`PLAN-sidearm-support-clear.md`, SA-6b); every piece below waits for a session with the developer, or for a decision of theirs.
A piece becomes its own `PLAN-<slug>.md` in the template's shape; this file shrinks as they land.

## Pieces to plan

### SA-6b Side-arm hand contacts

The knee fork link is merged (state in `docs/status/animation.md`, "Side-arm link"; its look is ISSUE 26-12-01-08).
The hand-contact half is `PLAN-sidearm-support-clear.md` (back to the planner: its 15 mm palm drop breaks the hold search's 50 mm support-margin rule; finding in the plan): it drops the settled support palm out of the gun body, records the accepted transient contacts (open thumb, left hand while the gun turns, reach through the resting gun, the heavy's put-away, the settled tube hold, the XS limbs) and closes ISSUE 26-11-29-06 and 26-12-01-09.
Left after it, each waiting for a session with the developer:
- A support finger shape: the closed left fist's fingers pass through the right hand (about 13 mm) and the left thumb through the grip (up to 15 mm) at every palm placement probed (`sidearm-contact-4`, `-5`); it needs per-digit curls that wrap the right fist. Filed as an issue when the plan merges.
- Not measured by the `sidearm-contact` probes: the folded wrist crossbows' hand clearance, and the heavy's settle and straighten pointing the gun at the sky beside the head.
- Constraints from what landed: the arc ends in a straight open hand fixed to the forearm; every hand turn stays under `k_hand_follow_jump_rad_per_ms` (20 degrees/ms) and `hand_follow_test` passes unchanged; the put-away timing (arc back 3/10, hand leaves 7/30) is what keeps the palm out of a tube gun.

### SA-4c The heavy's side-arm stance

Not yet an issue; the developer decided to keep today's heavy rows (SA-4b shipped the medium only).
- The heavy keeps its rows, a support band -40..35 and no wrist rule (`holdWristRuled(heavy)` false). Outside the band its free arm points forward with an open hand (ISSUE 26-09-19-01 (h)); in the centred far stance its left hand falls up to 220 mm short of the support at -30 and its wrist breaks the bound at 35 samples (probe `sidearm-hold-6`).
- Start from `generated/probe/sidearm-hold-6/output.txt` and the probe method that worked for the medium: an analytic key grid per pitch, a bend direction changing at most 30 degrees between keys, then the search, then a hand repair of airborne A4/A7 cases, a 1.5-degree barrel clamp so the barrel is never traded for the wrist, the side-arm gun floor 0.3 % (`holdGunMin`).
- Related open issues that the rows touch: 26-11-04-04 (b) (heavy at -85 sees a sliver of the gun), 26-11-28-22 and 26-11-28-21 (medium low look and recorded airborne cases), 26-11-30-10 (medium support rows below -40 have no effect: reach gate against the table), 26-11-28-17 (released hand in first person), 26-11-28-02 (stale heavy steady table).
- Regenerates `k_hold_cover_residuals` and the steady intervals; kernel hash; run alone against `hold_table.hpp`, `steady_pitch.hpp` and `steady_hold`. Pair: high (a re-derived table under a hard rule).

### Wrist angle of the small and medium tube guns

The developer wants more natural tube-gun wrists. No issue filed. Today's tube holds bend the wrist far:
- probe `tube-wrist-1` (`generated/probe/tube-wrist-1/`, BASE 0a2fd06), over view pitch -60..60:
  - deviation +49..+105 and flexion -63..-103 on every suit;
  - level band (|pitch| <= 30): about 85 to 92 degrees each;
- measured against the side-arm bound, the largest excess is 111 to 118 degrees.

Moving the small and medium grips forward (0 to 150 mm) and toward the centre (0 to 120 mm) on the keys -60..60 does not fix it, with the elbow hint fixed or moved along:
- the best variant without a new unyielding failure cuts the largest excess by at most 14 % (light 111.9 to 96.6);
- the level-band bend stays at 80 to 90 degrees;
- several variants make the medium carrier worse.

The forearm meets the barrel at nearly a right angle; the grip position is not the cause. Candidates for a next probe:
- the elbow hint itself (closer to the body and lower);
- or the search with a wrist tier for the small and medium classes, starting from today's rows.

Before either, the developer should confirm the metric. It measures the forearm against the barrel, which suits a pistol held at arm's length. A shouldered gun with a pistol grip is held naturally with the forearm well below the barrel, so a different neutral may be wanted.

## Open decisions for the developer

- Architecture follow-up beyond `PLAN-weapon-drawn-parts-split`: `weaponTriggerBox` and `weaponRail` stay sim-visible through `weaponGripPoint`, so a trigger or rail look change still rebuilds the sim.

## Decided

- ISSUE 26-11-08-01 (the side arm's raise out of the hand carry spans about three frames): accepted as it is; visuals match gameplay timing, adapt only if players complain. Closed.

## Open issues touching the side arms

Filed, not planned; each has its own file in `docs/issues/`.
- 26-11-29-06 hand contacts and 26-12-01-09 snap-pose bar direction: closed by `PLAN-sidearm-support-clear.md`.
- 26-12-01-08 the fork reads as an outline.
- 26-11-29-03 revolver drum swap reads as a teleport at the 0.4 cut.
- 26-11-29-04 the falling drum may graze the heavy's right fist (needs a test).
- 26-11-28-21 medium: eight airborne cases are a recorded A4/A7 deviation.
- 26-11-28-22 medium: the right arm fills the first-person view looking down.
- 26-11-28-17 released and eased left hand in first person; heavy specular spots.
- 26-11-30-10 medium support rows below -40 have no effect.
- 26-11-28-02 heavy steady pitch intervals stale against the search; no test guards the table.
- 26-11-04-04 look leftovers of the 23 cm side arms (crossbow limbs, heavy at -85, folded impaler XS).
- 26-10-26-08 snap clearance unmeasured (first-person view, thrusters, tubes, another held gun, body-mode sink, melee items).
- 26-10-26-11 `sidearmInHandBox` equality tested loosely.
- 26-09-29-03, nit 26-11-14-12 weapon model shapes and placeholder looks.
- 26-09-19-01 (h) the heavy's free arm outside its support band.

## Probe lessons

- A probe's sanity line must prove the table data is compiled in (a `static_assert` on a row) and reproduce the previous round's numbers; patches stack, so state the base.
- Print rejection reasons per criterion from the first round of a search probe.
- A probe whose decision rule names a variant must also measure the variant that isolates each factor.
- A clearance check must not test a state the shipped model already has.
- A plan that adds a fast hand turn must check it against `k_hand_follow_jump_rad_per_ms`; a hand-over plan must measure the hand boxes against the gun's parts.
- A search must never trade the barrel's aim for a softer rule: the wrist is its own tier after the unyielding failures.

## For the orchestrator

Run nothing from this file as a task. Wake the planner when the developer is present and picks SA-6b, SA-4c or an item above.
