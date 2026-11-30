# PLAN-backside-thruster-fields: widened fields of fire and the firing extension

Status: draft (umbrella). Landed:
- slide table 812062b;
- main fields aac802a;
- heel-orb rule 2189f03;
- (a) slid orbs a905f9c;
- (b) shoulder/waist fields f9f5466.

- (c) foot art 53c0d02: necks, a flare limited by the ridge mesh's width bound, DEEP ridge on one ring.

Probe lesson: `pack_ridge_test`, `mount_mesh_test`, `suit_mesh_test` and four more render targets are tagged `manual`, so `//...` and package wildcards skip them. A probe brief names them explicitly or runs `//:smoke`. ff-1, sf-1 and sf-3 did not, though the merge gates did.

Still to plan:
- the heavy main rows: ready as `PLAN-backside-heavy-bends` (low; probes hr-1..hr-4). It fixes the bends with a cap that follows the axis. The bundle look (ISSUE 26-11-24-18) is accepted by the developer: no layout on the foot separates the trunks (hr-2).
- then `PLAN-backside-handover`. Housekeeping follow-up: rename `MainJetSlide`, `k_main_jet_slides`, `MainSlideAnchor` now that the shoulders have rows. The history of the items:
- (a) the render plan: ready as `PLAN-backside-slid-orbs` (normal). ISSUE 26-11-25-17 split out, ready as `PLAN-backside-heel-orb-rule` (low; probes rf-1, rf-1b, rf-2). Decided: the heavy rear 2 mm exception is permanent; MERC cut-outs stay at rest; the `\pre`, pose-promise and `rho` items are declined. Originally listed:
  - drawn slides that follow the slewed axis, and orbs, flames and trunks drawn from the slid centre (ISSUE 26-11-25-18). For example, the heavy upper's flame along (-1,-1,-1) crosses the outer lower orb today. `thruster_root_test`'s "ahead" loop still covers slid jets;
  - trunk and stilt clauses at slid centres;
  - the slid ball against MERC's pack (0.4 mm on the heavy upper, 0.6 mm on the medium upper, tf-6) and against the animation pack body (up to 13.1 mm inside);
  - the heavy `k_main_rear` trunk along (1,-1,1), which comes 1.48 mm into the same side's `k_main_lower` orb. It is excepted in `thrusterRoots`' Doxygen until this plan resolves it;
  - a `\pre` on `thrusterJetSlideMm` that every slide row has its orb and anchor (orchestrator nit);
  - the medium upper mains' dark band 5–10° forward of straight down, which fails the orb clause although the table bit is set (ISSUE 26-11-25-17). Decide whether it is a slide-interpolation gap (the render plan) or a cell or table fix;
  - the open question of whether a header should promise that a given main fires along a given jet at a given pose (tester gap, reviewer disagrees). Decide it here;
  - the `ρ`→`rho` renames left in `suit_mesh.hpp` (nit);
  - a P-REN step.
  ISSUE 26-11-25-16 (legs and hip tassets do not move for the down-forward jets) stays out of scope: leg animation.
- (b) shoulder and waist fields (being planned; shoulder-waist roots landed at 8c5a885, heel-orb rule at 2189f03). Decided so far:
  - Shoulder, as below: 20 allowed. New against today's 15: `(0,1,-1)`, `(1,1,-1)` (forward-down) and `(-1,-1,u)` for all three `u`.
  - Waist (developer, planner session): the rule below (17), plus straight forward `(0,1,0)`, which is allowed today and is kept. Forward-up `(0,1,1)` is added too if the measurement shows it possible. Forward-down `(0,1,-1)` is already in the rule.
  - New against today's 9 (`thruster_field.hpp:76`): `(1,f,1)` for all three `f`, `(1,1,-1)`, `(0,1,-1)`, `(-1,-1,u)` for all three `u`, `(0,-1,1)`, and maybe `(0,1,1)`.
  - Measured: probes sf-1 and sf-2 (`generated/probe/sf-1/`, `sf-2/`, BASE ff54e86; sanity passed).
    - With the candidate masks, every animation, render and render_sim clause holds except the strict field and the stow check. Those name the blockers:
      - shoulder `(0,1,-1)`: the shoulder joint, on every suit;
      - waist `(0,1,1)`: the chest;
      - waist `(-1,-1,u)` ×3: the stowed guns; `(-1,-1,-1)` also the rear main orb.
    - Every other new jet is clear at rest.
  - Decided (developer):
    - waist `(0,1,1)` is not possible, so dropped;
    - waist `(-1,-1,u)` ×3 forbidden;
    - final waist: allowed iff `o == 1 || (o >= 0 && (f == -1 || u == -1)) || (o, f, u) == (0, 1, 0)`, 15 allowed. All six new waist jets are clear at rest: `(1,f,1)` ×3, `(1,1,-1)`, `(0,1,-1)`, `(0,-1,1)`.
  - Shoulder `(0,1,-1)` slides straight out, the slide table's existing down-forward rule (sf-2: the least of out, up, forward, back, out-up).
    - First clear at 1 mm (light), 28 mm (medium), 5 mm (heavy); straight back is within 4 mm.
    - Three new rows. No anchor is needed, because a down-forward row never reads one.
    - The table keeps its `main` names (a rename would break the tester's files mid-plan; housekeeping nit).
    - The final shoulder field: 20 allowed, all clear (four at rest, forward-down slid).
  - sf-3 (BASE a905f9c) ran the whole suite with the final masks and the three shoulder rows. No clause broke; only old-rule pins fail. (b) is ready as `PLAN-backside-shoulder-waist-fields` (low).
- (c) the foot-look art plan: ready as `PLAN-backside-foot-art` (`art-ultra`; probe ff-1). It covers foot items (1), (2) and (4). Item (3), the heavy rows and ISSUE 26-11-24-18 with 26-11-16-01 (d), is a separate normal plan still to be planned (developer).
Pair: per sub-plan.
Backlog source: docs/backlog/final-backside-redesign.md (series step 8 of 9): "it is paramount that all thrusters fire at their directions (...) if there is a blocker, there are two solutions: (...) legs shall be animated to point forward (out of scope, but flagged) (...) animate fireing position outwards".
Concept sources: `guidance/unbound - movement.csv` (the 26 jet directions, `unbound/modelling/suit/thruster_field.hpp`).

## Decided with the developer

Fields of fire (exhaust directions in a pod's `(out, forward, up)` frame, `thrusterForbiddenMask`), replacing today's:
- Every main role (`k_main_lower`, `k_main_upper`, `k_main_lower_outer`, `k_main_rear`) alike: every direction with `up = -1` (9), every direction with `forward = -1` (9; 3 shared), and straight out `(+1, 0, 0)`: 16 allowed. New against today: down-forward `(o, +1, -1)` and back-up `(o, -1, +1)`.
  - Back-up: the orbs' firing position extends back along their trunk, the lower mains further than the upper ones.
  - Down-forward: the firing position extends outward to clear the glutes; the legs do not count as a blocker (moving the legs forward is out of scope and gets an issue).
- Shoulder: every direction with `out` 0 or +1 (17) and the inward-backward ones `(-1, -1, u)` (3): 20 allowed; the other inward ones stay forbidden. Forward-down is allowed (the trunks may extend, rise or tilt forward for it).
- Waist (heavy): every direction with `out = +1` (9), every direction with `forward = -1` (9), and the downward ones without an inward part `(o >= 0, f, -1)` (6): 17 allowed.
- Heel roles unchanged.
- The ridge foot's look moves here (developer, merc-fall planning session; the orchestrator's art-critic findings on `PLAN-backside-main-roots`, issues 26-11-24-16 onward):
  - (1) CORE's foot does not read as the trunks' base. A wider foot (`k_spine_foot_half_width_mm`) or a trunk-to-foot blend was blocked by the medium `main_upper` stow margin (0.19 mm, probe main-roots-3), which the orb moves and the tilt here may free.
  - (2) DEEP's foot reads as a glossy wedge with horn tips (CORE's medium shows the tips too).
  - (3) The heavy's corner trunks sweep flat over the S-curved inner trunks, so the rows are unreadable; this goes with the heavy's tight bends (ISSUE 26-11-16-01 (d)).
  - (4) Thin cyan slivers along trunk silhouettes at grazing angles.

  The art part likely runs as its own `art-ultra` sub-plan after the mains.
- Where the main cluster blocks itself, the cluster plane tilts slightly. The tilt and any orb optimisation belong to this plan (developer, main-roots planning session); `PLAN-backside-main-roots` keeps today's orb centres unless one gets in its roots' way.

Decided in the thruster-fields planning session (developer, probes tf-1..tf-6 in `generated/probe/`):
- The firing extension is a slide of the drawn orb, presentation only. It is a pure function of the orb's drawn axis (trilinear interpolation of a per-jet table), so it rides the 900°/s slew and the flame lights when the axis arrives, as today. No extra wait ("burn at once").
- Slide distances are "just enough" (least whole millimetre that clears):
  - down-forward jets slide straight out;
  - back-up jets slide back along the trunk, 50–130 mm, accepted as measured;
  - the inward or level jets the cluster blocks slide along the trunk too (a third slide).
- Forbidden instead: medium `main_upper` (-1,1,-1), heavy `main_rear` (-1,1,-1) and (0,1,-1).
- The cluster tilt was not needed for the mains: with the slides every world direction is clean (tf-5).

## Current state

`unbound/modelling/suit/thruster_field.hpp` `thrusterForbiddenMask`: mains 10 (outermost) / 9 allowed, `k_main_upper` 7, `k_main_rear` 9, shoulder 15, waist 9. `animation/thruster_firing.hpp` (`thrusterFiring`, strict field `suitThrusterFieldViolations` empty on every suit), `animation/thruster_slew.hpp` (pods turn at 900°/s). No firing-position extension exists.

## Open questions (for the planner session)

- The extension rule (which directions, how far, at what rate) and where it lives (animation, presentation only).
- Which directions the legs block and how the strict field excludes them; the issue for the leg animation.
- Split: mains first, shoulder and waist second.
