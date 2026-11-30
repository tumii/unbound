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
- **Needs the developer first:** how a ring can read at rest (the pin beside the gun, a different attach point, or accept no ring at rest) and whether the ring reading as a needle or fork at 720p on the light and medium is kept.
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

No issue filed. Found by probe `sidearm-hold-1`: in today's tube-gun holds the arm folds to about 0.53 of its reach and the forearm comes up from out and below (deviation +46..+86, flexion -61..-86, total up to about 100 degrees). Only the side-arm class has a wrist bound (`holdWristRuled`). Decide whether to bound the other classes; if yes, the same search tier applies. The orchestrator may file it.

### A sound of its own for the heavy bullet

The developer settled that the heavy round may look like the light one in flight and a deeper sound tells them apart. `audio/sound_cues.cpp` still gives both bullets the same cue (and the revolver `pistolFire()`). A small audio plan, no sim change.

## Open decisions for the developer

- ISSUE 26-11-08-01: the side arm's raise out of the hand carry spans about three frames at 60 fps (draw 50 ms) against 150 ms for the lowering; accept it or give the raise a presentation-only clock of its own.
- Architecture follow-up: `modelling/weapon/weapon_geometry.hpp` mixes the sim-visible envelope with the drawn parts (about 1300 lines, 618 dependents), so every drawn-part change rebuilds the sim. Splitting the parts into a leaf header is not part of the series.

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
