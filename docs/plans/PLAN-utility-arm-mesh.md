# PLAN-utility-arm-mesh: the utility arm (and the heavy's twin arm) in high detail: armoured round sleeves, dark joints, chamfered claws and fingers, inside today's arm envelope

Status: ready
High pair: no (render only; no pose, sim or layout value changes; every mesh lies inside the primitive it replaces)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 4: Revisit the high model" (plan 2 of 4 of step 4; after PLAN-anatomy-mesh, before PLAN-pack-mounts and PLAN-armor-refit). Developer, 2026-10-05: "add mesh for the ulitiy arm as direct follow up plan".
Concept sources: `csvs/unbound - armors - public summary.csv` rows ",general,""... along the 'spine' of the armors there is an array of small robotic arms. in addition to those, there is one major (main-) arm at the top of the array (between upper shoulders).""" and ",main arm,""has approximately the same size as a normal arm. hand actuator interchangable (arm-slot) ...""".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Inherits PLAN-anatomy-mesh S1 to S6. Restated where this plan acts on them:
- S2 Mid detail (`suit_model = body`) and `capsule` stay as they are; the arm keeps its primitives there.
- S6 In mesh mode the player colour shows only through the glowing lips and the optics.
- Steps 1 to 3 are done and frozen. The arm's layout, lengths, poses and grippers are PLAN-utility-arm-layout's and PLAN-arm-weapon-ready's; this plan only draws them. Step 5 re-adds the small and medium carrier pairs, so they are not meshed here.

## Developer decisions (planning session 2026-10-05)

- U1 Style "armoured sleeves". Each segment is a dark undersuit core under a round sleeve in the team armour colour, with a thin ring glowing in the player colour at each sleeve end (as the suit's chevron lips). Joints and hubs are dark balls. Claws and gripper fingers are chamfered armour-coloured blocks. Sleeves are round, so they read the same at any roll; nothing spins as the arm moves.
- U2 No hold cue in mesh mode: the gripper does not change colour while it holds something. Mid detail keeps its cue.

Planner decisions (engineering):
- M1 **Covered arms.** The utility arm on every suit, and the heavy's large arm, which is the utility arm's mirrored twin (PLAN-utility-arm-layout D2), each with its gripper or rail claws. The small and medium carrier pairs keep today's primitive draw in every mode (step 5).
- M2 **Every mesh lies inside the primitive it replaces.**
  - A segment lies inside the capsule of `segment_radius` about its drawn line.
  - A joint lies inside its sphere of `segment_radius * k_arm_elbow_joint_radius_scale`.
  - A hub lies inside its sphere of `hub_radius`.
  - A gripper finger or claw block lies inside its box.

  Every arm clearance promise of steps 2 and 3 (arm vs body, orbs, stows, guns, other arm) is made on those primitives, so it holds unchanged in mesh mode.
- M3 **Meshes are built at start-up per suit and matched at draw time.** Matching is by drawn length (segments), radius (balls) or half extents (blocks), within 0.5 mm. A drawn element with no match falls back to today's primitive. Tests assert that the game's poses never fall back.
- M4 **The arm base merges into the pack in PLAN-pack-mounts.** Here the root joint is a dark ball like the other joints.

## Goal

In mesh mode every suit part except the arm is a modelled mesh (PLAN-anatomy-mesh); the arm is still a stack of darkened player-colour spheres, cylinders and boxes. This plan gives the main arm and the heavy's twin arm the suit's armour language: armoured sleeves, dark joints, glowing lips and chamfered claws. The concept's "major (main-) arm" then reads as part of the suit, at no cost to the clearances steps 2 and 3 proved.

## Scope

- In:
  - `render:arm_mesh`: the segment, ball and chamfered-block builders, the per-suit set of arm meshes and its drawn-length rule.
  - The `SuitMeshTable` arm entries and their upload.
  - `armMeshDraws`, the pure statement of what mesh mode draws for the utility arm and the large arm.
  - `addArm` and `addCarrierArms` in `k_mesh` drawing through it.
  - Scene scripts `arm_mesh_a` to `arm_mesh_c` and the art round.
- Out (do not add):
  - Any arm, gripper, claw, gun or flag pose change.
  - The small and medium carrier pairs (step 5).
  - The arm base socket and its merge into the pack (PLAN-pack-mounts).
  - Arm-held guns, the grapple launcher and placeables (their own draws are unchanged).
  - The mid and capsule arm draws.
  - A hold cue in mesh mode (U2).
  - New config keys or bindings.

## Current state

- `src/unbound/animation/arm_pose.hpp`: `ArmPose {joint[4], segment_count, segment_radius}`, `armPose(state, aim, now, flags, motion)`. Weapon and grapple: two segments of `l` on the rail. Other items: three segments `{l, l, k_utility_arm_hand_segment_length}` (PLAN-utility-arm-layout §2).
- `src/unbound/animation/carrier_arm_pose.hpp`: `CarrierArmPose {carrier, side, joint[6], segment_count, segment_radius, holding}`, `carrierArmPoses` (order small left/right, medium left/right, large). The large arm is `carrier == k_large`.
- `src/unbound/animation/gripper_pose.hpp`: `GripperPose {hub_center, hub_radius, parts[6], count, grip}`.
  - `utilityGripperPose`: the rail claws (`railClawPose(detail::railArmClaw(), A.joint[2], box)`) for `k_weapon`/`k_grapple`; else `gripperPose(utilityGripper(suit), …)`.
  - `carrierGripperPoses`: the large arm gets rail claws when its slot is occupied, else `carrierGripper(suit, k_large)` in `k_cradle`.
  - Part boxes use the `WeaponBoxPose` convention (`half_extents` x right, y up, z forward).
- `unbound/modelling/suit/gripper.hpp`: `GripperGeometry`, `handGripper(r)`, `clampGripper(r)` (hub `6r/5`; `grasp_offset`). `unbound/modelling/suit/rail_claw.hpp`: `RailClawGeometry`, `railClaw(r, q)` (saddle, four jaws, hub `2 * saddle_half.up`). `suit_geometry.hpp`: `utilityGripper(t)`, `carrierGripper(t, category)`, `suitGeometry(t).arm` (`segment_lengths`, `segment_radius` = `k_utility_arm_segment_radius` 35 mm), `.carriers.large_arm`.
- `src/unbound/animation/weapon_parts.hpp`: `k_arm_root_joint_radius_scale = 1.1`, `k_arm_elbow_joint_radius_scale` (equal to it).
- `src/unbound/render/entity_effects.hpp/.cpp`:
  - `addArm` (~line 476, Doxygen ~290): per segment a cylinder of `segment_radius` from `joint[i]` to `joint[i+1]`, the last to the gripper's `hub_center`; joint spheres at `joint[0..n-1]`; the gripper hub sphere and part boxes; all in darkened `body_color`, the gripper undarkened while holding.
  - `addCarrierArms` (~651): the same for every carrier arm, with joint spheres of the elbow scale.
  - Callers: `renderer3d_impl.cpp` ~1355 and ~1430 (`addArm`), ~1362 and ~1437 (`addCarrierArms`), inside `beginSuitLighting(s.suit_model)` brackets.
  - After PLAN-anatomy-mesh `SuitMeshTable` holds `base_mesh`, `armor_mesh`, `hand_mesh`, `mannequin_mesh`, `pod_mesh` and `clearance`. `SuitMeshDraw` and `suitMeshPalette` exist.
- `src/unbound/render/suit_mesh.hpp`: `LoftRing`, `buildLoft`, `FacetedFace`, `buildFacetedSolid`, `appendMesh`, `k_loft_segments` (24), `k_suit_sphere_rings` (12).
- STATUS "Every robot-carried gun rides a rail", "Robot grippers" sections; ISSUES "Weapon-arm-rails leftovers", "Large-weapon-rail leftovers" (b) (the claws read as a narrow fork; art direction, not addressed here beyond the new block look).

## Design

### Segment mesh (U1)

- Local frame: origin on the segment's start joint, `+z` along the segment to `z = L`, `x`/`y` across. `r` = the arm's `segment_radius`, `j = r * k_arm_elbow_joint_radius_scale` (the joint ball radius).
- `buildArmSegmentMesh(L, r)` is the concatenation (`appendMesh`) of these, every piece a smooth `buildLoft` of `k_loft_segments` points per ring:
  1. **Core.** Circles of radius `r * 3 / 5` at `z = 0` and `z = L`, `k_undersuit`.
  2. **Sleeve**, only when `z_b - z_a >= r`, with `z_a = j` and `z_b = L - j` (clear of both joint balls). Circles at `(z_a, r * 3 / 4)`, `(z_a + c, r)`, `(z_b - c, r * 17 / 20)`, `(z_b, r * 3 / 4)` with `c = min(r / 4, (z_b - z_a) / 4)`, `k_primary`. It tapers from shoulder-thick to slimmer toward the effector, with chamfered ends.
  3. **Lips**, only with a sleeve. Two bands of radius `r * 39 / 50` (0.78 r): `z ∈ [z_a - k_arm_lip_mm, z_a]` and `z ∈ [z_b, z_b + k_arm_lip_mm]`, `k_emissive`. `k_arm_lip_mm = 3` (engineering: a thin ring like the chevron lips).
- Every vertex has `sqrt(x² + y²) <= r` and `0 <= z <= L` (M2). A loft's caps lie at its end rings.

### Ball and block meshes

- `buildArmBallMesh(radius)`: a smooth sphere loft of `k_suit_sphere_rings` rings × `k_loft_segments` points (as the suit's joint spheres), centred on the origin, `k_undersuit`.
- `buildChamferedBoxMesh(half, chamfer, tone)`: a hard-edged convex solid (`buildFacetedSolid`), the box of half extents `half` (x, y, z) with every edge and corner cut by `chamfer`. Six face rectangles, twelve edge rectangles and eight corner triangles (26 faces). Every vertex lies inside or on the box. `chamfer = min(half) / 3`. Tone `k_primary`.

### Per-suit arm mesh set (`armMeshSet`)

- `r = suitGeometry(s).arm.segment_radius`.
- Drawn segment lengths, `armSegmentDrawnLengthsMm(s)`: the sorted, de-duplicated (within 0.5 mm) set of `L - o`.
  - `L` ranges over every entry of `suitGeometry(s).arm.segment_lengths`, plus the large arm's `segment_length` when the suit has one.
  - `o` ranges over `0`, `utilityGripper(s).grasp_offset`, and `carrierGripper(s, k_large).grasp_offset` on a suit with a large arm.
  - Only positive values count. Rail claws have their hub on the effector (`o = 0`); every other gripper's hub is `grasp_offset` short of it.
- Ball radii: `j` (every joint, root included), `utilityGripper(s).hub_radius`, `railClaw(r, k_weapon_rail_half_section).hub_radius`, and `carrierGripper(s, k_large).hub_radius` on the heavy. De-duplicated within 0.5 mm.
- Block half extents (`WeaponBoxPose` convention):
  - a finger segment of `utilityGripper(s)`, and of `carrierGripper(s, k_large)` when present: `(half_width, half_thickness, segment_length / 2)`;
  - the rail claw saddle `(saddle_half.right, saddle_half.up, saddle_half.forward)` and jaw `(jaw_half.right, jaw_half.up, jaw_half.forward)` (the axis order `weaponFrameVec` uses, written out so render needs no physics edge);
  - de-duplicated.
- One mesh per distinct entry. The set is tiny (at most 9 segments, 4 balls, 4 blocks per suit).

### Draw rule (`armMeshDraws`, M3)

- Arms: `k_utility` is `armPose(state, aim, now, flags, motion)` with `utilityGripperPose(...)`. `k_large` is the `carrierArmPoses` entry with `carrier == k_large`, with its `carrierGripperPoses` entry; nothing when the suit has no large arm.
- Order, per arm:
  - the ball at `joint[i]` for `i < n` (`n` = `segment_count`);
  - each segment `i < n` from `joint[i]` to `joint[i+1]`, the last to the gripper's `hub_center`;
  - the hub ball at `hub_center`;
  - the gripper's `count` parts in order.
- Segment frame: `origin = start`, `forward = unit(end - start)`, `right = unit(cross(forward, ref))`, `up = cross(right, forward)`, where `ref` is world up `(0, 0, 1)` unless `|forward.z| >= 0.9`, then world `(1, 0, 0)`. The mesh is round, so the roll this picks is invisible.
- Ball frame: `origin = centre`, world axes (`right (1,0,0)`, `up (0,0,1)`, `forward (0,1,0)`).
- Block frame: the part's `center`, `right`, `up`, `forward`.
- Matching: a segment matches the set's mesh whose length is within 0.5 mm of `|end - start|`; a ball the mesh whose radius is within 0.5 mm; a block the mesh whose half extents are within 0.5 mm per axis.
- Fallbacks:
  - an unmatched segment goes to `fallback_segments` (start, end, radius) and is drawn as today's cylinder;
  - an unmatched block goes to `fallback_boxes` and is drawn as today's box;
  - an unmatched ball goes to `fallback_balls`;
  - all in the darkened body colour as today.
- A segment of zero length (start equals end within 1e-6 mm) draws nothing, as today.

### Drawing

- `addArm` and `addCarrierArms` gain `SuitModel model, SuitMeshTable const& meshes, SDL_FColor armor_color` (the effect colour is already a parameter of `addArm`; `addCarrierArms` gains `SDL_FColor effect_color` too).
- `k_mesh`:
  - `addArm` issues one `addRigidMesh(draw.mesh, origin, right, up, forward, suitMeshPalette(armor_color, body_color, effect_color), glowForAlpha(k_glow_suit_seam, 1))` per `armMeshDraws(..., k_utility).draws` entry, then the fallbacks.
  - `addCarrierArms` does the same for `k_large`, then draws every other carrier arm (the pairs) exactly as today.
- `k_body` and `k_capsule`: unchanged, including the hold cue (U2).
- `SuitMeshTable` gains `arm[s]`: `ArmMeshIndices {std::vector<std::pair<double, std::size_t>> segments; std::vector<std::pair<double, std::size_t>> balls; std::vector<std::pair<Vec3<double>, std::size_t>> blocks;}`, keyed by length (mm), radius (mm) and half extents (mm). `renderer3d_impl.cpp` uploads them after the hand meshes.

### Dependency edges

- New `render:arm_mesh` (`src/unbound/render/arm_mesh.hpp/.cpp`) → `render:entity_vertex`, `render:suit_mesh` (loft and faceted builders), `//unbound/modelling:suit`, the `//unbound/modelling` weapon target that exports `weapon/weapon_geometry.hpp` (`k_weapon_rail_half_section`), `animation:weapon_parts` (the joint scale). No physics edge.
- `render:entity_effects` → `render:arm_mesh`. It already depends on `animation:arm`, `animation:carrier_arm` and `animation:gripper`.
- Run `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check`.

### Tuning knobs (art round only; log every move)

- The sleeve radii shares (3/4, 1, 17/20) within `(3/5, 1]`.
- The core share 3/5 within [1/2, 3/4].
- The lip radius share within `(core share, sleeve start share]`.
- `k_arm_lip_mm` within [2, 6].
- The chamfer share 1/3 within [1/5, 2/5].
- Nothing else moves. M2 must keep holding.

### Scene shots (art critic; 720p only, `--size 1280x720`; default `--suit-model mesh`; output under `/tmp/unbound_sv/arm_mesh/<script>/`)

| Script | What | Settings |
|---|---|---|
| `arm_mesh_a_hang.sh` | Every suit at rest with the arm gun hanging; the heavy's two arms | as `arm_layout_a_hang.sh` |
| `arm_mesh_b_fire.sh` | Drawn arm guns at -89, -45, 0, 45, 89 | as `arm_layout_b_fire.sh` |
| `arm_mesh_c_items.sh` | Gripper arm: idle, throw windup, flag carry, grapple ready | as `arm_a_throw.sh`, `flag_a_stand_third_person.sh`, `rails_g_grapple.sh`, each with `--suit-model mesh`, 720p |

### Public API sketch

```cpp
// src/unbound/render/arm_mesh.hpp  (target render:arm_mesh)

/// \brief Length (mm) along a segment of each glowing lip band (`buildArmSegmentMesh`).
inline constexpr double k_arm_lip_mm = 3.0;

/// \brief One arm segment of drawn length `length_mm` and arm radius `radius_mm` (`r`), in its
///   own frame: origin on the start joint, `+z` along the segment to `z = length_mm`. With `j = r *
///   k_arm_elbow_joint_radius_scale`, `z_a = j`, `z_b = length_mm - j`: a `k_undersuit` core
///   loft of radius `3r/5` over `[0, length_mm]`; when `z_b - z_a >= r`, a `k_primary` sleeve
///   loft through the circles `(z_a, 3r/4)`, `(z_a + c, r)`, `(z_b - c, 17r/20)`, `(z_b, 3r/4)`
///   with `c = min(r/4, (z_b - z_a)/4)`, and two `k_emissive` lip bands of radius `39r/50` over
///   `[z_a - k_arm_lip_mm, z_a]` and `[z_b, z_b + k_arm_lip_mm]`; otherwise the core alone.
///   Every vertex has `x^2 + y^2 <= r^2` (within 1e-3) and `0 <= z <= length_mm`. Each piece is
///   closed; the whole is invariant (as a vertex set, within 1e-3) under a rotation about `z` by
///   `2 pi / k_loft_segments`. Deterministic.
/// \pre `length_mm > 0`, `radius_mm > 0`.
[[nodiscard]] EntityMeshData buildArmSegmentMesh(double length_mm, double radius_mm);

/// \brief A smooth `k_undersuit` ball of `radius_mm` about the origin: `k_suit_sphere_rings` rings
///   of `k_loft_segments` points, every vertex within 1e-3 of the sphere. Closed, deterministic.
/// \pre `radius_mm > 0`.
[[nodiscard]] EntityMeshData buildArmBallMesh(double radius_mm);

/// \brief The box of half extents `half_mm` (x, y, z) centred on the origin with every edge and
///   corner cut by `chamfer_mm`: 26 planar faces (6 face rectangles, 12 edge rectangles, 8 corner
///   triangles), hard-edged (`buildFacetedSolid`), every vertex `tone`. Every vertex lies inside
///   or on the box; the solid is symmetric under negating any axis; closed (positive volume).
/// \pre every `half_mm` component `> 0`; `0 < chamfer_mm < min(half_mm)`.
[[nodiscard]] EntityMeshData buildChamferedBoxMesh(std::array<double, 3> const& half_mm,
                                                   double chamfer_mm, MeshTone tone);

/// \brief The drawn segment lengths of `suit`'s utility arm and large arm (mm), ascending,
///   de-duplicated within 0.5 mm: every positive `L - o` with `L` an entry of
///   `suitGeometry(suit).arm.segment_lengths` or the large arm's `segment_length` (when the suit
///   has a large arm), and `o` one of `0`, `utilityGripper(suit).grasp_offset`,
///   `carrierGripper(suit, k_large).grasp_offset` (large arm only). Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<double> armSegmentDrawnLengthsMm(suit::SuitType suit);

/// \brief The arm meshes of `suit`, each with its key: one `buildArmSegmentMesh(L, r)` per
///   `armSegmentDrawnLengthsMm` entry; one `buildArmBallMesh` per distinct radius among the joint
///   radius `r * k_arm_elbow_joint_radius_scale`, `utilityGripper(suit).hub_radius`, the rail
///   claw's `hub_radius` and (large arm) `carrierGripper(suit, k_large).hub_radius`; one
///   `buildChamferedBoxMesh(half, min(half) / 3, k_primary)` per distinct block among the finger
///   segment of `utilityGripper(suit)` (and of `carrierGripper(suit, k_large)`), `(half_width,
///   half_thickness, segment_length / 2)`, and the rail claw's saddle and jaw as `(half.right,
///   half.up, half.forward)`. `r` is the arm's
///   `segment_radius`; the rail claw is `railClaw(r, k_weapon_rail_half_section)`. Distinct means
///   more than 0.5 mm apart (per axis for blocks). Deterministic. \pre `suit` valid.
struct ArmSegmentMesh { double length_mm; EntityMeshData mesh; };
struct ArmBallMesh { double radius_mm; EntityMeshData mesh; };
struct ArmBlockMesh { std::array<double, 3> half_mm; EntityMeshData mesh; };
struct ArmMeshSet { std::vector<ArmSegmentMesh> segments; std::vector<ArmBallMesh> balls;
                    std::vector<ArmBlockMesh> blocks; };
[[nodiscard]] ArmMeshSet armMeshSet(suit::SuitType suit);

// src/unbound/render/entity_effects.hpp

// SuitMeshTable gains `std::array<ArmMeshIndices, k_suits> arm;` with
//   struct ArmMeshIndices { std::vector<std::pair<double, std::size_t>> segments;   // length mm
//                           std::vector<std::pair<double, std::size_t>> balls;      // radius mm
//                           std::vector<std::pair<std::array<double, 3>, std::size_t>> blocks; };

/// \brief Which robot arm `armMeshDraws` draws: the utility arm or the large carrier arm.
enum class RobotArm : std::uint8_t { k_utility, k_large };

/// \brief A segment, ball or block mesh mode could not match, drawn as today's primitive.
struct ArmFallbackSegment { unbound::Vec3<unbound::Length> start; unbound::Vec3<unbound::Length> end;
                            unbound::Length radius; };
struct ArmFallbackBall { unbound::Vec3<unbound::Length> center; unbound::Length radius; };

/// \brief The mesh-mode draws of one robot arm, plus what fell back.
struct ArmMeshDraws {
    std::vector<SuitMeshDraw> draws;
    std::vector<ArmFallbackSegment> fallback_segments;
    std::vector<ArmFallbackBall> fallback_balls;
    std::vector<unbound::WeaponBoxPose> fallback_boxes;
};

/// \brief The mesh-mode draws of `arm` of `state`, in draw order. `k_utility`: `A = armPose(state,
///   aim, now, flags, motion)`, `G = utilityGripperPose(state, aim, now, flags, motion)`.
///   `k_large`: `A` the `carrierArmPoses(state, aim, now, motion)` entry with `carrier ==
///   k_large` and `G` its `carrierGripperPoses` entry; no draws when there is none. With `n =
///   A.segment_count`, `r = A.segment_radius`: the ball at `A.joint[i]` of radius `r *
///   k_arm_elbow_joint_radius_scale` for every `i < n`; then segment `i < n` from `A.joint[i]` to
///   `A.joint[i + 1]` (the last to `G.hub_center`), skipped when shorter than 1e-6 mm; then the
///   ball at `G.hub_center` of `G.hub_radius`; then `G.parts[0 .. G.count)`. Each element is
///   matched in `meshes.arm[state.suit_type]` (segment by length, ball by radius, block by half
///   extents, all within 0.5 mm) and becomes a `SuitMeshDraw` on its frame (segment: origin the
///   start, `forward` the unit direction, `right = unit(cross(forward, ref))`, `up =
///   cross(right, forward)`, `ref` world `(0, 0, 1)` unless `|forward.z| >= 0.9`, then `(1, 0,
///   0)`; ball: its centre, world axes; block: the part's centre and axes); an unmatched element
///   goes to the matching fallback list instead, in order. Pure.
/// \pre as `armPose` (`k_utility`) or `carrierArmPoses` (`k_large`); `meshes.arm` filled for the
///   suit.
[[nodiscard]] ArmMeshDraws armMeshDraws(unbound::PlayerState const& state,
    unbound::WeaponAim const& aim, unbound::TickPoint now,
    std::span<unbound::FlagState const> flags, unbound::BodyMotion const& motion,
    SuitMeshTable const& meshes, RobotArm arm);

// addArm(entity_renderer, state, aim, now, flags, body_color, effect_color, motion, SuitModel
//   model, SuitMeshTable const& meshes, SDL_FColor armor_color): k_mesh draws every
//   armMeshDraws(k_utility).draws entry with addRigidMesh in suitMeshPalette(armor_color,
//   body_color, effect_color) and glowForAlpha(k_glow_suit_seam, 1), then the fallbacks as
//   today's primitives in the darkened body colour; every other model exactly as today.
// addCarrierArms(entity_renderer, state, aim, now, body_color, motion, SuitModel model,
//   SuitMeshTable const& meshes, SDL_FColor armor_color, SDL_FColor effect_color): k_mesh draws
//   the large arm through armMeshDraws(k_large) as above and every other carrier arm as today;
//   every other model exactly as today.
```

## Acceptance criteria

Each holds for every suit unless stated otherwise.

- A1 In mesh mode the utility arm and (heavy) the large arm draw only meshes from `armMeshSet`. Segments are round core-and-sleeve meshes with two glowing lips; joints and hubs are dark balls; fingers and claws are chamfered armour blocks.
- A2 M2: every arm mesh lies inside the primitive it replaces (segment capsule of `segment_radius`, joint sphere, hub sphere, part box). No pose, gripper, claw, gun or sim value changes; `k_kernel_identity_hash` is unchanged.
- A3 For every pose in the Test contract's pose set, `armMeshDraws` returns no fallback for either arm.
- A4 `k_body` and `k_capsule` arm draws are unchanged, including the hold cue. The small and medium carrier pairs draw as today in every mode.
- A5 No mesh-mode arm vertex is `k_secondary`. The only `k_emissive` vertices are the lip bands.
- A6 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The three scene scripts run with the built binary and write 720p shots.

## Test contract

Never pin a share, a radius, a length or a count of meshes as a literal. Pin the documented formulas, relations and order.

- `buildArmSegmentMesh`:
  - Classes: a long segment (sleeve and lips present), a segment just above the sleeve threshold, a short one below it (core only).
  - Every vertex inside the radius-`r` cylinder over `[0, L]`.
  - Tones: `k_undersuit`, `k_primary`, `k_emissive` present exactly when the sleeve is.
  - The emissive vertices all lie in the two lip intervals.
  - Rotational invariance by `2 pi / k_loft_segments`.
  - Deterministic.
  - Non-positive arguments are undefined: do not test.
- `buildArmBallMesh`: every vertex at the radius (1e-3), `k_undersuit`, closed (every edge shared by two triangles).
- `buildChamferedBoxMesh`:
  - 26 faces; every vertex inside or on the box; symmetric under each axis negation; positive volume; every vertex the given tone.
  - The precondition violations are undefined: do not test.
- `armSegmentDrawnLengthsMm`: equals the documented set built in the test from `suitGeometry`, `utilityGripper` and `carrierGripper`; ascending; no two within 0.5 mm; every entry positive.
- `armMeshSet`: one segment mesh per drawn length with the same key order; the ball radii and block half extents are the documented sets; every mesh as its builder documents.
- `armMeshDraws`:
  - The draw order and count for a resting arm, a weapon arm (rail claws: 5 parts), a gripper arm (`utilityGripper` parts), and the heavy's large arm with its slot occupied and empty.
  - `k_large` on the light and medium gives no draws.
  - Each draw's frame per the rule: the segment origin is the start joint; `forward` is its unit direction; `right`, `up`, `forward` orthonormal with `up == cross(right, forward)`; a block draw's axes equal the part's.
  - A3: over the pose set no fallback appears. The pose set is, per suit:
    - every arm item (none, weapon, grapple, a throwable, a placeable, the flag) at rest;
    - the arm gun drawn at the `k_arm_ready_pitches` and at τ = 0, ¼, ½, ¾, 1 of its ready;
    - the throw windup at its keyframes;
    - the heavy's large slot occupied and empty.
  - Build the `SuitMeshTable` in the test from `armMeshSet` with distinct made-up indices; no GPU.
  - Fallback path: with a table whose segment list is emptied, every segment appears in `fallback_segments` with its start, end and radius.
- Smoke (stepWorld, the `tests/render_sim` pattern): one agent per suit draws its arm gun, looks from -89 to +89 and stows; the heavy also draws its large slot. Every frame's `armMeshDraws` for both arms has no fallback and finite frames.
- Must not be tested: the shares and `k_arm_lip_mm` as numbers, mesh vertex counts, colours beyond the tone mapping, the glow level.

## Playtest steps

Settings: `./play --host`, `testbed` map, Esc → graphics → `suit_model = mesh`, third person (Z). Spawn as Light, Medium and Heavy in turn. Window 1280×720.

1. Standing, orbit the camera; switch to the arm slot (5) and back; throw a grenade; pick up a flag if the mode allows.
   - Correct:
     - The main arm reads as suit armour: team-coloured round sleeves over a dark core, a thin ring of your colour glowing at each sleeve end, dark ball joints.
     - Armour-coloured chamfered claws on the gun's rail, armour-coloured fingers when it holds a grenade.
     - On the heavy, the left twin arm looks the same.
   - Wrong: arm parts in your colour; sleeves that spin or flicker as the arm moves; gaps between sleeve and joint; claws off the rail; a primitive cylinder or box showing among meshes (a fallback).
   - Over-corrected: sleeves visibly thicker than the old arm; glowing rings brighter than the suit's chevron lips.
   - Known: the arm's root still sits on the pack as a plain ball (PLAN-pack-mounts merges it). The small and medium carrier pairs keep their old look (step 5).
2. Esc → graphics → `suit_model = body`.
   - Correct: the arm as before (darkened player colour; the gripper brightens while holding).

## Sequencing

1. **Builders (green).** `render:arm_mesh` with `buildArmSegmentMesh`, `buildArmBallMesh`, `buildChamferedBoxMesh`, `armSegmentDrawnLengthsMm`, `armMeshSet` and tests.
2. **Table and draw rule (green).** `ArmMeshIndices` on `SuitMeshTable`, the upload in `renderer3d_impl.cpp`, `RobotArm`, `ArmMeshDraws`, `armMeshDraws` and tests (incl. A3's pose set).
3. **Drawing (green).** `addArm`/`addCarrierArms` signatures and their `k_mesh` branches; callers updated; smoke test.
4. **Scene scripts and art round.** `arm_mesh_a` to `arm_mesh_c`; tune only the knobs; log every move.

Each step builds and tests on its own. The plan runs after PLAN-anatomy-mesh is merged (it uses `SuitMeshDraw` and the table layout) and before PLAN-pack-mounts. It cannot run in parallel with any plan touching `render/entity_effects*`, `render/renderer3d_impl.cpp` or `render/suit_mesh.hpp`.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator):
- (1) A3 fails: some pose in the set draws a segment, ball or block the set does not cover (a length, radius or part the plan did not foresee). Report the pose and the element.
- (2) Any test outside `entity_effects` and the new target fails.

## Out of scope / follow-ups

- The arm base socket merged into the pack (PLAN-pack-mounts, M4).
- The small and medium carrier pairs in high detail, with step 5's auxiliary arms.
- Arm-held guns, the grapple launcher and the rail as high-detail meshes (no plan yet; the draft does not ask).
- The claws' art direction from ISSUES "Large-weapon-rail leftovers" (b) beyond the block look (broader claws, a rail that reads as its own part).

## Open questions

None (developer approved 2026-10-05).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the arm's `segment_radius` and joint scale, the gripper and claw geometries, the U1 style shares as first-pass knobs, the 3 mm lip as engineering).
- [x] No new dependency edge violates MAP.md; no include cycle (`render:arm_mesh` → render, modelling and `animation:weapon_parts`; `render:entity_effects` → `render:arm_mesh`).
- [x] Simulation invariants hold: nothing in the sim changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
