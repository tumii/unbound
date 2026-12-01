# PLAN-RUNWAY-sidearms: what is left of the side-arm work

Status: runway (not implementable; no coder reads this as a task)
Design rows: guidance/unbound - numbers - weapons.csv (pistol, heavy pistol), guidance/unbound - weapons - public summary.csv (side arms), guidance/unbound - armors - public summary.csv (side arm)
Owner: planner + developer.

The series (light pistol, revolver, heavy bullet, support hand, envelopes, models, hold rows, reload pose and reloads, ring link) is merged; its current state is in `docs/status/animation.md` (side-arm bullets), `docs/status/combat.md` and the Doxygen of the headers named there.
No side-arm plan is ready. Every piece below waits for a session with the developer, or for a decision of theirs.
A piece becomes its own `PLAN-<slug>.md` in the template's shape; this file shrinks as they land.

## Pieces to plan

### SA-6b A ring that reads at rest

ISSUE 26-11-29-06; playtest decision at the end of P-ARM-78.
- Today the ring is drawn only while the gun is on its arc: at rest a straight ring from the pin inside the forearm to the grip's lower back corner crosses the gun on every side arm, and no stadium width clears it (a width that does leaves the forearm from 30 mm and still cuts the thumper at 100 mm). The held ring crosses the heavy's hand by up to 16 mm, the medium's by 2 to 3 mm.
- Developer's design for the mechanism (decided):
  - The link has two legs, one on the inside and one on the outside of the forearm, each carried by a hidden joint on its side of the arm. It is modelled as one piece; the joints are not drawn.
  - The round end at the side arm lets the link also yaw with the wrist, which is flexed outward in most firing positions.
  - The attach point on the guns was chosen so it never gets in the way of any motion; keep it.
  - Widening the link so its legs straddle the forearm is wanted.
  - So the old relation "back-bar ends inside the forearm capsule" (`sidearmPivot` Doxygen) is replaced by: the legs clear the forearm on both sides.
  - Probe `sidearm-ring-3` measured the back-bar end depth by width: the ends leave the forearm from about 40 mm (light -2.2 mm at 40, medium -0.8, heavy +1.4 at 40 and -3.3 at 50).
  - Shape (developer, 2026-12-01): a tapered fork. A back bar wide enough to straddle the forearm, with the two legs converging to a small round end at the attach point (today's 14 mm). So `sidearmRing` gets two widths: back bar and front end.
  - Probe `sidearm-ring-5` (BASE 0a2fd06) found three things:
    - A straight taper cuts the gun body at rest at every back width up to 160 mm (9 to 20 mm), because at rest the gun hangs with its top on the forearm and the link runs through it to the grip's bottom.
    - The pin sits off centre: the armour surface along the axle is 22 to 32 mm away on one side and 54 to 80 mm on the other. So the joints go on the two armour surfaces, not symmetric about the pin.
    - In hand, the round end and legs cross the right hand by 5 to 16 mm at every width.
    - (Its sanity line 2 failed by a definition slip in the probe, max over bar ends instead of max over weapons of the min; the comparable minimum reproduced, 7.69 against 7.7.)
  - Leg shape (developer, 2026-12-01): knee legs. They run parallel and wide past the gun body, then taper over the last stretch to the small round end. Rounds `sidearm-ring-6` and `-7` chose 55 mm minimum leg distance and a 10 mm turn-in.
  - The developer accepts the arc cuts (thumper up to 18 mm) and the cut through the impaler XS limbs while they are unfolded at rest. In hand the fork stays hidden.
  - Planned: `PLAN-sidearm-fork-link.md`. SA-6b's remaining hand-contact items (below) are a later plan.
- Stills of today's link (1080p, an earlier build): `generated/sv/sidearm-ring-link/` (`draw-*-right/100.png` at rest with no ring, `120.png` and `130.png` on the arc).
- Then probes of the hand boxes against the gun's parts (not only the body and arm capsules), covering: the open thumb cutting the shotgun and thumper at the hand-over (up to 12 mm), the leaving palm brushing the resting gun (6 mm, accepted), the settled small-tube hold overlapping the resting side arm (4 to 6 mm), the folded wrist crossbows, the impaler XS' hand clearance with folded limbs, and the heavy's settle and straighten pointing the gun at the sky beside the head.
- Constraints from what landed: the arc ends in a straight open hand fixed to the forearm (the only arc that clears the forearm: into the held grip it cuts 28 mm, into a wrist-straightened hand 31 mm); every hand turn stays under `k_hand_follow_jump_rad_per_ms` (20 degrees/ms), so a fast turn must be checked against it and `hand_follow_test` must pass unchanged; the put-away timing (arc back 3/10, hand leaves 7/30) removed a 14 to 16 mm palm cut on put-aways to a tube gun.
- Touches `render/entity_effects.hpp` (`sidearmHarnessDraw`), `animation/sidearm_hand.hpp`; not beside a plan that edits `human_arm_pose.cpp`. Presentation only. Pair: normal, art critic after the reviewer.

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

- ISSUE 26-11-08-01 (the side arm's raise out of the hand carry spans about three frames): accepted as it is. The developer wants visuals to match gameplay timing exactly; adapt only if players complain. The orchestrator closes the issue and removes its link in `src/unbound/animation/hand_carry.hpp`.
- The heavy bullet's deeper sound: `PLAN-heavy-bullet-sound.md`.
- The drawn weapon parts split out of `weapon_geometry.hpp`: `PLAN-weapon-drawn-parts-split.md`.

## Open issues touching the side arms

Filed, not planned; each has its own file in `docs/issues/`.
- 26-11-29-06 ring at rest and hand contacts (SA-6b).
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
