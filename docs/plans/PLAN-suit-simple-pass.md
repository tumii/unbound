# PLAN-suit-simple-pass: plain undersuit, no pack, plain helmet, moved thrusters, 200/200/400 utility arm

Status: ready
High pair: no
Backlog source: docs/backlog/re-re-model-simple-and-fast.md
Concept sources: guidance/unbound - armors - public summary.csv rows
"thrusters,general: build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere",
"differences: silhouette of light/medium/heavy armor is distinct, notable difference in size",
"main arm: has approximately the same size as a normal arm";
guidance/deviation-thruster-orb-pairs.md (2x orbs per CSV thruster; unchanged by this plan).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

At a first glance the suits must show which class they are, which way they thrust and that the thrust is physically plausible.
Today the mesh suits carry comic single-bulb muscles, a slab pack that hides the thrusters, secondary-colour helmet ridges and an over-long utility arm (310/450/340 mm segments) whose searched poses look degenerate.
This pass strips those, moves the orbs as the developer asked and fixes the arm at 200/200/400 mm.
Collision promises that the moves break are logged as measured instead of fixed: per the developer, "first glance" clarity beats guaranteed collision freedom here, and a later pass will rebalance them.

## Scope

- In:
  1. Mesh mode: the undersuit loses every muscle; every anatomy part is the plain anatomy host.
  2. The pack is not drawn in mesh mode or body (mid) mode. It stays in the modelling data as an invisible landmark: thrusters, carrier roots and arm roots do not move.
  3. Stowed guns move in onto a new, flatter seat: the drawn back's deepest point over the pack's height.
  4. The mesh helmet loses all secondary plates (brow chevron, both cheek plates, crest).
  5. The main thrusters drop by 1 / 1.5 / 2 orb diameters (light / medium / heavy).
  6. The shoulder orbs move back by one orb diameter, and the heavy's waist orbs move back to where the shoulder orbs sit today.
  7. The utility arm (and the heavy's large arm) gets 200 mm weapon segments plus the existing 400 mm hand segment on every suit. The hang becomes "straight back, then straight down"; the other arm fields stay as today.
  8. Every shipped-row collision promise these moves break becomes a `[measured]` log, plus one new log listing the unreached arm-gun aims (telescoping candidates).
- Out (non-goals; do not add):
  - Any new pack mesh, thruster housing, stalk redesign or the C-shaped shell from the draft. That is the follow-up plan.
  - Re-searching the arm (`tools/arm_layout` stays as it is apart from compiling), and telescoping arm segments.
  - Moving the firing mounts (`firing[k_right_shoulder]`, `firing[k_left_shoulder]`).
  - Flame or field re-checks against the moved stows, and fixing any collision the moves cause.
  - Scale-mail work (PLAN-armor-refit stays blocked as it is). Muscles for an "ultra" mode.
  - The 2D renderer gets nothing new: its utility arm follows the shorter segments automatically.

## Current state

- STATUS "Arms, animation, rig" and "Rendering 3D": `suit_model` body|capsule|mesh; mesh = "per-part muscled undersuit + armour layer, helmet, pack, boots, thruster stalks and arm sockets".
- Muscles: `unbound/modelling/suit/muscle.hpp` (`Muscle`, `k_muscle_specs`, `muscleReliefPercent`) and `unbound/modelling/suit/anatomy.hpp` (`MuscleSolid`, `muscleSolids`, `undersuitOutsideMm` = host smooth-unioned with muscles). `src/unbound/render/anatomy_mesh.hpp` `buildUndersuitPartMesh` meshes `undersuitOutsideMm`. `armor_fit.cpp` and `suit_mesh.cpp` only `#include` `muscle.hpp`; neither uses a muscle symbol.
- Pack in mesh mode: `suit_mesh.cpp` `chestBaseMesh` meshes `chestBaseOutsideMm` (`animation/thruster_mount.hpp`: chest undersuit smooth-unioned with `integratedPackPart`). The `k_backpack` slot holds only the stalks and arm sockets. `armor_fit.cpp` also calls `chestBaseOutsideMm`/`integratedPackPart`, and the light's strap back runs stop on `integratedPackPart` (`pack_buried`). These stay.
- Pack in body mode: `entity_effects.hpp` `addSuitBody` draws `meshes.mannequin_mesh[suit][i]` for every part, `k_backpack` included. `addDebris` draws the same mesh per piece.
- Stows: `animation/handover_pose.hpp` `swingKeyframe` `k_stow`: anchor `forward = L.backpack_rear - k_stow_gap` (pack rear face; pack depth `2 * backpack_half_forward` = 34 / 40 / 44 mm).
- `modelling/suit/body_proportions.hpp` `BodyLandmarks`: `waist_back`, `backpack_rear`, and `torsoHalfForwardAt` (the side-profile half depth).
- Helmet: `buildSuitMeshes` `k_head` armour = brow chevron + 2 cheek plates + `A.helmet_crest_plates` crest plates, all `k_secondary` (`suit_mesh.cpp` around `cheekPlate`, `k_cheek_*`, `k_crest_*`). `armor.hpp` `ArmorLayout::helmet_crest_plates` (3 / 4 / 4).
- Thrusters: `modelling/suit/thruster_placement.hpp` `derivedThrusterLayout`. Rules quoted in its Doxygen; the relevant terms:
  - bottom row `U_m = abdomen_joint_up - R`;
  - waist `up = main_top + 2R`, `forward` = largest 5-step `<= 0` clearing the hip joint;
  - shoulder `forward = -min(chest.half_forward + inflation/2, q)`;
  - foot outer `f` = largest 5-step `<= 0` with `(w.right - x)² + f² >= K²`.
  - `R = k_thruster_pod_radius` = 40 mm, so one diameter is 80 mm.
- Stow floor: `suit_geometry.hpp` `derivedStowFloor` = max(pack bottom, main tops), capped. It follows the mains.
- Utility arm: `SuitGeometryInputs::weapon_arm_segment_length` (310 / 450 / 340), `arm_hang` (light 65/170/280, medium 45/175/730, heavy 65/175/730), `idle_tilt_back`, `arm_fire_hint`, `arm_ready`, `arm_root`; `makeSuitGeometry` builds `segment_lengths = {l, l, k_utility_arm_hand_segment_length}` (400). The heavy's large arm uses `l` too. `firing[k_throw] = derivedThrowOffset(root, derivedArmReleaseOffset(l), eye)`. This is the only sim-visible input: `physics/weapon_pose.hpp` `throwOrigin`.
- Kernel pin: `src/unbound/physics/kernel_identity_test.cc` `k_kernel_identity_hash`. Its scenario throws, so a new `l` changes it.
- Promise tests that the moves will hit:
  - `tests/render_sim/thruster_orbs_step_world_test.cc`: `ThrusterLayoutFieldTest.*` (A2 body/orb, A3 stows), `ThrusterLayoutCoverageTest` (A6), `CompactPodsRowsTest.EveryOrbIsInsideTheCapsule`, `NoOrbBallEntersAStow`, `TheStowFitHoldsUnlessDeferred`.
  - `src/unbound/animation/arm_layout_test.cc` `ArmLayoutPromiseTest.*`, `ArmLayoutContinuityTest`.
  - `arm_ready_layout_test.cc` (`... WhereTheRowDoesNot`), `thruster_layout_check_test.cc` (stow fit), `carrier_*_test.cc`.
  - `unbound/modelling/suit/suit_geometry_test.cc` `DerivedThrusterLayoutTest.*`, `SuitAttachmentTest.*`.
  - `tools/arm_layout/layout_search_reproduction_test.cc` (manual).
- Issues in the area:
  - 26-10-06-00 (triangle budget, chest base + pack): may close, see step 3.
  - 26-10-06-01 (anatomy readability: muscles, crest): mostly moot.
  - 26-10-10-03 (b)(e) (pack edge, pack standoff): moot once the pack is not drawn.
  - 26-10-10-01 (belt mains vs small stow).
  - 26-10-05-01 (measured residuals).
  - 26-10-06-05, 26-10-11-04 (arm promises).
  - The orchestrator narrows these at merge. The coder deletes only 26-10-06-00, and only if step 3's condition holds.

## Design

All changes are in presentation and modelling data. The only sim effect is the throw origin (step 6).

### Rules that apply in every step (demotion)

When a test on the **shipped rows** fails because of this plan's geometry, the coder converts it, never the geometry, as follows:

- It keeps computing the same quantity.
- It prints one `[measured] <test-tag> <suit> ...` line per failing item (suit, role/side or gun, pitch, obstacle, depth in mm with 2 decimals where the function gives one).
- It asserts nothing about those items.

Tests on hand-made inputs (unit tests of the violation functions) stay asserted.
A test phrased "X where the row does not" becomes "X adds a violation of that kind that the row's own list lacks".
Every converted test is listed in the coder's journal (`.handover/`), with its measured lines, for the orchestrator to file as issues.
These stay asserted throughout: `ThrusterLayoutCoverageTest` (A6), the new straight-down criterion (step 5), every mesh-contract test of `buildSuitMeshes`, and the kernel pin apart from step 6.

Stop conditions (halt, write the journal, hand back; do not demote these):

- (S1) A6 fails on any suit after step 5.
- (S2) The straight-down criterion fails at a drop of 0 on any suit.
- (S3) A test outside `animation`, `render`, `tools/scene_viewer`, `tools/arm_layout`, `tests/render_sim` and `modelling` fails (a sim or net effect beyond the throw origin).

### 1. Plain undersuit (muscles removed)

- Delete `unbound/modelling/suit/muscle.hpp` and its BUILD entry, `MuscleSolid`, `muscleSolids` and their tests, and the stale `#include`s in `armor_fit.cpp`/`suit_mesh.cpp`.
- `undersuitOutsideMm(suit, i, r, f, u)` becomes exactly `bodyPartOutsideMm(anatomyHost(suit, i), ·)`. `anatomyHost` is unchanged (narrowed neck end and pelvis underside).
- `buildUndersuitPartMesh`, `undersuitCellMm` and `k_undersuit_suit_triangle_max` are unchanged in signature.
- Remove the `\todo ISSUE 26-10-06-01` link from `buildUndersuitPartMesh` only if the orchestrator closes that issue. The coder leaves it.

### 2. Helmet plates removed

- `buildSuitMeshes` `k_head`: the armour layer is empty (no vertices). The base stays `buildHelmetShellMesh(suit)`.
- Delete the brow, cheek and crest builders and their constants in `suit_mesh.cpp`, and `ArmorLayout::helmet_crest_plates` with its row values and tests. `helmet_optics` stays.
- Optics positions are unchanged: `optics` is seated on the shell, which does not change.

### 3. Pack not drawn

- Mesh mode: the `k_chest` base becomes `buildUndersuitPartMesh(suit, chest_index)` like every other anatomy part. Delete `chestBaseMesh`.
- `chestBaseOutsideMm`, `integratedPackPart`, `packBlendMm`, `k_pack_blend_share` stay, because `armor_fit` and the strap stop rule read them. The `k_backpack` slot keeps stalks and sockets.
- Body mode: `addSuitBody` with `k_body` draws every part except `k_backpack`. `addDebris` with any model other than `k_mesh` draws nothing for a piece whose part is `k_backpack`. In `k_mesh` it keeps drawing that slot's base (stalks, sockets).
- `buildMannequinMeshes` is unchanged, so the table still holds the slab mesh (debris, tools).
- Triangle budget: the `k_undersuit_suit_triangle_max` test also counts the chest's base from now on.
  - If every suit's total is `<= 60000`, delete issue 26-10-06-00 and its link(s).
  - Otherwise the chest's count is logged `[measured]`, the old count stays asserted, and the issue stays.

### 4. Stow seat

- New landmark `BodyLandmarks::stow_seat` (`body_proportions.hpp`): `-(torsoHalfForwardAt(p, yoke_bottom_up) + inflation / 2)`. That is the drawn back's depth on the centre plane at the pack's top, the deepest point of the drawn back over the pack's height on the shipped rows, because the profile is non-decreasing there.
  - Source: developer decision ("flatten the seat considerably, just move the stows in").
  - Engineering: the deepest point keeps every stow out of the drawn back.
  - Expected move-in ≈ 19 / 24 / 23 mm, measured, not contract.
- `swingKeyframe` `k_stow` (both carriers): the anchor's `forward = L.stow_seat - k_stow_gap` (was `L.backpack_rear - k_stow_gap`). Nothing else in the key changes.
- Add a static_assert per row in `suit_geometry.hpp`: `L.backpack_rear < L.stow_seat` (the stows moved toward the body).
- `backpack_rear` keeps every other reader: thruster `F_m`, `layout_search.cpp`.

### 5. Thrusters moved

New data in `thruster_placement.hpp`, `R = k_thruster_pod_radius`:

- `mainThrusterDrop(SuitType)`: light `2R`, medium `3R`, heavy `4R` (80 / 120 / 160 mm: 1, 1.5, 2 diameters). Source: backlog draft.
- `k_shoulder_thruster_setback = 2 * k_thruster_pod_radius` (one diameter). Source: backlog draft.

Rule changes in `derivedThrusterLayout` (every other term as today):

- `U_m = p.abdomen_joint_up - R - mainThrusterDrop(type)`. All four main roles follow, since they are built on `U_m`.
- Waist `up = main_top + mainThrusterDrop(type) + 2R`, where `main_top` is the largest main `up` of the dropped layout. So the waist keeps today's height.
- Shoulder `forward = s0 - k_shoulder_thruster_setback`, with `s0 = -min(chest.half_forward + inflation / 2, q)` (today's value).
- Waist `forward = s0`. This is the heavy's waist moved back to today's shoulder depth. It replaces the hip-joint search; the hip clearance is no longer a rule.
- Foot outer: `f` is the largest multiple of 5 that is `<= 0` with `(w.right - x)² + (f - w.forward)² >= K²`. The waist column's real depth now enters.

Straight-down criterion, the up-thrust read (asserted, new, in `thruster_orbs_step_world_test.cc`):

- At rest (`thrusterCheckPoses().front()`), the straight-down world exhaust (jet direction `(0, 0, -1)`) fires every `k_main_lower` orb exactly along it, on every suit.
- If a suit's drop breaks this, the coder lowers that suit's `mainThrusterDrop` in 20 mm steps (a quarter diameter) until it holds, and records the value in the journal.
- It is a stop condition only if no drop `>= 0` passes.

Then: delete the `\pre ... right + R <= describe(type).radius`-style capsule wording that no longer holds from `derivedThrusterLayout`'s Doxygen. The static_assert on `right` stays (only `forward` moves).

`EveryOrbIsInsideTheCapsule` and A2/A3 follow the demotion rule.

### 6. Utility arm 200 / 200 / 400

- `suit_geometry.hpp`: new `k_utility_arm_weapon_segment_length = 200 * mm`. Delete `SuitGeometryInputs::weapon_arm_segment_length` and its row values. `makeSuitGeometry` uses the constant for `l`, everywhere it used the field (segments, large arm, throw offset).
  - Change the row static_assert "l a multiple of 10 in [150, 450]" to `arm.segment_lengths == {200, 200, 400}`.
  - Source: developer decision ("go back to hard coded 200/200/400 mm").
- `arm_hang` of every row: `{.segment1_back = 90 * deg, .segment2_back = 180 * deg, .rear_drop = <the row's today's value>}`, meaning straight back, then straight down. `idle_tilt_back`, `arm_fire_hint`, `arm_ready`, `arm_root` and all `firing` entries keep today's values.
- `ArmGeometry` Doxygen "Sources": the root, hang, idle tilt, fire hint and ready via are hand-set row values, and `segment_lengths[0..1]` is `k_utility_arm_weapon_segment_length`.
  - Drop the claims that `idle_tilt_back` is "the smallest multiple of 5 that passes" and that the rows are `searchArmLayout`'s output. The rule's clauses (a)-(e) stay documented as what `idleTiltViolations` checks.
  - `layout_search.hpp` `searchArmLayout`: delete the "Reproducibility: each suit's row ... is this result" sentence.
  - Delete `tools/arm_layout/layout_search_reproduction_test.cc` and its BUILD target.
  - `searchArmLayoutAt`'s `\pre` "rows of the suits before `type` hold their searched values" becomes "uses the shipped rows of the suits before `type` as the growth bound".
- Throw origin: `firing[k_throw]` follows the 200 mm arm. Re-pin `k_kernel_identity_hash` in this step only. The commit message names the throw offset as the cause.
- Telescoping list, new test `ArmLayoutMeasureTest.UnreachedAimsAreLogged` in `arm_layout_test.cc`:
  - For every suit, every gun of `armGunSet(suit, side)` (side +1, and -1 on a suit with a large carrier) and every pitch of `k_arm_layout_pitches`, print one line per `k_unreached` entry of `armFiringViolations` on the shipped row: `[measured] unreached <suit> side <+1|-1> <gun> pitch <deg>`.
  - It asserts only that the run is deterministic: two passes give the same lines.

### Public API sketch

```cpp
// unbound/modelling/suit/body_proportions.hpp, BodyLandmarks
/// The stowed guns' seat plane (body frame `forward`, mm): `-(torsoHalfForwardAt(p,
/// yoke_bottom_up) + inflation / 2)`, the drawn back on the centre plane at the pack's top. Every
/// stow's pack-side face lies `k_stow_gap` behind it. On every shipped row it lies strictly in
/// front of `backpack_rear` (static_asserted in suit_geometry.hpp).
MilliMeterI32 stow_seat;
// bodyLandmarks(p) \brief gains: "`stow_seat = -(torsoHalfForwardAt(p, p.yoke_bottom_up) +
// inflation / 2)`" in the list of exact expressions (`/` truncates).

// unbound/modelling/suit/thruster_placement.hpp
/// \brief How far suit `type`'s main thrusters sit below belt height beyond the bottom row's top
///   at the belt: light `2 R`, medium `3 R`, heavy `4 R` with `R = k_thruster_pod_radius` (one,
///   one and a half and two orb diameters). Pure, constexpr.
/// \pre `type` valid (as `suit::describe`).
[[nodiscard]] constexpr MilliMeterI32 mainThrusterDrop(suit::SuitType type);

/// \brief How far the shoulder orbs sit behind the depth the shoulder rule's capsule bound gives:
///   one orb diameter.
inline constexpr MilliMeterI32 k_shoulder_thruster_setback = 2 * k_thruster_pod_radius;

/// derivedThrusterLayout \brief: as today, with these terms replaced (D = mainThrusterDrop(type),
///   s0 = -min(chest.half_forward + inflation / 2, q), q as today):
///   - `U_m = p.abdomen_joint_up - R - D`;
///   - `k_waist`: `up` = the largest `up` of the main twins plus `D + 2 R` (the waist keeps the
///     height of a layout without the drop); `right` as today; `forward = s0`;
///   - `k_shoulder`: `forward = s0 - k_shoulder_thruster_setback`; `right`, `up` as today;
///   - `k_foot_outer`: `f` the largest multiple of 5 that is `<= 0` with `(w.right - x)² + (f -
///     w.forward)² >= K²` (`f = 0` on a suit without a waist).
///   So `forward` of a shoulder and of a waist twin is a multiple of 5 (s0 is), and an orb may lie
///   outside the hit capsule (presentation only; measured, not promised).
/// \pre `type` valid; `p` a row's proportions on which every `right` is positive and `right + R
///   <= describe(type).radius`.
[[nodiscard]] constexpr ThrusterLayout derivedThrusterLayout(suit::SuitType type,
                                                             BodyProportions const& p);

// unbound/modelling/suit/suit_geometry.hpp
/// \brief The utility arm's two weapon segments (and the heavy's large arm's two), every suit:
///   200 mm each; with `k_utility_arm_hand_segment_length` the arm is 200 / 200 / 400 mm.
inline constexpr MilliMeterI32 k_utility_arm_weapon_segment_length = 200 * mm;
// makeSuitGeometry: `l = k_utility_arm_weapon_segment_length` (SuitGeometryInputs has no
// weapon_arm_segment_length field); the rest of its \brief unchanged.

// unbound/modelling/suit/anatomy.hpp
/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the undersuit of part
///   `part_index` of `suit`: `bodyPartOutsideMm(anatomyHost(suit, part_index), ·)`. Negative
///   inside. Every point with a negative value lies inside or on the drawn part
///   (`bodyPartOutsideMm(suitBody(suit)[part_index], ·) <= 0`). Pure.
/// \pre `suit` valid; `hasAnatomy(suitCoreBody(suit)[part_index].kind)`.
[[nodiscard]] double undersuitOutsideMm(suit::SuitType suit, std::size_t part_index, double right,
                                        double forward, double up);

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes \brief / \detail edits:
//  - Base: `buildUndersuitPartMesh(suit, i)` for every `hasAnatomy` centre or right part, the
//    `k_chest` included (no chest base, no pack in any layer); "except that the `k_chest` base is
//    the chest base" deleted.
//  - Armour empty (no vertices) always for `k_head` as well (added to the list with `k_jaw` ...).
//  - `k_head`: base `buildHelmetShellMesh(suit)`, every vertex `k_primary`, `helmetEnvelopeOutsideMm
//    <= 0.5`; no armour. The brow, cheek and crest text is deleted.
//  - The anatomy-base clause "every vertex lies within undersuitCellMm(suit, i) of the drawn part"
//    now covers the `k_chest` too; "No base vertex is `k_secondary`" stays; the `k_chest` clause
//    keeps only its armour text (scale mail, straps, band, cascade, back runs).

// src/unbound/render/entity_effects.hpp
// addSuitBody \brief, `k_body`: "per part `i` except the `k_backpack` part (the pack is not drawn;
//   the orbs still ride its posed frame)".
// addDebris \brief: "with any other model one mesh, ... ; a piece whose part is the suit's
//   `k_backpack` part draws nothing with a model other than `k_mesh`".

// src/unbound/animation/handover_pose.hpp, swingKeyframe \detail:
//  - `k_stow`, small carrier: `P(0, L.stow_seat - k_stow_gap, G.stow_floor_up + s) ...`
//  - `k_stow`, medium carrier: `P(0, L.stow_seat - k_stow_gap, L.backpack_top -
//    k_medium_stow_drop) ...`; "behind the pack's rear face" -> "behind the stow seat (the drawn
//    back at the pack's top)".
```

## Acceptance criteria

Each holds on light, medium and heavy unless it names a suit.

1. No `muscle.hpp`, `Muscle`, `MuscleSolid`, `muscleSolids`, `k_muscle_specs` or `muscleReliefPercent` remains in the tree. `undersuitOutsideMm` equals `bodyPartOutsideMm(anatomyHost(...))` at sampled points.
2. `buildSuitMeshes(s)[head].armor` has no vertices, and no `k_secondary` vertex exists in any `k_head` layer. `ArmorLayout` has no `helmet_crest_plates`.
3. The `k_chest` base of `buildSuitMeshes(s)` is `buildUndersuitPartMesh(s, chest)` vertex for vertex. No mesh-mode base vertex lies inside `integratedPackPart(s)` while lying outside every drawn part `suitBody(s)` other than `k_backpack`. In other words, no pack geometry is drawn.
4. `addSuitBody` with `k_body` issues no draw for the `k_backpack` part, and `addDebris` with `k_body` draws nothing for a `k_backpack` piece. With `k_mesh`, the `k_backpack` slot still draws its stalks and sockets.
5. `bodyLandmarks(p).stow_seat` is the stated expression on every row and lies strictly in front of `backpack_rear`. Every `k_stow` keyframe's pack-side face lies `k_stow_gap` behind `stow_seat` (within 1e-6 mm at zero motion, level aim).
6. `derivedThrusterLayout` follows the changed rules. Compared with today's layout (computable in a test from the formula with `D = 0` and no setback), on every suit:
   - each main twin is `mainThrusterDrop` lower and has the same `right`/`forward`;
   - the waist twin has the same `up` and its `forward` equals today's shoulder `forward`;
   - each shoulder twin is exactly `2R` further back;
   - foot-rear twins are unchanged.
7. At rest the straight-down exhaust fires every `k_main_lower` orb exactly along it, on every suit (with any `mainThrusterDrop` lowered per the step 5 rule, and recorded).
8. `ThrusterLayoutCoverageTest` (A6: every exhaust fires an orb; sideways fires the outermost bottom-row main and the shoulder of that side) passes unchanged.
9. `suitGeometry(s).arm.segment_lengths == {200, 200, 400}`. A heavy's `carriers.large_arm.segment_length == 200`. Every row's `arm.hang` is `(90, 180, today's rear_drop)`. `idle_tilt_back`, `fire_hint`, `ready`, `root` and every `firing` entry other than `k_throw` are bit-identical to today.
10. `firing[k_throw] == derivedThrowOffset(arm.root, derivedArmReleaseOffset(200 mm), eyeRestPoint(...))`. The kernel pin is unchanged after steps 1-5 and re-pinned in step 6, with that offset as the only physics-visible change (no file under `src/unbound/physics/`, `world/` or `server/` changed apart from the kernel test's constant).
11. `UnreachedAimsAreLogged` prints the documented line format and is deterministic. The coder's journal holds its full output and every demoted test with its measured lines.
12. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` and `scripts/dependency-graph.sh --check` are green. No new dependency edge.
13. Code comments carry no history (no "today", "was", "previous" in the new Doxygen).

## Test contract

- `undersuitOutsideMm`:
  - Classes: points inside, on and outside `anatomyHost`, each anatomy kind, each suit.
  - Assert equality with `bodyPartOutsideMm(anatomyHost(...), ·)` within 1e-9, and the drawn-part containment.
  - Precondition violation (non-anatomy part): undefined, not tested.
- `buildSuitMeshes` (edited clauses only):
  - `k_head` armour empty and no `k_secondary` in the head;
  - `k_chest` base equals `buildUndersuitPartMesh`;
  - every existing generic clause (closed, unit normals, vertex max, CCW) still asserted on every part.
  - Do not pin vertex counts.
- `addSuitBody`/`addDebris`: through the existing recording renderer used by `entity_effects_test.cc`. Body mode draws `k_body_part_max - 1` part meshes, the missing one being `k_backpack`'s. Debris: a `k_backpack` piece draws nothing in `k_body` and draws in `k_mesh`.
- `bodyLandmarks().stow_seat`:
  - the exact expression on each row and on one hand-made `BodyProportions` (vary `yoke_bottom_up` across `u0`/`u1` of `torsoHalfForwardAt` to cover the clamp);
  - strictly in front of `backpack_rear` on the rows.
- `swingKeyframe` `k_stow`: the box's pack-side face plane at `stow_seat - k_stow_gap` for every stow-set gun on both carriers. Every other assertion of the existing stow tests stays as a relation.
- `mainThrusterDrop`: `light < medium < heavy`; each a positive multiple of `R / 2` (half a diameter); equal to `2R`, `3R`, `4R` unless the journal records a lowered value. This is the documented contract, so the tester reads the Doxygen value.
- `derivedThrusterLayout`: per role, the relations in acceptance 6 against a reference computed in the test from the documented formula. Plus a hand-made `BodyProportions` where the waist column forces the foot-outer `f < 0` (the `(f - w.forward)` term), and one where it does not (`f = 0`).
- Straight-down criterion: acceptance 7, per suit.
- Arm: acceptance 9 and 10 as relations to `derivedThrowOffset`/`derivedArmReleaseOffset`. Do not assert any violation count on the shipped rows.
- Smoke scenario: extend `tools/scene_viewer/scene_viewer_smoke_test.cc` with one run per suit of `--suit <s> --suit-model mesh --camera side --do 0:jet:600@0 --at 500` (plus its required `--out` to the test's temp dir). Each run exits 0. That exercises the moved orbs, the pack-less mesh, the moved stows and the 200 mm arm through the app's draw path.
- Must not be tested: exact orb coordinates in mm, the measured move-in of the stows, triangle totals, any `[measured]` value, the arm's violation lists, or the kernel hash value beyond the existing pin.

## Playtest steps

Use `bazel build //tools/scene_viewer`. The out directory is free.

1. **Class read** (mesh): for `s` in light, medium, heavy run `scene_viewer --suit $s --suit-model mesh --camera third --distance 2500 --at 100 --size 1280x720 --out /tmp/unbound_sv/simple/$s`.
   - Correct: three clearly different builds; plain smooth undersuit; plates and mail only where the armour layer puts them; no pack slab.
   - Wrong: bulbs on chest/arms, a slab on the back.
   - Over-corrected: the heavy no longer reads heavier than the medium.
2. **Helmet** (mesh, `--camera front --distance 1200`): a smooth team-colour dome with chin guard and the row of glowing optics only.
   - Wrong: any secondary-colour ridge, brow or cheek plate.
3. **Pack gone in mid detail**: as step 1 with `--suit-model body --camera side`. No slab. The thruster orbs and stowed guns hang in place behind the back.
   - Wrong: a slab.
   - Over-corrected: orbs or stows missing.
4. **Stows**: `--suit medium --suit-model mesh --camera side --distance 1500 --weapons melee,pistol,disc_launcher_s,chaingun_m,none,none`.
   - Correct: guns lie close to the back, a visible gap of a couple of centimetres at most at the pack's top, and they never sink into the back.
   - Wrong: a hand-width gap, or guns cut by the back.
5. **Thrust reads**, in game (`./play`, roam, each suit, third person port 1):
   - jet straight up: mains flame downward, low behind the hips;
   - dash right: the left-side orbs flame leftward;
   - jet + back: shoulder orbs flame forward past the shoulders.
   - Correct: each direction obvious within a second.
   - Wrong: a direction where no orb lights, or flames visibly through the torso.
6. **Arm**: each suit, `--suit-model mesh --camera third --distance 2000`, idle; then `--arm-item weapon` (the railgun) with `--do 0:look:0,0@0`, `0:look:0,45@0` and `0:look:0,-45@0` (one run each, `--at 600`).
   - Correct: a compact arm about a human arm's length, hanging gun straight down behind the back.
   - Accepted for now: the gun not reached at some aims (see the telescoping list).
   - Wrong: arm segments through the head.
7. **Throw**: throw a grenade at a level look. It leaves from the arm's tip above the right shoulder, not from inside the body.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own; demotions happen in the step whose change causes the failure.

1. Muscles out: modelling `anatomy.hpp/.cpp`, BUILD, tests; drop the includes in `armor_fit.cpp`, `suit_mesh.cpp`; render anatomy tests.
2. Helmet plates out: `suit_mesh.cpp/.hpp`, `armor.hpp` field, tests.
3. Pack not drawn: `suit_mesh` chest base; `entity_effects` body/debris; triangle-budget test and issue 26-10-06-00 per the rule.
4. Stow seat: `body_proportions.hpp` landmark, `suit_geometry.hpp` static_assert, `handover_pose.hpp`; demote stow-related promises (`NoOrbBallEntersAStow`, stow fit, A3, carrier rest boxes, arm idle-tilt clause (a)) as they fail.
5. Thrusters: `thruster_placement.hpp` data and rules, `suit_geometry_test.cc` rule tests, the straight-down criterion, demotions (A2, A3, capsule, root flame clause).
6. Arm: constant, rows, docs, reproduction test removal, kernel re-pin, the telescoping log, arm-promise demotions.

Steps 1-3 touch only `render`/`modelling:anatomy` and can run in parallel with any plan that avoids `suit_mesh.*`, `anatomy*`, `entity_effects.*`.
Steps 4-6 touch `suit_geometry.hpp`, `thruster_placement.hpp` and `handover_pose.hpp`, so they cannot run in parallel with PLAN-armor-refit, PLAN-carrier-pairs, PLAN-held-arm-reach, PLAN-weapon-handover, PLAN-sidearm-snap or PLAN-arm-actions if any of those is active.

## Out of scope / follow-ups

- The remodelling continuation (the draft's last line), as a separate plan once this lands and is looked at:
  - the pack as a mesh shell around the lower thrusters, C-shaped from the side, near-zero depth at the stows and thicker above for the arm base and shoulder/hip thrusters;
  - thruster housings and supports;
  - the auxiliary/carrier arm re-mesh.
- Telescoping the arm's second segment for the aims `UnreachedAimsAreLogged` lists.
- Re-establishing the demoted collision promises (flame fields vs moved orbs and stows, orb inside capsule, arm hang/idle/ready).
- Muscles as real muscle groups in a future ultra-detail mode.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (draft: drops, setback, 200/200/400; developer: hang straight back-down, stow seat, throw follows the arm; engineering: 20 mm fallback step, stow seat at the deepest back point).
- [x] No new dependency edge violates MAP.md; no include cycle (all changes inside existing targets; one BUILD entry removed).
- [x] Simulation invariants hold: `stepWorld` untouched; the only sim input change is the constexpr throw offset, re-pinned deliberately.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
