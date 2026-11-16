# PLAN-thruster-roots-ridge: main-thruster trunks grow from beside the ridge, behind the stowed gun

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (line 1), docs/backlog/improve-visual-fidelity.md (runway piece VF-08)
Concept sources: none (drawn roots only; no guidance row places a thruster root). Art canon: docs/background/suit.md (the developer updates it, see runway "Developer actions").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The main thrusters' trunks (CORE tentacles, DEEP antennas, MERC stilts) grow from the back beside the spine ridge, just under the small stow's carrier tube, run straight down behind the stowed gun and turn to their orb only once they are below it. The stowed gun then lies on the trunks instead of floating above roots on the pelvis. Orb centres, firing and flames do not change.

Draft, quoted: "main-thruster arms shall shall attach below the lower stop (there IS place, see: screenshot_20261116_084052.png) -> given that they now have a flexible "base", we may consider to model their fireing positions more flexible too, in a follow up, for now, keep orb positions and attach from under the stow (basically, the weapon lies on the thrusters antenae/tentacles)".
Developer, 2026-11-16, clarifying: "roots shall be HIGHER UP, optimally emerging from the back ridge and can form around the stow (first only down, then, once they are clear of the stow, directly to the orb. For the heavy, the tubes may have to lie one next to the other, but that is fine"; root height chosen: just under the carrier tubes.

## Scope

- In:
  - A new root rule for every main pod (`ThrusterRole::k_main_lower`, `k_main_upper`, `k_main_lower_outer`, `k_main_rear`): root on the chest bone beside the ridge, with a knee below the stow floor.
  - The trunk of a root with a knee as two spans (root to knee, knee to nozzle) for the tentacle and antenna styles; MERC's stilt as two straight pieces through the knee.
- Out:
  - Orb centres, `modelling`, the firing rule, flames, clearance tables (`animation/thruster_firing`, `thruster_clearance`): untouched.
  - `k_waist`, `k_shoulder` and foot pods keep today's root rule to the millimetre. The heavy's waist trunk is 1.8 mm inside a small-slot gun at rest today (probe 1) and stays so: follow-up.
  - Firing positions that use the flexible base (the draft's own follow-up); VF-10b.
  - Fewer pieces per trunk: the two-span trunk draws 24 pieces instead of 12 per main (2 / 4 / 8 mains on light / medium / heavy). Reducing that belongs to the per-frame primitive levels plan (runway decision 16).
  - Carrier tube rows (`k_tube_rows`) and stow keys: untouched.

## Current state

Read for this plan at `2e15e04`:

- `src/unbound/render/thruster_root.hpp/.cpp` (`//src/unbound/render:thruster_root`): `thrusterRoots(suit)`, one `ThrusterRoot {bone, point, tangent}` per pod, cached per suit. Every chest pod but `k_shoulder` (`isLowerBackPod`) roots on `Bone::k_pelvis` at `stow_floor_up - k_root_floor_margin_mm` (12) or `k_root_stagger_mm` (36) lower, spread over `k_root_band_span` of the pelvis width, cast along `+forward` by `castOnto` onto the drawn pelvis, abdomen and hip joints; `rootFromHit` sinks the hit `k_root_sink_mm` (10), rounds to mm, and sets `tangent = unit(n + w)`.
- `src/unbound/render/thruster_stalk.hpp/.cpp` (`:thruster_stalk`): `thrusterStalk(root, root_tangent, center, axis, outlet_depth, radius)` gives one `CubicSpan` with handles `k_thruster_stiffness` (0.35) of the span.
- `src/unbound/render/entity_effects.cpp`: `thrusterPodPoses` places each root with `restPointOn(suit, torso, root.bone, root.point)` and turns the tangent into the bone's world axes; `thrusterStalkPath` samples `{stalk.curve}` with `k_thruster_stalk_samples` (12) pieces, radius `k_thruster_root_share` (0.75) of 25 mm at the root to 25 mm; `addThrusters` draws per `ThrusterStyle`: `k_orb` (MERC: sphere on `root_mm`, frustum `root_mm` to `center_mm`, radii 16 to 10), `k_tentacle_stalk`, `k_antenna_stalk` (both `thrusterTentaclePath(thrusterStalkPath(stalk))`, then `addThrusterStalkEnds`). `darkPodAxis` reads `unit(center_mm - root_mm)`.
- `unbound/modelling/suit/tube_arms.hpp`: `k_tube_rows[suit].slots[StowSlot::k_small]->right_tube` (`base`, `radius`): the small slot's carrier tube base on the ridge flank; every suit has a small slot. `tubeStowKey`: a small-slot gun's lower side is `stow_floor_up + k_stow_gap` (5), its pack-side face `k_stow_gap` behind `backpack_rear`.
- `src/unbound/render/pack_ridge.hpp`: `spineRidgeHalfWidthMm(suit, up)`; the ridge mesh is built in the chest bone's frame and cut at the stow floor.
- STATUS.md: the thruster lines under the animation and mesh-suit sections. Issues touched, none closed: `low-26-10-12-02` (b), `low-26-10-01-15` (a), `low-26-11-02-12`, `low-26-10-10-02`.

Probes (all BASE `2e15e04`, sanity passed, no fixes by the prober):
- `generated/probe/thruster-roots-1/`: today's lower-back trunks at rest, every allowed jet, against the stow solids of `armLayoutStowsAt`: least clearance to small-slot guns 42.3 / 8.6 / -1.8 mm (light / medium / heavy; the heavy's negative value is its waist pair). Lowering the roots never helps.
- `generated/probe/thruster-roots-2/`: between the core back and the guns' pack-side face there are 49 to 63 mm (light), 64 to 79 (medium), 84 to 99 (heavy) over the small stows' heights. Stow floor 1010 / 1131 / 1211; small tube base up 1080 / 1200 / 1280, radius 14 / 16 / 18.
- `generated/probe/thruster-roots-3/`: the rule of this plan (unrounded points). Result rows in "Numbers".

## Design

One module (`render`), three targets: `thruster_root` (rule), `thruster_stalk` (the drop span), `entity_effects` (pose and draw). New edge: `render:thruster_root -> render:pack_ridge` (add the line to `scripts/dependency_rules.txt`; `thruster_root_test` already depends on `:pack_ridge`, so there is no cycle). `thruster_root` reads `tube_arms.hpp` through `//unbound/modelling:tube_arms` (`render:thruster_root -> modelling`; add the rule line if it is missing). Render thread only; no config, key, wire or map change.

### The rule (right side; the left twin mirrors exactly in `right`)

For the main pods of one side, ranked by `|center.right|`, ties by index (`rank` 0 is the innermost):

1. `T` = the small slot's right tube, `floor = stow_floor_up`. Root height `u_r = T.base.up - T.radius - k_root_tube_drop_mm`; knee height `u_k = floor - k_root_knee_drop_mm`.
2. `right = spineRidgeHalfWidthMm(suit, u_r) + k_root_flank_gap_mm + rank * k_root_pitch_mm`, the same for root and knee casts.
3. Both casts start at `(right, -k_root_cast_setback_mm, u)` and go along `+forward` onto the union of the drawn `k_chest`, `k_abdomen`, `k_pelvis`, `k_yoke` and both `k_hip_joint` parts of `suitBody(suit)`.
4. Root `point` = root hit moved `k_root_sink_mm` inward, rounded to mm. `tangent = unit((0, 0, -1) + k_root_lean * n_r)`, `n_r` the root hit's outward normal.
5. `knee` = knee hit moved `k_root_knee_stand_mm` outward along its normal, rounded to mm. The trunk passes the knee moving along `(0, 0, -1)`.
6. `bone = Bone::k_chest` (the ridge and the orbs ride the chest).

The trunk: span 1 = `thrusterDropSpan(root, tangent, knee, down)`; span 2 = `thrusterStalk(knee, down, center, axis, ...).curve`; sampled together by `sampleTube({span1, span2}, k_thruster_stalk_samples, k_thruster_root_share R, R)`, so the taper runs over the whole trunk. `down` is the root bone's `-up` in the world.

MERC (`ThrusterStyle::k_orb`, `SuitModel::k_mesh`) with a knee: sphere of `k_thruster_stilt_root_radius_mm` on `root_mm` and on `knee_mm`, a frustum `root_mm` to `knee_mm` of that radius at both ends, a frustum `knee_mm` to `center_mm` from that radius to `k_thruster_stilt_tip_radius_mm`. Reason: the straight stilt from the new root runs 4.7 mm into a small-slot gun on the heavy (probe 3, `stilt_small`). The bent stilt was not probed; it is clear by construction: knee top `floor - 30 + 16` and orb centre plus 10 mm both lie below `floor`, the guns' lower side is `floor + 5`, and the upper piece stays within 31 mm of the back where the gap is at least 49. The acceptance criteria assert it.

### Numbers

All in `thruster_root.hpp`, engineering choices fixed by probe 3:

| Constant | Value | Reason |
|---|---|---|
| `k_root_tube_drop_mm` | 24.0 | root centre below the carrier tube's lower edge: trunk root radius 18.75 plus 5 |
| `k_root_flank_gap_mm` | 20.0 | root centre beside the ridge flank: about one root radius |
| `k_root_pitch_mm` | 40.0 | trunks side by side; 30 overlaps neighbours by 10 to 17 mm |
| `k_root_knee_drop_mm` | 30.0 | smallest probed drop at which the heavy's neighbours overlap under 5 mm |
| `k_root_knee_stand_mm` | 15.0 | knee centre off the back: the trunk lies on the body, sunk about 6 mm |
| `k_root_lean` | 0.5 | the trunk leaves the back gently and heads down |

`k_root_stagger_mm`, `k_root_floor_margin_mm`, `k_root_band_span` stay: the waist rule still reads them.

Probe 3 at these values (pitch 40, drop 30, knee tangent down), least or worst over every main, every allowed jet direction and the idle axis, 12 pieces per span:

| | Light | Medium | Heavy |
|---|---|---|---|
| Root height `u_r` (floor) | 1042 (1010) | 1160 (1131) | 1238 (1211) |
| Clearance to small-slot guns (mm) | 27.8 | 20.0 | 24.2 |
| Clearance to medium-slot guns (mm) | no slot | 122.1 | 201.7 |
| Deepest in `suitBody` beyond the radius (mm; bound 10) | -8.8 | -3.4 | -2.8 |
| Least `(p - root) · tangent` past the first sample (mm) | 5.9 | 5.6 | 5.0 |
| Least `spineRidgeOutsideMm` at a centre (mm) | 15.6 | 20.9 | 28.0 |
| Least `packRidgeOutsideMm` at a centre (mm) | 9.9 | 8.7 | 15.5 |
| Surface gap to the carrier tube's base ball (mm) | 7.8 | 9.9 | 13.3 |
| Neighbouring trunks at idle, surface gap (mm) | one main per side | -1.2 | -4.4 |

The probe did not round root and knee to whole millimetres (a shift under 0.9 mm) and measured the rest body only.

### Public API sketch

`src/unbound/render/thruster_root.hpp` (constants above, each with `\brief ... (engineering)`), changed struct and Doxygen:

```cpp
/// \brief Where a thruster grows from: the bone it rides, the point in the body frame at rest, a
///   little under the drawn surface, the unit direction it leaves along as components
///   `(right, forward, up)` of the bone's axes, and for a main pod the knee its trunk passes
///   before it turns to the orb (body frame at rest, same bone); nullopt on every other pod.
struct ThrusterRoot {
    Bone bone = Bone::k_pelvis;
    FrameOffsetMm point{};
    Vec3<double> tangent{};
    std::optional<FrameOffsetMm> knee{};
};

/// \brief Whether `role` is a main thruster: `k_main_lower`, `k_main_upper`,
///   `k_main_lower_outer` or `k_main_rear`.
[[nodiscard]] constexpr bool isMainThruster(ThrusterRole role);

/// \brief One root per pod of `suitThrusters(suit)`, in that order.
/// \pre `suit` valid.
/// \detail Built once per suit from the drawn parts of `suitBody(suit)`, whatever the faction. `c`
///   the pod's centre, `floor = suitGeometry(suit).stow_floor_up`, `T` the right tube of
///   `k_tube_rows[suit].slots[StowSlot::k_small]`. Rules:
///   - main pods (`isMainThruster(role)`): `bone == k_chest`, `knee` set. Per side the mains rank
///     by `|c.right|`, ties by index. With `u_r = T.base.up - T.radius - k_root_tube_drop_mm`, `u_k
///     = floor - k_root_knee_drop_mm` and `x = spineRidgeHalfWidthMm(suit, u_r) +
///     k_root_flank_gap_mm + rank k_root_pitch_mm`: root and knee are cast from behind the body
///     along `+forward` at `(x, ·, u_r)` and `(x, ·, u_k)` onto the drawn chest, abdomen, pelvis,
///     yoke and hip joints. `point` is the root hit moved `k_root_sink_mm` inward along its
///     outward normal `n`, rounded to whole mm; `tangent = unit((0, 0, -1) + k_root_lean n)`;
///     `knee` is the knee hit moved `k_root_knee_stand_mm` outward along its normal, rounded to
///     whole mm. So `floor < point.up < T.base.up - T.radius`, `knee.up < floor`, `tangent.z < 0`, and per side the roots' `|right|`
///     rise strictly with the pods' rank;
///   - `k_waist`: `bone == k_pelvis`, `knee` nullopt; the lower-back rule: per side the chest pods
///     other than `k_shoulder` (mains included in the count) sort by `|right|`, ties by index; pod
///     `i` of `n` sits at height `floor - k_root_floor_margin_mm` when some such pod of its side
///     has a lower centre, else `k_root_stagger_mm` lower, across `k_root_band_span (i + 1/2) / n
///     W(u)`, `W` the drawn pelvis's half width at that height; cast along `+forward` onto the
///     drawn pelvis, abdomen and hip joints; `tangent` as the last rule below;
///   - `k_shoulder`: `bone == k_chest`, `knee` nullopt. Cast from `c` toward
///     `(k_root_shoulder_share |J.right|, Y.forward, Y.up)` on its side, `J` the drawn shoulder
///     joint, `Y` the drawn yoke, onto the drawn yoke and chest;
///   - foot roles: `bone` the pod's shin (`thrusterBone`), `knee` nullopt. Cast from `c + (0, 0,
///     k_root_foot_rise_mm)` horizontally toward the axis of the drawn `k_shin` of that side at
///     that height, onto that shin;
///   - left and right twins mirror exactly in `right` (`point`, `knee`, `tangent`);
///   - without a knee: `point` is the hit moved `k_root_sink_mm` inward, rounded to whole mm, and
///     with `w` the unit direction from `point` to the pod's rest nozzle `c +
///     k_pod_outlet_depth_share radius k_thruster_idle_axis`: `tangent = unit(n + w)` when `n · w
///     >= 0`, else `n`.
///   The trunk of a pod is `sampleTube` over `{thrusterStalk(point, tangent, c, e, ...).curve}`
///   without a knee and over `{thrusterDropSpan(point, tangent, knee, (0, 0, -1)),
///   thrusterStalk(knee, (0, 0, -1), c, e, ...).curve}` with one, `k_thruster_stalk_samples`
///   pieces per span, radius `k_thruster_root_share k_thruster_stalk_radius_mm` to
///   `k_thruster_stalk_radius_mm` (render/thruster_stalk.hpp). At rest, for every jet direction
///   `e` allowed by `thrusterForbiddenMask` and for `k_thruster_idle_axis`:
///   - every sample past the first stays ahead of the root, `(p - point) · tangent > 0`;
///   - no sample lies deeper inside `suitBody(suit)`, the `k_backpack` landmark included, than its
///     radius plus `k_root_sink_mm`;
///   - no sample's centre lies inside the drawn ridge (`packRidgeOutsideMm`,
///     `spineRidgeOutsideMm`, render/pack_ridge.hpp);
///   - on a main pod's trunk no sample's surface (centre less radius) lies inside a stow solid of
///     `armLayoutStowsAt(suit, floor)` (animation/arm_layout.hpp), small or medium slot;
///   - main trunks of one side overlap each other by at most `k_root_pair_overlap_max_mm` at
///     `k_thruster_idle_axis` (sample surfaces; they lie side by side).
///   The rest pose only; trunks on a posed body are not covered. A cast that misses is a
///   programming error on a shipped suit: the first call throws `std::bad_optional_access`.
///   Thread safe, deterministic.
[[nodiscard]] std::span<ThrusterRoot const> thrusterRoots(suit::SuitType suit);
```

`k_root_pair_overlap_max_mm = 6.0` (`\brief` how far two neighbouring main trunks of one side may sink into each other at rest (engineering)).

`src/unbound/render/thruster_stalk.hpp`, new:

```cpp
/// \brief The first span of a trunk with a knee: from `root_mm`, leaving along `root_tangent`, to
///   `knee_mm`, arriving along `knee_tangent`.
/// \pre both tangents unit; every input finite.
/// \detail With `L = |knee_mm - root_mm|` and `s = k_thruster_stiffness`: `control_mm = (root_mm,
///   root_mm + s L root_tangent, knee_mm - s L knee_tangent, knee_mm)`. So the span starts on the
///   root along `root_tangent` and ends on the knee along `knee_tangent`, where
///   `thrusterStalk(knee_mm, knee_tangent, ...)` continues with the same direction (the joined
///   path has no kink). `L == 0` gives four equal points. Pure, deterministic.
[[nodiscard]] CubicSpan thrusterDropSpan(Vec3<double> const& root_mm,
                                         Vec3<double> const& root_tangent,
                                         Vec3<double> const& knee_mm,
                                         Vec3<double> const& knee_tangent);
```

`src/unbound/render/entity_effects.hpp`, changed:

- `ThrusterPodPose` gains `std::optional<unbound::Vec3<double>> knee_mm;` and `unbound::Vec3<double> knee_tangent;`. `thrusterPodPoses` Doxygen adds: "`knee_mm = restPointOn(suit, torso, R.bone, *R.knee)` in mm when `R.knee` is set, else nullopt; `knee_tangent = -G.up` then, else zero." `slewedThrusterPodPoses` carries both through unchanged.
- `addThrusters` Doxygen, per style, adds the knee case in the words of "The rule" above: for `k_tentacle_stalk` and `k_antenna_stalk`, `T = thrusterStalk(knee_mm, knee_tangent, center_mm, axis, ...)` and `Q = sampleTube({thrusterDropSpan(root_mm, root_tangent, knee_mm, knee_tangent), T.curve}, ...)`; the socket sphere stays on `root_mm`; neck, bell and disc as today from `T`. For `k_orb` on `k_mesh`: the two spheres and two frusta of the MERC paragraph. Without a knee every style draws exactly what it draws today.

### Blast radius

| Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|
| `//src/unbound/render:thruster_root` | 24 |
| `//src/unbound/render:thruster_stalk` | 25 |
| `//src/unbound/render:entity_effects` | 22 |

No header outside `render` changes. Expected size: 8 files (`thruster_root.hpp/.cpp`, `thruster_stalk.hpp/.cpp`, `entity_effects.hpp/.cpp`, `render/BUILD.bazel`, `scripts/dependency_rules.txt`), one module, about 70 coder turns.

### Derived data

- No hold table, layout, baked map, kernel hash, snapshot version or modelling row changes: roots are render-only and nothing in `animation` or `physics` reads them (`grep thrusterRoots`: `entity_effects.cpp` and tests only).
- A dark pod's calm axis (`darkPodAxis`) reads `unit(center_mm - root_mm)` and so shifts with the root; accepted, not tuned.
- Relation tests whose values move: the trunk promises in `thruster_root_test` (ahead, body depth, ridge) with the margins of the table above; the old pelvis-row assertions for mains no longer describe the contract.
- STATUS.md's thruster-root sentence and MAP.md's `thruster_root` line: the orchestrator updates them on landing.

## Acceptance criteria

For each suit (light, medium, heavy), at rest, over `k_thruster_idle_axis` and every jet direction allowed for the pod's role, unless a line says otherwise:

1. Every main pod's root has `bone == k_chest`, a knee, `stow_floor_up < point.up < T.base.up - T.radius`, and `knee.up < stow_floor_up`; twins mirror exactly; per side `|point.right|` rises strictly with rank.
2. Every `k_waist`, `k_shoulder` and foot root follows its documented rule, which is today's unchanged, and has no knee; the diff does not alter the code path that computes them.
3. Every main trunk sample's surface is outside every stow solid of `armLayoutStowsAt(suit, stow_floor_up)`.
4. Every trunk keeps the three older promises (ahead of root, body depth at most radius plus `k_root_sink_mm`, centre outside both ridges).
5. Neighbouring main trunks of one side overlap by at most `k_root_pair_overlap_max_mm` at the idle axis (medium and heavy; the light has one main per side).
6. MERC mesh suit: the two stilt pieces of every main (sampled as tapered capsules along `root_mm`, `knee_mm`, `center_mm`) are outside every small-slot stow solid.
7. A pod without a knee draws the same primitives as before this plan, for each of the three styles (the draw list of `addThrusters` for a foot or shoulder pod is unchanged in count and geometry).
8. `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
9. The commit message of the rule change names the three probe paths.

Not established by the planner: the look; the posed body (the root and knee ride the chest, the body under the knee rides the pelvis and abdomen, so a bent torso can lift the knee off the back or sink it); clearance with fewer than 12 pieces per span; the carrier tubes during a switch (only the tube's base ball at rest was measured).

## Test contract

`thrusterRoots(suit)`:
- Classes: each suit; per role class (main, waist, shoulder, foot); left and right twin.
- Assert the relations of the Doxygen: bones, knee presence, height bands, strict rank order, exact mirroring, unit tangents, `tangent.z < 0` on mains, and the five trunk promises over idle and every allowed jet direction, built exactly as the Doxygen composes the trunk.
- Precondition violation (`suit` out of range): undefined, not tested.

`thrusterDropSpan`:
- Classes: distinct root and knee with arbitrary unit tangents; `root == knee` (four equal points); tangents equal to the chord direction (straight span: all control points collinear, in order).
- Assert: end points, end directions (first and last control differences parallel to the tangents with positive sign), handle length `k_thruster_stiffness L` by relation, and that the direction at the knee equals the start direction of `thrusterStalk(knee, knee_tangent, ...)`.

`thrusterPodPoses` / `addThrusters`:
- `knee_mm` set exactly for main pods, on the root's bone; `knee_tangent` is that bone's `-up`; both survive `slewedThrusterPodPoses`.
- Smoke: `addThrusters` for a mesh suit of each faction and each suit at rest, not jetting: draws succeed; for CORE and DEEP a main pod yields more trunk pieces than a foot pod (two spans against one); for MERC a main pod yields two stilt frusta and a foot pod one.

Do not test: the constants' values, exact coordinates of any root or knee, the probe's margins, sample counts as literals (use `k_thruster_stalk_samples`), internal helpers of `thruster_root.cpp`.

## Playtest steps

**P-REN-87** (scene viewer or `./play`, 720p, `suit_model = mesh`, `mesh_quality = high`): for CORE, DEEP and MERC, each suit, chase view from behind and from the side, a small-slot gun stowed and then held.
- Correct: each main trunk comes out of the back beside the ridge just under the gun-carrier tube, runs down behind the stowed gun and bends to its orb below it; the gun rests on the trunks; on the heavy four trunks lie side by side per side; with the gun in hand the trunks read as growing from the ridge.
- Wrong: a trunk passes through the gun, the ridge or a carrier tube; trunks cross each other; a MERC stilt cuts the gun.
- Over-corrected: trunks stand visibly off the back, or the knee makes a loop below the gun.
- Also look while bending forward and back (look pitch up and down while standing): note whether the knee leaves or sinks into the lower back; report, do not fix here.

## Sequencing

1. `thruster_stalk.hpp/.cpp`: add `thrusterDropSpan`. Builds alone.
2. `thruster_root.hpp/.cpp`, `render/BUILD.bazel`, `scripts/dependency_rules.txt`: constants, `isMainThruster`, `ThrusterRoot::knee`, the main rule beside the kept lower-back rule (waist only), Doxygen. Add deps `:pack_ridge`, `//unbound/modelling:tube_arms`. After this step the mains' roots sit high but trunks are still drawn as one span from the root (through the gun): the tree builds, the picture is wrong until step 3, and the existing `thruster_root_test` cases that assert the pelvis rows for mains fail until the tester rewrites them against the new contract. Steps 2 and 3 therefore land in one coder round.
3. `entity_effects.hpp/.cpp`: `ThrusterPodPose::knee_mm`, `knee_tangent`; `thrusterPodPoses` fills them; `thrusterStalkPath` and the three style branches of `addThrusters` use the knee; Doxygen.

Parallel: disjoint from terrain, lean and helmet plans. Shares `entity_effects.cpp` with any plan drawing on agents (the per-frame primitive levels plan when written): not in parallel with that one.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result with a passed sanity line; derived data is listed. (The MERC bent stilt is derived, not probed; criterion 6 asserts it.)
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
