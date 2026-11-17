# PLAN-thruster-roots-stacked: the heavy's main and waist trunks root beside the ridge in two layers

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (thruster roots), ISSUE 26-11-16-01, 26-11-16-02, 26-11-16-14
Concept sources: none (drawn trunks only; orb centres and `guidance/` rows untouched; no deviation file touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the heavy the fourth main trunk roots on the hip's corner (188 mm from the mid-plane), not beside the ridge, and the waist trunks root on the lower back inside the seat form's cheek and pass 1.8 mm inside a stowed small-slot gun.
Developer decision (runway decision 20): the roots come from beside the ridge in two stacked layers under the small stow, three in the lower layer (the outermost is the waist trunk's) and two in the upper layer.
The outermost main then roots at 133 mm and the waist at 153 mm, all on the back; the waist trunk leaves from above the stow floor and clears the guns.

## Scope

- In: `thrusterRoots`' rule for a side with more than two ridge pods (mains and waist): lanes half a pitch apart, alternating a lower layer on the back and an upper layer standing off it; the lower layer's knee further down than the upper's.
- In: the waist pod takes a ridge lane (bone `k_chest`, no knee) instead of the lower-back rule; the lower-back rule and its constants go.
- In: the trunk contract extended to the waist trunk and amended for the upper layer and MERC's pack panel.
- In: ISSUE 26-11-16-02 and 26-11-16-14 closed.
- Out: the light and the medium (at most two ridge pods per side): their roots, knees and trunks stay exactly as they are.
- Out: orb centres, `modelling:suit`, the firing rule, the pack carve.
- Out: `k_thruster_root_share` (ISSUE 26-11-02-12 stays open), the trunk-to-thruster transition and the taste points of ISSUE 26-11-16-01 (that issue stays open, narrowed by the orchestrator to those).
- Out: trunks on a posed body (as today: rest only).

## Current state

- `src/unbound/render/thruster_root.hpp/.cpp`: `thrusterRoots(suit)` gives one `ThrusterRoot{bone, point, tangent, knee}` per pod of `suitThrusters(suit)`.
  - Mains (`isMainThruster`): rank by `|c.right|` per side; lane `x = spineRidgeHalfWidthMm(suit, u_r) + k_root_flank_gap_mm (20) + rank * k_root_pitch_mm (40)`; root cast along `+forward` at `(x, ·, u_r)`, `u_r = T.base.up - T.radius - k_root_tube_drop_mm`, sunk `k_root_sink_mm` (10); knee cast at `u_k = floor - k_root_knee_drop_mm (30)`, standing `k_root_knee_stand_mm` (15) off; tangent `unit((0, 0, -1) + k_root_lean n)`; bone `k_chest` (`mainRoot`, `mainRank`).
  - `k_waist` (heavy only): the lower-back rule on bone `k_pelvis` (`lowerBackHit`, `lowerBackRank`, `takesUpperRow`, `isLowerBackPod`, `pelvisHalfWidthMm`; constants `k_root_stagger_mm`, `k_root_floor_margin_mm`, `k_root_band_span`). No other reader of those constants (grep over `src`, `tools`).
  - Shoulder and foot rules: untouched by this plan.
- Pods per side (`unbound/modelling/suit/thruster_placement.hpp`, probe output): light one main; medium two mains; heavy four mains (orbs at right 50, 100, 150, 220) and one waist (290, -190, 1411; stow floor 1211).
- Reader: `src/unbound/render/entity_effects.cpp` poses `root.point`, `root.tangent` and `root.knee` on `root.bone` ("a root and its knee ride the root's bone, which need not be the pod's"); nothing else reads `thrusterRoots`.
- Trunk shape: `render/thruster_stalk.hpp` (`thrusterDropSpan`, `thrusterStalk`, `k_thruster_root_share` 0.75, radius 18.75 to 25 mm).
- Issues: 26-11-16-01 (spacing: this plan; transition gap and taste points: not this plan), 26-11-16-02 and 26-11-16-14 (their `\todo` lines sit above `thrusterRoots`).

## Design

One file pair, `src/unbound/render/thruster_root.hpp/.cpp`. No new dependency.

**Ridge pods.** A ridge pod is a main or the waist (`isRidgeThruster`). Per side they rank by `|c.right|`, ties by index: rank `k` of `n`.

**Flat (`n <= 2`: light, medium).** Exactly today's main rule: lane `x_0 + k * k_root_pitch_mm`, knee at `floor - k_root_knee_drop_mm`. (No suit with `n <= 2` has a waist.)

**Stacked (`n > 2`: heavy).** Lane `x_0 + k * k_root_pitch_mm / 2`. Even `k` is the lower layer, odd `k` the upper layer with `lift = k_root_layer_mm`:
- root: the root cast's hit moved `lift - k_root_sink_mm` along its outward normal;
- a main's knee: cast at `floor - k_root_knee_drop_mm` (upper layer) or `floor - k_root_lower_knee_drop_mm` (lower layer), moved `k_root_knee_stand_mm + lift` outward; tangent as today;
- the waist (no knee): tangent by the knee-less rule (`unit(n + w)` or `n`), bone `k_chest`.

On the heavy that is, inner to outer: lower main (lower layer), rear main (upper), lower outer main (lower), upper main (upper), waist (lower): the upper layer carries the two higher orbs and turns to them first; the lower layer runs 20 mm further down the back and turns under them.

Probes (heavy, every allowed jet and the idle axis; `generated/probe/root-layers-1/`, BASE `4d2b768`; `root-layers-2/`, BASE `81ab6f0`; sanity: the flat lanes reproduce the production roots within 0.5 mm, round 2 reproduces round 1's rows):
- Free depth between the back and a stowed small-slot gun at root height: 51 mm (light), 57 mm (medium), 68 mm (heavy, growing outward).
- Chosen row (pitch 40, layer 32, lower knee drop 50; rule fixed before the run: feasible, then smallest outermost lane, then smallest drop): outermost lane 153.4 mm (the waist; the outermost main 133.4; today 188); trunks into each other at idle at most 5.1 mm (rear main against lower outer main, at up 1230); mains at least 5.5 mm from a small-slot gun and 196.2 mm from a medium-slot gun; at most 1.4 mm deeper in the body than their radius; clear of the spine ridge by 28.0 mm; an upper-layer trunk's centre up to 5.8 mm inside MERC's pack panel (`packRidgeOutsideMm`); never past the seat form. Waist trunk: 17.9 mm from a small-slot gun, 27.8 mm from a medium-slot gun, at most 0.9 mm into a main trunk.
- Medium stacked: not feasible in any of 90 rows (the upper trunk enters the small-slot gun by 1.0 to 7.6 mm), so `n <= 2` stays flat.
- Knee drop 30 for both layers fails (trunks 10.6 mm into each other); drops past 70 fail again (the inner lower main meets its neighbours).

Numbers (engineering, from the probe), all in `thruster_root.hpp`:

| Constant | Value |
|---|---|
| `k_root_layer_mm` | 32.0 |
| `k_root_lower_knee_drop_mm` | 50.0 |
| `k_root_pack_sink_max_mm` | 8.0 (measured 5.8) |
| removed | `k_root_stagger_mm`, `k_root_floor_margin_mm`, `k_root_band_span` |

`k_root_pitch_mm`'s `\todo ISSUE 26-11-16-01` line stays (the issue stays open for the transition).

### Public API sketch

```cpp
/// \brief How far an upper-layer root and knee stand further off the back than a lower-layer one
///   (mm): the upper trunk lies in the groove between two lower trunks (engineering).
inline constexpr double k_root_layer_mm = 32.0;
/// \brief How far a lower-layer main trunk's knee sits below the stow floor on a stacked side
///   (mm): it turns to its orb under the upper layer's trunks (engineering).
inline constexpr double k_root_lower_knee_drop_mm = 50.0;
/// \brief How deep an upper-layer trunk's centre may lie inside MERC's pack panel
///   (`packRidgeOutsideMm`) (mm): the roots may come from the ridge (engineering).
inline constexpr double k_root_pack_sink_max_mm = 8.0;

/// \brief Whether `role` roots beside the ridge: a main thruster or `k_waist`.
[[nodiscard]] constexpr bool isRidgeThruster(ThrusterRole role) {
    return isMainThruster(role) || role == ThrusterRole::k_waist;
}
```

`thrusterRoots` Doxygen: the "main pods" and "`k_waist`" bullets are replaced by one:

```cpp
///   - ridge pods (`isRidgeThruster(role)`): `bone == k_chest`; `knee` set on a main, nullopt on
///     the waist. Per side the ridge pods rank by `|c.right|`, ties by index: rank `k` of `n`.
///     With `u_r = T.base.up - T.radius - k_root_tube_drop_mm`, `x_0 = spineRidgeHalfWidthMm(suit,
///     u_r) + k_root_flank_gap_mm`: a flat side (`n <= 2`) has `x = x_0 + k k_root_pitch_mm`,
///     `lift = 0`, `u_k = floor - k_root_knee_drop_mm`; a stacked side (`n > 2`) has `x = x_0 + k
///     k_root_pitch_mm / 2`, and for even `k` (the lower layer) `lift = 0`, `u_k = floor -
///     k_root_lower_knee_drop_mm`, for odd `k` (the upper layer) `lift = k_root_layer_mm`, `u_k =
///     floor - k_root_knee_drop_mm`. Root and knee are cast from behind the body along `+forward`
///     at `(x, ·, u_r)` and `(x, ·, u_k)` onto the drawn chest, abdomen, pelvis, yoke and hip
///     joints and the seat form (`seatFormOutsideMm`, render/seat_form.hpp). `point` is the root
///     hit moved `lift - k_root_sink_mm` along its outward normal `n`, rounded to whole mm. A
///     main: `tangent = unit((0, 0, -1) + k_root_lean n)`, `knee` the knee hit moved
///     `k_root_knee_stand_mm + lift` outward along its normal, rounded to whole mm. The waist:
///     `tangent` by the knee-less rule below. So `floor < point.up < T.base.up - T.radius` on a
///     lower-layer or flat root (an upper-layer root within `k_root_layer_mm` of that band),
///     `knee.up < floor`, a main's `tangent.z < 0`, per side the roots' `|right|` rise strictly
///     with rank, and on a stacked side every upper-layer knee lies above every lower-layer
///     knee;
```

The trunk bullets after "At rest, for every jet direction..." change as follows (the others stay):

```cpp
///   - no sample lies deeper inside `suitBody(suit)`, the `k_backpack` landmark included, than its
///     radius plus `k_root_sink_mm`; on a ridge pod's trunk nor deeper inside the seat form;
///   - no sample's centre lies inside the spine ridge (`spineRidgeOutsideMm`), and none inside the
///     pack panel (`packRidgeOutsideMm`, render/pack_ridge.hpp) but an upper-layer trunk's, by at
///     most `k_root_pack_sink_max_mm`;
///   - on a ridge pod's trunk no sample's surface (centre less radius) lies inside a stow solid of
///     `armLayoutStowsAt(suit, floor)` (animation/arm_layout.hpp), small or medium slot;
///   - ridge trunks of one side overlap each other by at most `k_root_pair_overlap_max_mm` at
///     `k_thruster_idle_axis` (sample surfaces).
```

The trunk sentence becomes: "... over `{thrusterStalk(point, tangent, c, e, ...).curve}` without a knee and over `{thrusterDropSpan(point, tangent, knee, (0, 0, -1)), thrusterStalk(knee, (0, 0, -1), c, e, ...).curve}` with one" (unchanged), and the two `\todo` lines for ISSUE 26-11-16-02 and 26-11-16-14 are removed.

### Blast radius

- `thruster_root.hpp` (`//src/unbound/render:thruster_root`): 24 dependents; constants and Doxygen, `thrusterRoots`' signature unchanged.
- Size: 2 source files, 2 issue files; one module; about 40 coder turns.

### Derived data

- No hold table, layout, map, kernel hash or snapshot version: roots are drawn only.
- Relation tests the new values touch (`src/unbound/render/thruster_root_test.cc`, the tester's), with the probe's margins on the heavy: stow gap 5.5 mm (small slot, mains), pair overlap 0.9 mm under the 6 mm bound, body depth 8.6 mm under its bound, pack panel 2.2 mm under the new 8 mm bound. The light's and medium's margins are unchanged (their roots are).
- `docs/background/suit.md` if it says where the waist trunks root (developer's file; orchestrator flags it).

## Acceptance criteria

- Light and medium: every `ThrusterRoot` (point, tangent, knee, bone) equals the parent commit's.
- Heavy: per side five ridge roots on bone `k_chest`, `|right|` rising strictly with the orbs' `|right|`; the waist's has no knee; the two upper-layer mains' knees lie above the two lower-layer mains' knees; left and right mirror exactly.
- Heavy: every bullet of the trunk contract holds over every allowed jet and the idle axis (stow solids, body depth, seat form, spine ridge, pack panel within `k_root_pack_sink_max_mm`, pair overlap, samples ahead of the root).
- Heavy: no ridge root's `|point.right|` exceeds 160 mm (was 188).
- `lowerBackHit`, `lowerBackRank`, `takesUpperRow`, `isLowerBackPod`, `pelvisHalfWidthMm` and the three removed constants are gone.
- `docs/issues/low-26-11-16-02-*.md`, `low-26-11-16-14-*.md` and their `\todo` lines are gone; ISSUE 26-11-16-01's line stays.
- Shots before and after of `tools/scene_viewer/scenes/thruster_a_idle.sh` and `faction_d_thrusters.sh` for the heavy of each faction are in the hand-off directory; the art critic judges the root bundle from behind and from the side, with and without a small-slot gun stowed.

## Test contract

`isRidgeThruster`: true for the four main roles and `k_waist`, false for `k_shoulder` and the foot roles.

`thrusterRoots` (every suit; the stacked clauses on the heavy):
- One root per pod, in `suitThrusters` order; mirror rule.
- Flat side: the documented lane, knee height and tangent relations (as today).
- Stacked side: lanes half a pitch apart in rank order; even ranks sunk `k_root_sink_mm` under the cast surface (1 mm), odd ranks `k_root_layer_mm - k_root_sink_mm` off it (1 mm, along the hit's normal); knee heights by layer; knee stand by layer; waist: bone `k_chest`, no knee, tangent by the knee-less rule (unit, within 90 degrees of the normal).
- Trunk contract bullets as documented, sampled with `sampleTube` at `k_thruster_stalk_samples`, for every allowed jet and the idle axis.
- Boundary: a suit with exactly two ridge pods per side (the medium) is flat; with five (the heavy) stacked. No shipped suit has three or four: not tested.
- Smoke: `thrusterRoots` for each suit returns without throwing and `entity_effects`' pod poses for a standing agent carry a knee exactly on the mains.
- Not to be tested: the constants' values, the measured margins, root coordinates as literals.

## Playtest steps

- P-REN-96 Root bundle (heavy, each faction, `tools/scene_viewer/scenes/thruster_a_idle.sh` and in game from behind and from the side, with and without a small-slot gun stowed, idle and jetting up): five trunks per side leave the back beside the ridge as one bundle, three on the back and two on top of them; the two upper ones turn back to the higher orbs first, the lower ones a little further down; the waist trunk leaves the bundle's outer edge and rises to the waist orb. Correct: a tidy stack close to the ridge, nothing from the hip's corner, the stowed gun lying on the bundle. Wrong: a trunk through a stowed gun; trunks cutting visibly through each other; an upper trunk's start hanging in the air above the back; the waist trunk stabbing through the cheek. Over: the bundle so thick that the small-slot gun appears to float on it. The medium and light look as before.

## Sequencing

1. `thruster_root.hpp`: the three constants, `isRidgeThruster`, the restated Doxygen; `thruster_root.cpp`: one ridge rule (rank over ridge pods, flat or stacked) replacing `mainRoot`/`mainRank` and the lower-back helpers; remove the dead helpers and constants. Builds alone.
2. Delete the two issue files and their `\todo` lines. Run the two scene scripts on the parent commit and after for the hand-off.

Shares no file with the tasset or arm-lift plans; not in parallel with another plan on `thruster_root`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (drawn only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: an upper-layer root starts 22 mm off the back, resting on the two lower trunks beside it (about 3 mm of air under it by arithmetic): whether that reads as growing from the bundle is the art critic's call. MERC's straight stilts and DEEP's antenna sleeves on the stacked lanes were not measured separately (the contract and the probe sample the trunk curve). The posed body. The look (the prober cannot render).
