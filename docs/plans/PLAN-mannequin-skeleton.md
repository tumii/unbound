# PLAN-mannequin-skeleton: a new player skeleton from athletic proportions, drawn as an inflated primitive mannequin

Status: ready
High pair: yes (one atomic data switch touching modelling, animation, physics, render and about forty tests; a sim value change with a kernel-hash update; a demotion rule the reviewer must police)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 1: revisit the player skeleton" (step 1 of 5 of the player-model redesign; steps 2 to 5 are out of scope here)
Concept sources: `csvs/unbound - armors - public summary.csv` row ",differences,""silhouette of light/medium/heavy armor is distinct, notable difference in size ..."""; the backlog draft, quoted below (it is the design source for this step).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, quoted (Step 1 only):
- "We found issues with the proportions of the head so we will revisit the whole skeleton. The mid-detail level shall be modelled as a Mannequin from simple primitives (cylinder,spheres, capsules, potentially conic capsules (upper legs?), squares with rounded corners, trapezoids with rounded corners). They shall be based on the real human proportions of athletic male persons. The amount of shapes used shall be almost minimal (i.e., use as few as possible but if a few primitives more improve visual fidelity a lot, don't hesitate to use them)."
- "Hands shall just be spheres (or ellipsoids) where the weapon handles are then placed in. The head/helm may consist of multiple primitives, a sphere is not enough, but is shall still be helmet-shaped, not model physiology."
- "The lights skeleton shall be 176cm in height and of a lean decathlon-athlete stature. The medium skeleton shall be 192cm in height and of a muscular sprinter stature. The heavy skeleton shall be 208cm in height and of an extrem robust linebacker stature. The skeletons shall have joints modelled etc. Like today. The skeletons are also the base for the high fidelity (mesh) rendering."
- "For the mid quality rendering, the mannequins shapes shall al be inflated by (2,4,6 cm in radius, leading to the desired 180,200,220 overall dimensions. (For high, this gives room for the armor/suit meshes keeping a similar visual mass in both modes). It is accepted that the inflation leads to some clipping, the un-inflated, however shall be able to handle the desired motion range without clipping/artefacts."
- "For the medium mannequin, Color wise, the body is team color, the joints areplayer color. (Same as flowing details on high). We add the glowing eyes details where the high detail will have them once we model that, until then, a row of glowing orbs is placed at the best guess locations with not too much effort."
- Orchestrator brief: "Constraints that only matter to parts a later step reworks (thrusters, backpack, weapons, arms, armor meshes) can be ignored here; later steps adapt to this skeleton, not the other way round."

## Developer decisions (2026-10-05, planning session)

- D1 One plan, High pair.
- D2 Attachments (thrusters, backpack, utility and carrier arms, stows, firing mounts, hand-over and swing anchors) keep deriving from the new body. Their literal inputs stay as they are today: backpack sizes, pod radii and layouts, the firing table, carrier segment lengths, `idle_tilt_back`. Any attachment-vs-body or gun-vs-body promise that fails on the new body is demoted (Design §Demotion), never a stop condition. Steps 2, 3 and 5 re-establish them.
- D3 The simulation follows the skeleton. `eye_height` becomes the mannequin's eye height. The shoulder pivot and the steep-aim standoff read the new body. The kernel identity hash changes.
- D4 High detail (`suit_model = mesh`) stays alive with artifacts accepted. The mesh builders read the new skeleton and the un-inflated (core) parts. A new part kind with no dedicated mesh draws its mannequin mesh. Mesh tests that fail are demoted. Step 4 refits it.
- D5 Hands are one ellipsoid per hand in both modes. The 14-box human hands stop being drawn, but `animation:hand` and `HandGeometry` stay: grips and palm points read them, and step 4 brings real hands back.
- D6 "Full motion range" for this plan is every pose the game drives today. With the arms at rest it is asserted. With the arms holding guns it is measured and reported. A joint model with a coupled joint-limit table is its own plan, Step 1b, planned right after this one (Out of scope).
- D7 The proportion table and the 30-part mannequin plus 4 eye orbs below are approved as the first pass. The art critic judges each suit. Numbers may move only through the tuning knobs (Design §Tuning knobs). Tests pin relations, never the literals.
- D8 PLAN-deep-heavy-shell is superseded (its Status line says so). Its D1 neck finding is answered here.

Planner decisions (engineering, no developer call needed):
- P1 Colours: body parts take `suitArmorColor` (team). Joint balls and hands take the agent's `body_color` (the player colour, which is the high-detail emissive "identity" colour). Eye orbs take `body_color` at `k_glow_suit_optics`. The backpack takes the undersuit tone (team, darkened), because it is equipment and gets redesigned in step 2.
- P2 Every mannequin part is a rigid mesh in its bone's frame, meshed from its exact solid by the existing `buildSurfaceNets`. One solid definition (`bodyPartOutsideMm`) serves meshing, the thruster clearance and the no-clip check.
- P3 The backpack is neither inflated nor part of the no-clip promise (step 2 redesigns it).
- P4 Eye orbs are not body parts. They are a separate `SuitGeometry::eyes` array on the head bone, so the no-clip and clearance consumers never see them.

## Goal

Replace the hand-tuned, box-torso body with a skeleton built from anthropometric stature fractions of three athletic men (176, 192 and 208 cm). Draw it as a small set of rounded primitives, inflated by 2, 4 and 6 cm, so that the drawn suits are exactly the 1.8, 2.0 and 2.2 m capsules the simulation collides with. This fixes the head and neck proportions the developer found wrong, and it freezes the base that steps 2 to 5 (thrusters, pack, arms, weapons, high-detail meshes) fit onto.

## Scope

- In:
  - New `BodyProportions` (heights, lengths, shape sizes, inflation) and the three rows in Design §Numbers.
  - The rest skeleton built from them: same 17 bones and parent tree, new joint heights.
  - The mannequin: 30 parts in two layers (core = un-inflated, drawn = inflated except the backpack), plus 4 eye orbs.
  - New part shapes: ellipsoid, conic capsule, rounded (tapered) box. `k_cylinder` is removed.
  - One canonical part solid (`bodyPartOutsideMm`).
  - Mid-detail drawing as rigid part meshes, with the P1 colours and glowing eye orbs.
  - Ellipsoid hands in both modes.
  - The sim values that follow the skeleton (eye height, shoulder pivot, steep standoff) and the kernel-hash update.
  - The no-clip check (`bodySelfOverlaps`): asserted for the driven body motions with arms at rest, measured for held-gun arms.
  - Mesh mode kept running on the new parts.
  - Downstream demotions.
  - Scene-viewer scripts `mannequin_a`..`mannequin_f`.
- Out (non-goals; do not add):
  - Thruster positions, the pack shape, utility and carrier arm roots or lengths, stow layout, weapon grips inside the hand ellipsoid, the ready/stow animation (steps 2, 3, 5).
  - The high-detail refit, muscle primitives and real hands (step 4).
  - Joint angles, joint limits, clamping (Step 1b).
  - A core-layer debug draw.
  - The 2D slice view (it draws capsules only and stays unchanged).
  - New config keys, key bindings, wire or map formats.

## Current state

- `unbound/modelling/suit/body_proportions.hpp`: `BodyProportions` (head, neck and limb radii, `chest_half`/`abdomen_half` boxes, joint heights, backpack), `BodyLandmarks` (`chest_top = shoulder_up + 30`, etc.), `backpackHalfRightAt`.
- `unbound/modelling/suit/skeleton.hpp`: `Bone` (17), `boneParent`, `mirroredBone`, `Skeleton`, `buildSkeleton(p, eye_height)`. The pelvis and abdomen joints are both at `hip_up`; the head joint is at `eye_height - head_radius/2`.
- `unbound/modelling/suit/body.hpp`: `BodyPartShape {sphere, capsule, cylinder, box}`, `BodyPartKind` (16 kinds incl. `k_visor`, `k_wrist_joint`), `BodyPart` (box `taper_bottom_half_right`), `k_body_part_max = 26`, `bodyPartBones`, `buildBody(p, eye_height)`.
- `unbound/modelling/suit/suit_geometry.hpp`: `SuitGeometryInputs` (literal `eye_height` = capsule height - 150), `makeSuitGeometry`, `k_suit_geometry_inputs`, `k_suit_geometries` with the static_asserted invariants (its long `\detail` lists the human-proportions relations and the attachment rules), `suitBody`, `suitSkeleton`, `suitHand`. `derivedThrusters`, `derivedCarrierArms`, `derivedArmRoot`, `derivedHandover`, `derivedSwing` and `derivedSteepStandoff` read the proportions.
- `unbound/modelling/suit/hand.hpp`: `buildHand` reads `forearm_length` and `arm_radius`.
- `src/unbound/physics/suit.hpp` `eyeHeightMm` reads `SuitGeometry::eye_height`. `src/unbound/physics/weapon_pose.hpp` reads `shoulder_up` (shot pivot) and the steep standoffs. `src/unbound/physics/kernel_identity_test.cc` pins `k_kernel_identity_hash`.
- `src/unbound/animation/body_pose.hpp`: `BodyPartPose`, `bodyPartPosesOn`, `bodyPartPoses` and `posedBodyPartPoses`. `body_motion.hpp` `torsoSkeletonPose` uses `chest_half.forward`/`abdomen_half.forward` for the waist-bend pivots and `shoulder_up` for the root. `thruster_firing.hpp` `detail::thrusterOutsideOf` is a body-frame solid test of the four old shapes. `thruster_housing.cpp` switches on shapes too.
- `src/unbound/render/entity_effects.cpp`: `addSuitBody` draws `k_body` as primitive spheres, capsules and boxes with `bodyPartTone` (`entity_visual_tuning.hpp`), then `addHands` (14 boxes) and the wrist laser. `k_mesh` draws `SuitMeshTable::part_mesh` (`suit_mesh.cpp`, keyed by `BodyPartKind`, reading `suitBody`). `debris.cpp` switches on shapes.
- STATUS: "Human body proportions per suit" (line ~361), "A joint tree under the suit body" (~363), "Suits drawn as a primitive body" (~365), "The body moves" (~342), "Human hands" (~359). ISSUES: "Human-proportions leftovers", "Suit-body-model leftovers", "Plate-redesign leftovers" (g, thick dark heavy neck). The heavy-neck measurement is in PLAN-deep-heavy-shell "Out of scope", which this plan answers.

## Design

### Frames and layers

- The body frame is unchanged: origin at the feet on the ground, `(right, forward, up)`, with `forward` along the horizontal heading.
- Every height in `BodyProportions` is in the body frame, so it already includes the lift. The core sole is at `up == inflation`, the drawn sole at `up == 0`, the core vertex at `inflation + stature` and the drawn vertex at `2 * inflation + stature == describe(type).height`.
- Two layers of the same 30 parts:
  - core (`buildCoreBody`): the un-inflated mannequin. The no-clip promise is made on it, and mesh mode builds on it.
  - drawn (`buildBody`): every part inflated by `p.inflation` except `k_backpack`. Mid detail draws it, and every existing clearance consumer reads it through `suitBody`.

### Shapes (`BodyPartShape`, solids defined by `bodyPartOutsideMm`)

- `k_sphere`: centre `a`, `radius`.
- `k_ellipsoid`: centre `a`, semi-axes `half_extents` along the body (bone) axes.
- `k_capsule`: conic capsule, the convex hull of sphere(`a`, `radius`) and sphere(`b`, `end_radius`). A plain capsule has `end_radius == radius`.
- `k_box`: rounded tapered box (amended 2026-10-05 for PLAN-joint-limits, which needs exact distances).
  - The solid is `P ⊕ B(rounding)`: an inner trapezoidal prism `P`, swept by a ball of radius `rounding`.
  - With `(r, f, u)` the point relative to `a`, `top = half_extents.right`, `bottom = taper_bottom_half_right` (or `top` when 0) and `ρ = rounding`, `P` is the product of:
    - the symmetric trapezoid in `(r, u)` with half widths `top - ρ` at `u = h.up - ρ` and `bottom - ρ` at `u = -(h.up - ρ)`;
    - the interval `|f| <= h.forward - ρ`.
  - So `half_extents` and `taper_bottom_half_right` are outer sizes, and `bottom` may exceed `top` (the yoke).
  - `bodyPartOutsideMm` is the exact signed distance to `P`, minus `ρ`. The distance to a product of convex sets is `sqrt(max(d_trap, 0)² + max(d_slab, 0)²)` outside and `max(d_trap, d_slab)` inside, where `d_trap` is the exact 2D signed distance to the trapezoid and `d_slab = |f| - (h.forward - ρ)`.
  - Requires `0 <= ρ < min(h.forward, h.up, top, bottom)`.
  - Inflation adds `δ` to `ρ` and to the outer sizes, so `P` is unchanged and inflation is an exact Minkowski sum.
- `k_cylinder` is removed (no part uses it). `WeaponPartShape` is a different enum and is untouched.
- Inflation by `δ` (`inflatedPart`):
  - sphere: `radius + δ`
  - ellipsoid: every semi-axis `+ δ`
  - capsule: both radii `+ δ`
  - box: every half extent `+ δ`, a positive `taper_bottom_half_right + δ`, `rounding + δ`
  - `a` and `b` unchanged.

### Parts (`k_body_part_max = 30`; 8 centre parts, then 11 per side, left before right)

Centre parts, in order:

| # | Kind | Shape | Bones `{bone, end_bone}` | Geometry (core) |
|---|---|---|---|---|
| 0 | `k_head` | ellipsoid | `{head, head}` | centre `H = (0, helmet_forward, inflation + stature - helmet_half.up)`, semi `helmet_half` |
| 1 | `k_jaw` | box | `{head, head}` | centre `(0, jaw_forward, chin_up + jaw_half.up)`, half `jaw_half`, bottom `jaw_bottom_half_right`, rounding `jaw_rounding` |
| 2 | `k_neck` | capsule | `{neck, head}` | `joint[neck]` to `joint[head]`, both radii `neck_radius` |
| 3 | `k_yoke` | box | `{chest, chest}` | centre `(0, yoke_forward, yoke_bottom_up + yoke_half.up)`, half `yoke_half` (top), bottom `yoke_bottom_half_right` (wider), rounding `yoke_rounding` |
| 4 | `k_chest` | box | `{chest, chest}` | spans `chest_joint_up`..`shoulder_up`, half `(chest.top_half_right, chest.half_forward, (shoulder_up - chest_joint_up)/2)`, bottom `chest.bottom_half_right`, rounding `chest.rounding` |
| 5 | `k_abdomen` | box | `{abdomen, abdomen}` | spans `abdomen_joint_up`..`chest_joint_up`, `abdomen` sizes (top == bottom) |
| 6 | `k_pelvis` | box | `{pelvis, pelvis}` | spans `crotch_up`..`abdomen_joint_up`, `pelvis` sizes |
| 7 | `k_backpack` | box | `{chest, chest}` | as today: centre `(0, L.backpack_forward, L.chest_center_up)`, half `backpack_half`, bottom `backpack_bottom_half_right`, rounding 0; never inflated |

Per side, in order, with joints from `buildSkeleton` (left = `mirroredAcrossRight` of right):

| # | Kind | Shape | Bones | Geometry (core) |
|---|---|---|---|---|
| 0 | `k_shoulder_joint` | sphere | `{upper_arm}` | at the shoulder, `shoulder_joint_radius` |
| 1 | `k_upper_arm` | capsule | `{upper_arm, forearm}` | shoulder → elbow, `upper_arm_radius.start` → `.end` |
| 2 | `k_elbow_joint` | sphere | `{forearm}` | at the elbow, `elbow_joint_radius` |
| 3 | `k_forearm` | capsule | `{forearm, hand}` | elbow → wrist, `forearm_radius.start` → `.end` |
| 4 | `k_hand` | ellipsoid | `{hand}` | centre wrist + `(0, buildHand(p).wrist_to_palm, 0)`, semi `hand_half` |
| 5 | `k_hip_joint` | sphere | `{thigh}` | at the hip, `hip_joint_radius` |
| 6 | `k_thigh` | capsule | `{thigh, shin}` | hip → knee, `thigh_radius.start` → `.end` |
| 7 | `k_knee_joint` | sphere | `{shin}` | at the knee, `knee_joint_radius` |
| 8 | `k_shin` | capsule | `{shin, foot}` | knee → ankle, `shin_radius.start` → `.end` |
| 9 | `k_ankle_joint` | sphere | `{foot}` | at the ankle, `ankle_joint_radius` |
| 10 | `k_foot` | box | `{foot}` | centre `(hip_half_width, foot_forward, inflation + foot_half.up)`, half `foot_half`, rounding `foot_rounding` |

`BodyPartKind` order (enum values): `k_head, k_jaw, k_neck, k_yoke, k_chest, k_abdomen, k_pelvis, k_backpack, k_shoulder_joint, k_upper_arm, k_elbow_joint, k_forearm, k_hand, k_hip_joint, k_thigh, k_knee_joint, k_shin, k_ankle_joint, k_foot`. `k_visor` and `k_wrist_joint` are removed. Every former `k_wrist_joint` use maps to `k_hand`, and every `k_visor` use goes away; eye orbs replace the visor in both modes.

Eye orbs (`SuitGeometry::eyes`, `k_eye_orb_count = 4`, each of radius `k_eye_orb_radius = 10 mm`, on the head bone, never inflated):
- Let `A, B` be the drawn helmet's right and forward semi-axes (`helmet_half + inflation`).
- Centres `(x, helmet_forward + B * k / 100 - k_eye_orb_radius / 2, eye_up)` for `(x, k) = (-(A*11/20), 83), (-(A/5), 98), (A/5, 98), (A*11/20), 83)`, in that order (left to right).
- This puts each orb half sunk in the drawn helmet's front surface at eye height (`sqrt(1 - 0.2²) ≈ 0.98`, `sqrt(1 - 0.55²) ≈ 0.83`). This is a best-guess placement per the draft ("without much effort").

### Skeleton (`buildSkeleton(p)`; bones, parents, mirror and order unchanged)

- `k_pelvis (0, 0, hip_up)`; `k_abdomen (0, 0, abdomen_joint_up)`; `k_chest (0, 0, chest_joint_up)`; `k_neck (0, 0, neck_up)`; `k_head (0, 0, head_joint_up)`.
- Right shoulder `(shoulder_half_width, 0, shoulder_up)`. Elbow `(shw, upper_arm_length/5, shoulder_up - upper_arm_length*49/50)`. Wrist `(shw - forearm_length/10, elbow.forward + forearm_length, elbow.up)` (today's ready pose).
- Right hip `(hip_half_width, 0, hip_up)`; knee `(hhw, 20, knee_up)`; ankle `(hhw, 0, ankle_up)`. Left = mirror.
- The rest axes of every bone are the body frame's (unchanged).
- `torsoSkeletonPose` keeps its rule. Its waist-bend pivots read the core half depths `abdomen.half_forward` and `chest.half_forward` (the skeleton's own sizes, not the inflated ones), and its root reads `shoulder_up`.

### Numbers (body frame, mm; first pass, D7)

Heights come from the stature fractions of Drillis and Contini (eye 0.936 S, shoulder 0.818 S, hip 0.530 S, knee 0.285 S, ankle 0.039 S, upper arm 0.186 S, forearm 0.146 S), each plus `inflation`. Head size is near-absolute: 230, 240 and 250 mm from vertex to chin, so the heavy's head no longer scales with height (the D1 finding of the superseded plan). Widths and radii are planner choices per stature type (lean, muscular, robust), adjusted so the core clears itself at rest. Every row is a developer-approved first pass (2026-10-05).

| Field | Light | Medium | Heavy |
|---|---|---|---|
| `inflation` / `stature` | 20 / 1760 | 40 / 1920 | 60 / 2080 |
| `eye_up` / `chin_up` / `head_joint_up` | 1665 / 1550 / 1590 | 1840 / 1720 / 1760 | 2015 / 1890 / 1935 |
| `neck_up` / `shoulder_up` | 1500 / 1460 | 1650 / 1610 | 1805 / 1760 |
| `chest_joint_up` / `abdomen_joint_up` | 1165 / 1055 | 1290 / 1175 | 1410 / 1300 |
| `hip_up` / `crotch_up` / `knee_up` / `ankle_up` | 955 / 860 / 520 / 90 | 1060 / 940 / 585 / 115 | 1160 / 1040 / 655 / 140 |
| `shoulder_half_width` / `hip_half_width` | 175 / 90 | 200 / 105 | 240 / 130 |
| `upper_arm_length` / `forearm_length` | 325 / 255 | 355 / 280 | 385 / 305 |
| `helmet_half` (r, f, u) / `helmet_forward` | (78, 98, 110) / 10 | (80, 100, 115) / 10 | (83, 103, 120) / 10 |
| `jaw_half` (r, f, u) / bottom / `jaw_forward` / rounding | (60, 45, 42) / 35 / 45 / 20 | (62, 47, 45) / 37 / 47 / 20 | (65, 50, 47) / 40 / 50 / 22 |
| `neck_radius` | 55 | 65 | 85 |
| `yoke_half` (r top, f, u) / bottom / `yoke_bottom_up` / `yoke_forward` / rounding | (80, 60, 50) / 165 / 1420 / -40 / 25 | (95, 75, 50) / 190 / 1570 / -50 / 30 | (120, 95, 52) / 230 / 1720 / -60 / 35 |
| `chest` top / bottom / half fwd / rounding | 165 / 125 / 110 / 40 | 190 / 145 / 125 / 45 | 235 / 180 / 160 / 55 |
| `abdomen` half right / half fwd / rounding | 125 / 100 / 40 | 145 / 112 / 45 | 170 / 145 / 55 |
| `pelvis` top / bottom / half fwd / rounding | 140 / 115 / 100 / 45 | 160 / 130 / 112 / 50 | 200 / 165 / 145 / 60 |
| `shoulder_joint_radius` / `elbow_joint_radius` | 55 / 42 | 65 / 48 | 85 / 60 |
| `upper_arm_radius` / `forearm_radius` (start→end) | 48→40 / 40→28 | 57→46 / 46→32 | 72→58 / 58→38 |
| `hand_half` (r, f, u) | (42, 50, 34) | (45, 54, 36) | (52, 60, 42) |
| `hip_joint_radius` / `knee_joint_radius` / `ankle_joint_radius` | 78 / 58 / 40 | 95 / 66 / 45 | 115 / 80 / 53 |
| `thigh_radius` / `shin_radius` (start→end) | 78→55 / 55→35 | 95→62 / 62→40 | 115→75 / 75→48 |
| `foot_half` (r, f, u) / `foot_forward` / rounding | (48, 135, 32) / 80 / 20 | (53, 145, 35) / 90 / 22 | (58, 160, 38) / 105 / 25 |
| `backpack_half`, `backpack_bottom_half_right` | today's literals, unchanged | same | same |

Resulting drawn shoulder half span (`shoulder_half_width + shoulder_joint_radius + inflation`): 250, 305 and 385, inside the capsule radii 300, 500 and 700. The sim eye height changes from 1650, 1850 and 2050 to 1665, 1840 and 2015.

### Tuning knobs (the only values the coder may move, in no-clip or art rounds)

- Every shape size (radii, half extents, roundings, `jaw_*`, `yoke_*`, `helmet_forward`, `foot_forward`) may move by up to 15 % of its table value.
- `head_joint_up` may move within `[chin_up + 20, eye_up - 40]`, and `abdomen_joint_up` per its relation (A2).
- Heights, lengths, `stature`, `inflation`, `shoulder_half_width` and `hip_half_width` are fixed.
- Every relation in A2 must keep holding. Each move goes into the plan's run log with its reason.

### Consumers of removed or renamed fields (the mapping the coder applies)

Rule: a consumer that keeps something *outside the drawn body* reads drawn sizes (core size `+ inflation`). A consumer of joint positions or lengths reads the skeleton.

| Today | Becomes |
|---|---|
| `SuitGeometryInputs::eye_height` (literal) | removed; `SuitGeometry::eye_height = body_proportions.eye_up` |
| `head_radius` in `derivedSteepStandoff` (`max(chest_half.forward, head_radius)`) | `max(L.chest_front, L.head_front)` |
| `chest_half.forward` (steep standoff, `backpack_forward`) | `L.chest_front` (= `chest.half_forward + inflation`) |
| `chest_half` / `abdomen_half` in `torsoSkeletonPose` | core `chest.half_forward` / `abdomen.half_forward` |
| `arm_radius` in `buildHand` (`* 9 / 10`) | `forearm_radius.end` |
| `arm_radius` in `wristLaserBox`, `weapon_motion` forearm rest offset | `forearm_radius.start + inflation` |
| `arm_radius / 4`, `* 3 / 10` (carrier radii), `arm_radius * 6 / 5` (hand-over) | `upper_arm_radius.start` in place of `arm_radius` (core, same formulas) |
| `hip_joint_radius` in `derivedSwing` | `hip_joint_radius + inflation` |
| `leg_radius` (boot pods), `foot_half.right` | `shin_radius.start + inflation`, `foot_half.right + inflation` |
| `neck_radius`, `abdomen_half` in `suit_mesh.cpp` | the core part's values |
| `L.chest_top`, `L.abdomen_center_up` | gone (no reader outside the body builders) |

### Animation

- New target `//unbound/modelling:body_solid` (`unbound/modelling/suit/body_solid.hpp`, deps `:suit` and common only; double arithmetic, header-only) holds `bodyPartOutsideMm`. `thruster_firing.hpp`'s `detail::thrusterOutsideOf` is deleted; `exhaustClearsBody` and `thruster_housing.cpp` call `bodyPartOutsideMm`.
- `body_pose.hpp`:
  - `BodyLayer {k_drawn, k_core}`.
  - `bodyPartPosesOn(state, pose, layer = k_drawn)`.
  - `BodyPartPose` gains `end_radius`, `rounding` and `index` (the part's index in its layer). An ellipsoid uses `box` for its centre, axes and semi-axes, like a box.
  - `posedBodyPartOutsideMm`.
  - `EyeOrbPose`, `eyeOrbPosesOn`.
- New target `animation:body_overlap` (`body_overlap.hpp`, deps `:body`, `//unbound/modelling:body_solid`): `PartOverlap`, `bodySelfOverlaps`.
- `partsAdjacent` (in `body.hpp`): two parts are adjacent when a bone of one (`bone` or `end_bone`) equals, or is the `boneParent` of, a bone of the other. Siblings are not adjacent, so the two thighs, a thigh and the abdomen, and the head and the yoke are checked.

### Render (3D backend only)

- New target `render:mannequin_mesh` (`mannequin_mesh.hpp/.cpp`, pure; deps `:entity_vertex`, `:surface_nets`, `//unbound/modelling:suit`, `:body_solid`):
  - `k_mannequin_cell_mm = 4.0`. Parts whose smallest dimension is below 24 mm (none in the table; eye orbs are drawn as spheres) use `k_mannequin_fine_cell_mm = 1.5`.
  - `mannequinTone`, `buildMannequinPartMesh`, `buildMannequinMeshes`.
- `SuitMeshTable` gains `std::array<std::array<std::size_t, k_body_part_max>, k_suits> mannequin_mesh`, filled at startup beside `part_mesh` (drawn layer).
- `entity_visual_tuning.hpp`: `bodyPartTone` is deleted; `mannequinPalette(armor_color, body_color)` is added.
- `addSuitBody`:
  - `k_body`: one `addRigidMesh` per part from `mannequin_mesh` with `mannequinPalette(armor_color, body_color)`, emissive glow 0.
  - `k_mesh`: as today, from `part_mesh`.
  - Both modes: the 4 eye orbs as `addSphere(center, k_eye_orb_radius, body_color, glowStrength(k_glow_suit_optics, …))`. Use the same glow call the mesh path uses for its optics today.
  - `addHands` is no longer called (D5). The hand is a part. `addWristLaserBox` stays.
- `addFirstPersonArms` in `k_body` mode draws the arm-side parts (shoulder joint to hand) from `mannequin_mesh`.
- Debris in `k_body` mode draws each piece with its part's `mannequin_mesh` and the mid palette. Debris stores the palette as today.
- `buildSuitMeshes` (mesh mode) reads `suitCoreBody` and `suitSkeleton`:
  - Kinds with a dedicated builder keep it (`k_head`'s helmet builder takes `h` = the ellipsoid's largest semi-axis).
  - `k_jaw`, `k_yoke`, `k_pelvis`, `k_hand` and `k_ankle_joint` return `buildMannequinPartMesh` of the core part with every vertex `k_undersuit`.
  - `armor.hpp` gives the new kinds no armour (reach 0).
  - The left-mirror rule is unchanged.
- 2D backend: no change. If it names a removed kind or shape, the coder maps it per the table above.

### Simulation (D3)

- `eyeHeightMm`, `firingWeaponPose`'s shoulder pivot and `derivedSteepStandoff` read the new values. The firing table literals stay relative to the eye, so muzzles move with it.
- No other kernel change.
- `k_kernel_identity_hash` is updated in its own commit whose message says "sim change: eye height and shoulder pivot follow PLAN-mannequin-skeleton".

### Demotion (D2, D4)

- A test or static_assert may be demoted only if it belongs to one of these families:
  - (a) thruster pod or exhaust vs body;
  - (b) utility arm, carrier arm, stow, rail or hanging-gun clearance or reach (incl. `idle_tilt_back`'s rule, carrier rest clearance, hand-over/swing reach);
  - (c) held-gun clearance and reach (body-motion promises A to E, `firingWeaponPose`'s clearance/reach contract, steep-standoff margins, weapon clearance tests);
  - (d) mesh-mode envelopes, plates, armour and nozzles (`suit_mesh_test`, `armor_test`, `suit_mesh_step_world_test`);
  - (e) the 14-box hand's drawn placement.
- "Demoted" means:
  - The failing assertion is removed, or narrowed to the suits or cases that still hold.
  - Its Doxygen promise is reworded to "measured, not promised (PLAN-mannequin-skeleton D2)".
  - The measured worst value is written into this plan's "Demoted" table (family, test or assert, suit, value), which the orchestrator moves to ISSUES at merge.
- A test that pins an old literal or an old kind of the body, skeleton or proportions themselves is rewritten to the new contract, not demoted.
- Body-motion promises F and G (body stays at the capsule; board vs face) are not demotable.

Demoted (filled by the coder):

| Family | Test / assert | Suit | Measured |
|---|---|---|---|

### Dependency edges

- New: `//unbound/modelling:body_solid` (modelling → common only).
- `animation:thruster_firing → //unbound/modelling:body_solid`.
- `animation:body_overlap → animation:body`, `//unbound/modelling:body_solid`.
- `render:mannequin_mesh → render:entity_vertex, render:surface_nets, //unbound/modelling:suit, //unbound/modelling:body_solid`.
- `render:entity_effects → render:mannequin_mesh`; `render:suit_mesh → render:mannequin_mesh`; `render:debris → render:mannequin_mesh` only if debris builds meshes itself (it should not: it reads `SuitMeshTable`).
- All of these are within existing package-level allowances (render → modelling, animation → modelling). Run `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check`.

### Scene shots (art critic; `tools/scene_viewer/scenes/`, each at `--size 1280x720` and `1920x1080`, default `--suit-model body`, output under `/tmp/unbound_sv/mannequin/<script>/`)

| Script | What | Settings |
|---|---|---|
| `mannequin_a_lineup.sh` | Proportions per suit: three suits side by side, front/side/back, standing, no weapon drawn | as `body_a_three_suits.sh` (light `y=2500`, heavy `y=-2500`; side shot along x), `--distance 9000`, `--at 100`, `--weapons none,none,none,none,none,none` |
| `mannequin_b_heads.sh` | Helmet shape, eye orbs, neck length: each suit alone, front and side | `--camera front` and `side`, `--distance 1500`, `--at 100`, per suit |
| `mannequin_c_motion.sh` | Clipping under motion, per suit, side camera | as `suit_mesh_b_stride_and_look_up.sh` (stride `move:f:800@200` at `--at 150,400,550,700,850`; `look:0,89@200` and `look:0,-89@200` at `--at 150,600`) plus `ski:1500@100` at `--at 400,900` |
| `mannequin_d_holds.sh` | Arms holding guns (measured), per suit, front and side | as `hands_b_two_handed_front.sh` with the per-suit weapon lists of `body_motion_a_standing_pitch.sh`, `switch:<largest>@0` and `switch:1@0` (pistol) |
| `mannequin_e_capsule_fit.sh` | Drawn body vs sim capsule | `mannequin_a_lineup.sh` with `--suit-model capsule`, and again with `body` |
| `mannequin_f_mesh_mode.sh` | High detail on the new skeleton (artifacts expected, D4) | `mannequin_a_lineup.sh` with `--suit-model mesh` |

### Public API sketch

```cpp
// unbound/modelling/suit/body_proportions.hpp

/// \brief A conic segment's radii: `start` at its first joint, `end` at its second.
struct TaperedRadius { MilliMeterI32 start; MilliMeterI32 end; };

/// \brief A torso block's horizontal sizes; its vertical span comes from two joint heights.
///   `top_half_right`/`bottom_half_right`: half widths at the top/bottom face; `half_forward`:
///   half depth; `rounding`: edge radius.
struct TorsoBlock {
    MilliMeterI32 top_half_right;
    MilliMeterI32 bottom_half_right;
    MilliMeterI32 half_forward;
    MilliMeterI32 rounding;
};

/// \brief The integer-mm proportions a suit's skeleton and mannequin are built from. Every `*_up`
///   is a height in the body frame (above the ground, the drawn sole); the core (un-inflated) sole
///   is at `inflation` and the core vertex at `inflation + stature`. Sizes are core sizes; the
///   drawn body adds `inflation` (`inflatedPart`). Half sizes are `(right, forward, up)`.
///   `backpack_half`/`backpack_bottom_half_right` keep today's meaning (pack box, never inflated).
struct BodyProportions {
    MilliMeterI32 inflation;
    MilliMeterI32 stature;
    MilliMeterI32 eye_up, chin_up, head_joint_up, neck_up, shoulder_up;
    MilliMeterI32 chest_joint_up, abdomen_joint_up, hip_up, crotch_up, knee_up, ankle_up;
    MilliMeterI32 shoulder_half_width, hip_half_width;
    MilliMeterI32 upper_arm_length, forearm_length;
    FrameOffsetMm helmet_half;
    MilliMeterI32 helmet_forward;
    FrameOffsetMm jaw_half;
    MilliMeterI32 jaw_bottom_half_right, jaw_forward, jaw_rounding;
    MilliMeterI32 neck_radius;
    FrameOffsetMm yoke_half;
    MilliMeterI32 yoke_bottom_half_right, yoke_bottom_up, yoke_forward, yoke_rounding;
    TorsoBlock chest, abdomen, pelvis;
    MilliMeterI32 shoulder_joint_radius, elbow_joint_radius;
    TaperedRadius upper_arm_radius, forearm_radius;
    FrameOffsetMm hand_half;
    MilliMeterI32 hip_joint_radius, knee_joint_radius, ankle_joint_radius;
    TaperedRadius thigh_radius, shin_radius;
    FrameOffsetMm foot_half;
    MilliMeterI32 foot_forward, foot_rounding;
    FrameOffsetMm backpack_half;
    MilliMeterI32 backpack_bottom_half_right;
};

/// \brief Heights and offsets derived from `BodyProportions` that the body and its attachments
///   use (body frame, mm).
struct BodyLandmarks {
    MilliMeterI32 chest_center_up;   ///< (chest_joint_up + shoulder_up) / 2
    MilliMeterI32 hip_up;            ///< p.hip_up
    MilliMeterI32 chest_front;       ///< chest.half_forward + inflation (the drawn chest's front)
    FrameOffsetMm head_center;       ///< (0, helmet_forward, inflation + stature - helmet_half.up)
    MilliMeterI32 head_reach;        ///< max(helmet_half.right, .forward, .up) + inflation
    MilliMeterI32 head_front;        ///< helmet_forward + helmet_half.forward + inflation
    MilliMeterI32 backpack_forward;  ///< -(chest_front + backpack_half.forward - 20)
    MilliMeterI32 backpack_bottom;   ///< chest_center_up - backpack_half.up
    MilliMeterI32 backpack_top;      ///< chest_center_up + backpack_half.up
    MilliMeterI32 backpack_rear;     ///< backpack_forward - backpack_half.forward
};

/// \brief The landmarks of `p`, each exactly the expression on its field. Pure integer
///   arithmetic (`/` truncates toward zero).
[[nodiscard]] constexpr BodyLandmarks bodyLandmarks(BodyProportions const& p);

// backpackHalfRightAt: unchanged contract.

// unbound/modelling/suit/skeleton.hpp

/// \brief The rest skeleton of `p`. Pure, constexpr, integer arithmetic.
/// \detail As `(right, forward, up)`: pelvis `(0, 0, hip_up)`, abdomen `(0, 0, abdomen_joint_up)`,
///   chest `(0, 0, chest_joint_up)`, neck `(0, 0, neck_up)`, head `(0, 0, head_joint_up)`; right
///   shoulder `(shw, 0, shoulder_up)`; elbow `(shw, upper_arm_length/5, shoulder_up -
///   upper_arm_length*49/50)`; wrist `(shw - forearm_length/10, elbow.forward + forearm_length,
///   elbow.up)`; right hip `(hhw, 0, hip_up)`, knee `(hhw, 20, knee_up)`, ankle `(hhw, 0,
///   ankle_up)`; every left joint `mirroredAcrossRight` of its right twin. Centre joints have
///   `right == forward == 0`. Every centre joint lies strictly above its parent's.
[[nodiscard]] constexpr Skeleton buildSkeleton(BodyProportions const& p);

// unbound/modelling/suit/body.hpp

/// \brief A body primitive's solid (exact definitions: `bodyPartOutsideMm`). `k_sphere`: centre
///   `a`, `radius`. `k_ellipsoid`: centre `a`, semi-axes `half_extents` along the frame axes.
///   `k_capsule`: convex hull of sphere(`a`, `radius`) and sphere(`b`, `end_radius`). `k_box`:
///   rounded box centred on `a`, `half_extents.right` its top face's half width,
///   `taper_bottom_half_right` its bottom face's (0: equal to the top; may be wider), edges
///   rounded by `rounding`.
enum class BodyPartShape : U8 { k_sphere, k_ellipsoid, k_capsule, k_box };

/// \brief What a body part is. Order as listed in PLAN-mannequin-skeleton Design §Parts.
enum class BodyPartKind : U8 { k_head, k_jaw, k_neck, k_yoke, k_chest, k_abdomen, k_pelvis,
    k_backpack, k_shoulder_joint, k_upper_arm, k_elbow_joint, k_forearm, k_hand, k_hip_joint,
    k_thigh, k_knee_joint, k_shin, k_ankle_joint, k_foot };

/// \brief One static primitive in the body frame. Unused fields are zero. `radius`: sphere;
///   capsule at `a`. `end_radius`: capsule at `b` (equal to `radius` for a plain capsule).
///   `half_extents`: ellipsoid semi-axes; box half extents. `taper_bottom_half_right`,
///   `rounding`: box only.
struct BodyPart {
    BodyPartKind kind; BodySide side; BodyPartShape shape;
    FrameOffsetMm a; FrameOffsetMm b;
    MilliMeterI32 radius; MilliMeterI32 end_radius;
    FrameOffsetMm half_extents;
    MilliMeterI32 taper_bottom_half_right; MilliMeterI32 rounding;
    constexpr bool operator==(BodyPart const&) const = default;
};

inline constexpr std::size_t k_body_part_max = 30;
inline constexpr std::size_t k_body_side_part_count = 11;
inline constexpr std::size_t k_body_center_part_count = 8;

/// \brief The bones of `kind` on `side` (table in PLAN-mannequin-skeleton Design §Parts).
/// \pre `side == k_center` exactly for the eight centre kinds (`k_head` .. `k_backpack`), else
///   `k_left` or `k_right`; anything else is undefined. Left bones are `mirroredBone` of right.
[[nodiscard]] constexpr BodyPartBones bodyPartBones(BodyPartKind kind, BodySide side);

/// \brief Whether two parts may touch: true iff a bone of `first` (`bone` or `end_bone` of
///   `bodyPartBones`) equals a bone of `second`, or is `boneParent` of one, or the reverse.
///   Symmetric. Siblings (two bones with the same parent) are not adjacent.
/// \pre each `(kind, side)` valid as for `bodyPartBones`.
[[nodiscard]] constexpr bool partsAdjacent(BodyPartKind first_kind, BodySide first_side,
                                           BodyPartKind second_kind, BodySide second_side);

/// \brief `part` grown by `delta`: sphere `radius + delta`; ellipsoid every semi-axis `+ delta`;
///   capsule `radius` and `end_radius` `+ delta`; box every half extent, `rounding` and a positive
///   `taper_bottom_half_right` `+ delta` (0 stays 0). `a`, `b`, kind, side, shape unchanged.
/// \pre `delta >= 0`.
[[nodiscard]] constexpr BodyPart inflatedPart(BodyPart part, MilliMeterI32 delta);

/// \brief The un-inflated mannequin of `p`: `k_body_part_max` parts, the 8 centre parts in kind
///   order, then the 11 left parts, then the 11 right parts, geometry per PLAN-mannequin-skeleton
///   Design §Parts. Every capsule has `a == joint[bones.bone]` and `b == joint[bones.end_bone]`,
///   every `k_*_joint` sphere `a == joint[bones.bone]`, every left part is `mirroredAcrossRight`
///   of its right twin (same sizes). The hand's centre is `joint[hand] + (0,
///   buildHand(p).wrist_to_palm, 0)`. Pure, constexpr, integer arithmetic.
[[nodiscard]] constexpr std::array<BodyPart, k_body_part_max> buildCoreBody(
    BodyProportions const& p);

/// \brief The drawn mannequin: `buildCoreBody(p)` with every part but `k_backpack` passed
///   through `inflatedPart(part, p.inflation)`; the backpack equals the core's.
[[nodiscard]] constexpr std::array<BodyPart, k_body_part_max> buildBody(BodyProportions const& p);

/// \brief One glowing eye orb in the body frame, carried by the head bone.
struct EyeOrb { FrameOffsetMm center; MilliMeterI32 radius;
                constexpr bool operator==(EyeOrb const&) const = default; };
inline constexpr std::size_t k_eye_orb_count = 4;
inline constexpr MilliMeterI32 k_eye_orb_radius = 10 * mm;

/// \brief The eye orbs of `p`, left to right, each at `up == eye_up` with radius
///   `k_eye_orb_radius`; with `A = helmet_half.right + inflation`, `B = helmet_half.forward +
///   inflation`: `right` = `-(A*11/20)`, `-(A/5)`, `A/5`, `A*11/20` and `forward =
///   helmet_forward + B*k/100 - k_eye_orb_radius/2` with `k` = 83, 98, 98, 83. Mirror-symmetric.
[[nodiscard]] constexpr std::array<EyeOrb, k_eye_orb_count> buildEyeOrbs(BodyProportions const& p);

// unbound/modelling/suit/body_solid.hpp  (target //unbound/modelling:body_solid)

/// \brief How far `(right, forward, up)` (body frame, mm) lies outside `part`'s solid: negative
///   strictly inside, zero on the surface, positive outside, for every shape. The value is the
///   exact Euclidean signed distance for `k_sphere`, `k_capsule` (the round-cone distance) and
///   `k_box` (the prism-plus-ball solid of PLAN-mannequin-skeleton Design §Shapes); for
///   `k_ellipsoid` it is `(|((p - a) / h)| - 1) * min(h)` (`h` the semi-axes), sign exact.
///   Lower-bound property, every shape: a positive value never exceeds the Euclidean distance from
///   the point to the solid (for the ellipsoid because the solid scaled by `k = |(p - a) / h|`
///   contains the solid grown by `(k - 1) min(h)`). Pure, deterministic, finite for finite input.
///   A capsule with `a == b` is the sphere of the larger of its two radii.
/// \pre `part` well formed: positive radii and half extents, `rounding <= min(half extents,
///   bottom half width when tapered)`. A malformed part gives an unspecified finite value.
[[nodiscard]] double bodyPartOutsideMm(BodyPart const& part, double right, double forward,
                                       double up);

// unbound/modelling/suit/suit_geometry.hpp

// SuitGeometryInputs: `eye_height` removed. SuitGeometry gains:
//   std::array<BodyPart, k_body_part_max> core_body;   // buildCoreBody(body_proportions)
//   std::array<EyeOrb, k_eye_orb_count> eyes;          // buildEyeOrbs(body_proportions)
// and sets eye_height = body_proportions.eye_up, body = buildBody(...), skeleton =
// buildSkeleton(body_proportions).

/// \brief `suitGeometry(t).core_body`. \pre `t` valid.
[[nodiscard]] constexpr std::span<BodyPart const> suitCoreBody(suit::SuitType t);
/// \brief `suitGeometry(t).eyes`. \pre `t` valid.
[[nodiscard]] constexpr std::span<EyeOrb const> suitEyeOrbs(suit::SuitType t);

// src/unbound/animation/body_pose.hpp

/// \brief Which layer of the mannequin to pose: the drawn (inflated) or the core (un-inflated).
enum class BodyLayer : U8 { k_drawn, k_core };

// BodyPartPose gains: Length end_radius; Length rounding; std::size_t index;
//   ellipsoid: `box` holds centre, the bone frame's axes and the semi-axes (WeaponBoxPose
//   convention x = right, y = up, z = forward), like a box.

/// \brief The parts of `layer` (`suitBody` or `suitCoreBody`) placed on `pose`; as today's
///   contract per shape, plus: `index` is the part's index in its layer; capsule `end_radius`,
///   box `rounding` are the part's as lengths; an ellipsoid fills `box` as a box does.
///   `bodyPartPosesOn(state, pose)` (default `k_drawn`) is today's call.
/// \pre `state.suit_type` valid.
[[nodiscard]] BodyPartPoses bodyPartPosesOn(PlayerState const& state, SkeletonPose const& pose,
                                            BodyLayer layer = BodyLayer::k_drawn);

/// \brief How far world point `p` lies outside posed part `part` of `state`'s suit in `layer`
///   (`bodyPartOutsideMm` of the rest part, evaluated after mapping `p` into the part's bone
///   frame `frame_*` and adding the bone's rest joint). Sign as `bodyPartOutsideMm`.
/// \pre `part` from `bodyPartPosesOn(state, ·, layer)`; its frame orthonormal.
/// \detail Rigid in the start bone: a capsule's far end is the rest offset carried by that bone,
///   which equals the posed `b` for every pose that keeps bone lengths (all poses the game makes).
[[nodiscard]] double posedBodyPartOutsideMm(PlayerState const& state, BodyLayer layer,
                                            BodyPartPose const& part, Vec3<Length> const& p);

/// \brief One posed eye orb: world centre and radius.
struct EyeOrbPose { Vec3<Length> center; Length radius; };

/// \brief `suitEyeOrbs(state.suit_type)` placed through `pose.bones[k_head]`
///   (`bonePoint(F, orb.center - joint[k_head])`), in the same order. \pre suit valid.
[[nodiscard]] std::array<EyeOrbPose, k_eye_orb_count> eyeOrbPosesOn(PlayerState const& state,
                                                                    SkeletonPose const& pose);

// src/unbound/animation/body_overlap.hpp  (target animation:body_overlap)

/// \brief Two non-adjacent posed parts that share interior volume.
struct PartOverlap { std::size_t first; std::size_t second; double depth_mm; };

/// \brief Every pair `first < second` of `bodyPartPosesOn(state, pose, layer)` parts, both not
///   `k_backpack` and not `partsAdjacent`, for which some point of the lattice
///   `{lattice_mm * (i, j, k) : i, j, k integers}` (world mm, anchored at the world origin) lies
///   strictly inside both (`posedBodyPartOutsideMm < 0`). `depth_mm` is the largest
///   `min(-outside_first, -outside_second)` over such lattice points. Sorted by `(first,
///   second)`; empty when nothing overlaps. Deterministic.
/// \pre `lattice_mm > 0`; suit valid; `pose` frames orthonormal.
[[nodiscard]] std::vector<PartOverlap> bodySelfOverlaps(PlayerState const& state,
                                                        SkeletonPose const& pose,
                                                        BodyLayer layer, double lattice_mm);

// src/unbound/render/mannequin_mesh.hpp  (target render:mannequin_mesh)

inline constexpr double k_mannequin_cell_mm = 4.0;
inline constexpr double k_mannequin_fine_cell_mm = 1.5;

/// \brief The tone of a mannequin part: `k_secondary` for `k_shoulder_joint`, `k_elbow_joint`,
///   `k_hand`, `k_hip_joint`, `k_knee_joint`, `k_ankle_joint`; `k_undersuit` for `k_backpack`;
///   `k_primary` for every other kind.
[[nodiscard]] constexpr MeshTone mannequinTone(BodyPartKind kind);

/// \brief `part`'s surface in the frame of its bone (joint `bone_joint`, body-frame mm): local
///   `(x, y, z) = (right, up, forward)` of `part`'s coordinates minus `bone_joint`; surface nets
///   of `bodyPartOutsideMm` over the part's bounding box grown by two cells, cell
///   `k_mannequin_cell_mm` (`k_mannequin_fine_cell_mm` when the part's smallest dimension is below
///   24 mm); every vertex `mannequinTone(part.kind)`. Closed, non-empty, deterministic. Every
///   vertex lies within one cell of the solid's surface (`|bodyPartOutsideMm| <= cell` at it).
[[nodiscard]] EntityMeshData buildMannequinPartMesh(BodyPart const& part, FrameOffsetMm bone_joint);

/// \brief `buildMannequinPartMesh` of every part of `suitBody(suit)` with its bone's rest joint,
///   in part order. \pre suit valid.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> buildMannequinMeshes(suit::SuitType suit);

// src/unbound/render/entity_visual_tuning.hpp

/// \brief The mid-detail palette (`MeshTone` order): primary `armor_color` (the team plate
///   colour, `suitArmorColor`), secondary `body_color` (the player colour), undersuit
///   `armor_color` with RGB scaled by `k_undersuit_tone_scale` (alpha kept), emissive
///   `body_color`. Pure.
[[nodiscard]] constexpr std::array<SDL_FColor, 4> mannequinPalette(SDL_FColor armor_color,
                                                                   SDL_FColor body_color);
// bodyPartTone: deleted.
```

## Acceptance criteria

Each holds for every suit (light, medium, heavy) unless stated otherwise.

- A1 `k_suit_geometry_inputs` carries the Design §Numbers rows (or the logged tuning-knob moves of them). `SuitGeometryInputs` has no `eye_height`. `SuitGeometry::eye_height == body_proportions.eye_up`.
- A2 These relations are static_asserted, with `S = stature`, `δ = inflation` and heights taken relative to the core sole (`x - δ`):
  - `2δ + S == describe(type).height`.
  - Ordering: `δ < ankle_up < knee_up < crotch_up < hip_up < abdomen_joint_up < chest_joint_up < shoulder_up < neck_up < head_joint_up`, and `chin_up < eye_up < δ + S`, and `chin_up < head_joint_up < eye_up`.
  - Stature fractions: `0.51 S <= hip - δ <= 0.55 S`; `0.27 S <= knee - δ <= 0.30 S`; `0.80 S <= shoulder - δ <= 0.84 S`; `0.92 S <= eye - δ <= 0.95 S`; `0.31 S <= upper_arm_length + forearm_length <= 0.35 S`; `forearm_length < upper_arm_length`; thigh `hip_up - knee_up` and shin `knee_up - ankle_up` differ by at most a tenth of the longer.
  - Head and neck (the D1 finding): `0.11 S <= (δ + S) - chin_up <= 0.135 S`; `chin_up - neck_up <= S / 20`.
  - Core clearances built into the data: `abdomen_joint_up >= hip_up + hip_joint_radius + 20`; `2 * (hip_half_width - thigh_radius.start) >= 20`.
  - Every capsule end radius is at most its start radius. Every `k_*_joint` sphere radius is at least the capsule radii that end on it.
  - The drawn head top `L.head_center.up + helmet_half.up + δ == describe(type).height`. The drawn foot bottom is at `up == 0`.
  - Every drawn part except forearms and hands lies within `describe(type).radius` of the vertical axis (today's axis-bound clause).
  - Across rows, light to medium to heavy:
    - Strictly increasing: `stature`, `inflation`, `shoulder_half_width`, `hip_half_width`, `chest.top_half_right`, `neck_radius`, `upper_arm_length`, `forearm_length`, `thigh_radius.start`.
    - Non-increasing: `((δ + S) - chin_up) / S`, compared as cross products.
- A3 `buildSkeleton` follows its Doxygen. Bone count, parents, mirror and order are unchanged.
- A4 `buildCoreBody`/`buildBody` follow their Doxygen and Design §Parts: 30 parts in the stated order with the stated shapes and bones. `k_visor`, `k_wrist_joint` and `BodyPartShape::k_cylinder` no longer exist anywhere in `src/`, `unbound/` or `tools/`.
- A5 The drawn layer is the core layer inflated by `δ` except the backpack, which is identical in both.
- A6 No-clip, asserted: `bodySelfOverlaps(state, torsoSkeletonPose(state, aim.frame, motion), k_core, 4.0)` is empty for every motion in the Test contract's driven set, with the arms at rest.
- A7 No-clip, measured: for the held set (Test contract), the worst `depth_mm` per suit, carrier class and state family is logged by the test and recorded in the "Demoted" table under family (c). It is not asserted.
- A8 Posed hands: for every posed arm, the `k_hand` part's centre equals `palmCenter(suit, arm)` within 1e-6 mm.
- A9 `k_body` draws every part as its mannequin mesh with `mannequinPalette`, and the 4 eye orbs as glowing spheres. Joint balls and hands are in the player colour, every other part except the backpack in the team plate colour, the backpack in its darker tone. No 14-box hand is drawn in either mode.
- A10 `k_mesh` runs: every suit's `buildSuitMeshes` returns 30 non-empty meshes from the core layer. Failures in family (d) are demoted, not fixed.
- A11 Simulation: `eyeHeightMm` and the shoulder pivot read the new values. `k_kernel_identity_hash` is updated in one commit whose message names the sim change. No other sim behaviour changes: no other physics test is edited except demotions in family (c).
- A12 Every removed or narrowed assertion appears in the "Demoted" table with its measured value, and its Doxygen says "measured, not promised (PLAN-mannequin-skeleton D2)". No demotion falls outside families (a) to (e).
- A13 `tools/run_tests.sh` is green. `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
- A14 The six scene scripts exist, run with the already-built binary, and write both window sizes.

## Test contract

Tests are written from the headers and this sketch. Never pin a table literal (a radius, a height, an eye height). Pin relations, orders, counts, symmetry and the documented formulas.

- `bodyLandmarks`: each field equals its documented expression for every suit row and for one hand-made `BodyProportions`. `backpack_rear < backpack_forward < 0`.
- `buildSkeleton`:
  - Classes: centre bones, right limb bones, left limb bones.
  - Assert: centre `right == forward == 0`; each centre joint strictly above its parent; left equals the mirror of right; the elbow is below the shoulder and the wrist forward of the elbow; `|elbow - shoulder|` and `|wrist - elbow|` are within 1 mm of the documented ready-pose geometry (no length literal).
- `bodyPartBones`, `partsAdjacent`:
  - Every kind on its valid sides. The left side mirrors the right.
  - `partsAdjacent` is symmetric and true for every part with itself.
  - True: chest–upper arm, neck–yoke, pelvis–thigh.
  - False: left thigh–right thigh, abdomen–thigh, head–yoke, head–chest, hand–thigh.
  - Invalid sides are undefined: do not test.
- `inflatedPart`: one part per shape. Each field moves by `delta` exactly as documented. `delta == 0` is the identity. A zero `taper_bottom_half_right` stays zero. The precondition `delta < 0` is undefined: do not test.
- `buildCoreBody`/`buildBody`:
  - Count, order, kind and side sequence, and shape per kind.
  - Capsule ends on joints; joint spheres on joints; left/right mirror.
  - `buildBody == inflatedPart(core, inflation)` for every part but the backpack, which is equal.
  - The drawn head top equals `describe(type).height`; the drawn foot bottom is at 0; the core sole is at `inflation`.
  - The hand centre is the wrist plus `wrist_to_palm` forward.
- `buildEyeOrbs`: four orbs at `eye_up`, mirror-symmetric pairs, `right` strictly increasing, each centre strictly inside the drawn head ellipsoid's bounding box, and the documented formula.
- `bodyPartOutsideMm`:
  - Per shape, the classes centre (< 0), on-surface (== 0 within 1e-9 at a documented surface point: sphere pole, capsule end cap, ellipsoid axis tip, box face centre, rounded corner point), just outside (> 0), far outside (> 0).
  - Conic capsule whose radius difference is at most a tenth of its length: the radius interpolates (a point at `radius_at(t) - 0.5` from the axis is inside, `+0.5` outside, with `t` mid-segment).
  - A capsule with `a == b` behaves as a sphere of the larger radius.
  - Tapered box: the half width at the top and bottom faces; a yoke-style box with bottom wider than top.
  - Exact distance for sphere, capsule and box. For the ellipsoid, a positive value is at most the brute-force distance to sampled surface points (the lower-bound property).
  - Invariant under a symmetric mirror of point and part.
- `posedBodyPartOutsideMm`: equals `bodyPartOutsideMm` of the rest part at rest pose (within 1e-9). Rigid: rotating and translating the whole pose and the point together leaves it unchanged (within 1e-6).
- `bodyPartPosesOn(…, layer)`: `k_core` and `k_drawn` give the same frames and indices; the radii differ by `inflation` except the backpack. An ellipsoid fills `box` with the bone frame's axes. The default layer is drawn.
- `eyeOrbPosesOn`: at rest, `bodyPoint` of each orb centre. Under any `BodyMotion` each orb keeps its rest offset in the head bone's frame (it moves rigidly with the head), so a `head_pitch` moves the orbs and no other motion changes their offset from the head joint.
- `bodySelfOverlaps`:
  - It takes a suit, so there are no free two-part cases. Use these:
    - The rest pose (`restSkeletonPose`) of every suit gives an empty result in `k_core` (only the core is promised; do not assert on `k_drawn`).
    - A pose with the right forearm bone rotated into the chest gives a non-empty result containing a pair (right forearm or hand, chest), with `depth_mm > 0`.
    - Lattice anchoring: the same pose translated by an exact lattice multiple gives identical output.
  - Sorted, `first < second`, no backpack, no adjacent pair.
  - `lattice_mm <= 0` is a precondition violation: do not test.
- No-clip driven set (A6, the asserted test):
  - Per suit, `motion = bodyMotionTarget(state, aim)` of the states that `body_motion_drive_test.cc` uses for promises A to E: standing at view pitches {-89, -60, -45, -30, 0, 30, 45, 60, 89}°; walking at {`k_walk_min_speed`, 3 m/s, the suit's top walk speed} in 8 travel directions at every `stride_phase` in steps of 1/16, view pitches {-45, 0, 45}; skiing at pitches {-45, 0, 45}, with and without `ski_locked`, and `ski_normal` level and tilted 30° each side; airborne at horizontal speeds {0, 10, 20, 40} m/s in 8 directions, pitches {-45, 0, 45}; the crouch drop at its cap; `foot_lift` 0 and the largest value `k_ski_foot_lift_leg_share` allows.
  - Pose `torsoSkeletonPose(state, aim.frame, motion)` and assert `bodySelfOverlaps(…, k_core, 4.0)` is empty, naming suit, state and pair on failure.
  - May be a `size = "large"` target.
- Held set (A7, measured): the same states, the pose `posedSkeleton(state, aim, now, motion)`, with the suit's largest gun of each carrier class it has plus the pistol drawn. Log the worst depth per (suit, class, family) and assert only that the result is finite.
- `mannequinTone`: every kind maps as documented.
- `mannequinPalette`: tone order and the undersuit scaling.
- `buildMannequinPartMesh`, one part of each shape:
  - Non-empty; every geometric edge shared by exactly two triangles.
  - Every vertex within one cell of the solid's surface.
  - Every vertex tone is `mannequinTone`.
  - Deterministic.
  - A left part's mesh is the mirror (`x` negated) of its right twin's within one cell.
- `buildMannequinMeshes`: 30 meshes in part order.
- Smoke: a `stepWorld` scenario through `app:frame_scene` or the existing `tests/render_sim` pattern. Three agents (one per suit) spawn, walk, ski and look at ±89°. Each frame's `posedBodyPartPoses` yields 30 finite parts and four finite eye orbs. Each frame's `bodySelfOverlaps(state, torsoSkeletonPose(state, aim.frame, bodyMotionTarget(state, aim)), k_core, 4.0)` is empty: the target, not the smoothed hold, matching A6.
- Kernel identity: only the hash constant changes.
- Must not be tested: any table literal (heights, radii, eye heights, hash value aside from the identity test's own constant), the cell sizes, the glow level, exact mesh vertex counts, colour values beyond the documented mapping.

## Playtest steps

Settings: `./play --host`, `testbed` map, `graphics suit_model = body`, third person (Z), side view (X). Spawn as Light, Medium and Heavy in turn (loadouts 1 to 3). Window 1280×720, then 1920×1080.

1. Standing, orbit with the mouse.
   - Correct: a helmeted mannequin with a jaw guard and a row of four glowing orbs at eye height facing forward; a short neck framed by trapezius; a V-shaped chest, abdomen and pelvis in the team colour; ball joints and ball hands in your colour. The light reads lean, the medium muscular, the heavy massive with a short thick neck.
   - Wrong: a long or thin neck, a head as wide as the shoulders, orbs at the back, the feet sunk into or floating above the ground, left and right swapped.
   - Over-corrected: a head too small for the body, no neck visible at all, joints so large the limbs read as beads.
2. Look fully down and fully up while standing, then walk in all directions, ski and jet.
   - Correct: no limb, head or jaw passes through the torso or the other leg.
   - Known and accepted: held guns and arms may touch the chest at steep aims (D2, family c). Thrusters, the pack and arms may clip the new body (D2).
3. First person (Z), each suit.
   - Correct: forearms and ball hands in view as before; no body part fills the view.
   - Wrong: the jaw or the helmet visible from inside.
4. Settings (Esc) → graphics → `suit_model = mesh`, then back to `body`.
   - Correct: the switch works without a restart; mesh mode shows today's armour style on a slimmer frame, with artifacts accepted.
   - Wrong: a crash, missing parts, or parts at the origin.
5. Second client (`./play --connect 127.0.0.1`): a remote suit looks the same as the local one; shots still leave the drawn muzzle.

## Sequencing

1. **Shapes and solid (green).**
   - Add `k_ellipsoid`, `end_radius` and `rounding` to `BodyPart` and `BodyPartPose`. Today's parts set `end_radius = radius` and `rounding = 0`.
   - Add `//unbound/modelling:body_solid` with `bodyPartOutsideMm` for all shapes, `k_cylinder` included for now, plus its tests.
   - Switch `thruster_firing` and `thruster_housing` to it and delete `thrusterOutsideOf`.
   - `entity_effects`/`debris` handle the new fields trivially.
2. **Mannequin meshes (green).**
   - Add `render:mannequin_mesh` (tone, part mesh, suit meshes) and `mannequinPalette`, with tests.
   - Add `SuitMeshTable::mannequin_mesh`, filled at startup.
   - `k_body` draws part meshes. Debris and first-person arms in `k_body` use them. The old shapes are still in place, so visuals stay close to today. `bodyPartTone` is deleted.
3. **Layers, adjacency, overlap (green).**
   - Add `BodyLayer`, `index`, `posedBodyPartOutsideMm`, `partsAdjacent` and `animation:body_overlap` with tests on the old body.
   - Add `SuitGeometry::core_body` and `suitCoreBody`. The core layer is temporarily equal to the drawn layer (`core_body = body`).
   - Eye orbs are not added yet: their formula needs the helmet fields of step 4.
4. **The data switch (does not build until its end; one commit series, commit when green).** Do it in this order:
   - (a) New `BodyProportions`, `bodyLandmarks`, `buildSkeleton(p)`.
   - (b) New kinds; `buildCoreBody`, `buildBody`, `inflatedPart`, `EyeOrb`, `buildEyeOrbs`; remove `k_visor`, `k_wrist_joint`, `k_cylinder`.
   - (c) `SuitGeometryInputs` and the rows; `SuitGeometry` fields (`core_body` now `buildCoreBody`, `eyes`, `suitEyeOrbs`); A2 relations replacing the old proportion clauses.
   - (d) The consumer mapping table.
   - (e) Mesh mode per Design §Render; `armor.hpp`.
   - (f) Rewrite the body, skeleton, proportions, hand and pose tests to the new contract.
   - (g) Run everything. Demote failures in families (a) to (e) per Design §Demotion and fill the "Demoted" table.
   - (h) Update `k_kernel_identity_hash` in its own commit.
   - A failure outside the families is a stop condition (below).
5. **No-clip tests (green).**
   - Add the driven-set test (A6) and the held-set measurement (A7).
   - If A6 fails, tune only the knobs in Design §Tuning knobs and log every move.
6. **Eye orbs drawn, scene scripts, smoke (green).**
   - Add `EyeOrbPose`/`eyeOrbPosesOn` with tests.
   - `addSuitBody` draws the orbs in both modes and stops calling `addHands`.
   - Add the six scripts and the smoke test.
   - Run the scripts at both sizes for the art critic.

The plan cannot run in parallel with any plan that touches `unbound/modelling/suit/`, `src/unbound/animation/` pose headers, `render/suit_mesh*`, `render/entity_effects*` or physics `weapon_pose.hpp`.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator):
- (1) A6 still fails after the tuning knobs are used up. Report the suit, state, pair and depth.
- (2) A test outside families (a) to (e) fails after step 4: sim, net, replay, F/G body-motion promises, or anything else.
- (3) Mesh mode crashes or produces an empty mesh that cannot be avoided without a builder rewrite.

## Out of scope / follow-ups

- **Step 1b, planned as docs/plans/PLAN-joint-limits.md (runs after this plan):** a joint model and coupled joint-limit table, verified once against the frozen core mannequin.
  - Per joint (neck, waist, shoulder, elbow, wrist, hip, knee, ankle): swing direction and twist, with frame ↔ angle conversions.
  - The child's range keyed by the parent's angle, so that every pose within the table is clip-free along its chain.
  - `withinJointLimits` / `clampToJointLimits` for steps 3 and 5.
  - Cross-chain pairs stay a pose-time check (`bodySelfOverlaps`).
  - (Developer, 2026-10-05: "fill one (large) table one time".)
- Steps 2 to 5 of the redesign (orchestrator-held): thruster orbs and pack, utility-arm bases and weapon keyframes, high-detail refit and hands, auxiliary arms and the human-arm handover. They also re-establish every demoted promise.
- A core-layer debug draw (scene viewer `--body-layer core`) for judging the un-inflated mannequin.
- Weapon grips placed inside the hand ellipsoid (draft: "where the weapon handles are then placed in"), which is step 3/5.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (anthropometric fractions, developer-approved table D7, engineering choices named).
- [x] No new dependency edge violates MAP.md; no include cycle (modelling:body_solid → common only; render and animation → modelling already allowed).
- [x] Simulation invariants hold: `stepWorld` stays pure; the sim reads integer-mm constexpr data; only the eye height and shoulder pivot change, with the hash update.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
