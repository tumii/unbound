# PLAN-link-mesh: the carrier-pair links, pins and grippers and the side-arm strap and hinge in high detail: rounded armour plates with glowing edge inlays, dark flush pins, chamfered claws; inside the clearance solids the step 5 promises use

Status: superseded (developer 2026-10-14, docs/backlog/intervention.md: the carrier pairs are removed; PLAN-core-tube-arms replaces them. Do not implement.)
High pair: no (render only; no pose, sim or layout value changes; every mesh lies inside the solid the promises were made on)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 5" (the auxiliary arms re-added) and "Step 4" (the high model); developer 2026-10-05: "plan the fine mesh for the small links". Follow-up of PLAN-carrier-pairs and PLAN-sidearm-snap, in the pattern of PLAN-utility-arm-mesh.
Concept sources: `csvs/unbound - armors - public summary.csv` row ",general,""... along the 'spine' of the armors there is an array of small robotic arms ...""" (same family as the main arm, smaller).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions (2026-10-05)

- K1 "Armour plates." Each pair link is a flat plate with rounded ends and chamfered faces in the team armour colour (`k_primary`), with a thin glowing inlay in the player colour (`k_emissive`) along both long edges (the chevron-lip language). Pins are dark undersuit cylinders (`k_undersuit`) with flush heads. The pair grippers are chamfered blocks and dark hubs, as the utility arm's (PLAN-utility-arm-mesh U1).
- K2 "Yes, same builders": the side-arm strap (PLAN-sidearm-snap) is a plate of the same builder in `k_undersuit` without inlay, and its hinge a dark ball.
- Inherited: PLAN-anatomy-mesh S2 (mid and capsule draws unchanged), S6 (player colour only through glowing details in mesh mode); PLAN-utility-arm-mesh U2 (no hold cue in mesh mode).

## Planner decisions

- L1 **Containment in the promise solids.** Every promise of PLAN-carrier-pairs, -weapon-handover and -sidearm-snap is made on a link's clearance capsule (radius `segment_radius` = width/2 about `joint[k] → link_end[k]`) and on the strap's thin box. So:
  - every plate vertex lies inside its link's capsule, every joint pin inside the union of the two capsules it joins, and the root pin inside link 0's;
  - every gripper block lies inside its part box; every hub inside its hub sphere;
  - the strap plate lies inside the capsule of radius width/2 about `hinge → attach`; the hinge ball inside the mid sphere (4 mm).
  - Every clearance proven there then holds in mesh mode unchanged.
- L2 **Stacks stay flat.** A plate's two flat faces lie exactly at ±τ/2 about its link line along `link_normal`, so folded neighbours (offset by τ) meet face to face and never interpenetrate. Only pin heads stand proud, by `k_pin_head_proud` = 0.3 mm (against z-fighting), and the neighbour hides that overlap.
- L3 **Meshes are built at start-up and matched at draw time** (PLAN-utility-arm-mesh M3): by length within 0.5 mm for plates, by the section for pins, by half extents for blocks and radius for balls. An unmatched element falls back to the mid primitive, and the smoke asserts the game's poses never fall back.

## Goal

The arm array along the spine, and the side arm's wrist harness, are the last small mechanisms still drawn as boxes and spheres in mesh mode. This plan gives them the suit's armour language at a smaller scale. The pairs then read as part of the same machine as the main arm, without moving a single clearance the step 5 proofs rest on.

## Scope

- In:
  - `render:link_mesh`: the plate builder (rounded ends, chamfered faces, optional edge inlay), the pin builder, the per-suit link mesh set, and `pairMeshDraws` / `sidearmStrapMeshDraws` (pure).
  - Reusing `render:arm_mesh`'s `buildChamferedBoxMesh` and `buildArmBallMesh` for grippers, hubs and the hinge.
  - The `SuitMeshTable` entries and their upload.
  - `addCarrierArms` and the strap draw in `k_mesh` through it.
  - One scene script and the art round.
- Out:
  - Any pose, layout, timing or sim value.
  - The mid (`k_body`) and capsule draws (S2).
  - The large arm and the utility arm (PLAN-utility-arm-mesh).
  - The hold cue in mesh mode (U2).
  - Textures.

## Current state (after PLAN-sidearm-snap)

- `src/unbound/animation/carrier_arm_pose.hpp`: pair members with `joint[k]` (link starts, `joint[n]` the effector), `link_end[k]`, `link_normal[k]`, `link_thickness`, `segment_radius` = width/2 (PLAN-carrier-pairs Design §3, eccentric pins); the large arm as before.
- `src/unbound/animation/gripper_pose.hpp`: `carrierGripperPoses` (pair grippers: `carrierGripper(suit, k_small | k_medium)`; hub, finger boxes).
- `unbound/modelling/suit/suit_geometry.hpp`: `CarrierPairLayout`, `LinkSection` `k_small_pair_link` {20, 10}, `k_medium_pair_link` {26, 12}, `k_sidearm_strap_section` {8, 3}, `SidearmHarness`.
- `src/unbound/animation/human_arm_pose.hpp`: `sidearmHarnessPose` → `{gun, strap, hinge}`; the hinge radius 4 mm (`k_sidearm_hinge_radius`).
- `src/unbound/render/arm_mesh.hpp/.cpp` (PLAN-utility-arm-mesh): `buildArmSegmentMesh`, `buildArmBallMesh`, `buildChamferedBoxMesh`, `armMeshSet`, `armMeshDraws`, `ArmMeshIndices` in `SuitMeshTable::arm`.
- `src/unbound/render/suit_mesh.hpp`: `buildLoft`, `buildFacetedSolid`, `appendMesh`, `k_loft_segments` 24, tones `k_primary`, `k_undersuit`, `k_emissive`; `suitMeshPalette`; `addRigidMesh`.
- `src/unbound/render/entity_effects.cpp`: `addCarrierArms` (mesh mode: the large arm through `armMeshDraws`; the pairs as PLAN-carrier-pairs Design §4 boxes, pin cylinders and root sphere); the strap and hinge draw of PLAN-sidearm-snap Design §5.

## Design

### 1. Plate (`buildLinkPlateMesh(length, width, thickness, inlay)`)

- Local frame: origin at the link start, `+z` along the link to `z = length`, `+y` the plate normal (`link_normal`), `+x = cross(y, z)` across the width.
- Outline in the `x–z` plane: a stadium, the two end semicircles of radius `width/2` about `(0, 0)` and `(0, length)`, each with `k_link_end_segments = 8` segments.
- Layers along `y`, each a prism of the outline (`buildFacetedSolid`):
  - Outer layers `y ∈ [τ/6, τ/2]` and `[−τ/2, −τ/6]`: the outline at full width, with the outer face's edge chamfered by `c = τ/6` (the outline inset by `c` at `y = ±τ/2`). `k_primary`.
  - Middle layer `y ∈ [−τ/6, τ/6]`:
    - with `inlay`: the outline inset by `k_link_inlay_depth` = 1 mm along the two straight long edges only (the round ends at full radius), `k_primary`; plus two inlay strips filling that 1 mm along the straight edges, `k_emissive`;
    - without `inlay`: the full outline, in the plate's tone.
  - The plate's tone is a parameter: `k_primary` for links, `k_undersuit` for the strap.
- Every vertex has `|y| <= τ/2` and lies within `width/2` of the segment `(0,0,0)–(0,0,length)` in `x–z` (L1, L2).
- Triangle budget: at most 400 per plate (engineering; 8-segment ends, three layers, two strips).

### 2. Pin (`buildLinkPinMesh(radius, thickness)`)

- A smooth `buildLoft` cylinder along `+y` of radius `width/4`, `k_undersuit`, in two lengths:
  - Joint pin: `y` from `−τ/2 − k_pin_head_proud` to `τ + τ/2 + k_pin_head_proud`, from the inner face of the link it leaves to the outer face of the link it enters, heads 0.3 mm proud. Origin at `link_end[k−1]`, `+y` = `link_normal[k]`.
  - Root pin: `y` from `−τ/2 − k_pin_head_proud` to `τ/2 + k_pin_head_proud`, through link 0 only. Origin at `joint[0]`, `+y` = `link_normal[0]`.
- Containment (L1), with `τ <= width/2` (static_asserted in PLAN-carrier-pairs):
  - A joint pin lies inside the union of the two capsules it joins. Its points with `y <= τ/2 + 0.3` are within `sqrt((width/4)² + (τ/2 + 0.3)²) < width/2` of `link_end[k−1]`; the others within the same bound of `joint[k]` (at `y = τ`).
  - A root pin lies inside link 0's capsule by the same bound.

### 3. Per-suit link mesh set (`linkMeshSet(suit)`)

- Plates: for each present pair, one mesh per distinct drawn link length:
  - `segment_length` for every link but the last;
  - the last link's length from its start to the gripper hub, `segment_length − carrierGripper(suit, c).grasp_offset`, when positive (as `armSegmentDrawnLengthsMm`).
  - Inlay on. Section from `k_small_pair_link` / `k_medium_pair_link`.
- Pins: a joint pin and a root pin per pair section.
- Grippers: `buildChamferedBoxMesh` per distinct finger half extents of `carrierGripper(suit, k_small)` and `k_medium`, and `buildArmBallMesh(hub_radius)` per distinct hub radius.
- Strap: one plate per side-arm weapon `w` the suit can carry, of length `|attach − hinge|` (constant over the harness angle, PLAN-sidearm-snap A4; computed from `sidearmHarnessPose` at angle 0 on a reference arm), section `k_sidearm_strap_section`, inlay off, tone `k_undersuit`; the hinge `buildArmBallMesh(k_sidearm_hinge_radius)`.
- De-duplicated within 0.5 mm. `SuitMeshTable::links[s]`: `LinkMeshIndices {plates (length, section) → index; pins (section) → index; blocks; balls; straps (weapon) → index}`.

### 4. Draw rule (`pairMeshDraws`, `sidearmStrapMeshDraws`; pure)

- Pairs: for each pair member of `carrierArmPoses(state, aim, now, motion)` with `carrierGripperPoses`:
  - the root pin at `joint[0]`;
  - for each link `k < n`: the plate from `joint[k]` to `link_end[k]` (the last to the gripper's `hub_center`), frame `origin = joint[k]`, `forward = unit(end − start)`, `up = link_normal[k]` made orthogonal to `forward`, `right = cross(forward, up)`;
  - for each `k >= 1`: the pin at `link_end[k−1]`, `up = link_normal[k]`;
  - the hub ball and the finger blocks (the parts' frames).
- Strap: when the side-arm carrier's slot is occupied, the strap plate from `hinge` to the attach point (the frame from `sidearmHarnessPose`'s `strap` box axes) and the hinge ball.
- Matching (L3): plate by length within 0.5 mm and section; others as PLAN-utility-arm-mesh. An unmatched element goes to the fallback lists, drawn as the mid primitive.

### 5. Drawing

- `addCarrierArms` (`k_mesh`): after the large arm, the pairs through `pairMeshDraws` with `addRigidMesh(..., suitMeshPalette(armor_color, body_color, effect_color), glowForAlpha(k_glow_suit_seam, 1))`, then the fallbacks.
- The strap draw (`k_mesh`) through `sidearmStrapMeshDraws`, likewise. First person draws it too.
- `k_body`, `k_capsule`: unchanged.
- `renderer3d_impl.cpp` uploads `links[s]` after the arm meshes.

### 6. Dependency edges

- New `render:link_mesh` (`src/unbound/render/link_mesh.hpp/.cpp`) → `render:arm_mesh` (the box and ball builders), `render:suit_mesh`, `render:entity_vertex`, `//unbound/modelling:suit`, `animation:carrier_arm`, `animation:gripper`, `animation:human_arm` (`sidearmHarnessPose`).
- `render:entity_effects` → `render:link_mesh`.
- No physics edge. Run the dependency check and `unused_deps`.

### 7. Tuning knobs (art round only; log every move)

- `k_link_end_segments` within [6, 12].
- The chamfer share `τ/6` within `[τ/10, τ/4]`.
- `k_link_inlay_depth` within [0.5, 2] mm.
- The pin radius share `width/4` within `[width/5, width/3]`.
- `k_pin_head_proud` within [0.1, 0.5] mm.

### 8. Scene shot (art critic; 1280×720)

`link_mesh_a.sh`, output `generated/sv/link-mesh/<suit>/`, `--suit-model mesh`:
- rest (`--at 100`) and folded (`--do "switch:1@0" --at 300`), cameras `back` and `side`, `--distance 2500`;
- the hand-over key (`--do "switch:1@0" --at 75`), camera `front`;
- the side-arm rest with a small gun held (`--weapons melee,pistol,<largest small>`, `--do "switch:2@0" --at 300`), camera `side`, `--distance 2000`.

The fullest hand-held loadout per suit, as PLAN-carrier-pairs §7. The art critic compares against `generated/sv/utility-arm-mesh/` for the family resemblance.

### Public API sketch

```cpp
// src/unbound/render/link_mesh.hpp  (new target :link_mesh)

/// \brief The rounded ends' segments per semicircle (PLAN-link-mesh §1; tuning knob).
inline constexpr int k_link_end_segments = 8;
/// \brief How deep the glowing inlay sits in each long edge of a pair link (mm).
inline constexpr double k_link_inlay_depth = 1.0;
/// \brief How far a pin head stands proud of the plate faces (mm), against z-fighting (L2).
inline constexpr double k_pin_head_proud = 0.3;

/// \brief A flat link plate (PLAN-link-mesh §1) in its local frame (`+z` along the link from 0
///   to `length`, `+y` the plate normal): a stadium outline (end semicircles of radius `width/2`
///   about the two ends), thickness `thickness` centred on `y = 0`, the outer faces' edges
///   chamfered by `thickness/6`; with `inlay` a `k_link_inlay_depth` emissive strip along each
///   straight edge in the middle third of the thickness. Tone `tone` (the inlay `k_emissive`).
///   Closed, outward-facing. Every vertex has `|y| <= thickness/2` and lies within `width/2` of
///   the segment from the origin to `(0, 0, length)`. At most 400 triangles. Pure.
/// \pre `length > 0`; `0 < thickness <= width`; `width > 2 * k_link_inlay_depth`.
[[nodiscard]] EntityMesh buildLinkPlateMesh(double length, double width, double thickness,
                                            bool inlay, SuitTone tone);

/// \brief An eccentric pin (PLAN-link-mesh §2): a cylinder of radius `width/4` along `+y`,
///   `k_undersuit`, from `-thickness/2 - k_pin_head_proud` to `1.5 * thickness +
///   k_pin_head_proud` (a joint pin through two stacked links) or to `thickness/2 +
///   k_pin_head_proud` when `root` (through one link). Closed. Pure.
/// \pre `0 < thickness <= width / 2`.
[[nodiscard]] EntityMesh buildLinkPinMesh(double width, double thickness, bool root);

/// \brief The suit's link meshes (PLAN-link-mesh §3): pair plates per drawn length and section,
///   pins per section, pair gripper blocks and hubs, side-arm straps per side-arm weapon and the
///   hinge ball, de-duplicated within 0.5 mm. Deterministic. \pre `suit` valid.
[[nodiscard]] LinkMeshSet linkMeshSet(suit::SuitType suit);

/// \brief One mesh draw: the set's mesh index and its frame (origin, right, up, forward).
struct LinkMeshDraw { std::size_t mesh; Vec3<double> origin, right, up, forward; };
/// \brief What mesh mode draws for the carrier pairs of `state` (PLAN-link-mesh §4): root pin,
///   plates, pins, hub and blocks per member, in that order; unmatched elements in the fallback
///   lists (drawn as the mid primitives). Pure.
/// \pre as `carrierArmPoses`; `set` is `linkMeshSet(state.suit_type)`.
struct LinkMeshDraws { std::vector<LinkMeshDraw> draws; std::vector<WeaponBoxPose> fallback_boxes;
    std::vector<std::array<Vec3<double>, 2>> fallback_segments; std::vector<Vec3<double>> fallback_balls; };
[[nodiscard]] LinkMeshDraws pairMeshDraws(PlayerState const& state, WeaponAim const& aim,
    TickPoint now, LinkMeshSet const& set, BodyMotion const& motion = {});
/// \brief The side-arm strap and hinge draws (PLAN-link-mesh §4); empty when the side-arm
///   carrier's slot is empty. Pure. \pre as `sidearmHarnessPose`; `set` the suit's.
[[nodiscard]] LinkMeshDraws sidearmStrapMeshDraws(PlayerState const& state, WeaponAim const& aim,
    TickPoint now, LinkMeshSet const& set, BodyMotion const& motion = {});
```

## Acceptance criteria

For every suit:

- A1 Containment (L1): every vertex of every plate draw lies inside its link's clearance capsule, every joint pin inside the union of the two capsules it joins, and every root pin inside link 0's; every gripper block inside its part box; every hub inside its sphere; the strap inside its capsule; the hinge inside its sphere. Checked on the posed draws of the smoke's frames.
- A2 Flat stack (L2): in every folded member, every vertex of plate `k+1` lies on the outer side of plate `k`'s outer face plane (within 1e-6 mm), pins excepted.
- A3 No fallback: over the smoke's frames `pairMeshDraws` and `sidearmStrapMeshDraws` have empty fallback lists.
- A4 Every mesh is closed and outward-facing; plates are within 400 triangles.
- A5 `k_body` and `k_capsule` draws are unchanged (their existing tests pass unedited), and no pose, layout or sim value changes.
- A6 `tools/run_tests.sh`, the dependency check and `unused_deps` pass. The scene script runs at 1280×720.

## Test contract

Never pin vertex counts beyond the 400 budget, colours beyond the tone assignment, or tuning-knob values.

- `buildLinkPlateMesh`:
  - the bounds (`|y| <= τ/2`, within `width/2` of the axis);
  - closed and outward;
  - with `inlay` the emissive triangles lie only within `k_link_inlay_depth` of the long edges and within the middle third of the thickness; without `inlay` there are none;
  - the budget;
  - degenerate classes: the minimum section {2·depth + ε, ε} builds; violated preconditions are not tested.
- `buildLinkPinMesh`: bounds, closed, tone.
- `linkMeshSet`: contains a plate for every drawn link length of every present pair, a strap for every side-arm weapon, and no duplicates within 0.5 mm; deterministic.
- `pairMeshDraws`: the order; frames orthonormal; a plate's origin on `joint[k]` and its `up` along `link_normal[k]`; the last plate ends at the hub; deterministic.
- `sidearmStrapMeshDraws`: empty without a side-arm slot; otherwise the strap's frame equals `sidearmHarnessPose`'s `strap` box axes at the current angle.
- Smoke: a `stepWorld` scenario per suit with the fullest hand-held loadout and the side arm, switching through every slot pair and drawing and putting away the side arm, at pitches −45, 0, 45. A1 to A3 are asserted on every frame.
- Must not be tested: knob values, exact triangle counts, colours beyond the tones.

## Playtest steps

Mesh mode (`suit_model = mesh`), 1280×720, each suit.

1. Look at the back at rest and with a gun drawn.
   - Correct: the pairs read as small armour-plated arms of the same family as the main arm; a thin glow line runs along each link's edges; the dark pins show as dots at the joints; folded, the links lie flat on each other like a closed pocket knife.
   - Wrong: links overlapping visibly when folded, glow lines flickering, gaps between plate and pin.
2. Draw and put away the side arm, slowed (Keypad −).
   - Correct: a slim dark strap hinged at the wrist carries the gun; it never changes length.

## Sequencing

1. **Builders (green).** `buildLinkPlateMesh`, `buildLinkPinMesh` and their tests.
2. **Set and draws (green).** `linkMeshSet`, `pairMeshDraws`, `sidearmStrapMeshDraws`; `SuitMeshTable::links` and the upload; tests.
3. **Drawing (green).** `addCarrierArms` and the strap draw in `k_mesh`; the smoke with A1 to A3.
4. **Pictures and art round.** `link_mesh_a.sh`; knob moves logged.

Not parallel with any plan touching `render/{entity_effects,suit_mesh,arm_mesh,renderer3d_impl}.*`.

Stop conditions:
- (1) A1 or A2 fails for a pose the game produces. Do not move a mesh outside its solid; report the element, suit and pose.
- (2) A fallback occurs (A3) because a drawn length is not in the set. Report the length; the set rule is missing a case.

## Out of scope / follow-ups

- Textured plates.
- A hold cue in mesh mode (U2).
- Meshing the large arm's rail claws differently (PLAN-utility-arm-mesh's).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: the style (K1, K2);
  - inherited: the link sections, the strap section, the hinge radius, 0.5 mm matching, the glow factor;
  - engineering: 8 end segments, the τ/6 chamfer, 1 mm inlay, width/4 pins, 0.3 mm heads, 400 triangles.
- [x] No new dependency edge violates MAP.md: `render:link_mesh` → render, animation and modelling targets that render already depends on.
- [x] Simulation invariants hold: render only.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
