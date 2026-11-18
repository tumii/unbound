# PLAN-thruster-trunk-join: a thruster trunk runs into its nozzle without a crease

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (thruster carriers), through ISSUE 26-11-16-01 item (a); the developer put it in scope on 2026-11-18.
Concept sources: none (no guidance row describes the trunk; no deviation file touches it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On CORE and DEEP suits a thruster's trunk ends in a short straight piece that meets the nozzle bell at up to 90 degrees at rest, with nothing rounding the joint, so a wedge shows (worst on the heavy's upper main). The trunk's curve now ends on the bell's back, arriving along the exhaust axis, so trunk and bell are one line; the straight piece goes.

## Scope

- In:
  - `thrusterStalk` ends its curve on the bell's back (`bell_mm`) instead of the nozzle.
  - `addThrusters` draws the whole trunk path, no neck; a ball closes DEEP's trunk at the bell.
  - `thrusterTentaclePath` and `k_thruster_tentacle_end_clearance_mm` are deleted.
  - Item (a) leaves the issue file of ISSUE 26-11-16-01.
- Out (non-goals and follow-ups):
  - MERC's stilts and orbs: not touched (the stilt ends inside the orb mesh).
  - Roots, knees, lanes, trunk radii, `k_thruster_root_share`: not touched (items (b) and (c) of the issue, and ISSUE 26-11-02-12, are a later plan).
  - The flame, the outlet, the firing rule, pod poses: unchanged; `nozzle_mm` stays where it is.
  - The turn that remains when a thruster fires back toward its own root (see Design): accepted, covered by the ball.

## Current state

Read at `a0d2104`.

- `src/unbound/render/thruster_stalk.{hpp,cpp}` (`//src/unbound/render:thruster_stalk`): `thrusterStalk(root_mm, root_tangent, center_mm, axis, outlet_depth_mm, radius_mm)` builds one cubic from the root to `nozzle_mm = center_mm + outlet_depth_mm axis`, arriving along `axis` when `axis · u >= 0` (`u` the unit chord), else along `unit(axis - (1 + k_thruster_arrival_lead) c u)`. `thrusterTentaclePath(path)` cuts a sampled path `R + k_thruster_tentacle_end_clearance_mm` = 37 mm of arc before its end. `k_thruster_nozzle_length_mm` = 25 = `k_thruster_stalk_radius_mm`.
- `src/unbound/render/entity_effects.cpp`, `addThrusters` and its file-local helpers `thrusterPodStalk`, `thrusterStalkPath`, `addThrusterStalkEnds`: for `k_tentacle_stalk` and `k_antenna_stalk` the path `Q` is sampled over the drop span (pods with a knee) and the stalk curve; the drawn trunk is `P = thrusterTentaclePath(Q)`; `addThrusterStalkEnds` draws the socket sphere, a straight frustum (the neck) from `P`'s last centre to `neck_end = nozzle_mm - axis * k_thruster_nozzle_length_mm`, the bell frustum from `neck_end` to `nozzle_mm`, and the disc. `addStripedTube` (CORE) draws a sphere on its path's first and last sample; `addTelescopingTube` (DEEP) draws none. The contract is `addThrusters`' Doxygen in `entity_effects.hpp` (the `k_tentacle_stalk`, `k_antenna_stalk` bullet).
- `src/unbound/render/thruster_root.hpp`: the trunk relations of `thrusterRoots` are stated over `sampleTube` of `thrusterStalk(...).curve`; `thruster_root_test.cc` (`trunkAlong`) and `entity_effects_test.cc` (`expectTrunkAheadOfItsRoot`) compose the trunk the same way, through `thrusterStalk`.
- No other caller of `thrusterStalk`, `thrusterTentaclePath` or `ThrusterStalk::nozzle_mm` of this header exists (`animation/thruster_mount.hpp` has an unrelated struct of the same name in namespace `unbound`).
- ISSUE 26-11-16-01, `docs/issues/low-26-11-16-01-thruster-trunk-transition.md`: items (a) transition, (b) stubs, (c) taste.

## Design

Probe `generated/probe/trunk-join-1/` (BASE `a0d2104`; sanity held: 33 existing tests pass, the heavy's upper main at `(220, -245, 1171)`; no fixes), every right pod of every suit at rest, the idle axis and every allowed jet (163 rows):

| | light | medium | heavy |
|---|---|---|---|
| Today, turn neck to bell, idle axis, worst | 64° | 70° | 91° (upper main 90°) |
| Today, the same over allowed jets, worst | 127° | 128° | 129° |
| Curve ending on the bell's back: turn at the bell where `axis · u >= 0` | 0° | 0° | 0° |
| The same where `axis · u < 0`, worst | 70° | 74° | 79° |

With the curve ending on the bell's back every test of `thruster_root_test` still passes (run with the stalk's depth shortened by the bell length).

Rule: the stalk's curve ends on `bell_mm = nozzle_mm - k_thruster_nozzle_length_mm axis`; the chord `u` and the span `L` are measured to `bell_mm`. The bell is the straight piece from `bell_mm` to `nozzle_mm` along `axis`. Where `axis · u >= 0` the trunk arrives along `axis`: no turn. Where the exhaust points back at the root the arrival is the existing forward-turned direction and a turn stays at the bell; a ball of the stalk radius on `bell_mm` closes it. That ball reaches exactly to the disc's plane (`k_thruster_nozzle_length_mm == k_thruster_stalk_radius_mm`), inside the bell and behind the disc's proud face, so the disc always shows whole; the 12 mm clearance and the cut are no longer needed.

Drawing, per stalk-style pod: `T = thrusterStalk(...)` as today; `Q` the sampled path as today (now ending on `T.bell_mm`); the trunk is drawn along the whole of `Q`. CORE: `addStripedTube(Q)` (its end sphere is the ball). DEEP: `thrusterAntenna(Q)` or `thrusterKneeAntenna(Q, K.arc_mm)` as today with `Q` in place of `P`, then a sphere of `T.radius_mm` on `T.bell_mm` in `armor_color`. Then the socket sphere, the bell frustum from `T.bell_mm` to `T.nozzle_mm`, the disc. No neck frustum. `addThrusterStalkEnds` loses its `neck_start` parameter.

No constant changes value. `k_thruster_tentacle_end_clearance_mm` is deleted.

### Public API sketch

`src/unbound/render/thruster_stalk.hpp`:

```cpp
/// \brief A thruster stalk: its curve from the root to the bell's back, the root, the bell's back
///   and the nozzle (world mm), its unit exhaust axis and the tip radius.
struct ThrusterStalk {
    CubicSpan curve;
    Vec3<double> root_mm{};
    Vec3<double> bell_mm{};
    Vec3<double> nozzle_mm{};
    Vec3<double> axis{};
    double radius_mm = 0.0;
};

/// \brief The trunk from `root_mm`, leaving along `root_tangent`, to the back of the nozzle bell
///   of the pod at `center_mm` with exhaust `axis`.
/// \pre `root_tangent` and `axis` unit; `outlet_depth_mm >= 0`; `radius_mm > 0`; every input
///   finite. A root on the bell's back gives a curve of four equal points.
/// \detail `nozzle_mm = center_mm + outlet_depth_mm axis`, `bell_mm = nozzle_mm -
///   k_thruster_nozzle_length_mm axis`, `L = |bell_mm - root_mm|`, `s = k_thruster_stiffness`, `u =
///   (bell_mm - root_mm) / L`, `c = axis · u`, the arrival `a = axis` when `c >= 0` or `L == 0`,
///   else `a = unit(axis - (1 + k_thruster_arrival_lead) c u)`; `curve = (root_mm, root_mm + s L
///   root_tangent, bell_mm - s L a, bell_mm)`, `axis` and `radius_mm` as given. Consequences: the
///   curve starts on the root along `root_tangent`; it ends on the bell's back moving along `axis`
///   when the exhaust does not point back at the root, so the bell, the straight piece from
///   `bell_mm` to `nozzle_mm`, continues it without a turn; otherwise it ends moving forward along
///   the chord (`a · u > 0`), so no hairpin forms, `a` varies continuously with `axis`, and the
///   trunk turns into the bell by the angle between `a` and `axis`. The nozzle lies on the orb's
///   outlet sphere exactly as an orb's does, so a flame starts where an orb's flame starts;
///   `bell_mm` and `nozzle_mm` move continuously with `axis`. For `root_tangent == axis` along the
///   chord the curve is straight. Pure, deterministic.
[[nodiscard]] ThrusterStalk thrusterStalk(Vec3<double> const& root_mm,
                                          Vec3<double> const& root_tangent,
                                          Vec3<double> const& center_mm, Vec3<double> const& axis,
                                          double outlet_depth_mm, double radius_mm);
```

Same header, other edits:
- `k_thruster_nozzle_length_mm`'s brief becomes: "The nozzle bell's length (mm): as long as the stalk radius, so the ball that ends a trunk on the bell's back reaches the disc's plane and no further (engineering)."
- Delete `k_thruster_tentacle_end_clearance_mm` and `thrusterTentaclePath` (declaration, definition).
- `thrusterDropSpan`'s Doxygen stays (the stalk from the knee still starts on the knee along the knee tangent).
- The file comment's second sentence becomes: "Its bell ends on the orb's outlet, so a flame starts where an orb's flame starts."

`src/unbound/render/entity_effects.hpp`, `addThrusters`, the `k_tentacle_stalk`, `k_antenna_stalk` bullet: keep the text up to and including "one taper over the whole trunk." (it defines `T` and `Q`), then replace the rest of the bullet by:

```
///     Then: a socket sphere of `k_thruster_root_share T.radius_mm` at `root_mm` in `armor_color`;
///     the stalk along the whole of `Q`, which ends on `T.bell_mm`, body `armor_color`
///     (`k_tentacle_stalk`: `addStripedTube(Q)` with stripes `eyeOrbColor(effect_color)` at
///     `k_glow_peak_tentacle_stripe`, whose end sphere lies on `T.bell_mm`; `k_antenna_stalk`:
///     `addTelescopingTube(thrusterAntenna(Q))` with rings `eyeOrbColor(effect_color)` at
///     `k_glow_peak_telescope_ring`, a dark shade so lit colour plus glow keeps the hue; on a pod
///     with a knee, `K` the sample of `Q` on the knee (index `k_thruster_stalk_samples`), instead
///     `addTelescopingTube(thrusterKneeAntenna(Q, K.arc_mm))`, whose only rings lie past the knee,
///     and, when `Q` reaches past the knee, a joint sphere of `K.radius_mm` on `K.center_mm` in
///     `armor_color` that closes the bend; in both cases a sphere of `T.radius_mm` on `T.bell_mm`
///     in `armor_color`); the bell, a frustum from `T.bell_mm` to `T.nozzle_mm`, from the stalk
///     radius to `k_thruster_nozzle_mouth_share` of it, in `armor_color`; a nozzle disc on
///     `T.nozzle_mm` about `T.axis` of the flame's base radius and half thickness
///     `k_thruster_disc_half_thickness_mm` in the dish colour, at the dish glow. The sphere on
///     `T.bell_mm` reaches the disc's plane and no further, so the disc shows whole whichever way
///     the trunk arrives.
```

### Existing tests

`src/unbound/render/thruster_stalk_test.cc` (the coder adapts these to the new contract):
- `ThrusterTentaclePathTest.*` (five tests) and their helpers: delete.
- `ThrusterStalkTest.TheCurveRunsFromRootToNozzleWithStiffnessHandles`, `TheCurveLeavesAlongTheTangentAndNeverArrivesBackward`, `AnExhaustPointingBackArrivesForwardAlongTheChord`, `TheArrivalIsTheAxisUpToThePerpendicular`, `TheArrivalIsContinuousAcrossThePerpendicular`, `TheArrivalVariesContinuouslyOverTheWholeTurn`, `AnAxisAlongTheChordGivesAStraightCurve`, `ARootOnTheNozzleGivesFourEqualFinitePoints` and the helper `arrivalOf`: the curve's end and the chord are `bell_mm`'s, not `nozzle_mm`'s; rename where the name says "nozzle".
- `TheNozzleIsTheOutletAlongTheCurrentAxis`, `TheNozzleMovesContinuouslyWithTheAxis`, the `ThrusterDropSpanTest`, antenna and knee-antenna tests: expected to pass unchanged.

`thruster_root_test.cc` and `entity_effects_test.cc`: expected to pass unchanged (probe).

### Blast radius

| Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|
| `//src/unbound/render:thruster_stalk` | 26 |
| `//src/unbound/render:entity_effects` | 23 |

One module (`render`). Changed files: `thruster_stalk.hpp`, `thruster_stalk.cpp`, `thruster_stalk_test.cc`, `entity_effects.hpp`, `entity_effects.cpp`, the issue file, the shots script. About 40 coder turns without art rounds.

### Derived data

None checked in. Trunks are composed per frame. No simulation, wire, map or kernel-hash input is touched.

## Acceptance criteria

- `tools/run_tests.sh` passes.
- `thruster_stalk.hpp` declares neither `thrusterTentaclePath` nor `k_thruster_tentacle_end_clearance_mm`; `grep -rn "thrusterTentaclePath\|k_thruster_tentacle_end_clearance_mm" src unbound tools` is empty.
- `thrusterStalk(...).curve.control_mm[3]` equals `bell_mm`, and `bell_mm == nozzle_mm - k_thruster_nozzle_length_mm * axis`, for every input.
- `addThrusters` draws no frustum between a trunk's end and `bell_mm` (no neck in `entity_effects.cpp`); `addThrusterStalkEnds` has no `neck_start` parameter.
- The diff leaves `thruster_root.{hpp,cpp}`, `thruster_root_test.cc` and every file outside `src/unbound/render/`, `docs/issues/` and `generated/sv/` untouched, except the tester's files.
- `docs/issues/low-26-11-16-01-thruster-trunk-transition.md` no longer has item (a); its "Done when" sentence reads "Done when a plan has closed (b) and the developer has ruled on (c)."; the "Where" line no longer names the trunk-to-nozzle join.
- The commit message names `generated/sv/thruster-trunk-join/` with `before/` and `after/` shots (see Playtest steps).
- In the `after/` shots no wedge, gap or step shows between a trunk and its bell on any suit of CORE and DEEP at rest; MERC's shots are identical before and after.

## Test contract

`thrusterStalk`:
- `nozzle_mm == center_mm + outlet_depth_mm * axis`; `bell_mm == nozzle_mm - k_thruster_nozzle_length_mm * axis`; `root_mm`, `axis`, `radius_mm` returned as given.
- Curve: `control_mm[0] == root_mm`, `control_mm[3] == bell_mm`, `control_mm[1] == root_mm + s L root_tangent`, `control_mm[2] == bell_mm - s L a` with `L`, `u`, `c`, `a` as documented (measured to `bell_mm`).
- Classes of `axis` against the chord to the bell: `c > 0` and `c == 0` (arrival is `axis`); `c < 0` (arrival is the documented turned direction, `a · u > 0`); `axis == u` with `root_tangent == u` (straight curve, points in order); `axis == -u`.
- Continuity: `a` and `bell_mm` vary continuously with `axis` over a whole turn, across `c == 0` included (both branches give `axis` there, so no value either side needs pinning).
- `L == 0` (root on the bell's back): four equal finite points.
- Outlet depths: 0, the pod's `k_pod_outlet_depth_share * radius`, and one larger than `k_thruster_nozzle_length_mm` (the bell's back lies behind or ahead of the pod centre; the relations above hold alike).
- Determinism: equal inputs, equal result.
- Precondition violations (non-unit vectors, negative depth, non-positive radius, non-finite input): undefined, not tested.

Smoke: for every suit, every pod of `suitThrusters`, with `thrusterRoots(suit)`, the idle axis and every jet allowed by `thrusterForbiddenMask`: compose the trunk as `thruster_root.hpp` documents (`thrusterDropSpan` to the knee where there is one, then `thrusterStalk`), sample it with `sampleTube`; the last sample's centre is `bell_mm`; where `axis · u >= 0` (`u` from the stalk's start to `bell_mm`) the last sample's tangent is `axis` within 1 degree.

Must not be tested: the values 25, 12, 37; the number or order of renderer draws; the size of the remaining turn where `c < 0`; anything about MERC's stilts.

## Playtest steps

One step, the next free `P-REN-<NN>`.

- Thruster trunks into nozzles (CORE and DEEP, each suit; third person from behind at rest, then jetting up, down and sideways, and dashing). Correct: every trunk runs into its nozzle bell as one curved line, the bell pointing along the flame; the glowing disc shows whole. Wrong: a wedge, gap or step between trunk and bell; a ball bulging past the bell's mouth or covering the disc; a flame starting beside its nozzle. Over: not applicable. Known and accepted: when a thruster fires back toward its own root (shoulder and waist thrusters firing up or inward) the trunk still turns sharply at the bell, rounded by a ball.

Shots for the art critic in `generated/sv/thruster-trunk-join/{before,after}/<faction>/`, by a script `generated/sv/thruster-trunk-join/shots.sh` modelled on `generated/sv/thruster-roots-stacked/extra.sh` (before from `main`'s scene viewer binary, after from the branch's). Per faction (`--ego-team` 0 merc, 1 core, 2 deep), common flags `--suit-model mesh --size 1280x720 --camera free --camera-frame body --weapons sword,none,none,none,none,none --fov 20`:

| Name | `--suit` | `--camera-at` | `--look-at` | Extra |
|---|---|---|---|---|
| `heavy_main` | heavy | `300,-1200,1300` | `215,-300,1165` | `--at 500` |
| `heavy_main_clay` | heavy | `300,-1200,1300` | `215,-300,1165` | `--mesh-view clay --at 500` |
| `medium_main` | medium | `200,-1155,1220` | `115,-255,1085` | `--at 500` |
| `light_main` | light | `130,-1125,1070` | `45,-225,933` | `--at 500` |
| `heavy_shoulder` | heavy | `420,-1225,2035` | `330,-325,1900` | `--at 500` |
| `medium_shoulder` | medium | `370,-1180,1860` | `285,-280,1725` | `--at 500` |
| `light_shoulder` | light | `320,-1135,1685` | `235,-235,1550` | `--at 500` |
| `heavy_feet` | heavy | `1100,80,400` | `290,80,150` | `--at 500` |
| `heavy_jet_up` | heavy | `750,-850,1200` | `60,-170,1230` | `--fov 30 --glow-percent 0 --do "jet:800@0,thrust_z:u:800@0" --at 300` |
| `heavy_jet_down` | heavy | `0,-1150,900` | `0,-170,1240` | `--fov 35 --glow-percent 0 --do "jet:800@0,thrust_z:d:800@0" --at 300` |
| `heavy_dash` | heavy | `1100,-190,1240` | `0,-190,1240` | `--fov 35 --glow-percent 0 --do "jet:800@0,move:f:800@0,dash@300" --at 350` |

(A later `--fov` replaces the common one. The first row is the camera of the issue's `nozzle_macro` picture.)

## Sequencing

1. `shots.sh` and the `before/` shots (no source change).
2. `thruster_stalk.{hpp,cpp}`: `bell_mm`, the new rule and Doxygen, the brief of `k_thruster_nozzle_length_mm`, the file comment; `thruster_stalk_test.cc`: the stalk tests adapted. `thrusterTentaclePath` stays for this step, so the tree builds; the picture is wrong between steps 2 and 3 (the neck degenerates), so both go in before any shot.
3. `entity_effects.{hpp,cpp}`: draw `Q`, the ball on DEEP, no neck, `addThrusterStalkEnds` without `neck_start`, the Doxygen bullet.
4. `thruster_stalk.{hpp,cpp}`, `thruster_stalk_test.cc`: delete `thrusterTentaclePath`, its constant and its tests.
5. The issue file; the `after/` shots.

Cannot run side by side with a plan that edits `entity_effects.cpp`'s thruster section or `thruster_stalk.hpp` (the later root-form plan); disjoint from `PLAN-heavy-shoulder-pod-clear` and from the pack carve.

## Out of scope / follow-ups

- Stubs under the carrier tube and trunk thickness at the root (ISSUE 26-11-16-01 (b), ISSUE 26-11-02-12): the root-form plan (a fairing on the back, root share 1.0).
- The remaining turn at the bell when a thruster fires back toward its root (up to about 80 degrees on shoulder, waist and foot thrusters): would need the pod's allowed directions or the arrival rule changed.
- Moving bones: the probe measured the rest body; foot thrusters ride the feet while their roots ride the shins, so their chords change in a stride or tuck. The rule is the same; the art critic's jet and dash shots cover it by eye.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source; `37 = 25 + 12` and the table were taken from the probe's rows.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The geometric premise carries a probe result with passed sanity lines; derived data is listed.
- [x] The playtest ID is left to the orchestrator; ISSUE 26-11-16-01 and 26-11-02-12 exist; shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; no shared header; the plan fits the size limit.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty. (The trunk relations with the shortened stalk were re-run with a printed switch in `generated/probe/pack-carve-1/output_join.txt`, BASE `7b06078`: all pass.)
