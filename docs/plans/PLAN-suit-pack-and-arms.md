# PLAN-suit-pack-and-arms: flat trapezoid backpack with built-in nozzles, 200/200/400 utility arm, slimmer carrier arms, segments to the joint centres

Status: ready
High pair: no
Backlog source: docs/backlog/fix-arms-part-deux.md, the proportion bullets:
> * all arms design: the cylinder shall go to the joint-ball's center rather than stopping at its outer radius
> * main arm could be shortened to 20/20/40
> * the heavy-slot arm is also 20/20 now
> * aux arms shall be a bit thinner
> * backpack shall be half as thick and a bit broader (the idea is that it is highly integrated into the suit)
> * backpack form shall be slightly trapezoid (smaller at the bottom, where the thrusters sit, broader towards the shoulders, where the shoulder thrusters are)
> * shoulder thrusters are part of the backpack, i.e., need to be moved inwards
> * all thrusters may be split if they model multiple ones, so the heavy main thruster can be four thrusters in a row, allowed by the flatter, thinner pack; but same holds for shoulders (could also be 2 above each other) -> the double/tripple/quadrupple thrusters may clip a bit (at least 1 radius between centers)

Concept sources: `csvs/unbound - numbers - armors.csv` (thruster count per suit, read through `suit::describe(t).thruster_count`; unchanged). Every size below is an engineering or developer decision; the CSVs give no body proportions.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 1 of 4 from the draft (developer 2026-09-29, order: this plan, PLAN-weapon-models, PLAN-weapon-stow-and-equip, PLAN-reload-and-flag-reach). The draft's "main arm idle shall have the long segment hanging down, [...] first segment [...] tilted back" bullet belongs to PLAN-weapon-stow-and-equip, because it only clears once the stows lie flat on the pack. This plan keeps today's idle rule (`idle_hang_back`) and re-derives its values.

## Goal

The backpack reads as part of the suit instead of a crate: half as thick, a trapezoid broadest at the shoulders, with the thrusters built into it as rows and columns of nozzles. The utility arm and the heavy's large arm are shorter (200/200/400 and 200/200), the carrier pairs thinner, and every arm segment runs into its joint balls without a notch. This is the proportion baseline the weapon, stow and equip plans build on. The shorter arm moves the throw release point, which the sim reads (`firing[k_throw]`).

## Scope

- In:
  1. Backpack proportions: half depth halved; top half width 5/4 of today's; bottom half width today's; drawn as a trapezoid in 3D.
  2. Back thrusters become a row of single nozzles along the pack's bottom edge; shoulder thrusters become a column of single nozzles in each top corner of the pack; boots unchanged.
  3. The utility arm root and the heavy's large-arm root sit on the pack's top rear edge, inward of the shoulder nozzles.
  4. Carrier pair roots follow the slanted pack sides; pair radii 3/4 of today's.
  5. Utility arm segments 200/200/400 mm; the heavy's large arm (the utility arm's first two segments) therefore 200/200; the release offset follows.
  6. `idle_hang_back` and the pair segment lengths re-derived by their existing documented rules.
  7. Every arm segment cylinder (utility, large, carrier pairs; 3D and 2D) spans joint centre to joint centre.
- Out (do not add):
  - The hanging-down idle with the tilting first segment, horizontal stows, equip swings, the heavy rail, the wrist laser, minimal pair lengths by the new stows: PLAN-weapon-stow-and-equip.
  - Weapon envelopes and held-item models: PLAN-weapon-models.
  - Boot thrusters (developer 2026-09-29: unchanged, one housing with a ring of flames).
  - Utility arm thickness (`k_utility_arm_segment_radius` stays 35 mm), joint sphere scales, colours.
  - A trapezoid in the 2D slice view: it draws a box's (forward, up) face, which the taper along `right` does not change.
  - Collision or clearance code treating the pack as a trapezoid: everything that tests against the backpack keeps using its box (the top width, the widest), which contains the trapezoid.

## Current state

- `unbound/modelling/suit/body.hpp`: `BodyProportions::backpack_half` (right, forward, up); `bodyLandmarks` gives `backpack_forward = -(chest_half.forward + backpack_half.forward - 20)` (the pack centre, front face 20 mm into the chest), `backpack_bottom`/`backpack_top`; `buildBody` makes the backpack a `k_box` part at `(0, backpack_forward, chest_center_up)`. `BodyPart` has `kind, side, shape, a, b, radius, half_extents`.
- `unbound/modelling/suit/suit_geometry.hpp`: today's pack halves light (110, 70, 190), medium (170, 100, 220), heavy (240, 130, 250). `derivedThrusters`: one back thruster at the pack's bottom centre with `flames.back` flames drawn as a ring, one thruster per shoulder at `(±shoulder_half_width, -chest_half.forward, shoulder_up)` (outside the pack), boots on the shins; `k_max_thrusters = 5`; `ThrusterFlames` light {2,1,0}, medium {4,1,1}, heavy {4,2,4}; the flame sum equals `2 * describe(t).thruster_count` (static_asserted). `derivedArmRoot`: `(large ? backpack_half.right/2 : 0, backpack_forward, backpack_top)`. `derivedCarrierArms`: pair roots `(backpack_half.right, backpack_forward, backpack_bottom + backpack_half.up*2/3 or *4/3)`, large root `(-(backpack_half.right/2), backpack_forward, backpack_top)`, radii `arm_radius/3`, `arm_radius*2/5`, `k_utility_arm_segment_radius`. `k_utility_arm_segment_lengths = {250, 250, 500}`, `k_utility_arm_segment_radius = 35`, `k_arm_release_offset = (171, 500, 470)`; `idle_hang_back` light 35 / medium 60 / heavy 50 degrees and pair segment lengths light 120, medium 160/170, heavy 210/220 mm, each by a documented rule computed with a throwaway probe. `derivedCarrierRests` puts the rests `k_carrier_rest_gap` behind `backpack_forward - backpack_half.forward` (the pack's rear face).
- `unbound/modelling/suit/thruster.hpp`: `ThrusterGeometry{center, radius, flames, side}`.
- `src/unbound/pose/body_pose.hpp`: `BodyPartPose` (box parts get a `WeaponBoxPose box`); `bodyPartPoses`, `posedBodyPartPoses`.
- `src/unbound/pose/arm_rig.hpp`, `arm_pose.hpp`, `carrier_arm_pose.*`: read lengths, radii, roots and `idle_hang_back` from modelling; `armPose`'s doc states `|throwOrigin - R|` "under 850 mm on every suit, so within `l1 + l2 + l3`".
- Drawing: `src/unbound/render/entity_effects.cpp` `addArmSegment` trims each cylinder at both ends by the joint sphere radius (`addArm`, `addCarrierArms`); `src/unbound/render/renderer.cpp` (2D, ~line 1254) does the same. `addThrusters` (entity_effects.cpp ~150) draws one sphere per `suitThrusters` entry and `flames` cones in a ring. `addBodyPart` draws a box with `addOrientedBox`. `EntityRenderer` (`render/entity_renderer.hpp`) has sphere, box, cone, cylinder primitives from `render/primitives.hpp`; no wedge.
- The sim reads `firingOffset(t, k_throw)` (= `derivedThrowOffset(arm.root, eye_height)`) through `physics/weapon_pose.hpp` `throwOrigin`. `src/unbound/physics/kernel_identity_test.cc` pins `k_kernel_identity_hash`; a plan that changes sim behaviour may re-pin it, naming the change in the commit.
- ISSUES "Utility-arm-rig leftovers" (f) (the heavy's right shoulder is a clump of roots) and "Suit-body-model leftovers" (e) ("thrusters read bolted on") are touched by this plan; neither is closed by it alone (the art critic judges).

## Design

### Pack

New `BodyProportions` field `MilliMeterI32 backpack_bottom_half_right` (the bottom face's half width); `backpack_half.right` is now the top face's half width (the widest), and stays the box's `right` extent everywhere a box is used.

| suit | `backpack_half` (right, forward, up) | `backpack_bottom_half_right` | today |
|---|---|---|---|
| light | (140, 35, 190) | 110 | (110, 70, 190) |
| medium | (215, 50, 220) | 170 | (170, 100, 220) |
| heavy | (300, 65, 250) | 240 | (240, 130, 250) |

Source: developer 2026-09-29: depth halved, top = 5/4 of today's half width rounded to 5 mm, bottom = today's.

`BodyLandmarks` gains `backpack_rear = backpack_forward - backpack_half.forward` (the rear face plane). Because the depth is exactly halved, `backpack_rear` equals today's `backpack_forward` on every suit, so the arm roots and the rests (both keyed to it below) stay where they are.

`BodyPart` gains `MilliMeterI32 taper_bottom_half_right` (default 0). For a `k_box` part: 0 is a plain box; `> 0` means the drawn solid narrows linearly from `half_extents.right` at its top face to this half width at its bottom face (a symmetric trapezoid prism, extruded along `forward`), always inside the box. Only the backpack sets it (`= backpack_bottom_half_right`). No new `BodyPartShape`: every clearance, collision and 2D consumer keeps treating the part as its box.

`BodyPartPose` gains `Length taper_bottom_half_right` (copied for a box; zero otherwise).

3D draw (`addBodyPart`, box case): when `taper_bottom_half_right > 0`, draw a central `addOrientedBox` of half extents `(taper, y, z)` plus one `addOrientedWedge` per side filling the slant: half extents `((x - taper)/2, y, z)`, centre `box.center ± box.right * (taper + (x - taper)/2)`, basis `(forward, ±right, up)`, where the wedge's vertical face is on its `-right` side (see `addOrientedWedge`). Otherwise `addOrientedBox` as today.

New primitive: `buildWedgeMesh` (`render/primitives.hpp`) and `EntityRenderer::addOrientedWedge` (opaque; handedness handled like `addOrientedBox`, by negating `forward`, which leaves a prism symmetric in `z` unchanged).

### Nozzles

`ThrusterFlames` keeps its fields with new meaning: `back` = nozzles in the back row, `shoulder` = nozzles per shoulder column, `boot` = flames per boot ring (unchanged). Values unchanged (light {2,1,0}, medium {4,1,1}, heavy {4,2,4}). Every back and shoulder nozzle has `flames = 1`; boots keep `flames = flames.boot`. So the flame sum stays `2 * thruster_count`.

`k_max_thrusters = 10` (heavy: 4 + 2 + 2 + 2).

`derivedThrusters(p, flames)`, with `L = bodyLandmarks(p)`, `bw = backpack_bottom_half_right`, `tw = backpack_half.right`, all pure integer arithmetic (`/` truncates toward zero). Order: back row left to right, left shoulder column top to bottom, right shoulder column top to bottom, left boot, right boot, then zero entries.
- Back row, `n = flames.back`: spacing `d = 2 * bw / (n + 1)`, radius `r_b = d * 4 / 5`, centre `i` (`i = 0..n-1`) at `(d * (2i - (n - 1)) / 2, L.backpack_rear, L.backpack_bottom)`, side `k_none`. Mirror-symmetric, spacing `d >= r_b` (draft: "at least 1 radius between centers"), the row inside the bottom face (`|right| + r_b <= bw`).
- Shoulder columns, `m = flames.shoulder`: radius `r_s = min(shoulder_joint_radius * 4 / 5, tw / 3)`; right column centre `j` (`j = 0..m-1`) at `(tw - r_s, L.backpack_rear, L.backpack_top - r_s - j * r_s)`, side `k_right`; the left column is its `mirroredAcrossRight`, side `k_left`. Spacing `r_s` (exactly one radius). Inside the top corners of the pack's outline seen from behind.
- Boots: unchanged (`(±hip_half_width, -leg_radius, (knee_up + ankle_up)/2)`, `leg_radius * 4 / 5`, `flames.boot`, `k_down`).
- `thruster_entries = flames.back + 2 * flames.shoulder + (flames.boot > 0 ? 2 : 0)`: light 4, medium 8, heavy 10.

Resulting numbers (for the reviewer; tests assert the rules, not these): back radius / centres light 58 / ±36, medium 54 / ±34, ±102, heavy 76 / ±48, ±144; shoulder radius / centre right light 46 / 94, medium 71 / 144, heavy 100 / 200 (heavy second nozzle 100 mm lower).

`addThrusters` needs no code change: it iterates the entries, and a one-flame entry draws one cone on its axis.

### Roots

- `derivedArmRoot(p, capacity) = (capacity.large > 0 ? backpack_half.right / 4 : 0, L.backpack_rear, L.backpack_top)`. The heavy's `tw/4 = 75` keeps the root sphere clear of the top shoulder nozzle (centre distance about 160 mm against 38 + 100 mm radii). `backpack_rear` is today's root `forward` on every suit, so the root moves only on the heavy (150 → 75 mm right).
- Large arm root: `(-(backpack_half.right / 4), L.backpack_rear, L.backpack_top)` (the utility root mirrored).
- Pair roots: `(backpackHalfRightAt(p, u), L.backpack_forward, u)` with `u = L.backpack_bottom + backpack_half.up * 2 / 3` (small) and `* 4 / 3` (medium); `backpackHalfRightAt` below.
- Pair radii: small `arm_radius / 4`, medium `arm_radius * 3 / 10` (draft "a bit thinner": 3/4 of `/3` and `2/5`): light 12; medium 18, 22; heavy 26, 31.

### Utility arm

- `k_utility_arm_segment_lengths = {200, 200, 400}` (draft "20/20/40" cm). The large arm is its first two segments (200/200, draft "heavy-slot arm is also 20/20").
- `k_arm_release_offset = (round(400 sin 20°), 400, round(400 cos 20°)) = (137, 400, 376)`: segments 1+2 (400 mm) leaning 20° right, segment 3 (400 mm) ahead, the same construction as today. `firing[k_throw]` follows through `derivedThrowOffset`. **This moves the sim's throw origin**; `k_kernel_identity_hash` may change, and the coder re-pins it in the commit that changes the lengths, naming "throw origin moved by the 200/200/400 utility arm".
- `armPose`'s release reach sentence becomes: "`|throwOrigin - R|` is at most `|eye - R| + |firingOffset(suit, k_throw)|`, under 700 mm on every suit, so within `l1 + l2 + l3` (800 mm) for every aim". Planner estimate: light 573, medium 594, heavy 688 mm. The coder confirms the bound with the same throwaway computation; if any suit exceeds 750 mm, stop and report (the reach contract would break).

### Re-derived constants

- `idle_hang_back`: the smallest multiple of 5° in [0, 90] satisfying today's `ArmGeometry::idle_hang_back` rule (text unchanged), computed with a throwaway probe after the pack and length changes. Record the three values in `k_suit_geometries`' Sources paragraph with the date.
- Pair segment lengths: the smallest multiple of 10 mm, at least 120 mm, satisfying today's documented reach rule (the Sources paragraph of `k_suit_geometries`), recomputed the same way and recorded the same way; the medium pair still longer than the small one.
- If a rule has no solution in its range for some suit, stop and report the suit and the failing clause. Do not widen a range or relax a rule.

### Segments to joint centres

`addArmSegment` (3D) and its 2D twin (`renderer.cpp` ~1254) lose their trims: every segment is a cylinder of `segment_radius` from `joint[i]` to `joint[i+1]` exactly. The joint and hand spheres are drawn as today. The `addArm`/`addCarrierArms` Doxygen (entity_effects.hpp) and the 2D comment block lose "trimmed ...".

### Dependencies

No new edge. `render:common` (primitives), `render:backend_3d` (entity_renderer, entity_effects), `pose` and `//unbound/modelling:suit` change inside their packages.

### Public API sketch

`unbound/modelling/suit/body.hpp`:

```cpp
/// \brief ... (existing text) ... `backpack_half` is the backpack's box: `right` its TOP face's
///   half width (the widest), `forward` half its depth, `up` half its height;
///   `backpack_bottom_half_right` its bottom face's half width (`<= backpack_half.right`): the
///   drawn pack is a trapezoid in the back view, narrowing linearly from top to bottom.
struct BodyProportions { /* ...existing fields... */ MilliMeterI32 backpack_bottom_half_right; };

/// \brief ... (existing text) ... `taper_bottom_half_right`: box only; 0 for a plain box; when
///   positive, the drawn solid narrows linearly along `up` from `half_extents.right` at the top
///   face to this half width at the bottom face (symmetric about the part's own `right == 0`
///   plane, extruded along `forward`); it always lies inside the box, which every clearance and
///   collision consumer keeps using. Zero for every other shape.
struct BodyPart { /* ...existing fields... */ MilliMeterI32 taper_bottom_half_right; };

/// \brief ... (existing landmarks) ... `backpack_rear = backpack_forward - backpack_half.forward`:
///   the rear face plane.
struct BodyLandmarks { /* ...existing fields... */ MilliMeterI32 backpack_rear; };

/// \brief The drawn backpack's half width at height `up` (body frame, above the feet):
///   `bottom + (top - bottom) * (clamp(up, L.backpack_bottom, L.backpack_top) - L.backpack_bottom)
///   / (2 * backpack_half.up)` with `top = backpack_half.right`, `bottom =
///   backpack_bottom_half_right`, `L = bodyLandmarks(p)`. So `bottom` at and below the bottom face,
///   `top` at and above the top face, linear in between, never outside [bottom, top]. Pure integer
///   arithmetic (`/` truncates toward zero).
/// \pre `backpack_half.up > 0`; `backpack_bottom_half_right <= backpack_half.right`.
[[nodiscard]] constexpr MilliMeterI32 backpackHalfRightAt(BodyProportions const& p,
                                                          MilliMeterI32 up);
```

`buildBody` Doxygen, backpack line: "box at `(0, L.backpack_forward, L.chest_center_up)`, half `backpack_half`, `taper_bottom_half_right = backpack_bottom_half_right`". Every other part: `taper_bottom_half_right == 0`.

`unbound/modelling/suit/suit_geometry.hpp`: `derivedThrusters`, `derivedArmRoot`, `derivedCarrierArms` Doxygen replaced by the rules in Design ("Nozzles", "Roots"), `k_max_thrusters = 10`, `ThrusterFlames` and `SuitGeometry::thrusters` docs as in Design. The `k_suit_geometries` static_assert list changes:
- "The first thruster has `side == k_none`" becomes: the first `flames.back` entries are `k_none` with `center.forward < 0`, one flame each, mirror-symmetric as a set (`mirroredAcrossRight` of each is in the set), consecutive centres at least one radius apart, each inside the bottom face (`|right| + radius <= backpack_bottom_half_right`); then `flames.shoulder` `k_left` entries and `flames.shoulder` `k_right` entries, the right column entry `j` the `mirroredAcrossRight` of the left column entry `j`, one flame each, consecutive centres exactly one radius apart vertically, each within the top face's half width (`|right| + radius <= backpack_half.right`) and its top at or below `backpack_top`; then, iff `flames.boot > 0`, the two boots as today.
- `thruster_entries` = `flames.back + 2 * flames.shoulder + (flames.boot > 0 ? 2 : 0)`, at most `k_max_thrusters`.
- Every row: `0 < backpack_bottom_half_right <= backpack_half.right`.
- Attachments: `arm.root == (large ? backpack_half.right / 4 : 0, backpack_rear, backpack_top)`; large root the mirror of that; pair roots on the slanted sides at `backpackHalfRightAt`; the back row's centres at `up == backpack_bottom`, `forward == backpack_rear`.
- The utility root sphere (`segment_radius * k_arm_root_joint_radius_scale`, pose) is not in modelling; the "root clears the shoulder nozzle" fact is a test in pose (see Test contract), not a static_assert.

`src/unbound/pose/body_pose.hpp`:

```cpp
/// \brief ... (existing) ... `taper_bottom_half_right`: the part's own (`BodyPart`), as a length,
///   for a box; zero otherwise.
struct BodyPartPose { /* ...existing fields... */ Length taper_bottom_half_right{}; };
```

`bodyPartPoses` Doxygen adds: "A box also copies `taper_bottom_half_right`." `posedBodyPartPoses` keeps it.

`src/unbound/render/primitives.hpp`:

```cpp
/// \brief A right triangular prism filling the box `[-hx, hx] x [-hy, hy] x [-hz, hz]` (x right,
///   y up, z forward): its cross-section in every `z` plane is the triangle `(-hx, -hy)`, `(-hx,
///   +hy)`, `(+hx, +hy)` -- full width at the top face `y = +hy`, zero width at the bottom edge
///   `x = -hx, y = -hy`, the vertical face at `x = -hx`, the slanted face from the bottom edge to
///   the top face's `+x` edge. Hard edges (each face its own vertices and one outward normal),
///   outward CCW winding. Closed form: 5 faces, `vertices = 18` (two triangles of 3, three quads
///   of 4), `triangles = 8` (`indices = 24`).
/// \pre every half extent > 0 -- returns an empty mesh otherwise.
[[nodiscard]] MeshData buildWedgeMesh(float half_width_mm, float half_height_mm,
                                      float half_length_mm);
```

`src/unbound/render/entity_renderer.hpp`:

```cpp
/// \brief Submits an OPAQUE wedge (`buildWedgeMesh`'s prism) at `center_mm` with half extents
///   `half_extents_mm` along (right, up, forward) and that basis (unit, orthogonal). A
///   left-handed basis is corrected by negating `forward` for both matrices (the prism is
///   symmetric in its own `z`, so the solid is unchanged, as with `addOrientedBox`); `right` is
///   never negated, so the vertical face stays on the `-right` side. Any half extent `<= 0` is
///   ignored. Lit like the boxes.
void addOrientedWedge(Vec3 const& center_mm, Vec3 const& half_extents_mm, Vec3 const& forward,
                      Vec3 const& right, Vec3 const& up, SDL_FColor const& color);
```

`src/unbound/render/entity_effects.hpp`: `addArm` and `addCarrierArms` Doxygen say "a cylinder of `segment_radius` from `joint[i]` to `joint[i+1]` (joint centre to joint centre)"; `addSuitBody` says "a box with `taper_bottom_half_right > 0` as a central box of that half width plus a wedge on each side filling the taper".

## Acceptance criteria

1. The three pack rows equal the Design table; `bodyLandmarks(p).backpack_rear` equals the pre-plan `backpack_forward` on every suit.
2. For every suit, `suitThrusters(t)` has `thruster_entries` entries in the documented order; the flame sum equals `2 * describe(t).thruster_count`; every back nozzle lies in the bottom face (`|right| + r <= backpack_bottom_half_right`), every shoulder nozzle within the top face's half width with its top at or below `backpack_top`; consecutive back nozzles are at least one radius apart; each shoulder column's consecutive nozzles exactly one radius apart; boots unchanged from before the plan.
3. For every suit, the utility root is `(large ? tw/4 : 0, backpack_rear, backpack_top)`; on the heavy the large root is its mirror, and the root joint sphere (`k_utility_arm_segment_radius * k_arm_root_joint_radius_scale`) does not intersect any shoulder nozzle sphere.
4. For every suit with pairs, each pair root's `right` equals `backpackHalfRightAt(p, root.up)`; small radius `arm_radius / 4`, medium `arm_radius * 3 / 10`; small strictly thinner than medium when both exist.
5. `k_utility_arm_segment_lengths == {200, 200, 400}`; the large arm's segment length equals its first entry; `k_arm_release_offset` follows the documented construction from the lengths.
6. `idle_hang_back` and the pair segment lengths satisfy their documented rules and are minimal under them (the throwaway probe's result is recorded in the Sources paragraph); every existing pose clearance test (`carrier_arm_pose_test`, `carrier_rest_clearance_test`, `weapon_clearance_test`, `arm_rig_test`, `arm_pose_test`, `human_arm_pose_test`, `flag_pose_test`) passes without relaxing a bound.
7. `armPose`'s release-reach sentence states the new bound, and the release hand reaches `throwOrigin` within 1e-6 mm on every suit at pitches -45..+45° (existing test).
8. `buildWedgeMesh` and `addOrientedWedge` exist as sketched; `primitives_test` covers the mesh.
9. In 3D the backpack is drawn as a trapezoid (central box + two wedges) on every suit; the 2D view draws it as before.
10. Every arm segment in both backends runs from joint centre to joint centre (no gap between a segment and its joint sphere, in any view).
11. `bazel test //...` green; `k_kernel_identity_hash` changed only if the throw-origin change causes it, re-pinned in the commit that changes the lengths, with that reason; `scripts/dependency-graph.sh --check` passes.

## Test contract

Tests from the public headers. Assert relations and the documented rules, never the literal table values beyond the Design table's pack row (which is the documented contract) and `{200, 200, 400}` (the draft's number).

`backpackHalfRightAt`: classes: below the bottom face → `backpack_bottom_half_right`; above the top face → `backpack_half.right`; at the two faces exactly; the midpoint → the mean (within 1 mm truncation); monotone non-decreasing in `up` over a sweep. A proportions value with `bottom == top` → constant. Precondition violation (`bottom > top`, `half.up == 0`): undefined, not tested.

`buildBody`: the backpack part's `taper_bottom_half_right == backpack_bottom_half_right`; every other part's is 0; the backpack box is unchanged in shape convention (`k_box`, `half_extents == backpack_half`).

`derivedThrusters` / `suitThrusters` (per suit, and on a synthetic `BodyProportions` + `ThrusterFlames{3, 2, 0}` to cover an odd row and a column): entry count and order; sides; mirror symmetry of the row as a set and of the columns entry by entry; spacing relations (row `>= radius`, column `== radius`); containment in the bottom face / top face as in criterion 2; one flame per back and shoulder nozzle; boots equal to the pre-plan rule; zero entries past `thruster_entries`.

`derivedArmRoot` / `derivedCarrierArms`: the root formulas above for `capacity.large` 0 and > 0; the large root is the utility root's `mirroredAcrossRight`; pair roots on `backpackHalfRightAt`; radii by the formulas; pair presence by capacity as today.

`pose` (a new case in `arm_rig_test` or `body_pose_test`): on the heavy, the root joint sphere and every shoulder nozzle sphere (centres through `detail::bodyPoint` at yaw 0) are disjoint.

`bodyPartPoses`: a box's `taper_bottom_half_right` is copied; other shapes zero.

`buildWedgeMesh`: vertex and index counts per the closed form; every vertex inside the box; each face's normal is outward (dot with face centroid minus the prism centroid > 0); the top face spans `x` in `[-hx, hx]` at `y = hy` and the bottom is the single edge `x = -hx, y = -hy`; an extent `<= 0` gives an empty mesh.

Existing tests that pin literals the plan changes (e.g. `suit_geometry_test.cc` lines ~445-462 pin 250/250/500, 35 and the 500-based release offset; ~399/416 pin `backpack_half.right / 2`): replace them with the relations above (lengths `== {200, 200, 400}` stays, being the draft's number; the release offset as the construction from the lengths).

Smoke scenario: `scene_viewer` for the art critic, per suit, at 1920x1080: back view idle (`--agent <suit>` default loadout), side view idle, back view jetting straight up (every back and shoulder nozzle flames), third person throw with a grenade arm. No automated smoke beyond `bazel test //...`: the drawn change has no unit-testable seam beyond the primitives (`EntityRenderer` has none, ISSUES "Weapon-box follow-ups" (c)).

Do not test: the resulting nozzle radii and centres in mm, the re-derived `idle_hang_back` and pair length values, colours, cone counts per frame.

## Playtest steps

`./play`, local, 3D, third person port 1 (Z), each suit in turn via the loadout screen (N), default loadout.

1. **Pack shape.** Stand still, orbit to the back (free third-person camera or the side view X then Z). Correct: a flat pack, clearly thinner than the torso's depth, broader at the shoulders than at the waist, nozzles along its bottom edge (light 2, medium 4, heavy 4) and in both top corners (heavy: 2 stacked per corner). Wrong: a thick crate, shoulder nozzles still outside the shoulders, nozzles floating off the pack. Over-corrected: the pack wider than the chest from behind.
2. **Jetting.** Jet straight up (right mouse), then sideways. Correct: every back nozzle flames; the shoulder nozzle on the side you thrust toward goes out, the other flames, as before. Wrong: a ring of flames from one back sphere (not split), or flames from the old shoulder positions.
3. **Arms.** Look at the utility arm and, on the medium and heavy, the carrier arms at rest. Correct: segments run into the joint balls without a visible notch; the utility arm is visibly shorter than before (its hanging segment ends around the lower back instead of the thighs); carrier arms thinner. The heavy's two arm roots on top of the pack sit closer to the middle, clear of the shoulder nozzles.
4. **Throw.** Throw a grenade (F, hold then release) standing and looking level, then 45° down. Correct: the grenade leaves from the hand at the end of the swing, closer to the body than before, on every suit. Wrong: the grenade appears away from the hand, or inside the head.
5. **2D.** Side view (X): the pack draws as a thin box behind the torso; arms and nozzles are drawn as spheres and bars without gaps at the joints.

## Sequencing

Each step builds and passes `bazel test //...` on its own.

1. `buildWedgeMesh` + `primitives_test`; `EntityRenderer::addOrientedWedge` (mesh uploaded like the box mesh). Unused.
2. `BodyPart::taper_bottom_half_right` (default 0), `BodyPartPose::taper_bottom_half_right`, the copy in `bodyPartPoses`, the 3D tapered draw in `addBodyPart`. Nothing sets a taper yet, so the picture is unchanged.
3. Segment cylinders to joint centres in both backends (render only).
4. Modelling pack and nozzles: `backpack_bottom_half_right`, the new pack rows, `backpack_rear`, `backpackHalfRightAt`, `buildBody` taper, `derivedThrusters`, `k_max_thrusters`, `derivedArmRoot`, large and pair roots, pair radii; the static_asserts; re-derive `idle_hang_back` and the pair lengths with the lengths still 250/250/500; update modelling and pose tests. The arm roots stay put on light and medium, so `firing[k_throw]` moves only on the heavy (the root 75 mm left); re-pin the kernel hash here if it changes.
5. Arm lengths 200/200/400, `k_arm_release_offset`, the `armPose` reach sentence; re-derive `idle_hang_back` and the pair lengths again; tests; kernel hash re-pin if it changes.

Parallel: touches `unbound/modelling/suit`, `src/unbound/pose` (docs and tests mostly), `render/primitives`, `render/entity_renderer`, `render/entity_effects`, `render/renderer.cpp`. Not parallel with PLAN-weapon-models (both edit pose clearance tests and suit_geometry Sources) or PLAN-weapon-stow-and-equip. Parallel with PLAN-dev-time-scale except for `renderer3d_impl.cpp` (not touched here).

## Out of scope / follow-ups

- The hanging idle with a tilting first segment: PLAN-weapon-stow-and-equip.
- A pose-level "pack as trapezoid" clearance test (every consumer uses the box, which is conservative).
- Nozzle flames still pass through limbs (ISSUES "Suit-body-model leftovers" (a), accepted).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer table, draft, or a stated rule).
- [x] No new dependency edge; no include cycle.
- [x] Simulation invariants hold: `stepWorld` unchanged; the throw origin moves through modelling data (a sim-behaviour change, hash re-pin allowed and named).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
