# PLAN-sidearm-models: a round-barrelled light pistol with a magazine, a square revolver with a drum

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/sidearm-improvements.md ("light pistol may get a bit smaller in all dimensions (except the grip, that stays) and gets a round muzzle, heavy pistol remains square"; "light pistol: box magazine in the grip, peeking out"; "heavy pistol has a cylindrical magazine (size enough to hold 6 bullets ...) => like a classic revolver drum")
Concept sources: guidance/unbound - weapons - public summary.csv rows "light pistol,"small fast projectile, high rof, medium magazine"" and "heavy pistol,"heavy fast projectile, medium rof, small magazine""; no deviation or under-playtest file touches them. Runway: docs/plans/PLAN-RUNWAY-sidearms.md (piece SA-5, decisions 3, 6, 16, 17).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Both pistols stop being plain bars. The light pistol gets a square receiver, a round barrel with a dark bore, and a box magazine that sticks out under the grip. The revolver gets a square frame with a six-chamber drum bulging out of its sides and a square barrel on the top chamber's line. The sizes are the envelopes `PLAN-sidearm-envelopes.md` set, so the two side arms read apart at a glance, in third person and first person, from each other and from the shotgun and the folded wrist crossbow.

## Scope

- In:
  - Part tables for `k_pistol` (3 parts) and `k_revolver` (12 parts) in `weaponParts`, built from named constants inside their envelopes.
  - `WeaponPart::dark` and `WeaponPartPose::dark`: a part drawn as an opening (bore, chamber), darker in 3D and left out in 2D.
  - The seated pistol magazine: `weaponMagazineBox(type, carrier)`, appended by `weaponPartPoses` after the trigger box. Not drawn while the loose reload magazine is (`withoutSeatedMagazine`).
  - `k_pistol_magazine_half_extents` becomes the seated magazine's size (longer than the grip), and `k_pistol_magazine_seat_drop` is new. The reload's seat point (`pistolMagazineCenter`, `pistolMagazinePose`, the left-hand fallback in `human_arm_pose.cpp`) moves to the seated magazine's centre, so the loose magazine starts and ends where the seated one sits.
  - Renderers: dark parts in `addWeaponPart` (3D) and `drawWeaponPartRect` (2D); `addWeaponBoxes` and `drawWeaponBoxes` hide the seated magazine during a pistol reload.
  - Side-arm entries of `k_hold_cover_residuals` regenerated.
  - Existing tests that pin "the pistol has no parts", "the last part is the trigger", the part counts and the magazine seat: updated (list under Sequencing).
- Issue items this plan answers; the orchestrator updates the issue files:
  - ISSUE 26-09-29-03 (d): the pistol is no longer a plain bar.
  - nit 26-11-14-12, first item: the light's pistol is no longer a flat slab.
  - ISSUE 26-11-04-04 (c): pistol and shotgun now differ in length and silhouette, and the folded wrist crossbow no longer looks like the holstered pistol. The shared colour of pistol and shotgun remains, so (c) narrows to the colour.
- Out:
  - The drum turning per shot; the revolver's drum reload, and a longer magazine path for the pistol (`PLAN-sidearm-reloads.md`, SA-7). The revolver keeps SA-1b's placeholder magazine during its reload.
  - Bores or chambers on any other weapon; colours (the heavy bullet's tracer, ISSUE 26-11-28-06); hold rows (SA-4); the ring link (SA-6).
  - Envelopes, muzzles and trigger boxes: unchanged from `PLAN-sidearm-envelopes.md`.

## Current state

This plan needs `PLAN-sidearm-envelopes.md` (SA-2) merged; everything below is as of that merge.

- `unbound/modelling/weapon/weapon_part.hpp` (target `//unbound/modelling:weapon`): `struct WeaponPart { shape, offset, half_extents, spins, spin_axis_offset, roll, folds, breaks, corner_radius }`; `WeaponPartShape { k_box, k_cylinder, k_frustum, k_rounded_box }`. A cylinder's axis is `forward`, `half_extents = (radius, half_length, radius)` (right, forward, up).
- `unbound/modelling/weapon/weapon_geometry.hpp` (same target, 624 dependents):
  - `weaponParts(type)` returns `{}` for both pistols, which `weaponPartPoses` draws as one box equal to the envelope. The `\detail` lists the non-empty families and the "every part lies inside the envelope" rule (per axis for a part with `spins == false`, `roll == 0`).
  - Part tables live in `namespace detail` (for example `k_ball_launcher_parts`, `chaingunParts` with `roundedMm`/`constexprSin`/`constexprCos` for ring offsets). The bound is `k_weapon_part_max = 13`.
  - From SA-2:
    - `k_pistol_half_extents` (20, 100, 20).
    - `k_revolver_chamber_gap` 2, `k_revolver_drum_wall` 3.
    - `k_revolver_chamber_ring_radius` = 26, `k_revolver_drum_radius` = 41.
    - Revolver envelope (41, 115, 43); revolver muzzle `(0, 115, 26)` (right, forward, up), pistol muzzle `(0, 100, 0)`.
  - `weaponTriggerBox(type, carrier)`: half extents `k_weapon_trigger_half_extents` (15, 25, 40), engaged on hand-held carriers. Offset: pistol (0, -66, -60), revolver (0, -76, -83).
  - `k_pistol_magazine_half_extents` (10, 20, 30), static_asserted to fit inside the trigger box.
  - `weaponBoreHalfExtents(type)` = drawn round radius + `k_weapon_bore_wall` = 17 for both pistols.
  - `drawnRoundRadius(k_pistol) == drawnRoundRadius(k_revolver) == k_bullet_draw_radius` = 12 (`round_size.hpp`, `weapon::isBullet`).
- `src/unbound/animation/weapon_motion.hpp` (target `//src/unbound/animation:weapon`, 134 dependents):
  - `struct WeaponPartPose { shape, pose, corner_radius }`.
  - `struct WeaponPartPoses { std::array<WeaponPartPose, k_weapon_part_max + 1> parts; count }`.
  - `weaponPartPoses(envelope, type, spin, fold, break, carrier)` poses the parts, then appends the trigger box or the rail as the last part (`append_underside`).
  - `pistolMagazinePose(state, aim, now, motion, presentation)`: the loose magazine while `reloadMotion` is `k_pistol_magazine` with `p < 0.8`. Before 0.2 it slides from `triggerGripPoint(held, weapon)` down by `travel`; from 0.2 it is ahead of the left fist.
- `src/unbound/animation/reload_hand.cpp` `detail::pistolMagazineCenter(box, weapon, p)`: the seat is `triggerGripPoint(box, weapon)`. `src/unbound/animation/human_arm_pose.cpp` (reload branch, near line 492) falls back to `triggerGripPoint(reload_held, ...)` as the left hand's reload target when the magazine is seated.
- Readers of `weaponPartPoses`: the hold search and cover (`tools/arm_layout/hold_search.cpp`, `animation/view_cover.cpp`), the held-arm checks (`animation/held_arm_model.cpp` `gunBoxes`, arm-vs-gun for upper arm, elbow, forearm only), carry layouts (`animation/arm_layout.cpp`, `tools/arm_layout/carry_probe.cpp`), course props (`render/course_prop.cpp`), and both renderers.
  - The simulation reads no part of the pistol or revolver: their muzzles come from the envelope rule.
- `src/unbound/render/entity_effects.cpp`:
  - `addWeaponPart(renderer, part, color)` draws by shape, called from `addWeaponBoxes`, the course-prop gun and the arm weapons.
  - `addWeaponBoxes` draws every slot's `drawnWeaponParts` in `color_for_weapon(weapon)`, then `pistolMagazinePose` in the current weapon's colour.
  - `scaledRgb(c, s)` scales RGB.
- `src/unbound/render/renderer.cpp` `drawWeaponPartRect` (2D: every part as the rect of its pose) and `drawWeaponBoxes` (the 2D counterpart of `addWeaponBoxes`, including the loose magazine).
- `src/unbound/render/entity_visual_tuning.hpp` (target `:entity_visual_tuning`, 74 dependents) holds render tuning such as `k_arm_darken_scale`.

## Design

### Shapes

Weapon frame (right, forward, up), envelope centre at the origin. `E` is the envelope, `b = weaponBoreHalfExtents(type).right` (17), `r = drawnRoundRadius(type)` (12), `R = k_revolver_chamber_ring_radius` (26), `D = k_revolver_drum_radius` (41).

**Light pistol** (E = (20, 100, 20)), parts in this order:

| # | Part | Shape | Offset | Half extents | Dark |
|---|---|---|---|---|---|
| 0 | receiver | box | (0, -E.f + Rh, 0) = (0, -45, 0) | (E.r, Rh, E.u) = (20, 55, 20) | no |
| 1 | barrel | cylinder | (0, E.f - k_weapon_bore_relief - Bh, 0) = (0, 49, 0) | (b, Bh, b) = (17, 50, 17) | no |
| 2 | bore | cylinder | (0, E.f - M, 0) = (0, 95, 0) | (r, M, r) = (12, 5, 12) | yes |

`Rh = k_pistol_receiver_half_length` 55, `Bh = k_pistol_barrel_half_length` 50, `M = k_weapon_bore_mark_half_length` 5, `k_weapon_bore_relief` 1.
- The receiver spans forward -100..10 and covers the trigger box (-91..-41).
- The barrel spans -1..99, so it reaches 11 mm into the receiver.
- The bore spans 90..100 and stands 1 mm proud of the barrel's front face, ending on the muzzle plane: a dark disc on a round muzzle.

**Revolver** (E = (41, 115, 43)). `W = k_revolver_frame_half_width` 20, `Fh = k_revolver_rear_half_length` 32, `Dh = k_revolver_drum_half_length` 30, `S = k_revolver_strap_half_thickness` 4. Drum centre `f = -E.f + 2 Fh + Dh` = -21. Parts in this order:

| # | Part | Shape | Offset | Half extents | Dark |
|---|---|---|---|---|---|
| 0 | rear frame | box | (0, -E.f + Fh, 0) = (0, -83, 0) | (W, Fh, E.u) = (20, 32, 43) | no |
| 1 | top strap | box | (0, f, E.u - S) = (0, -21, 39) | (W, Dh, S) = (20, 30, 4) | no |
| 2 | bottom strap | box | (0, f, -(E.u - S)) = (0, -21, -39) | (20, 30, 4) | no |
| 3 | barrel | box | (0, (a + c) / 2, R) = (0, 61, 26) | (b, (c - a) / 2, b) = (17, 53, 17) | no |
| 4 | bore | cylinder | (0, E.f - M, R) = (0, 110, 26) | (r, M, r) = (12, 5, 12) | yes |
| 5 | drum | cylinder | (0, f, 0) = (0, -21, 0) | (D, Dh, D) = (41, 30, 41) | no |
| 6..11 | chambers k = 0..5 | cylinder | (roundedMm(-R sin(k pi/3)), f, roundedMm(R cos(k pi/3))) = (0, 26), (-23, 13), (-23, -13), (0, -26), (23, -13), (23, 13) | (r, Dh + k_weapon_bore_relief, r) = (12, 31, 12) | yes |

The barrel's rear `a = f + Dh - k_weapon_bore_relief` = 8 overlaps the drum by 1 mm; its front `c = E.f - k_weapon_bore_relief` = 114.

How it reads:
- The rear frame is the square body over the grip: it spans forward -115..-51 and covers the trigger box (-101..-51).
- The drum sits directly in front of it (-51..9). The frame is 40 mm wide and the drum 82 mm, so the drum bulges 21 mm out of each side.
- Seen from the side, the drum's curve covers the frame face for |up| < sqrt(41² - 20²) ≈ 35.8 mm. The straps (up 35..43) close the frame above and below it, so the drum sits in a square hole.
- The chambers stand 1 mm proud of both drum faces. The top one continues into the barrel (covered by it); the five others show as dark discs on the drum's front face.
- The square barrel runs along the top chamber's line and ends on the muzzle plane with a dark round bore.
- Every part lies inside E per axis:
  - chamber outer edge `R + r` = 38 ≤ D = 41 (the drum wall);
  - chamber lateral extent 23 + 12 = 35 ≤ 41;
  - barrel top `R + b` = 43 = E.u;
  - chamber length -52..10 within ±115;
  - 12 parts ≤ `k_weapon_part_max` 13.

**Seated magazine** (light pistol only):
- Half extents `k_pistol_magazine_half_extents` = (10, 20, 63). It is centred under the trigger box in right and forward, its top face on the trigger box's top face (the grip box's bottom face).
- So `k_pistol_magazine_seat_drop = k_pistol_magazine_half_extents.up - k_weapon_trigger_half_extents.up` = 23. The magazine's centre is 23 mm below the trigger box centre, and it reaches `2 * 23 = 46` mm below the grip's bottom.
- The peek comes from probe `sidearm-models-1` (below), by the rule fixed before the run: the deepest fist overhang over the three suits plus 15 mm, rounded up to 5 mm, gives 45; the magazine's half height must be whole mm, so the peek is the next even value, 46.
- It is narrower than the grip (10 < 15 right, 20 < 25 forward), so where the fingers wrap the grip the magazine stays inside it.

**Dark parts:**
- 3D: drawn in `scaledRgb(color, k_weapon_part_dark_scale)`, with `k_weapon_part_dark_scale = 0.3` (engineering: reads as a hole and keeps the gun's hue).
- 2D: not drawn. The 2D view draws every part as a filled rect; an opening's rect lies inside the solid that holds it, and drawing it would paint stripes across the drum.
- Every checker (cover, held-arm, layouts) treats a dark part like any other solid. Each lies inside or 1 mm proud of a solid part, so the checks see no new volume.

**Reload:**
- While `pistolMagazinePose` is engaged (the loose magazine is drawn), the seated magazine of the current slot is not drawn (`withoutSeatedMagazine`). So a magazine is never drawn twice, and from 0.8 on the seated one is back.
- The loose magazine's seat moves to the seated magazine's centre (`triggerGripPoint - up * k_pistol_magazine_seat_drop`). At `p = 0` and from 0.8 on, the loose and seated magazines coincide.
- The revolver's reload placeholder uses the same seat rule with its own trigger box. It has no seated magazine, so nothing is hidden for it (SA-7 replaces it).

### Probe results

`generated/probe/sidearm-models-1/` (BASE `6b935bd`, no fixes, the brief's static_asserts compiled). The control tree C was BASE plus SA-2's envelopes and revolver muzzle (`probe-C.patch`); P was C plus this plan's parts, dark flag, seated magazine with peek 40 (half height 60, drop 20) and the seat move (`probe-P.patch`). Sanity: on BASE `hold_search_test` and `hand_pose_test` pass.

- Fist overhang below the trigger box's bottom (right hand gripping the pistol, pitches -60..60, identical at every pitch):
  - light 11 mm;
  - medium 20 mm;
  - heavy 29 mm.
  
  In every row the fist's part below the grip spans the magazine's footprint (forward ±20, right ±10 around the trigger centre). So 46 mm leaves 35 / 26 / 17 mm visible below the fist.
- Side-arm hold report (`search --hold --class side --report`):
  - P vs C: no hard failure on either; no residual inside pitch [-30, 30]; every residual at -89..-60.
  - Light: the revolver's -85 / -80 cover residuals disappear.
  - Medium: revolver -65 cover 0.323 → 0.310, -60 0.315 → 0.307; new pistol -89 gun share 0.007.
  - Heavy: new pistol -75 gun share 0.008; revolver -85 gun 0.004 → 0.001; new revolver -80 gun 0.005.
- `search --suit <s> --steady`: side-arm rows byte-identical on C and P for all three suits. The support intervals do not change.
- Tests failing on P only (all expected changes of this plan; the full list is under Sequencing step 3):
  - `weapon_geometry_test`: 2 tests;
  - `reload_motion_test`: 1 test (the seat moved by the drop);
  - `weapon_motion_test`: 7 tests (counts, the last-part-is-the-trigger rule, the side-arm smoke test's "parts inside the envelope", which the magazine leaves);
  - `hold_search_test`: residuals.
  
  The carry-layout, held-arm, hand and view tests pass on P.
- The probe used peek 40. This plan's 46 lengthens the magazine by 6 mm downward, under the grip, where the arm-vs-gun check (upper arm, elbow, forearm) finds no arm part on P. The coder regenerates the residuals from the final tree.

### Public API sketch

```cpp
// unbound/modelling/weapon/weapon_part.hpp, in struct WeaponPart, after corner_radius:

    /// \brief Whether the part is an opening (a bore or a chamber mouth) drawn darker than the gun:
    ///   the 3D renderer draws it in the weapon colour scaled by `k_weapon_part_dark_scale`, the 2D
    ///   renderer not at all. Every clearance, cover and layout checker treats it as any other
    ///   solid. True only for the light pistol's bore and the revolver's bore and six chambers;
    ///   false for every other part of every weapon.
    bool dark = false;

// unbound/modelling/weapon/weapon_geometry.hpp

/// \brief How far a dark bore or chamber stands proud of the face it opens on, and how far a
///   barrel's front face sits behind the envelope's front face (so the bore ends on the muzzle
///   plane). Engineering: visible, too small to change any check.
inline constexpr MilliMeterI32 k_weapon_bore_relief = 1 * mm;

/// \brief The half length of a dark bore part at a muzzle. Engineering.
inline constexpr MilliMeterI32 k_weapon_bore_mark_half_length = 5 * mm;

/// \brief The light pistol's receiver half length: the receiver covers the rear of the envelope
///   and the trigger box below it. Engineering.
inline constexpr MilliMeterI32 k_pistol_receiver_half_length = 55 * mm;

/// \brief The light pistol's round barrel half length; its front face sits
///   `k_weapon_bore_relief` behind the envelope's front, its rear inside the receiver.
inline constexpr MilliMeterI32 k_pistol_barrel_half_length = 50 * mm;

/// \brief The revolver frame's half width (rear frame and straps); narrower than
///   `k_revolver_drum_radius`, so the drum bulges out of both sides. Engineering.
inline constexpr MilliMeterI32 k_revolver_frame_half_width = 20 * mm;

/// \brief The half length of the revolver's rear frame, behind the drum. Engineering.
inline constexpr MilliMeterI32 k_revolver_rear_half_length = 32 * mm;

/// \brief The half length of the revolver's drum. Engineering.
inline constexpr MilliMeterI32 k_revolver_drum_half_length = 30 * mm;

/// \brief The half thickness of the revolver's straps above and below the drum, flush with the
///   envelope's top and bottom faces. Engineering.
inline constexpr MilliMeterI32 k_revolver_strap_half_thickness = 4 * mm;

/// weaponParts \detail additions (both in the list of non-empty families):
///   - light pistol (`k_pistol`), 3 parts, with `E` its envelope: a receiver box at
///     `(0, -E.forward + k_pistol_receiver_half_length, 0)`, half extents `(E.right,
///     k_pistol_receiver_half_length, E.up)`; a round barrel (`k_cylinder`) on the axis, radius
///     `weaponBoreHalfExtents(k_pistol).right`, half length `k_pistol_barrel_half_length`, front
///     face at `E.forward - k_weapon_bore_relief`; a dark bore cylinder on the axis, radius
///     `drawnRoundRadius(k_pistol)`, half length `k_weapon_bore_mark_half_length`, front face at
///     `E.forward` (on the muzzle).
///   - revolver (`k_revolver`), 12 parts, with `E` its envelope, `R =
///     k_revolver_chamber_ring_radius`, `f = -E.forward + 2 * k_revolver_rear_half_length +
///     k_revolver_drum_half_length` (the drum's centre): a rear frame box behind the drum
///     (`(0, -E.forward + k_revolver_rear_half_length, 0)`, half extents
///     `(k_revolver_frame_half_width, k_revolver_rear_half_length, E.up)`); a top and a bottom
///     strap box over the drum's length at `up = +-(E.up - k_revolver_strap_half_thickness)`, half
///     extents `(k_revolver_frame_half_width, k_revolver_drum_half_length,
///     k_revolver_strap_half_thickness)`; a square barrel box at `up = R`, section half extents
///     `weaponBoreHalfExtents(k_revolver)`, from `f + k_revolver_drum_half_length -
///     k_weapon_bore_relief` to `E.forward - k_weapon_bore_relief`; a dark bore cylinder at `up =
///     R`, radius `drawnRoundRadius(k_revolver)`, half length `k_weapon_bore_mark_half_length`,
///     front face at `E.forward` (on the muzzle); the drum, a cylinder on the envelope axis at
///     `forward = f`, radius `k_revolver_drum_radius`, half length `k_revolver_drum_half_length`;
///     six dark chamber cylinders, radius `drawnRoundRadius(k_revolver)`, half length
///     `k_revolver_drum_half_length + k_weapon_bore_relief` (proud of both drum faces), at
///     `forward = f`, chamber `k` (0..5) at angle `k pi / 3` from `+up` toward `-right` on a ring
///     of radius `R` about the drum axis, offsets rounded to whole mm (the first on the barrel's
///     line).
///   Every part of both lies inside the envelope per axis (no part spins, rolls, folds or breaks).
///   The revolver's drum and its four side chambers reach beyond
///   `k_revolver_frame_half_width` in `right`; every other part of it lies within it.

/// \brief The light pistol's seated magazine (half extents, weapon frame): narrower than the
///   trigger box in `right` and `forward`, and taller, so it fills the grip and sticks out under
///   it (static_asserted). The loose magazine of a reload has the same size.
inline constexpr FrameOffsetMm k_pistol_magazine_half_extents{
    .right = 10 * mm, .forward = 20 * mm, .up = 63 * mm};

/// \brief How far the seated magazine's centre sits below the trigger box's centre:
///   `k_pistol_magazine_half_extents.up - k_weapon_trigger_half_extents.up`, so the magazine's top
///   face is the trigger box's top face and its bottom face lies `2 * k_pistol_magazine_seat_drop`
///   below the trigger box's bottom face.
inline constexpr MilliMeterI32 k_pistol_magazine_seat_drop =
    k_pistol_magazine_half_extents.up - k_weapon_trigger_half_extents.up;
static_assert(k_pistol_magazine_half_extents.right < k_weapon_trigger_half_extents.right &&
                  k_pistol_magazine_half_extents.forward < k_weapon_trigger_half_extents.forward &&
                  k_pistol_magazine_seat_drop > 0 * mm,
              "the magazine is narrower than the grip and sticks out under it");

/// \brief The seated magazine of `type` carried by `carrier`, as a `k_box` part in the weapon
///   frame. Engaged exactly when `type` is `k_pistol` and `weaponTriggerBox(type, carrier)` is
///   engaged (a hand-held carrier: `k_side_arm`, `k_small`, `k_medium`); `nullopt` for every other
///   type (the revolver included) and on every other carrier. When engaged: half extents
///   `k_pistol_magazine_half_extents`, offset `(t.right, t.forward, t.up -
///   k_pistol_magazine_seat_drop)` with `t` the trigger box's offset: centred under the grip in
///   `right` and `forward`, top face on the trigger box's top face. `spins`, `folds`, `breaks`,
///   `dark` false, `roll` 0. Not part of `weaponParts`; it lies outside the envelope, below it.
///   Pure, constexpr.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponMagazineBox(
    weapon::WeaponType type, weapon::WeaponCategoryType carrier);

// src/unbound/animation/weapon_motion.hpp

/// WeaponPartPose gains, after corner_radius:
    /// The part's `WeaponPart::dark`; false for the trigger box, the rail and the magazine.
    bool dark = false;

/// WeaponPartPoses: room for `k_weapon_part_max` parts plus the trigger box or the rail plus the
///   seated magazine (`std::array<WeaponPartPose, k_weapon_part_max + 2>`).

/// weaponPartPoses \detail changes:
///   - every posed part carries its `WeaponPart::dark`;
///   - after the trigger box or rail: when `weaponMagazineBox(type, carrier)` is engaged, one more
///     `k_box` part, the last, posed like the trigger box (centre `envelope.center + right*o.x +
///     up*o.y + forward*o.z` with `o = weaponFrameVec(magazine.offset)`, the envelope's axes,
///     `half_extents = weaponFrameVec(magazine.half_extents)`), whatever `spin_rad`, `fold`,
///     `break_rad`. So the light pistol on a hand-held carrier ends in its trigger box, then its
///     magazine; every other gun still ends in its trigger box or rail.
///   - `count` is `max(1, weaponParts(type).size()) + (trigger or rail engaged ? 1 : 0) +
///     (magazine engaged ? 1 : 0)`, at most `k_weapon_part_max + 2`.

/// \brief `parts` without the seated magazine: when `weaponMagazineBox(type, carrier)` is engaged,
///   `parts` with its last entry dropped (`count - 1`; the entries before it unchanged); `parts`
///   unchanged otherwise. Meant for `weaponPartPoses(..., type, ..., carrier)` or
///   `drawnWeaponParts` of the same `type` and `carrier`, while the loose magazine of a reload is
///   drawn instead. Pure.
/// \pre `parts.count >= 1` when the magazine is engaged (it is the last entry).
[[nodiscard]] inline WeaponPartPoses withoutSeatedMagazine(WeaponPartPoses parts,
                                                           weapon::WeaponType type,
                                                           weapon::WeaponCategoryType carrier);

/// pistolMagazinePose \detail: `S` (the seat the loose magazine slides out of before 0.2) becomes
///   `triggerGripPoint(G, w) - G.up * k_pistol_magazine_seat_drop` with `w` the reloading weapon:
///   for the light pistol the centre of its seated magazine part, so at `p = 0` the loose magazine
///   coincides with the seated one. `half_extents = weaponFrameVec(k_pistol_magazine_half_extents)`
///   as before (now the seated magazine's size). Every other statement unchanged.

// src/unbound/animation/reload_hand.hpp
/// pistolMagazineCenter \detail: `S = triggerGripPoint(box, weapon) - box.up *
///   k_pistol_magazine_seat_drop` (seated: the seated magazine's centre); `O`, `D` and the fifths
///   unchanged.

// src/unbound/animation/human_arm_pose.hpp: the reload paragraph's seated fallback reads
//   `triggerGripPoint(G, w) - G.up * k_pistol_magazine_seat_drop` (the seated magazine's centre).

// src/unbound/render/entity_visual_tuning.hpp
/// \brief The RGB scale of a dark weapon part (`WeaponPart::dark`: a bore or a chamber mouth)
///   against its weapon's colour: dark enough to read as an opening, keeping the gun's hue.
constexpr double k_weapon_part_dark_scale = 0.3;

// src/unbound/render/entity_effects.hpp, addWeaponBoxes \brief additions: a part with `dark`
//   is drawn in `scaledRgb(colour, k_weapon_part_dark_scale)` (in `addWeaponPart`, so the course
//   props and the arm weapons follow); while `pistolMagazinePose` is engaged, the current slot's
//   parts are drawn through `withoutSeatedMagazine` (the loose magazine replaces the seated one).
// src/unbound/render/renderer.cpp: drawWeaponPartRect draws nothing for a `dark` part;
//   drawWeaponBoxes hides the seated magazine as addWeaponBoxes does; its comment says both.
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `modelling/weapon/weapon_part.hpp`, `weapon_geometry.hpp` | `//unbound/modelling:weapon` | 624 |
| `modelling/suit/hold_table.hpp` (residuals) | `//unbound/modelling:suit` hold table | 522 |
| `animation/weapon_motion.hpp` | `//src/unbound/animation:weapon` | 134 |
| `animation/human_arm_pose.hpp` (Doxygen), `reload_hand.hpp` (Doxygen), `.cpp` edits | `//src/unbound/animation:human_arm` | 183 |
| `render/entity_visual_tuning.hpp` | `//src/unbound/render:entity_visual_tuning` | 74 |
| `render/entity_effects.cpp`/`.hpp`, `render/renderer.cpp` | render | rebuilt by the above anyway |

12 production files across three modules (modelling, animation, render). That is at the split limit, and the plan stays one piece on purpose:
- The render edits are three small functions.
- Split off, they would leave `main` drawing the dark chambers as stripes in 2D and the magazine twice during a reload.
- The art pair judges the look only with them in.

The shared header (`weapon_geometry.hpp`, 624 dependents) changes in one step of its own (step 1), API-additive. Estimate 80 to 120 coder turns, most of them looking at pictures.

### Derived data

- `k_hold_cover_residuals`: side-arm entries regenerated in this plan (`search --hold --class side --report`).
- `k_steady_pitch_intervals`: unchanged (probe: byte-identical support rows).
- Kernel hash, snapshot version, replay version: unchanged. No part of either pistol is read by the simulation (muzzles come from the envelope rule); a reported hash change is a defect.
- Carry layouts and hold curves: unchanged (layout and carry-probe tests pass on the probe tree; `k_hold_curves` not touched).
- The info page and the tutorial booths draw from the same tables: no edit.

## Acceptance criteria

1. `weaponParts(k_pistol)` and `weaponParts(k_revolver)` match the Shapes tables (sizes 3 and 12), built from the named constants, not literals (read in `weapon_geometry.hpp`).
2. `weaponMagazineBox`, `withoutSeatedMagazine`, `WeaponPart::dark`, `WeaponPartPose::dark` exist as sketched; `WeaponPartPoses` holds `k_weapon_part_max + 2`.
3. `bazel run //tools/arm_layout:search -- --hold --class side --report` prints no hard failure for any suit and no side-arm residual inside pitch [-30, 30]; `k_hold_cover_residuals` matches it (`hold_search_test` passes); `k_hold_curves` and `k_steady_pitch_intervals` untouched (`git diff` of the merge).
4. `kernel_identity_test` passes without a hash change; `k_snapshot_format_version` unchanged.
5. The scene pictures listed under Playtest steps exist in `generated/sv/sidearm-models/` and the art critic accepts them.
6. `tools/run_tests.sh` passes; the three merge-gate scripts pass.

## Test contract

- `weaponParts(k_pistol)`, with `E = weaponBoxHalfExtents(k_pistol)` and muzzle `m = weaponMuzzles(k_pistol)[0]`:
  - 3 parts, every one inside `E` per axis.
  - Exactly one dark part: a cylinder whose axis passes through `m` (offset right and up equal `m`'s), radius `drawnRoundRadius(k_pistol)`, front face (`offset.forward + half_extents.forward`) at `E.forward`.
  - Exactly one non-dark cylinder: radius `weaponBoreHalfExtents(k_pistol).right`, on the same axis, front face `k_weapon_bore_relief` behind `E.forward`.
  - One box whose rear face is `-E.forward`, section equal to `E`'s; it contains the trigger box's forward span.
- `weaponParts(k_revolver)`, with `E`, `R = k_revolver_chamber_ring_radius`, muzzle `m`:
  - 12 parts, every one inside `E` per axis.
  - Exactly one non-dark cylinder (the drum): on the envelope axis (right = up = 0), radius `k_revolver_drum_radius`.
  - Six dark cylinders with the drum's `forward` offset:
    - radius `drawnRoundRadius(k_revolver)`;
    - each at a distance from the drum axis within 1 mm of `R`;
    - pairwise centre distance at least `2 * drawnRoundRadius(k_revolver) + k_revolver_chamber_gap - 1 mm`;
    - each longer than the drum by `2 * k_weapon_bore_relief`;
    - one of them with right 0 and up `R` (on the barrel's line).
  - One more dark cylinder (the bore): axis through `m`, front face at `E.forward`.
  - No part except the drum and the chambers reaches beyond `k_revolver_frame_half_width` in `|right|`.
  - The drum reaches beyond it on both sides.
- `dark`: false for every part of every other weapon (loop over `k_count`).
- `weaponMagazineBox(type, carrier)`:
  - Engaged for `k_pistol` on `k_side_arm`, `k_small`, `k_medium`; `nullopt` for `k_pistol` on `k_arm`, `k_large`, `k_melee`, `k_none`, and for every other type on every carrier (the revolver included).
  - When engaged, with `t` the trigger box:
    - `right` and `forward` offsets equal `t`'s;
    - top face (`offset.up + half.up`) equals `t`'s top face;
    - bottom face lies `2 * k_pistol_magazine_seat_drop` below `t`'s bottom face;
    - `half.right < t.half.right`, `half.forward < t.half.forward`.
- `weaponPartPoses`:
  - For `k_pistol` on a hand-held carrier: `count == weaponParts(k_pistol).size() + 2`; the entry before the last is the trigger box, and the last is the magazine, posed through the envelope's axes at its offset, at every `spin`, `fold`, `break_rad`.
  - For `k_pistol` on `k_arm`: `count == size + 1` (rail, no magazine).
  - Each posed part's `dark` equals its `WeaponPart`'s; trigger, rail and magazine are not dark.
  - The same gun on a hand-held and a robot carrier differs only in its trailing underside part(s).
- `withoutSeatedMagazine`:
  - Drops exactly the last entry for `k_pistol` on a hand-held carrier.
  - Returns its input unchanged for the revolver, for `k_pistol` on `k_arm`, and for a chaingun.
- `detail::pistolMagazineCenter(box, k_pistol, 0)` equals the centre of the magazine part that `weaponPartPoses(box', k_pistol, 0, 0, 0, k_side_arm)` appends, for `box'` with `box`'s centre and axes (to 1e-6 mm). The fifths (S to O to D to O to S) are unchanged relative to that seat.
- `pistolMagazinePose`: at `p` just below `k_reload_hand_in` (0.2), its centre lies below the seat along `-G.up` by the travel; the left-hand promise for `0.2 <= p < 0.8` still holds (existing test).
- Render, through the recorded primitives of the existing render tests:
  - A dark part is drawn in a colour whose RGB channels are each below the weapon colour's.
  - In 2D a dark part draws nothing.
  - During a pistol reload at progress 0.3, the current slot draws no box at the seated magazine's pose, and the loose magazine is drawn once.
  - From progress 0.8 on, the seated magazine box is drawn.
- Smoke: a light suit holding the light pistol (`--weapons sword,pistol,...`, slot 1) and a medium suit holding the revolver, each posed through `weaponBoxPoses` and `drawnWeaponParts`:
  - every part except the trigger box and the magazine lies inside the envelope pose;
  - the magazine's lowest point lies below the trigger box's lowest point;
  - the revolver's six chambers each lie within the drum's radius.
- Must not test: the literal sizes (55, 50, 32, 30, 4, 63), the dark scale value, the peek value except as the relation above, the probe's residual numbers.

## Playtest steps

Scene pictures for the art critic (step 5 of Sequencing). Run them from the worktree root after `bazel build //tools/scene_viewer`, `V=bazel-bin/tools/scene_viewer/scene_viewer`, `O=generated/sv/sidearm-models`:

```sh
for suit in light medium heavy; do
  for gun in pistol revolver; do
    "$V" --out "$O/tp_${suit}_${gun}_side" --map flat --suit "$suit" \
        --weapons "sword,$gun,disc_launcher_s,none,none,none" --slot 1 --camera side \
        --distance 2500 --at 400 --size 1920x1080
    "$V" --out "$O/tp_${suit}_${gun}_front" --map flat --suit "$suit" \
        --weapons "sword,$gun,disc_launcher_s,none,none,none" --slot 1 --camera front \
        --distance 1800 --at 400 --size 1920x1080
  done
done
for gun in pistol revolver; do
  for p in 0 -45; do
    "$V" --out "$O/fp_light_${gun}_p$p" --map flat --suit light \
        --weapons "sword,$gun,disc_launcher_s,none,none,none" --slot 1 --camera first \
        --do "look:0,$p@100" --at 400 --size 1280x720
  done
done
"$V" --out "$O/reload_light_pistol" --map flat --suit light \
    --weapons "sword,pistol,disc_launcher_s,none,none,none" --slot 1 --camera side \
    --distance 2500 --do "fire@100,reload@150" --at 400,900 --size 1920x1080
"$V" --out "$O/tp_medium_shotgun_wristcrossbow_side" --map flat --suit medium \
    --weapons "sword,shotgun,wrist_crossbow,none,none,none" --slot 1 --camera side \
    --distance 2500 --at 400 --size 1920x1080
"$V" --out "$O/backend2d_light_revolver" --map flat --suit light --backend 2d \
    --weapons "sword,revolver,disc_launcher_s,none,none,none" --slot 1 --at 400 --size 1280x720
```

The art critic checks:
- The pistol reads as a pistol, with a round barrel, a dark muzzle and a magazine showing under the fist on every suit.
- The revolver reads as a revolver, with the drum bulging from a square frame and dark chamber mouths visible from the front.
- In the reload shots, at 400 ms one magazine is in the left hand and none in the grip; at 900 ms the magazine is back in the grip.
- The pistol differs from the shotgun and the folded wrist crossbow.
- The 2D picture shows no stripes on the revolver.

Wrong:
- A dark part drawn in full gun colour.
- The magazine hidden inside the heavy's fist.
- Two magazines drawn at once.
- The drum hidden inside the frame.

P-WPN-88 (side-arm models in play), `./play --host` on `drop`, light and heavy suits, loadouts with the pistol and the revolver:
1. Hold each at eye level and at 45 degrees down in first person: the pistol shows a round barrel and the magazine below the fist; the revolver shows its drum bulging out of the frame. Wrong: a plain bar; the drum invisible.
2. Watch a bot or second client holding each from 5 m and 20 m: the two pistols are told apart by shape. Wrong: the same silhouette.
3. Reload the pistol: the magazine leaves the grip, comes back, and is never drawn twice. Wrong: a magazine stays in the grip while another one is in the left hand.

## Sequencing

1. Modelling (shared header, one step): `weapon_part.hpp` `dark`; in `weapon_geometry.hpp`:
   - the new constants;
   - `detail::k_pistol_parts` and `detail::k_revolver_parts` (chambers built in a `constexpr` helper the way `chaingunParts` builds its ring);
   - the two `weaponParts` cases and their `\detail`;
   - `k_pistol_magazine_half_extents` (10, 20, 63), `k_pistol_magazine_seat_drop` and the new static_assert, replacing the old one;
   - `weaponMagazineBox` after `weaponTriggerBox`.

   `bazel build //...`. Update the two `weapon_geometry_test` cases `WeaponPartsTest.EveryOtherWeaponHasNoParts` and `WeaponPartsTest.NonEmptyExactlyForTheListedFamilies`: add the two pistols to their lists. Steps 1 to 3 are one commit: the parts move the cover residuals, and the pistol no longer serves the part-count tests, so the tree is green only after step 3.
2. Animation:
   - `WeaponPartPose::dark`, the capacity, `weaponPartPoses` (dark copied, magazine appended last), `withoutSeatedMagazine`;
   - the seat move in `reload_hand.cpp` `pistolMagazineCenter`, `weapon_motion.hpp` `pistolMagazinePose` (the `p < k_reload_hand_in` branch: `S - G.up * travel * (p / k_reload_hand_in)` from the new `S`), and the fallback in `human_arm_pose.cpp`'s reload branch;
   - the Doxygen of `weaponPartPoses`, `WeaponPartPoses`, `pistolMagazinePose`, `pistolMagazineCenter`, and the reload paragraph in `human_arm_pose.hpp`.
   
   `bazel build //...`.
3. Data and existing tests:
   - Regenerate the residuals: `bazel run //tools/arm_layout:search -- --hold --class side --report` (about 10 s); replace the side-arm entries of `k_hold_cover_residuals` with the printed ones.
   - Update the tests the probe found:
     - `reload_motion_test` `PistolMagazineCenterTest.SlidesOutDropsComesBackAndSeatsAtTheFifths`: the seat is the seated magazine's centre.
     - `weapon_motion_test`:
       - `WeaponPartPosesTest.SingleBoxWeaponReturnsOneBoxEqualToTheEnvelopeThenItsTrigger`: pick a gun without parts, no longer the pistol.
       - `WeaponPartPosesFoldTest.CountEqualsThePartTablePlusTheTriggerAtEveryFold`;
       - `WeaponPartPosesTriggerTest.CountIsThePartsOrOneBoxPlusOneForAnEngagedTriggerOrRail`;
       - `WeaponPartPosesTriggerTest.TheLastPartIsTheTriggerPosedThroughTheEnvelopesAxes`: the trigger is the last part but one when the magazine is engaged.
       - `WeaponPartPosesCarrierTest.CountIsThePartsPlusOneWhenTriggerOrRailIsEngaged`;
       - `WeaponPartPosesCarrierTest.TheSameGunOnTwoCarriersDiffersOnlyInTheLastPart`;
       - `SideArmSmokeTest.LightSuitHoldsEverySideArmWithPartsInsideAndTheTriggerBelow`: the magazine lies below the envelope like the trigger box.
   - `bazel test //...` green; a kernel hash change is a defect, not a rewrite. Commit steps 1 to 3.
4. Render:
   - `k_weapon_part_dark_scale` in `entity_visual_tuning.hpp`;
   - `addWeaponPart`: dark colour;
   - `addWeaponBoxes`: compute `pistolMagazinePose` before the slot loop, and draw the current slot through `withoutSeatedMagazine` while it is engaged;
   - `renderer.cpp`: `drawWeaponPartRect` skips dark parts, and `drawWeaponBoxes` hides the seated magazine the same way;
   - Doxygen and comments.
   
   `bazel test //...`. Commit.
5. Look: build the scene viewer, run the Playtest scene block, and iterate on the engineering constants marked "Engineering" (part lengths, strap thickness, dark scale, relief) within the envelopes if the pictures ask for it. Any change to a constant re-runs step 3's residual regeneration. Commit each round.
6. `tools/run_tests.sh` and the three merge-gate scripts.

Needs `PLAN-sidearm-envelopes.md` merged. Not beside another plan editing `modelling/weapon` or `k_hold_cover_residuals` (SA-4 regenerates the same residuals: run it after this one or rebase its data step).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan (SA-2's constants from its plan, being implemented).
- [x] Geometric premises carry a probe result (`sidearm-models-1`, BASE `6b935bd`); derived data is listed.
- [x] P-WPN-88 is free; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge (modelling ← animation ← render, all existing).
- [x] Blast radius filled in; the shared header is step 1; the size is at the limit, kept whole for the reason given.
- [x] Simulation invariants hold (presentation and offline tables only; no sim read).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
