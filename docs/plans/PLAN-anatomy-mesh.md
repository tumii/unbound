# PLAN-anatomy-mesh: the high-detail suit gets a muscled undersuit, a real helmet with its optics row (which the mid model's eyes then follow) and articulated hands

Status: ready
High pair: no (render and modelling only, no sim value moves; the risky part is the mechanical split of `buildSuitMeshes` into two layers, which keeps every armour builder byte-identical)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 4: Revisit the high model", item 4a (plan 1 of 4 of step 4; PLAN-utility-arm-mesh, PLAN-pack-mounts and PLAN-armor-refit follow, in that order)
Concept sources: `csvs/unbound - armors - public summary.csv` row ",differences,""silhouette of light/medium/heavy armor is distinct, notable difference in size ...""" (per-suit relief); the backlog draft, quoted below.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, quoted:
- "Given the medium model that now mechanically works from an animation, thruster and gunplay perspective, enable the high model again."
- "4a) increase fidelity of mannequin -> model the shape of the body with more primitives to show all major muscle groups/ give a more than mannequin outline. Also : hands are added back."
- "4b) meshes where they are now, adapted to new shape and sizes BUT ..." (PLAN-pack-mounts and PLAN-armor-refit).
- Step 1 draft, for the inflation's purpose: "(For high, this gives room for the armor/suit meshes keeping a similar visual mass in both modes)".
- Step 1 draft, on the eyes: "We add the glowing eyes details where the high detail will have them once we model that, until then, a row of glowing orbs is placed at the best guess locations".
- Whole-procedure hint: "Any constraints on parts that will be reworked can be ignored in the former steps." Steps 1 to 3 (PLAN-mannequin-skeleton, PLAN-joint-limits, PLAN-thruster-orbs, PLAN-thruster-layout, PLAN-utility-arm-layout, PLAN-arm-weapon-ready) are done and frozen. Step 5 (auxiliary arms, the hand-over) is not considered here.

Orchestrator brief (decisions from step 1's run, 2026-10-05):
- The mid-detail drawn layer inflates the helmet and the feet by the full 20/40/60 mm, the backpack not at all, and every other part by half (`drawnInflation`). Clearance rules keep the full-inflation envelope (`envelopePart`). The mesh builders read the core parts.
- Mesh mode floats the eye orbs in front of the helmet; step 4 places them on the high helmet.
- Art-critic taste points for step 4: the helmet reads as a near-sphere from the side and the jaw disappears; from the front the jaw box reads as a snout; the heavy's neck is as wide as its head; the hands read as boxing gloves; the pelvis underside reads as trunks; the medium's V-taper is faint.

## Developer decisions (planning session 2026-10-05)

- S1 Step 4 is four plans, run in this order because all touch `render/suit_mesh.cpp` or the mesh table:
  - this plan (anatomy, helmet and optics, hands);
  - PLAN-utility-arm-mesh, the direct follow-up (high-detail meshes of the utility arm);
  - PLAN-pack-mounts (pack merged into the suit, thruster pans, struts and yokes, the light's H straps);
  - PLAN-armor-refit (gapless scale mail, single-stack chevrons, the remaining plates refit).
- S2 Mid detail (`suit_model = body`) is frozen, with one exception (S5). Muscles, hands and the taste fixes apply to mesh mode only. Every step 1 to 3 promise stays proven on the unchanged mid body.
- S3 (for PLAN-pack-mounts) The ankle orbs get a pan in the boot or shin armour only, with no strut.
- S4 (for PLAN-pack-mounts) Each shoulder and hip strut starts on the pack's side edge at the point nearest its orb.
- S5 The optics come back. The four eye orbs were intermediate. The high helmet carries a row of `helmet_optics` optics (6 light, 8 medium and heavy). The mid model's eyes use the same layout ("medium suit eyes shall be in same positions as high"), so the mid eye count and placement change in this plan.
- S6 Joints are coloured only in mid detail, because mid has no glowing details. Mesh-mode joints stay undersuit spheres, as today. In mesh mode the player colour shows through the glowing lips and the optics.

Planner decisions (engineering):
- P1 **Two layers per part in mesh mode.** `buildSuitMeshes` returns a base mesh and an armour mesh per part. Base: the anatomy undersuit, the joint spheres, the helmet shell, the boots and today's pack. Armour: every plate builder of today, unchanged except the helmet plates. Reason: the later plans replace the armour layer without touching the anatomy, and the art critic judges the anatomy alone through a scene-viewer flag (`--mesh-armor off`).
- P2 **The undersuit fits inside the mid drawn part; the armour fits inside the envelope.** Each anatomy part's undersuit solid lies inside its drawn part, the core inflated by `drawnInflation`, which is half the inflation. The other half is room for the armour (PLAN-armor-refit makes that a promise). This is the draft's "room for the armor ... similar visual mass", and it keeps every attachment clearance proven on the envelope valid in mesh mode.
- P3 **Muscles are axis-aligned ellipsoids seated on their host.** Each one is placed by a rule: a ray from an anchor inside the host part along a body axis finds the host's surface, and the ellipsoid stands a set height proud of that surface. Its solid joins the host by a polynomial smooth minimum and is meshed by the existing `buildSurfaceNets`. Every limb is near axis-aligned at rest (upper arm, thigh and shin vertical, forearm forward), and parts are meshed at rest in their bone frame, so no rotated primitive is needed.
- P4 **One optics layout, seated on each mode's own helmet** (S5). Optics share count, height and sideways placement in both modes. Each sits half sunk in its mode's helmet surface: the mid drawn helmet (core head inflated by `inflation`), or the high helmet shell (core head inflated by `inflation − plate_thickness`). Identical coordinates would bury the mid optics, which sit one plate thickness further out. So "same positions" means the same layout, seated per mode.
- P5 **Hands in mesh mode are the seven boxes per hand of `animation:hand`** (`humanHandPoses`, closed per grip), each drawn as a rounded-box mesh. The `k_hand` ellipsoid is not drawn in mesh mode, except as a debris piece.

## Goal

Mesh mode is the high-detail suit. Today it is the old armour shrink-wrapped onto the new mannequin, with a sphere helmet, floating eyes and no hands (PLAN-mannequin-skeleton D4). This plan gives it a body the armour can sit on:
- a muscled undersuit that reads as lean (light), muscular (medium) and robust (heavy);
- a helmet with a real row of optics, which the mid model's eyes then copy;
- articulated gloved hands.

All of it stays inside the volumes the step 1 to 3 clearances were proven on. The next plans fit the utility arm, the pack and mounts, and the armour onto this base.

## Scope

- In:
  - The two-layer mesh table (base, armour), its draw path as one pure function (`suitMeshDraws`), and the scene-viewer flag `--mesh-armor on|off`.
  - The muscle table and its solids (`//unbound/modelling:anatomy`).
  - The two mesh-mode host reshapes: a tapered neck and a narrowed pelvis underside.
  - Anatomy base meshes for the neck, yoke, chest, abdomen, pelvis, upper arm, forearm, thigh and shin.
  - The helmet: shell with the jaw guard blended in, the brow, cheek and crest plates re-laid on it.
  - The optics layout (`buildEyeOrbs` with count and seat), drawn in both modes: mid on the drawn helmet, mesh on the shell.
  - Hand part meshes and their draws in third and first person.
  - Scene scripts `anatomy_a` to `anatomy_e` and the art round.
- Out (non-goals; do not add):
  - Anything else in `suit_model = body` or `capsule` (S2; the eyes are the only mid change), the 2D view, the sim, the kernel hash.
  - Joint colour in mesh mode (S6).
  - Utility-arm meshes (PLAN-utility-arm-mesh, next).
  - The pack shape, its merge into the torso, thruster pans, struts and yokes, the light's straps (PLAN-pack-mounts).
  - Scale mail, chevrons, pauldrons, forearm and shin shells, boots: the armour builders stay byte-identical, and their reach stays measured as today (PLAN-armor-refit).
  - Hands against weapon grips (step 5). Heavy armour plates (postponed by the draft). Textures.

## Current state

- `unbound/modelling/suit/body.hpp`:
  - `BodyPart`, `BodyPartKind` (19 kinds), `k_body_part_max = 30`.
  - `buildCoreBody`, `buildBody`, `inflatedPart`, `drawnInflation(kind, inflation)` (full for `k_head`/`k_foot`, 0 for `k_backpack`, half otherwise), `envelopePart`.
  - `EyeOrb`, `k_eye_orb_count = 4`, `k_eye_orb_radius = 10 mm`, `buildEyeOrbs(p)` (~line 482: four orbs at fixed shares on the drawn helmet).
- `unbound/modelling/suit/body_solid.hpp` (`:body_solid`): `bodyPartOutsideMm`.
- `unbound/modelling/suit/suit_geometry.hpp`: `SuitGeometry::eyes` (~line 352, filled ~554, checked ~1324), `suitEyeOrbs` (~1023), `suitCoreBody`, `suitBody`, `suitSkeleton`, `suitHand`, `suitGeometry(t).body_proportions`. It includes `body.hpp` but not `armor.hpp`; both are in `//unbound/modelling:suit`, and `armor.hpp` includes only `body.hpp`.
- `src/unbound/animation/body_pose.hpp`: `EyeOrbPose`, `eyeOrbPosesOn(state, pose)` (~line 220) returning `std::array<EyeOrbPose, k_eye_orb_count>`. Readers: `render/entity_effects.cpp` ~100 (both modes draw the orbs as spheres in `eyeOrbColor(body_color)` with `k_glow_suit_optics`), `body_pose_test.cc`, `body_test.cc`, `tests/render_sim/mannequin_step_world_test.cc`.
- `unbound/modelling/suit/hand.hpp`: `HandGeometry`. `src/unbound/animation/hand_pose.hpp`: `HandPart` (7), `handPose`, `HumanHandPoses`, `humanHandPoses(state, aim, now, motion)`. Its box convention: `half_extents` x = right, y = up, z = forward.
- `unbound/modelling/suit/armor.hpp`: `ArmorLayout`, incl. `plate_thickness` (6/9/10 mm) and `helmet_optics` (6/8/8; even, in [6, 8]; Doxygen says "reserved for step 4", no reader today), `armorReach`, `scaleMailCovers`.
- `src/unbound/render/suit_mesh.hpp/.cpp`:
  - `buildSuitMeshes(suit)` returns one mesh per part: an undersuit loft or sphere first, then the plates (Doxygen ~lines 418-571).
  - `undersuitRings`: the loft rings the scale mail is laid on.
  - The helmet is built as a sphere of the head ellipsoid's largest semi-axis (the head reach overshoot in ISSUES "Mannequin-skeleton leftovers" (f)(d)).
  - Joint spheres are `k_undersuit` lofts at `k_joint_draw_share` (3/5) of the radius; the hip uses `min(r, r_thigh)`.
  - `k_jaw`, `k_yoke`, `k_pelvis`, `k_hand` and `k_ankle_joint` use `buildMannequinPartMesh` in `k_undersuit`.
- `src/unbound/render/mannequin_mesh.hpp`: `mannequinCellMm`, `buildMannequinPartMesh`, `k_mannequin_suit_triangle_max = 60000`. `src/unbound/render/surface_nets.hpp`: `buildSurfaceNets(sdf, grid, tone)`.
- `src/unbound/render/entity_effects.hpp/.cpp`:
  - `SuitMeshTable {part_mesh, mannequin_mesh, pod_mesh, …, clearance}`, `addSuitBody`, `addFirstPersonArms` (mesh mode draws `k_elbow_joint`, `k_forearm`, `k_hand`), `addDebris`.
  - `renderer3d_impl.cpp` (~line 153) fills the table. `renderer_api.hpp` has `FrameScene::suit_model`.
  - `entity_visual_tuning.hpp` `suitMeshPalette(armor, identity, effect)`: tones `k_primary` armour, `k_secondary` effect, `k_undersuit` darkened armour, `k_emissive` identity.
- `tools/scene_viewer/scene_script.hpp/.cpp`: `--suit-model` (default `mesh`). Scenes `mannequin_*.sh`, `suit_mesh_*.sh`, `human_hands_*.sh` in `tools/scene_viewer/scenes/`.
- STATUS "Mannequin skeleton" (~line 386). ISSUES "Mannequin-skeleton leftovers": (f)(d) (mesh-mode reach) is closed here for `k_head` only, the rest goes to PLAN-armor-refit; (b) (orb colour) is untouched. ISSUES "Suit-mesh-pipeline leftovers" (a) (undersuit tone) stays with the colour plan.

## Design

### Layers (P1)

`SuitPartMeshes {EntityMeshData base; EntityMeshData armor;}`; an empty `armor` (no vertices) means no armour mesh. Per kind:

| Kind | Base | Armour |
|---|---|---|
| `k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin` | `buildUndersuitPartMesh` (anatomy) | today's plates of that kind (scale mail, straps and band, cascades, forearm shell, shin chevrons and shell), byte-identical; the abdomen's two gluteal lofts are dropped (the glute muscles replace them) |
| `k_shoulder_joint`, `k_elbow_joint`, `k_hip_joint`, `k_knee_joint` | today's `k_undersuit` sphere loft, unchanged (S6) | shoulder: today's pauldron; others: none |
| `k_ankle_joint` | today's `buildMannequinPartMesh`, `k_undersuit`, unchanged | none |
| `k_head` | `buildHelmetShellMesh` | brow chevron, cheek plates, crest plates re-laid on the shell (Design §Helmet) |
| `k_jaw` | `buildMannequinPartMesh` of the core jaw, every vertex `k_undersuit` (hidden in the helmet; kept so every slot is non-empty) | none |
| `k_hand` | `buildMannequinPartMesh` of the core hand, every vertex `k_undersuit` (drawn only as a debris piece) | none |
| `k_foot` | today's boot | none |
| `k_backpack` | today's cushion and front face | today's dorsal ridge |

- `undersuitRings` stays, as the rings the scale mail and straps are laid on. They are no longer drawn. Its Doxygen says so; its contract is otherwise unchanged.
- A left part's base and armour are each its right twin's, mirrored as today.

### Muscles (`//unbound/modelling:anatomy`, `unbound/modelling/suit/anatomy.hpp`, P3)

- `Muscle`: `k_pectoral, k_latissimus, k_upper_erector, k_rectus_abdominis, k_oblique, k_lower_erector, k_gluteus, k_biceps, k_triceps, k_forearm_extensor, k_forearm_flexor, k_quadriceps, k_vastus_lateralis, k_hamstring, k_adductor, k_calf` (16).
- `SeatDirection`: `k_out, k_in, k_front, k_back, k_up, k_down`. For a right-side solid these are `+right, −right, +forward, −forward, +up, −up`. A left-side solid flips `right`.
- Instances:
  - A muscle on a centre host (`k_chest`, `k_abdomen`, `k_pelvis`) is one solid (`BodySide::k_center`) when its anchor's right percent is 0, else a mirrored pair (left, then right).
  - A muscle on a side host is one solid per side (left, then right).
  - `muscleSolids(suit)` lists them in `Muscle` order: 31 solids, 13 on centre hosts (six pairs and the rectus abdominis) and 9 per side.
- Reference sizes of a host `H` (its high host, below):
  - box (chest, abdomen, pelvis): `(right, forward, up) = (half_extents.right, half_extents.forward, half_extents.up)` about the centre `a`.
  - capsule (limbs): `L = |b − a|`, `u = (b − a) / L`. Position `t = anchor.up / 100` along it gives the axis point `a + u L t` and the radius `r_t = radius + (end_radius − radius) t`. The anchor's right and forward percents are offsets of `r_t`. For the semi-axes, the body axis with the largest `|u|` component takes its percent of `L`; the other two take percents of `r_t`.
- Seat rule (`muscleSolids`), per solid:
  1. `Q` = the anchor point from the percents.
  2. `n` = the seat direction.
  3. `S = Q + n t*`, the first surface point of the high host along `n`: the smallest `t* >= 0` with `bodyPartOutsideMm(H, Q + n t*) >= 0`, by bisection to 1e-3 mm on `[0, 2 max(reference size)]`.
  4. Semi-axes `s` from the percents. `s_n` is the semi-axis along `n`'s axis.
  5. `h = proud_percent · relief_percent(suit) · drawnInflation(host, inflation) / 10000` (mm).
  6. Centre `C = S + n (h − s_n)`.
  7. The solid is a `k_ellipsoid` `BodyPart` (kind = the host's kind, side as above). `C` and `s` are rounded to the nearest mm (half away from zero), every semi at least 1 mm.
  8. Blend `k = blend_percent · drawnInflation(host, inflation) / 100` (mm, double).
  9. Apex `S + n h`, kept unrounded on `MuscleSolid` for the relief promise.
- `relief_percent`: light 70, medium 100, heavy 90 (planner, from the step 1 statures: lean, muscular, robust; the heavy reads through mass more than relief).
- First-pass table (planner's art first pass; every field is a tuning knob, Design §Tuning knobs). Anchor and semi columns are percents as `(right, forward, up)`; on a capsule host the anchor's `up` is the along-axis position.

| Muscle | Host | Seat | Anchor % | Semi % | Proud % | Blend % |
|---|---|---|---|---|---|---|
| pectoral | chest | front | (45, 0, 35) | (45, 35, 35) | 70 | 60 |
| latissimus | chest | out | (60, −30, −10) | (30, 50, 70) | 90 | 40 |
| upper_erector | chest | back | (15, 0, −20) | (12, 30, 70) | 50 | 60 |
| rectus_abdominis | abdomen | front | (0, 0, 0) | (55, 30, 90) | 60 | 60 |
| oblique | abdomen | out | (60, 10, 0) | (25, 60, 80) | 50 | 60 |
| lower_erector | abdomen | back | (15, 0, 0) | (12, 30, 90) | 50 | 60 |
| gluteus | pelvis | back | (45, 0, −10) | (45, 40, 50) | 90 | 40 |
| biceps | upper_arm | front | (0, 0, 55) | (60, 60, 30) | 80 | 60 |
| triceps | upper_arm | back | (0, 0, 45) | (70, 60, 35) | 70 | 60 |
| forearm_extensor | forearm | up | (0, 0, 30) | (70, 30, 60) | 70 | 60 |
| forearm_flexor | forearm | down | (0, 0, 30) | (60, 30, 60) | 60 | 60 |
| quadriceps | thigh | front | (0, 0, 45) | (55, 60, 40) | 80 | 60 |
| vastus_lateralis | thigh | out | (0, 0, 55) | (55, 60, 35) | 70 | 60 |
| hamstring | thigh | back | (0, 0, 50) | (60, 55, 40) | 70 | 60 |
| adductor | thigh | in | (0, 0, 25) | (50, 50, 25) | 60 | 60 |
| calf | shin | back | (0, 0, 30) | (65, 60, 25) | 90 | 40 |

  (Forearm semis: its axis is `forward` at rest, so the forward percent is of `L` and the right and up percents are of `r_t`.)
- Relations (static_asserted on the table; tests pin them through the API):
  - `proud_percent + blend_percent / 4 <= 100`;
  - `proud_percent >= 30`;
  - every anchor lies inside its high host on every suit (`bodyPartOutsideMm(H, Q) < 0`);
  - `s_n > h` on every suit (the centre lies inside the host, so no muscle floats).

### High hosts (mesh mode only, S2)

`anatomyHost(suit, part_index)` is the core part, except:
- `k_neck`: `end_radius = min(neck_radius, helmet_half.right · 7 / 10)` (integer). The heavy's neck then visibly narrows under the helmet (critic: "as wide as its head"; planner 7/10).
- `k_pelvis`: `taper_bottom_half_right = min(pelvis.bottom_half_right, hip_half_width)`. The underside then sits inside the thigh tops instead of reading as trunks (planner).

### Undersuit solid and mesh

- `smin(x, y, k) = min(x, y) − max(k − |x − y|, 0)² / (4k)` for `k > 0`, `min(x, y)` for `k == 0`.
- `undersuitOutsideMm(suit, part_index, right, forward, up)` starts from `f_H`, the high host's `bodyPartOutsideMm`. Each of the part's muscle solids is folded in, in `muscleSolids` order: `f = smin(f, bodyPartOutsideMm(m.solid, ·), m.blend_mm)`. It is defined only for the nine anatomy kinds of Design §Layers. Since `smin <= min`, the undersuit contains the high host.
- `buildUndersuitPartMesh(suit, i)`:
  - surface nets of `undersuitOutsideMm` over the axis-aligned box of the drawn part `i` (its exact bounds), grown by two cells;
  - cell `undersuitCellMm(suit, i)`, the minimum of `mannequinCellMm` over the high host and the part's muscle solids;
  - every vertex `k_undersuit`; in the bone frame like every suit mesh.
- Budget: the base meshes of the 13 anatomy parts of one suit (5 centre parts, 4 per side) together have at most `k_undersuit_suit_triangle_max = 60000` triangles (engineering: the mannequin's budget, PLAN-mannequin-skeleton D1).

### Helmet

- `δ = inflation`, `t = armorLayout(suit).plate_thickness`. `δ > t` on every suit (20 > 6, 40 > 9, 60 > 10; static_assert).
- `E_x` is the core head ellipsoid inflated by `x`; `J_x` the core jaw box inflated by `x`; `k_h = jaw_rounding` (core).
- `helmetShellOutsideMm(suit, r, f, u) = smin(E_{δ−t}, J_{δ−t}, k_h)` in the head part's body-frame coordinates. The jaw guard flows out of the dome as a chin guard, not a box.
- `helmetEnvelopeOutsideMm = smin(E_δ, J_δ, k_h)`.
- `buildHelmetShellMesh`: surface nets of the shell solid over its box grown by two cells, cell `mannequinCellMm` of `E_{δ−t}`, every vertex `k_primary`.
- Armour on the head: today's brow chevron, the two cheek plates and `helmet_crest_plates` crest plates.
  - Every point the builder places on or relative to "the sphere of radius `h` about the centre" is re-derived on `E_{δ−t}`. A point at direction `d` from the centre goes to the ellipsoid's surface point along `d`, `centre + d / |d ⊘ semi|` (`⊘` component-wise division), plus the same offsets along `d` as before.
  - The visor band stays `h / 4` either side of `eye_up`, now with `h` = the ellipsoid's `up` semi-axis. The cheek plates' "below the optic line's outer end" reads the outermost optic of the shell seat (Design §Optics).
  - Counts, tones, lips and lapping are unchanged.

### Optics (S5, P4)

- `k_eye_orb_count` is replaced by `k_eye_orb_max = 8`. `EyeOrbs {std::array<EyeOrb, k_eye_orb_max> orbs; std::size_t count;}`. Entries at and past `count` are value-initialised. `k_eye_orb_radius` stays 10 mm.
- `buildEyeOrbs(p, count, seat_inflation)`; constexpr, integer arithmetic, `/` truncates, `isqrt` = floor integer square root (new `detail::isqrtFloor`, constexpr):
  - `A = helmet_half.right + seat_inflation`, `B = helmet_half.forward + seat_inflation`, `w = A · k_eye_spread_percent / 100`.
  - Left half, `i < count / 2`: `right_i = −(w − i · 2w / (count − 1))`. Right half: `right_i = −right_{count−1−i}`, an exact mirror.
  - `forward_i = helmet_forward + B · isqrt(A² − right_i²) / A − k_eye_orb_radius / 2`; `up_i = eye_up`; `radius = k_eye_orb_radius`.
  - So each optic sits on the helmet's horizontal section through its centre, half a radius in, at eye height. This is today's rule (`forward` from the section, `−r/2`), generalised from four fixed shares to `count` spread optics.
- `k_eye_spread_percent = 70` (planner). The outer optics wrap to about 45° around the visor. With the closest seat (mesh light: `A` = 92 mm, 6 optics) neighbours are about 25 mm apart, so the 20 mm optics never touch.
- `SuitGeometry`:
  - `eyes = buildEyeOrbs(p, armorLayout(t).helmet_optics, p.inflation)`: mid, on the drawn helmet `E_δ`.
  - `optics = buildEyeOrbs(p, armorLayout(t).helmet_optics, p.inflation − armorLayout(t).plate_thickness)`: mesh, on the shell.
  - `suit_geometry.hpp` includes `armor.hpp` (same target; no cycle).
  - Static_asserted per suit and seat: neighbouring centres at least `2 · k_eye_orb_radius` apart; `count == helmet_optics`.
- `suitEyeOrbs(t)` returns the first `count` of `eyes`; new `suitHelmetOptics(t)` returns the first `count` of `optics`.
- Seating, promised per suit:
  - every `suitEyeOrbs` centre has `bodyPartOutsideMm(drawn head part, c)` in `[−k_eye_orb_radius, k_eye_orb_radius / 2]`;
  - every `suitHelmetOptics` centre has `helmetShellOutsideMm(c)` in the same interval.
- `EyeSeat {k_drawn, k_mesh}`. `eyeOrbPosesOn(state, pose, seat = k_drawn)` returns `EyeOrbPoses {std::array<EyeOrbPose, k_eye_orb_max> orbs; std::size_t count;}`, placed through the head bone as today, from `suitEyeOrbs` (`k_drawn`) or `suitHelmetOptics` (`k_mesh`).
- Drawing is unchanged except the count and seat: `k_body` draws `eyeOrbPosesOn(·, k_drawn)`, `k_mesh` draws `eyeOrbPosesOn(·, k_mesh)`, each orb `addSphere(center, radius, eyeOrbColor(body_color), glowForAlpha(k_glow_suit_optics, 1))`.
- `ArmorLayout::helmet_optics` stays. Its Doxygen becomes "the number of helmet optics in both modes (`buildEyeOrbs`)"; its clauses (even, in [6, 8], the medium has more than the light) stay.

### Hands (P5)

- `buildHandPartMesh(suit, part)` is the rounded box of the hand part's half extents. Palm `(a, c, b)` as `(right, up, forward)`; a digit segment `(w, t, l / 2)` from `suitHand(suit)`, exactly the extents `handPose` gives.
  - It is centred on the origin in the box's own frame (x right, y up, z forward).
  - `rounding = t_d · 4 / 5` (integer; `t_d` = the digits' half thickness `Lh / 16`, below every half extent).
  - Surface nets of its `bodyPartOutsideMm` (a `k_box` part with those half extents mapped to `(right, forward, up)`), cell `mannequinCellMm`, every vertex `k_undersuit`.
  - Both hands use the same seven meshes (each is symmetric in its own three axes).
- Drawn on `humanHandPoses(state, aim, now, motion)`: per box, origin = box centre, axes = box axes.

### Draw path

- `SuitMeshTable`:
  - `part_mesh` is replaced by `base_mesh[s][i]` (always set) and `armor_mesh[s][i]` (`std::optional<std::size_t>`, empty when the part has no armour).
  - It gains `hand_mesh[s][p]` for `p < k_hand_part_count`.
  - `renderer3d_impl.cpp` uploads per suit: base meshes in part order, then the non-empty armour meshes in part order, then the seven hand meshes, then the mannequin meshes and the pod mesh as today.
- `suitMeshDraws` (pure, API below) is the one statement of what mesh mode draws.
- `addSuitBody` (`k_mesh`) and `addFirstPersonArms` (`k_mesh`) issue one `addRigidMesh(draw.mesh, draw.origin, draw.right, draw.up, draw.forward, suitMeshPalette(armor_color, body_color, effect_color), glowForAlpha(k_glow_suit_seam, 1))` per draw, in order. The optics (Design §Optics) and the wrist laser box follow as today. Capsule draws are unchanged; mid draws are unchanged except the eyes.
- `addSuitBody` and `addFirstPersonArms` gain a trailing `bool mesh_armor` parameter, which only `k_mesh` reads. The 3D backend passes `scene.mesh_armor`.
- `addDebris` with `k_mesh`: a piece draws `base_mesh[s][part]`, then `armor_mesh[s][part]` when set, on its frame, with today's palette, glow and alpha rule. Debris ignores `mesh_armor`.
- `FrameScene::mesh_armor` (`bool`, default `true`). Only the scene viewer sets it. No config key, no binding (KEYS.md unchanged).
- Scene viewer: `--mesh-armor on|off` (default `on`) sets `FrameScene::mesh_armor`.
  - Any other value is the parse error `"unknown --mesh-armor '<v>'"`.
  - A repeated flag: the last wins (as `--suit-model`).

### Dependency edges

- New `//unbound/modelling:anatomy` → `//unbound/modelling:suit`, `//unbound/modelling:body_solid`, `//unbound/common:*` as needed. That is modelling → common only, so `check_structural_deps.sh` assertion 8 holds.
- New `render:anatomy_mesh` (`src/unbound/render/anatomy_mesh.hpp/.cpp`) → `render:entity_vertex`, `render:surface_nets`, `render:mannequin_mesh`, `//unbound/modelling:anatomy`, `//unbound/modelling:suit`.
- `render:suit_mesh` → `render:anatomy_mesh`. `render:entity_effects` → `animation:hand` already exists.
- Within `//unbound/modelling:suit`: `suit_geometry.hpp` → `armor.hpp`.
- Run `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check`.

### Tuning knobs (the only values the coder may move in the art round)

- Every field of the muscle table and `relief_percent`, keeping the Design §Muscles relations.
- `k_eye_spread_percent` within [55, 80], keeping the optics spacing relation.
- The neck's 7/10, within [6/10, 9/10].
- The hand rounding share 4/5, within [1/2, 9/10).
- Each move goes into the run log with its reason. Nothing else moves; a needed change elsewhere is a stop condition.

### Scene shots (art critic; `tools/scene_viewer/scenes/`; 720p only)

All shots at `--size 1280x720` (developer rule 2026-10-05: 3D scenes without HUD), default `--suit-model mesh`, output under `/tmp/unbound_sv/anatomy/<script>/`.

| Script | What | Settings |
|---|---|---|
| `anatomy_a_undersuit.sh` | The anatomy per suit, no armour: lean, muscular, robust; V-taper; no trunks | as `mannequin_a_lineup.sh` (three suits, front, side, back, no guns), plus `--mesh-armor off` |
| `anatomy_b_heads.sh` | Helmet, chin guard, the optics row seated under the brow, neck; with armour | as `mannequin_b_heads.sh`, `--suit-model mesh`, 720p only |
| `anatomy_c_hands.sh` | Hands per grip, third and first person | as `human_hands_a_holds.sh` and `human_hands_c_first_person.sh`, mesh, 720p only |
| `anatomy_d_motion.sh` | Undersuit in motion (stride, ±89° look, ski), armour on and off | as `mannequin_c_motion.sh` with `--suit-model mesh`, each run once with `--mesh-armor on` and once `off` |
| `anatomy_e_mid_eyes.sh` | The mid model's new optics row matches the high one | `anatomy_b_heads.sh` run with `--suit-model body` and with `mesh`, same cameras |

### Public API sketch

```cpp
// unbound/modelling/suit/body.hpp

inline constexpr std::size_t k_eye_orb_max = 8;           // replaces k_eye_orb_count
inline constexpr I32 k_eye_spread_percent = 70;

/// \brief Up to `k_eye_orb_max` optics, the first `count` valid, left to right; the rest
///   value-initialised.
struct EyeOrbs { std::array<EyeOrb, k_eye_orb_max> orbs; std::size_t count;
                 constexpr bool operator==(EyeOrbs const&) const = default; };

/// \brief The helmet optics row of `p`: `count` optics of radius `k_eye_orb_radius` at `up ==
///   eye_up`, seated on the helmet ellipsoid of semi-axes `helmet_half + seat_inflation`. With
///   `A = helmet_half.right + seat_inflation`, `B = helmet_half.forward + seat_inflation`, `w = A *
///   k_eye_spread_percent / 100`: for `i < count / 2`, `right_i = -(w - i * 2w / (count - 1))`;
///   for the rest `right_i = -right_{count - 1 - i}` (exact mirror); `forward_i = helmet_forward
///   + B * isqrt(A^2 - right_i^2) / A - k_eye_orb_radius / 2`. `right` strictly increasing.
///   Pure, constexpr, integer arithmetic (`/` truncates toward zero, `isqrt` the floor square
///   root).
/// \pre `count` even, `2 <= count <= k_eye_orb_max`; `0 <= seat_inflation`.
[[nodiscard]] constexpr EyeOrbs buildEyeOrbs(BodyProportions const& p, std::size_t count,
                                             MilliMeterI32 seat_inflation);

// unbound/modelling/suit/suit_geometry.hpp
// SuitGeometry: `EyeOrbs eyes` (seat `inflation`) and new `EyeOrbs optics` (seat `inflation -
//   armorLayout(t).plate_thickness`), both with `count = armorLayout(t).helmet_optics`.

/// \brief The mid model's eyes: the first `count` of `suitGeometry(t).eyes`. Every centre lies
///   within `[-k_eye_orb_radius, k_eye_orb_radius / 2]` of the drawn head part
///   (`bodyPartOutsideMm`). \pre `t` valid.
[[nodiscard]] constexpr std::span<EyeOrb const> suitEyeOrbs(suit::SuitType t);

/// \brief The mesh model's optics: the first `count` of `suitGeometry(t).optics`, the same count
///   and `right`/`up` per index as `suitEyeOrbs(t)` up to the seat's width ratio. Every centre
///   lies within `[-k_eye_orb_radius, k_eye_orb_radius / 2]` of the helmet shell
///   (`helmetShellOutsideMm`). \pre `t` valid.
[[nodiscard]] constexpr std::span<EyeOrb const> suitHelmetOptics(suit::SuitType t);

// src/unbound/animation/body_pose.hpp

/// \brief Which helmet the optics sit on: the mid drawn helmet or the mesh shell.
enum class EyeSeat : U8 { k_drawn, k_mesh };

/// \brief Posed optics, the first `count` valid.
struct EyeOrbPoses { std::array<EyeOrbPose, k_eye_orb_max> orbs; std::size_t count; };

/// \brief `suitEyeOrbs` (`k_drawn`) or `suitHelmetOptics` (`k_mesh`) of `state.suit_type` placed
///   through `pose.bones[k_head]` as today (`bonePoint(F, orb.center - joint[k_head])`), same
///   order and count. \pre suit valid.
[[nodiscard]] EyeOrbPoses eyeOrbPosesOn(PlayerState const& state, SkeletonPose const& pose,
                                        EyeSeat seat = EyeSeat::k_drawn);

// unbound/modelling/suit/anatomy.hpp  (target //unbound/modelling:anatomy)

/// \brief The muscle groups the high-detail undersuit shows (PLAN-anatomy-mesh Design §Muscles).
enum class Muscle : U8 { k_pectoral, k_latissimus, k_upper_erector, k_rectus_abdominis,
    k_oblique, k_lower_erector, k_gluteus, k_biceps, k_triceps, k_forearm_extensor,
    k_forearm_flexor, k_quadriceps, k_vastus_lateralis, k_hamstring, k_adductor, k_calf, k_count };

/// \brief The body axis a muscle is seated along, for a right-side solid: `k_out` +right, `k_in`
///   -right, `k_front` +forward, `k_back` -forward, `k_up` +up, `k_down` -up. A left-side solid
///   flips the right component.
enum class SeatDirection : U8 { k_out, k_in, k_front, k_back, k_up, k_down };

/// \brief One muscle's placement, the same for every suit, in percents of its host's reference
///   sizes (Design §Muscles): `anchor_percent` and `semi_percent` as `(right, forward, up)`; on a
///   capsule host `anchor_percent[2]` is the position along the segment from its first joint.
struct MuscleSpec {
    Muscle muscle; BodyPartKind host; SeatDirection seat;
    std::array<I16, 3> anchor_percent; std::array<U8, 3> semi_percent;
    U8 proud_percent; U8 blend_percent;
    constexpr bool operator==(MuscleSpec const&) const = default;
};

/// \brief The muscle table, one row per `Muscle` in enum order (Design §Muscles first pass).
///   Static_asserted: `proud_percent + blend_percent / 4 <= 100`, `proud_percent >= 30`, every
///   host one of `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_forearm`, `k_thigh`,
///   `k_shin`.
inline constexpr std::array<MuscleSpec, toUnderlying(Muscle::k_count)> k_muscle_specs{...};

/// \brief How strongly a suit's muscles stand out, in percent of the table's proud heights
///   (light lean, medium muscular, heavy robust). \pre `suit` valid.
[[nodiscard]] constexpr U8 muscleReliefPercent(suit::SuitType suit);

/// \brief The part of `suitCoreBody(suit)` at `part_index` as the mesh-mode undersuit builds on it:
///   the core part, except `k_neck` with `end_radius = min(neck_radius, helmet_half.right * 7 /
///   10)` and `k_pelvis` with `taper_bottom_half_right = min(pelvis.bottom_half_right,
///   hip_half_width)`. Never larger than the core part (contained in it). Pure.
/// \pre `suit` valid; `part_index < k_body_part_max`.
[[nodiscard]] BodyPart anatomyHost(suit::SuitType suit, std::size_t part_index);

/// \brief One placed muscle: its solid (`k_ellipsoid`, kind and side of its host part, integer
///   mm), the index of its host in `suitCoreBody(suit)`, the smooth-union blend (mm) and its apex
///   (body frame, mm, unrounded: the seated surface point plus `n * h`).
struct MuscleSolid {
    Muscle muscle; BodySide side; std::size_t host_index; BodyPart solid;
    double blend_mm; std::array<double, 3> apex;
};

/// \brief Every muscle of `suit` placed by the seat rule of PLAN-anatomy-mesh Design §Muscles, in
///   `Muscle` order. A centre-host muscle whose anchor right percent is 0 gives one `k_center`
///   solid; any other centre-host muscle gives a mirrored pair, left then right; a side-host
///   muscle gives one solid on each side, left then right, on that side's host part. Count: 31.
/// \detail With `H = anatomyHost(suit, host_index)`, `n` the seat direction and `h =
///   proud_percent * muscleReliefPercent(suit) * drawnInflation(host, inflation) / 10000`:
///   the apex lies outside `H` by `h` within 1e-3 mm (`bodyPartOutsideMm(H, apex)`, the host's
///   surface point found by bisection along `n` from the anchor, then `h` further along `n`);
///   the solid's centre lies strictly inside `H`; its semi-axis along `n` exceeds `h`; the
///   solid's extent along `n` ends at the apex up to the mm rounding. A left solid is the
///   `mirroredAcrossRight` of its right twin, a `k_center` solid is mirror-symmetric (centre
///   `right == 0`). Deterministic.
/// \pre `suit` valid.
[[nodiscard]] std::vector<MuscleSolid> muscleSolids(suit::SuitType suit);

/// \brief Whether `kind` gets an anatomy undersuit in mesh mode: true for `k_neck`, `k_yoke`,
///   `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`; false
///   for every other kind.
[[nodiscard]] constexpr bool hasAnatomy(BodyPartKind kind);

/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the undersuit of part
///   `part_index` of `suit`: `bodyPartOutsideMm(anatomyHost(...), ·)` folded with every muscle
///   solid whose `host_index == part_index`, in `muscleSolids` order, by `smin(f, g, k) = min(f,
///   g) - max(k - |f - g|, 0)^2 / (4k)` with `k = blend_mm`. Negative inside. Pure.
/// \detail Contracts, every suit and anatomy part: every point with a negative value lies inside
///   or on the drawn part (`bodyPartOutsideMm(suitBody(suit)[part_index], ·) <= 0`): the
///   undersuit fits in the mid model's drawn part, leaving the envelope's other half to the
///   armour; every point inside `anatomyHost` has a negative or zero value (the host is
///   contained); every muscle apex of the part has a value `<= 0.5` (the muscle shows, it is not
///   swallowed by the blend).
/// \pre `suit` valid; `hasAnatomy(suitCoreBody(suit)[part_index].kind)`.
[[nodiscard]] double undersuitOutsideMm(suit::SuitType suit, std::size_t part_index,
                                        double right, double forward, double up);

/// \brief How far body-frame point `p` (mm) lies outside the mesh-mode helmet shell of `suit`:
///   `smin(E, J, k_h)` with `E`, `J` the core head ellipsoid and core jaw box each grown by
///   `inflation - plate_thickness` (`inflatedPart`), `k_h` the core jaw's rounding; each term is
///   `bodyPartOutsideMm`. Pure.
/// \detail Every `suitHelmetOptics(suit)` centre has a value in `[-k_eye_orb_radius,
///   k_eye_orb_radius / 2]` (seated: neither floating nor buried).
/// \pre `suit` valid.
[[nodiscard]] double helmetShellOutsideMm(suit::SuitType suit, double right, double forward,
                                          double up);

/// \brief As `helmetShellOutsideMm` with both parts grown by the full `inflation`: the head's
///   clearance envelope. Every helmet vertex (shell and plates) lies within 0.5 mm of it or inside.
/// \pre `suit` valid.
[[nodiscard]] double helmetEnvelopeOutsideMm(suit::SuitType suit, double right, double forward,
                                             double up);

// src/unbound/render/anatomy_mesh.hpp  (target render:anatomy_mesh)

/// \brief The triangle budget of one suit's anatomy undersuit: the base meshes of every part with
///   `hasAnatomy` together have at most this many triangles, on every suit.
inline constexpr std::size_t k_undersuit_suit_triangle_max = 60000;

/// \brief The surface-nets cell (mm) of part `part_index`'s undersuit: the minimum of
///   `mannequinCellMm` over `anatomyHost(suit, part_index)` and the part's muscle solids. Pure.
/// \pre as `undersuitOutsideMm`.
[[nodiscard]] double undersuitCellMm(suit::SuitType suit, std::size_t part_index);

/// \brief Part `part_index`'s undersuit surface in its bone's rest frame (local `(x, y, z) =
///   (right, up, forward)` minus the bone's rest joint, as every suit mesh): surface nets of
///   `undersuitOutsideMm` over the drawn part's axis-aligned bounds grown by two cells, cell
///   `undersuitCellMm`. Every vertex `k_undersuit`. Closed, non-empty, deterministic; every
///   vertex within one cell of the undersuit's surface. \pre as `undersuitOutsideMm`.
[[nodiscard]] EntityMeshData buildUndersuitPartMesh(suit::SuitType suit, std::size_t part_index);

/// \brief The helmet shell in the head bone's rest frame: surface nets of
///   `helmetShellOutsideMm`, cell `mannequinCellMm` of the grown head ellipsoid, every vertex
///   `k_primary`. Closed, non-empty, deterministic. \pre `suit` valid.
[[nodiscard]] EntityMeshData buildHelmetShellMesh(suit::SuitType suit);

/// \brief Hand box `part` of `suit` as a rounded box centred on the origin in the box's own frame
///   (x right, y up, z forward): half extents exactly those `handPose` gives that part (palm `(a,
///   c, b)`, digit segment `(w, t, l / 2)`), rounding `t_d * 4 / 5` (`t_d` the digits' half
///   thickness), surface nets of its exact solid, every vertex `k_undersuit`. Closed, non-empty,
///   deterministic, symmetric under negating any one axis (within one cell); every vertex within
///   one cell of the solid's surface. \pre `suit` valid; `part < HandPart::k_count`.
[[nodiscard]] EntityMeshData buildHandPartMesh(suit::SuitType suit, HandPart part);

// src/unbound/render/suit_mesh.hpp

/// \brief One part's two mesh-mode layers: `base` (never empty) and `armor` (empty when the part
///   has no armour). Both in the part's bone rest frame.
struct SuitPartMeshes { EntityMeshData base; EntityMeshData armor; };

/// \brief The two layers of every part of `suitCoreBody(suit)`, in part order, per PLAN-anatomy-mesh
///   Design §Layers. Base: `buildUndersuitPartMesh` for `hasAnatomy` kinds; today's joint sphere
///   lofts (shoulder, elbow, hip, knee) and today's ankle mesh, unchanged; `buildHelmetShellMesh`
///   for `k_head`; `buildMannequinPartMesh` of the core part, all `k_undersuit`, for `k_jaw` and
///   `k_hand`; today's boot for `k_foot`; today's cushion and front face for `k_backpack`.
///   Armour: exactly today's plate vertices and indices of that kind in today's order (the scale
///   mail, straps and band, cascades, pauldron, forearm shell, shin chevrons and shell, the
///   pack's ridge), the abdomen without its gluteal lofts; for `k_head` the brow, cheeks and crest
///   re-laid on the shell's ellipsoid (Design §Helmet); empty for every other kind. A left part's
///   layers are its right twin's mirrored in `x` (positions and normals negated in `x`, every
///   triangle's second and third index swapped). Every armour vertex keeps today's reach contract
///   (measured figures in ISSUES "Mannequin-skeleton leftovers" (f)(d)); for `k_head` every
///   vertex of both layers satisfies `helmetEnvelopeOutsideMm <= 0.5`. No vertex of any base
///   mesh is `k_emissive` or `k_secondary`. Deterministic.
/// \pre `suit` valid.
[[nodiscard]] std::array<SuitPartMeshes, k_body_part_max> buildSuitMeshes(suit::SuitType suit);

// src/unbound/render/entity_effects.hpp

// SuitMeshTable: part_mesh removed; adds
//   std::array<std::array<std::size_t, k_body_part_max>, k_suits> base_mesh;
//   std::array<std::array<std::optional<std::size_t>, k_body_part_max>, k_suits> armor_mesh;
//   std::array<std::array<std::size_t, k_hand_part_count>, k_suits> hand_mesh;

/// \brief One rigid mesh draw of a mesh-mode suit: uploaded mesh `mesh` on the world frame
///   `origin`, `right`, `up`, `forward` (axes unit, orthogonal, `up == cross(right, forward)`).
struct SuitMeshDraw { std::size_t mesh; unbound::Vec3<unbound::Length> origin;
    unbound::Vec3<double> right; unbound::Vec3<double> up; unbound::Vec3<double> forward; };

/// \brief Which draws `suitMeshDraws` makes: the whole suit, or the first-person arms.
enum class SuitMeshScope : std::uint8_t { k_whole, k_first_person_arms };

/// \brief The mesh-mode draws of `state`'s suit, in draw order. `k_whole`: for every part `i` of
///   `posedBodyPartPoses(state, aim, now, motion)` in part order except the two `k_hand` parts,
///   `base_mesh[s][i]` on the part's posed bone frame, then, when `armor` and `armor_mesh[s][i]`
///   has a value, that mesh on the same frame; then the left hand's seven boxes in `HandPart`
///   order, then the right hand's, each `hand_mesh[s][p]` on its box of
///   `humanHandPoses(state, aim, now, motion)` (origin the box centre, axes the box's).
///   `k_first_person_arms`: the same rule restricted to the `k_elbow_joint` and `k_forearm` parts
///   (both sides), then the two hands. `s` is `state.suit_type`. Pure.
/// \pre as `posedBodyPartPoses`; `meshes` filled for `state.suit_type`.
[[nodiscard]] std::vector<SuitMeshDraw> suitMeshDraws(unbound::PlayerState const& state,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion,
    SuitMeshTable const& meshes, SuitMeshScope scope, bool armor);

// addSuitBody / addFirstPersonArms: trailing `bool mesh_armor`; k_mesh issues one addRigidMesh
//   per suitMeshDraws entry (k_whole / k_first_person_arms) in suitMeshPalette with
//   glowForAlpha(k_glow_suit_seam, 1), then (addSuitBody) the optics of eyeOrbPosesOn(·, k_mesh)
//   and (both) the wrist laser box as today; k_body draws eyeOrbPosesOn(·, k_drawn). Doxygen
//   updated (orb count, the hand sentence becomes "drawn in k_mesh only").
// addDebris k_mesh: base then armour (when set) per piece.

// src/unbound/render/renderer_api.hpp FrameScene:
//   /// Scene viewer only (`--mesh-armor off`): mesh-mode suits skip their armour layer. The game
//   /// never changes it.
//   bool mesh_armor = true;

// tools/scene_viewer/scene_script.hpp SceneScript:
//   /// `--mesh-armor on|off` (PLAN-anatomy-mesh): `FrameScene::mesh_armor`; any other value is
//   ///   the parse error "unknown --mesh-armor '<v>'"; repeated: the last wins. Default on.
//   bool mesh_armor = true;
```

## Acceptance criteria

Each holds for every suit (light, medium, heavy) unless stated otherwise.

- A1 `buildSuitMeshes` returns two layers per part per Design §Layers. The armour layer of every kind except `k_head` and `k_abdomen` is vertex-for-vertex today's plate output of that kind. The abdomen loses only its two gluteal lofts. Joint, ankle, boot, jaw, hand and pack bases are today's meshes.
- A2 `muscleSolids` gives 31 solids per suit in the documented order, seated per the rule. Every anchor and every centre is inside its host; every apex is `h` outside the host.
- A3 Containment: for every anatomy part, high host ⊆ undersuit ⊆ drawn part (lattice check, Test contract). Every muscle apex is on or inside the undersuit (`<= 0.5`).
- A4 The anatomy meshes of one suit total at most `k_undersuit_suit_triangle_max` triangles. Every anatomy mesh is closed, deterministic and `k_undersuit`.
- A5 The heavy's high neck end radius is below its helmet's core half width. On every suit the high pelvis bottom half width is at most `hip_half_width`.
- A6 No mesh-mode base vertex carries the player colour (`k_emissive`) or the effect colour (`k_secondary`); joints are undersuit (S6).
- A7 Helmet: every head vertex (both layers) satisfies `helmetEnvelopeOutsideMm <= 0.5`.
- A8 Optics:
  - Both modes have `helmet_optics` optics per suit.
  - Mid and mesh agree in count and `up` for every index, and in `right` up to the ratio of their seat widths.
  - Every centre is within the seating bound of its mode's helmet; neighbours never overlap.
  - `k_eye_orb_count` no longer exists anywhere in `src/`, `unbound/`, `tools/` or `tests/`.
- A9 Mesh mode draws the hands from `humanHandPoses` with `hand_mesh`, in third and first person, and never the `k_hand` base mesh. Debris still draws the `k_hand` piece.
- A10 `suitMeshDraws` follows its Doxygen. `addSuitBody` and `addFirstPersonArms` in `k_mesh` draw exactly through it; `addDebris` follows the layer rule. `k_capsule` draws are unchanged; `k_body` draws change only in the optics.
- A11 `--mesh-armor off` drops every armour mesh and nothing else. The game never sets it.
- A12 No sim, wire, config or key change; `k_kernel_identity_hash` unchanged. Only these tests change, and only as the Test contract says: `suit_mesh_test.cc`, the eye tests in `body_test.cc`, `body_pose_test.cc` and `mannequin_step_world_test.cc`, the `entity_effects` tests and the scene-viewer parser tests. Every other test passes unmodified.
- A13 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The five scene scripts run with the built binary and write 720p shots.

## Test contract

Tests come from the headers and this sketch. Never pin a table literal: a percent, a radius, an optics count, a triangle count other than the budget, the 7/10, the 70 % spread. Pin relations, counts, orders, symmetry and the documented formulas.

- `buildEyeOrbs`:
  - Classes: `count` 2 and `k_eye_orb_max`, plus the suits' own; `seat_inflation` 0 and positive.
  - Exactly `count` valid entries; the rest value-initialised.
  - `right` strictly increasing and exactly mirror-symmetric (`right_i == -right_{count-1-i}`, equal `forward` and `up`).
  - Every `up == eye_up`, every radius `k_eye_orb_radius`.
  - The documented formula, for one hand-made `BodyProportions`.
  - A larger `seat_inflation` moves every optic outward (larger `|right|` or equal, larger `forward`).
  - Odd or out-of-range `count` is undefined: do not test.
- `suitEyeOrbs` / `suitHelmetOptics`, per suit:
  - Count equals `armorLayout(t).helmet_optics`.
  - Equal `up` per index; `right` signs equal per index.
  - Each centre within its seating bound (drawn head part; `helmetShellOutsideMm`).
  - Neighbouring centres at least `2 * k_eye_orb_radius` apart.
- `eyeOrbPosesOn(·, seat)`:
  - At rest, `bodyPoint` of each centre of the seat's list; count equals the list's.
  - Moves rigidly with the head bone (today's tests, rewritten for both seats).
  - The default seat is `k_drawn`.
- `muscleSolids`, per suit:
  - Count 31. Muscle order. Side sequence per the instance rule (rectus abdominis one `k_center` solid; every other centre-host muscle a left/right pair; side-host muscles left then right).
  - Every solid is a `k_ellipsoid` with the host's kind. Its host index points at a part of that kind and side (`k_center` for centre hosts).
  - Mirror: every left solid equals `mirroredAcrossRight` of its right twin; the `k_center` solid has centre `right == 0`.
  - Seat: `bodyPartOutsideMm(anatomyHost, apex)` equals `h` within 1e-3 (`h` from the documented formula with `muscleReliefPercent` and `drawnInflation`). The centre is strictly inside the host; the semi along the seat axis exceeds `h`.
  - Deterministic: two calls are equal.
- `muscleReliefPercent`: light < heavy <= medium (the documented order of statures). Do not pin the values.
- `anatomyHost`:
  - Equals the core part for every kind but neck and pelvis.
  - Neck `end_radius == min(core, helmet_half.right * 7 / 10)`, other fields equal. Pelvis bottom per formula.
  - Contained in the core part (lattice points inside the host are inside the core).
- `hasAnatomy`: every kind as documented.
- `undersuitOutsideMm`, per suit and anatomy part:
  - Containment (A3) on a lattice of 5 mm over the drawn part's bounds grown by 10 mm: every point with a negative value has drawn-part outside `<= 0`; every point with host outside `<= 0` has a value `<= 0`.
  - Every apex of the part's muscles has a value `<= 0.5`.
  - With no muscle (neck, yoke), the value equals the host's `bodyPartOutsideMm` within 1e-9.
  - At a point outside every muscle's bounds by more than its blend, the value equals the host's.
  - The precondition (a kind without anatomy) is undefined: do not test.
- `helmetShellOutsideMm` / `helmetEnvelopeOutsideMm`: shell ⊆ envelope (lattice, 5 mm); the shell contains the core head and core jaw.
- `undersuitCellMm`: at most `mannequinCellMm(anatomyHost)` and at most each muscle solid's.
- `buildUndersuitPartMesh`:
  - Non-empty; every geometric edge shared by exactly two triangles; every vertex `k_undersuit`.
  - Every vertex, mapped back to the body frame, within one cell of the undersuit surface (`|undersuitOutsideMm| <= undersuitCellMm`).
  - Deterministic; a left part's mesh is its right twin's mirrored in `x` within one cell.
  - Budget A4 summed per suit.
- `buildHelmetShellMesh`: closed, `k_primary`, every vertex within one cell of the shell surface.
- `buildHandPartMesh`, each `HandPart`:
  - Closed; `k_undersuit`; every vertex within one cell of the rounded box's surface.
  - Its bounding box within one cell of the documented half extents.
  - Symmetric under negating x, y or z (each vertex has a mirror vertex within one cell).
- `buildSuitMeshes`:
  - 30 entries; every `base` non-empty; no base vertex `k_emissive` or `k_secondary`.
  - `armor` empty exactly for the kinds Design §Layers names.
  - Head layers within the helmet envelope.
  - Left/right mirror rule for both layers.
  - The armour of `k_chest`, `k_shin`, `k_forearm`, `k_shoulder_joint` and `k_backpack` equals today's documented plate rules: the existing `suit_mesh_test.cc` plate tests, retargeted from the combined mesh to `armor`. Joint-sphere tests are retargeted to `base`. Undersuit-loft and gluteal assertions are deleted with their subject, not demoted.
- `suitMeshDraws`:
  - `k_whole` with `armor`: 28 base draws (30 parts minus 2 hands), plus one draw per set `armor_mesh`, plus 14 hand draws, in the documented order.
  - Without `armor`: no `armor_mesh` index appears.
  - Every part draw's frame equals that part's posed bone frame from `posedBodyPartPoses`. Every hand draw's origin and axes equal the matching `humanHandPoses` box.
  - No draw uses a `k_hand` base mesh.
  - `k_first_person_arms`: only elbow and forearm parts, plus 14 hand draws.
  - Build the `SuitMeshTable` in the test with distinct made-up indices; no GPU.
- Scene viewer `parseSceneArgs`: `--mesh-armor on`/`off` set the field; any other value gives the documented error; the last of two wins; the default is on.
- Smoke (stepWorld): three agents (one per suit) walk, ski and look at ±89° under `stepWorld` (the `tests/render_sim` mannequin smoke pattern). Every frame satisfies:
  - `suitMeshDraws` (`k_whole`, armour on) has the documented count and finite frames, with a `SuitMeshTable` filled with distinct indices;
  - `eyeOrbPosesOn` gives `helmet_optics` finite optics for both seats.
- Must not be tested: muscle table literals, relief values, the spread percent, optics counts as numbers, cell sizes, triangle counts below the budget, the glow level, colours beyond the tone mapping, the exact helmet plate vertex counts.

## Playtest steps

Settings: `./play --host`, `testbed` map, third person (Z), side view (X). Spawn as Light, Medium and Heavy in turn (loadouts 1 to 3). Window 1280×720.

1. Esc → graphics → `suit_model = mesh`. Standing, orbit the camera around each suit.
   - Correct:
     - Under the armour, a dark undersuit with visible chest, back, arm and leg muscles. The light reads lean, the medium clearly V-shaped, the heavy massive.
     - A helmet with a chin guard and a crest. A row of glowing optics in your colour (6 on the light, 8 on the medium and heavy) sits in the helmet front under the brow and wraps slightly around the sides.
     - A short neck that narrows under the heavy's helmet. Dark undersuit joints with no colour. Gloved hands with a thumb and fingers.
   - Wrong: optics floating in front of the helmet or hidden inside it; touching optics; a sphere helmet; coloured joints; missing hands; boxing-glove hands.
   - Over-corrected: bodybuilder bulges, muscles larger than the mid model's silhouette.
   - Known and accepted until PLAN-armor-refit: medium and heavy scale mail and chevrons may intersect or float over the new muscles. The utility arm keeps its mid look until PLAN-utility-arm-mesh.
2. Walk, ski, jet and look fully up and down.
   - Correct: muscles and optics move rigidly with their bones; no gap opens at the waist or neck that was not there before.
3. First person (Z), switch through the loadout's guns.
   - Correct: gloved hands and forearms in view; the fingers close on each grip.
   - Known and accepted (step 5): fingers may pass into a grip.
4. Esc → graphics → `suit_model = body`.
   - Correct: mid detail unchanged except the eyes: the same optics row (6 or 8) in the same place, now on the mid helmet; coloured joint bands as before. The switch needs no restart.
   - Wrong: the optics sunk into the mid helmet or floating off it; a different number or arrangement from mesh mode.

## Sequencing

1. **Two layers (green, no visual change).**
   - `SuitPartMeshes`; `buildSuitMeshes` splits today's output per Design §Layers, but with today's undersuit lofts and helmet still in `base`.
   - `SuitMeshTable` `base_mesh`/`armor_mesh` and the upload.
   - `suitMeshDraws`, without hands yet: the `k_hand` base is still drawn, and the 14 hand draws come in step 5.
   - `addSuitBody`/`addFirstPersonArms`/`addDebris`; `mesh_armor` on `FrameScene` and the scene-viewer flag, with tests.
   - `suit_mesh_test.cc` retargeted to `armor`/`base`.
2. **Anatomy data (green).** `//unbound/modelling:anatomy` with `Muscle`, `SeatDirection`, `MuscleSpec`, `k_muscle_specs`, `muscleReliefPercent`, `anatomyHost`, `hasAnatomy`, `muscleSolids`, `undersuitOutsideMm` and tests. Nothing draws them yet.
3. **Anatomy meshes (green).** `render:anatomy_mesh` (`undersuitCellMm`, `buildUndersuitPartMesh`); `buildSuitMeshes` bases switch to it; gluteal lofts dropped; budget test. Run `anatomy_a` for a first look.
4. **Helmet and optics (green).**
   - `helmetShellOutsideMm`, `helmetEnvelopeOutsideMm`, `buildHelmetShellMesh`; the head's plates re-laid.
   - `EyeOrbs`, the new `buildEyeOrbs`, `detail::isqrtFloor`, `SuitGeometry::optics`, `suitHelmetOptics`, `EyeSeat`, `eyeOrbPosesOn(·, seat)`; both draw paths; `k_eye_orb_count` removed.
   - The eye tests rewritten; tests.
5. **Hands (green).** `buildHandPartMesh`, `hand_mesh` upload, the hand draws in `suitMeshDraws` and the `k_hand` exclusion; tests and smoke.
6. **Scene scripts and art round.** `anatomy_a` to `anatomy_e`; tune only the knobs; log every move. The mid eyes follow every optics move automatically (one formula).

Each step builds and tests on its own. The plan cannot run in parallel with any plan touching:
- `render/suit_mesh*`, `render/entity_effects*`, `render/renderer3d_impl.cpp`, `render/renderer_api.hpp`;
- `unbound/modelling/suit/{armor,body,suit_geometry}.hpp`, `animation/body_pose.hpp`;
- the scene viewer's argument parser.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator):
- (1) A3, A7 or A8's seating cannot hold for some suit with the tuning knobs.
- (2) Any test outside those A12 names fails.
- (3) The budget A4 cannot be met with the documented cell rule.

## Out of scope / follow-ups

- PLAN-utility-arm-mesh (next, S1; developer 2026-10-05: "add mesh for the utility arm as direct follow up plan"): high-detail meshes for the utility arm (and the heavy's mirrored arm) on the step 3 layout. Whether claws and the arm bases' merge into the pack belong there or to PLAN-pack-mounts is decided when that plan is drafted.
- PLAN-pack-mounts (S1, S3, S4):
  - the pack merged into the torso as one mesh with no gap;
  - main-thruster pans;
  - shoulder and hip struts from the nearest pack side edge, each with a pan and a Y-yoke whose stem turns with the orb;
  - ankle pans in the boot or shin armour;
  - the light's chevron straps to the breast belt and back to the pack in an H, merging into the pack;
  - flames must keep clearing every new solid (the PLAN-thruster-layout strict fields and coverage stay green).
- PLAN-armor-refit:
  - medium and heavy scale mail with no gaps (hips included);
  - frontal chevrons more delicate and tight, reading as one stack when upright;
  - every armour vertex inside `envelopePart`, closing ISSUES "Mannequin-skeleton leftovers" (f)(d);
  - the remaining plates refit to the muscled undersuit.
  - The draft's idea of texture-based scale mail waits for a renderer that has textures.
- Heavy armour plates (postponed by the draft until light and medium are done).
- Hands against weapon grips, and the hand-over (step 5).
- A mid-detail art round for the remaining step 1 taste points (S2 froze mid apart from the eyes).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (first-pass art table and knobs, the stature words for relief, the mannequin budget, the armour plate thickness, `helmet_optics`, the 70 % spread with its spacing check).
- [x] No new dependency edge violates MAP.md; no include cycle (`modelling:anatomy` → modelling and common; `render:anatomy_mesh` → render and modelling; `suit_geometry.hpp` → `armor.hpp` inside one target).
- [x] Simulation invariants hold: nothing in the sim changes (eye orbs are presentation only; `eye_height` is untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
