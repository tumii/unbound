# PLAN-backside-shoulder-waist-fields: the widened shoulder and waist fields of fire

Status: ready
Pair: low (recommended: two rules and three table rows in two `modelling` headers, plus one Doxygen phrase in `render`; every number given and probe-checked against the whole suite; no sim, wire or thread change)
Order: the next backside plan. It is sub-plan (b) of `PLAN-backside-thruster-fields`. After it come the foot-art sub-plan (c) and then `PLAN-backside-handover`.
Backlog source: docs/backlog/final-backside-redesign.md (series step 8 of 9): "it is paramount that all thrusters fire at their directions (...) if there is a blocker, there are two solutions: (...) animate fireing position outwards".
Concept sources: `guidance/unbound - movement.csv` (the 26 jet directions: "'direction' is the linear combination of x,y and z-axis, meaning you can jet/dash in 26 different directions"). No deviation or under-playtest file touches thruster fields. Presentation only: no simulation code reads a field of fire.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The shoulder and waist orbs cover only part of their directions today: the shoulder 15 of 26, the heavy's waist 9. This plan widens both, as the developer decided:
- the shoulder fires every direction without an inward part, plus inward-back;
- the waist fires every outward direction, straight back and back-up or back-down without an inward part, every downward direction without an inward part, and straight forward.

The one new shoulder direction the body blocks (forward-down) is cleared the way the mains' are: the orb slides straight out before it fires.

## Scope

- In:
  1. `thrusterForbiddenMask`'s shoulder and waist rules (`unbound/modelling/suit/thruster_field.hpp`): shoulder 20 allowed, waist 15.
  2. Three slide rows for the shoulder's forward-down jet `(0, 1, -1)` in `k_main_jet_slides` (`unbound/modelling/suit/thruster_slide.hpp`): light 1 mm, medium 28, heavy 5.
  3. The Doxygen that says the shoulder never slides (`thruster_slide.hpp`, `src/unbound/render/entity_effects.hpp`) now says which roles slide.
- Out:
  - Renaming `MainJetSlide`, `k_main_jet_slides`, `MainSlideAnchor` and `k_main_slide_anchors`, although the table now also holds shoulder rows. A rename breaks the tester's files mid-plan; it is a housekeeping follow-up.
  - Shoulder or waist anchors: a down-forward row never reads one (`thrusterJetSlideMm`).
  - The waist's inward-back jets `(-1,-1,u)` and forward-up `(0,1,1)` stay forbidden (developer: the stowed guns and the chest block them, and no slide clears them).
  - ISSUE 26-11-25-14 (shoulder paths close to the arm pads): unchanged here; sf-3 found every pad clause still holding with the new jets.
  - The foot art (sub-plan (c)), the hand-over paths.

## Current state

Cited from the code at a905f9c.

- `unbound/modelling/suit/thruster_field.hpp` (target `//unbound/modelling:thruster_field`):
  - Doxygen of `thrusterForbiddenMask`, lines 75–76: "`k_shoulder`: `o == -1 || (f == 1 && u == -1)` (15 allowed)." and "`k_waist`: `o == -1 || u == 1 || (f == 1 && u == -1)` (9 allowed)."
  - The `forbidden` lambda, lines 96–99: `case ThrusterRole::k_shoulder: return d.out == -1 || (d.forward == 1 && d.up == -1);` and `case ThrusterRole::k_waist: return d.out == -1 || d.up == 1 || (d.forward == 1 && d.up == -1);`.
  - Only the heavy has waist orbs (`thrusterRoles`); every suit has a shoulder pair.
- `unbound/modelling/suit/thruster_slide.hpp` (target `//unbound/modelling:thruster_slide`):
  - File comment (lines 18–20): "How far a main orb slides before it fires (...)".
  - `MainJetSlide`; `k_main_jet_slides`, `std::array<MainJetSlide, 28>`, ordered by suit, role (enum order: `k_main_lower`, `k_main_upper`, `k_main_lower_outer`, `k_main_rear`, `k_shoulder`, …), then jet index.
  - `thrusterJetSlideMm`: a down-forward row (`forward == 1 && up == -1`) returns `(σ d, 0, 0)` before any anchor lookup. Its `\detail` ends "every role without a row (`k_shoulder`, `k_waist`, the heel roles) slides 0 at every jet. A main role of `suit` with a row has an anchor." (lines 102–104).
  - `thrusterSlideMm`: "zero for every role without a row".
- `src/unbound/render/entity_effects.hpp:444`, `slewedThrusterPodPoses`: "by zero for a role without a row (heel, shoulder, waist) and on `k_thruster_idle_axis`".
- Every other reader of the slide is role-agnostic and follows the table without a change:
  - `thrusterPodAllows`, `thrusterFieldViolations`, `suitExhaustRays` (`thruster_firing`);
  - `suitThrusterStowViolations`, `armSocketFlameHits` (`thruster_layout_check`);
  - `pack_shell.cpp` and `pack_wings.cpp` `slide_max_mm`;
  - `slewedThrusterPodPoses` and the trunk and stilt contract of `thrusterRoots`.
- Probes, all under `generated/probe/`:
  - sf-1 (BASE ff54e86; candidate masks). Every animation, render and render_sim clause held except two:
    - the strict field, which named the shoulder's `(0,1,-1)` (the shoulder joint, every suit) and the waist's `(0,1,1)` (the chest) and `(-1,-1,-1)` (the rear main orb);
    - the stow check, which named the waist's `(-1,-1,u)` ×3 (the stowed guns).
    
    Sanity: no row on a main or heel role; every row on a new jet.
  - sf-2 (BASE ff54e86, sf-1's patch plus a slide search). Sliding the shoulder orb along the forward-down jet first clears body, orbs, stows and arm sockets at:

    | suit | out | up | forward | back | out-and-up |
    |---|---|---|---|---|---|
    | light | 1 | 171 | 171 | 1 | 3 |
    | medium | 28 | 242 | 242 | 32 | 69 |
    | heavy | 5 | 258 | 258 | 8 | 15 |

    Both twins are equal. Sanity: sf-1's rows reproduced.
  - sf-3 (BASE a905f9c, the final masks and the three rows of this plan). Every render and render_sim test passes. That covers the slid-jet trunk, stilt, pad-cone, tube-arm, helmet, stow and orb clauses, the field, `suit_mesh` and the pack carve.
    - Only six tests fail, all pins of the old rules:
      - `thruster_field_test` ×2: the old masks and counts;
      - `thruster_slide_test` ×3: every row a main role; one anchor per slid role; "shoulder, waist and heel never slide";
      - `thruster_firing_test` `TheLightUpAndBackFiresBothMainsAlongTheExhaustShouldersFollowDark`: the light's shoulders now fire along `(0,1,-1)`.
    - Sanity: the un-patched subset passed; `ArmSocketFlameHitsTest.IsZeroOnEveryRowsRootAndDeterministic` passes after the change.

## Design

All in `unbound/modelling/suit/`, plus one Doxygen phrase in `src/unbound/render/entity_effects.hpp`. No BUILD change, no new edge.

- Shoulder rule: forbidden iff `o == -1 && f != -1`. 20 allowed: every direction with `out` 0 or +1 (17) and inward-back `(-1, -1, u)` (3).
- Waist rule: forbidden iff `!(o == 1 || (o >= 0 && (f == -1 || u == -1)) || (o, f, u) == (0, 1, 0))`. 15 allowed:
  - every outward direction (9);
  - `(0, -1, u)` for every `u` (3);
  - `(0, 0, -1)`, `(0, 1, -1)` (2);
  - straight forward `(0, 1, 0)` (1).
- Slide rows (sf-2, the least whole millimetre straight out; `straight out` is the table's existing rule for down-forward jets):

  | suit | role | jet | mm |
  |---|---|---|---|
  | light | k_shoulder | (0, 1, -1) | 1 |
  | medium | k_shoulder | (0, 1, -1) | 28 |
  | heavy | k_shoulder | (0, 1, -1) | 5 |

  Each goes after its suit's last row (shoulder follows every main role in enum order). The array grows from 28 to 31. Do not round or re-derive these distances; their margins are under 1 mm.
- No anchor row: `thrusterJetSlideMm` returns a down-forward slide before it reads an anchor.

### Public API sketch

`unbound/modelling/suit/thruster_field.hpp`, `thrusterForbiddenMask` Doxygen, the two lines become:

```cpp
///   - `k_shoulder`: `o == -1 && f != -1` (20 allowed: every direction without an inward part,
///     and inward-back `(-1, -1, u)`).
///   - `k_waist`: `!(o == 1 || (o >= 0 && (f == -1 || u == -1)) || (o, f, u) == (0, 1, 0))` (15
///     allowed: every outward direction, the backward and the downward ones without an inward
///     part, and straight forward).
```

`unbound/modelling/suit/thruster_slide.hpp`:
- The file comment: "How far a main or shoulder orb slides before it fires along a jet of its field, and between jets: the firing position moves clear of the stowed guns, the pelvis, the shoulder joint and the cluster's own orbs. Presentation only (never read by the simulation). Pure."
- `k_main_jet_slides`' `\brief`: "Every non-zero slide, by suit, role, then jet index: the mains' rows and the shoulders' forward-down rows. A (suit, role, jet) without a row slides 0. (...)" The rest is unchanged.
- `thrusterJetSlideMm`'s `\detail`, the closing sentences become: "So the left twin's slide is the right twin's with `right` negated; `|slide| == d`; every role without a row (`k_waist`, the heel roles) slides 0 at every jet, and `k_shoulder` slides only along its down-forward jet. Every row that is not down-forward is a main role's and has an anchor (a down-forward row reads none)."
- `MainJetSlide`'s `\brief` already says "the orb of `role` on `suit`". The measured clause list gains "the shoulder joint": "(measured: the least whole millimetre at which its exhaust column clears the body, legs excepted on a main's down-forward jets, the glutes, the stows, the arm sockets, the other orbs and their trunks, with the whole cluster slid for the same world exhaust)".
- `thrusterSlideMm`'s "zero for every role without a row." stays as is (still true).

`src/unbound/render/entity_effects.hpp:444`: "by zero for a role without a row (heel, shoulder, waist)" becomes "by zero for a role without a row (heel, waist) and for a shoulder off its forward-down jet's face".

Check the "face" wording against `thrusterSlideMm`: a shoulder's only non-zero lattice value is `(0, 1, -1)`. The interpolation puts weight on it only when `q.y > 0` and `q.z < 0`. So a shoulder's slide is zero exactly when `e.y <= 0 || e.z >= 0` in its bone axes. The coder may write that condition instead of "off its forward-down jet's face": "and for a shoulder whenever its axis is not both forward and downward".

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `thruster_field.hpp` | `//unbound/modelling:thruster_field` | 80 of 1628 |
| `thruster_slide.hpp` | `//unbound/modelling:thruster_slide` | 74 |
| `entity_effects.hpp` (Doxygen) | `//src/unbound/render:entity_effects` | 23 |

- Files: those three headers. Modules: `modelling`, plus one Doxygen phrase in `render`.
- About 15–30 coder turns.

### Derived data

None baked. `buildThrusterClearance`'s tables, `suitExhaustRays`, the pack shell and wings carve, and the suit meshes are built at start-up from the masks and the table. The relation tests sf-3 ran (pads, tube arms, helmet, stows, orbs, sockets, suit mesh, pack) all hold with the new rays.

## Acceptance criteria

1. `thrusterForbiddenMask` follows the two rules. Its Doxygen reads as the sketch.
2. `k_main_jet_slides` has 31 rows: the 28 before plus the three shoulder rows, in suit, role, jet order.
3. The Doxygen of `thruster_slide.hpp` and `entity_effects.hpp:444` reads as the sketch. `grep -rn "heel, shoulder, waist\|k_shoulder\`, \`k_waist\`, the heel" src unbound` prints nothing.
4. `suitThrusterFieldViolations` and `suitThrusterStowViolations` are empty on every suit, and `armSocketFlameHits` is 0 on every row's root. These are the existing tests, still green.
5. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`thrusterForbiddenMask`, every suit, for `k_shoulder` and (on the heavy) `k_waist`:
- each bit equals the documented rule;
- allowed counts are 20 and 15;
- the shoulder allows no `(-1, f, u)` with `f != -1`;
- the waist forbids `(0, 1, 1)` and `(-1, -1, u)`, and allows `(0, 1, 0)`.

The main and heel rules are unchanged (existing tests).

`k_main_jet_slides`:
- every row's role is in `thrusterRoles(row.suit)` and is a main role or `k_shoulder`;
- every `k_shoulder` row is down-forward (`forward == 1 && up == -1`);
- every row that is not down-forward has exactly one anchor;
- every row's jet is allowed by its role's mask;
- distances positive; ordering by suit, role, jet index.

`thrusterJetSlideMm`, every suit:
- `k_shoulder` along `(0, 1, -1)` is `(σ d, 0, 0)` with `d` the row's distance (compare with the row, not a literal); zero at every other jet;
- `k_waist` and the heel roles are zero at every jet.

`thrusterSlideMm` for `k_shoulder`: zero whenever `e.y <= 0 || e.z >= 0` (bone axes); non-zero, along `±right`, when `e.y > 0 && e.z < 0`.

`thrusterFiring` / `thrusterPodAllows` (`thruster_firing_test`): the light's `TheLightUpAndBack…ShouldersFollowDark` test is rewritten. Along chest-frame `(0, 1, -1)` at rest, the light's shoulder orbs now fire with the mains (they no longer follow dark).

Smoke:
- On the light at rest, along the shoulder's forward-down exhaust `(0, 1, -1)` (chest frame), `thrusterFiring` lights both shoulder orbs. sf-3 showed exactly this.
- `slewedThrusterPodPoses` on the medium, settled on an axis whose bone components are `(0, 1, -1)` for both shoulder pods, draws each at its rest centre plus `σ d` along the bone's `right` (the row's distance). On the idle axis it draws them back at rest.
- On medium and heavy, whether the shoulders fire along `(0, 1, -1)` also depends on the other pods and the tuck table. The contract there is the empty strict field (criterion 4), not a firing count.

Must not test the distances or counts beyond the documented rules as literals, or the probe margins.

## Playtest steps

P-REN-131 (the orchestrator files it; P-REN-130 is `PLAN-backside-slid-orbs`'s):
1. Any suit, `suit_model = mesh`. Jet up while backpedalling (exhaust forward-down).
   - Correct: the shoulder orbs now fire too, their flames pointing forward and down past the arms. On the medium they first move about 3 cm outward.
   - Wrong: the shoulder orbs stay dark, or a shoulder flame starts inside the shoulder ball.
2. Heavy suit.
   - (a) Jet up while backpedalling: the waist orbs at the flanks now also fire forward-and-down.
   - (b) Dive forward and down: they fire back-and-up.
   - Correct: no waist flame crosses a stowed gun or the chest. Wrong: the waist orbs stay dark in either move.
3. Any suit at rest: nothing moves compared with before.

## Sequencing

1. `thruster_field.hpp`: the two rules and their Doxygen. Builds. `thruster_field_test`'s mask pins fail until the tester's round.
2. `thruster_slide.hpp`: the three rows, the array size, the Doxygen. Builds.
3. `entity_effects.hpp`: the Doxygen phrase. Builds.
4. Run the merge-gate scripts; hand off.

No coder step touches tests or merges. Do not run in parallel with another plan that edits these three headers.

On landing, the orchestrator:
- updates `docs/status/presentation.md`'s thruster-field sentence: the shoulders fire every direction without an inward part and inward-back, sliding out for forward-down; the heavy's waist fires outward, back, down without an inward part, and straight forward;
- marks item (b) of `PLAN-backside-thruster-fields` done.

## Out of scope / follow-ups

- Rename the slide table's `main` names now that the shoulders slide too (housekeeping).
- The foot art (`PLAN-backside-thruster-fields` (c)), then `PLAN-backside-handover`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed declaration has its Doxygen in the sketch; no new function.
- [x] Every number has a source (sf-2 slides; counts recomputed from the rules: shoulder 17 + 3 = 20; waist 9 + 3 + 2 + 1 = 15).
- [x] Every "Current state" claim is cited from code read for this plan (a905f9c).
- [x] The premises carry probes sf-1..sf-3 with sanity passed; derived data: none baked.
- [x] P-REN-131 follows P-REN-130; no issue ID is closed or named except 26-11-25-14 (exists); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; three headers.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
