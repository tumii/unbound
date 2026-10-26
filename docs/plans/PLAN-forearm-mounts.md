# PLAN-forearm-mounts: side arm and melee grip on the forearm armour

Status: ready
Pair: high (a hard rewrite: the side-arm link, the melee rest and the melee swing's hand rules across animation, render, a tool and many tests)
Backlog source: docs/backlog/ZZZ-housekeeping.md, "features": "modelling: fix sidearms and melee weapons not being attached to arms". The developer's brief for this plan (quoted, it is the spec):
> The side arms shall be riding at the right arm, directly at the armor (zero distance) of the lower arms. To be more precise, the muzzle is facing in hand direction and, in idle, is directly at the front edge of the lower-arm armor, on the line between pinky and elbow.
> the attachment mechanism is attached at the sidearm's lower back of the grip. the placement on the armor is derived such that is is in the center of the resting position and the in-hand position, allowing for a single circular motion around that point to snap the weapon from the arm (resting position) into the hand (firing position) and back.
> We ignore clipping in handover and with thrusters etc. in this pass, all these issues can be solved by animation but are out of scope here -> we fix the position to the lower arm bone and the mechancism to snap it in and out of hand here, not more.
> The melee weapons sit on the left arm at the same position; the only sidearms in game are practically only the grips. they may lie flatly attached to the armor and do a linear motion forward into the hand that flexes to turns almost 90 deg to the pink side (whatever is the natural joint maximum in that direction) and snatches the grip, then the blade extends (practically momentarily when in hand). We can have a thin metal rail where the weapon grip moves along the armor which may clip with the grip (internal clasp that is not modelled in the block, fine for now).

Concept sources: guidance/unbound - armors - public summary.csv rows "melee weapon,is attached to left arm such that it can be drawn at any time" and "side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time"; guidance/unbound - weapons - public summary.csv rows "melee ... melee weapons are mounted to left arm, always ready" and "side arms ... side arms are mounted to the right arm, always ready". No guidance/deviation-*.md touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Decisions taken with the developer while planning (do not reopen):
- D1 Rest surface: the forearm armour hull (`suit_model` mesh) in every model. In `body`/`capsule` mode the drawn forearm is 4 / 11 / 20 mm (light / medium / heavy) thicker than the hull, so the gun and the grip sit that deep inside it. Accepted.
- D2 Melee grab wrist bend: 90 degrees toward the pinky side (an armoured wrist; the fist's grip axis then runs parallel to the rail).
- D3 Melee timing: the grab runs inside the 250 ms swing (first 1/10, 25 ms), the arc over the rest with the blade out within 12.5 ms; after the swing a 50 ms animated put-back in the cooldown tail.
- D4 The side-arm clearance model (`sidearm_model`) and `tools/arm_layout search --sidearm` are deleted; issue 26-10-19-07 is closed by this plan; the orchestrator files a follow-up issue (see "Out of scope").

## Goal

The side arm and the melee grip are mounted on the forearm armour, so they ride the forearm bone wherever the arm goes and never float off the arm or turn with the wrist. This is the TARGET look of the CSV rows above ("attached to right arm with some mechanic that can snap it into the right hand", "attached to left arm such that it can be drawn at any time"). The side arm snaps between the arm and the hand in one arc about a pin on the armour. The melee grip slides off a rail into a bent left hand before the swing and goes back after it.

## Scope

- In:
  - S1 One source for the forearm hull's rest geometry (`unbound/modelling/suit/forearm_hull.hpp`). `render/suit_mesh.cpp` builds the drawn hull from it, and the mesh stays bit-identical.
  - S2 The side arm at rest: lying on the right hull's ridge (the pinky-side centre line), its top face on the armour, its muzzle face at the hull's front edge and pointing toward the hand, carried by the right forearm bone.
  - S3 The side-arm snap. A pin on the right ridge is equidistant from the grip's lower-back point at rest and in a straight-wristed hand. The link holds that grip point, and one arc about the pin carries the gun into the hand on the draw and back on the put-away. The seat slide is removed. The link (strap and pin) is drawn in the 3D backend as today.
  - S4 The melee weapon at rest is only its grip: a flat 100 mm grip on the left hull's ridge in the same place, carried by the left forearm bone. A thin rail lies under it.
  - S5 The melee grab and put-back. During the swing's first 1/10 the left hand bends 90 degrees toward the pinky side, the grip slides from the rail into the open hand, and the hand closes. The swing arc then runs over the remaining 9/10, with the blade fully out within 1/18 of the arc. After the swing, a 50 ms put-back returns the hand to the forearm, the grip slides back onto the rail, and the hand turns back to its hold.
  - S6 The melee trail and the 2D/3D melee draws follow the arc's progress, not the swing's.
  - S7 Removal of the old link (rest rule, seat, `sidearmLink`, the clearance model and its search mode) and of the old melee forearm rest (`detail::forearmRestPose`, `k_forearm_rest_gap_mm`).
- Out (non-goals and follow-ups):
  - No clearance promise of any kind for the rested, snapping or grabbed side arm or melee grip: against the body, the upper arm (a side arm is up to 312 mm long and reaches past the elbow), the thrusters, the held gun, the tubes, the first-person view. The orchestrator files one follow-up issue at merge: "Side-arm and melee snap clearance unmeasured". It covers: the clipping above; the melee hand's cut from the grab pose to the arc start; the left elbow's possible step at the put-back's half; the 4-20 mm sink in `body`/`capsule` mode; the grip's 90-degree turn from the grab frame to the arc frame.
  - No per-`SuitModel` rest surface (D1). No link or rail in the 2D backend. No new weapon art (the grip is a plain box). No change to the arc's own shape, to `resolveMeleeHits`, to the sim, the wire or any config key. No fix of the forearm roll snap near a straight arm (issue 26-10-01-14); the gun and grip follow the bone exactly as the hull does.

## Current state

- Side arm: `src/unbound/animation/human_arm_pose.hpp` lines ~467-753. `SidearmHarnessState {swing, seat}` drives a parallel link: `sidearmLink`, `sidearmHarnessPose`, `sidearmSeatOffset`, `detail::sidearmInHandBox`, `detail::sidearmAttachPoint` (the gun envelope's bottom-rear edge), and the schedules `sidearmDrawHarness`, `sidearmPutAwayHarness`, `sidearmDrawOpenShare`, `sidearmPutAwayOpenShare` with `k_sidearm_reach_end` 1/2, `k_sidearm_swing_end` 4/5, `k_sidearm_seat_end` 9/10, `k_sidearm_open_end` 1/15, `k_sidearm_unseat_end` 2/15, `k_sidearm_swing_back_end` = `k_tube_in_end`. The rest box takes the hand's axes (`hand_forward`, `hand_up`), not the forearm's. It sits `k_sidearm_rest {5, 5}` mm behind the wrist and under the drawn forearm's thickest radius (`unbound/modelling/suit/sidearm_harness.hpp`), so a bent wrist swings the rested gun off the arm.
- `humanArmPoses` (same header) runs the right hand's side-arm draw and put-away rules (see its `\detail` "Side-arm draw" and "Side-arm put-away"). Only the put-away reads `k_sidearm_unseat_end`.
- `src/unbound/animation/weapon_motion.hpp`: `idleWeaponPose` (side arm `{1, 0}` on the link; melee `detail::forearmRestPose`, the 200 mm folded box strapped outside the left forearm with a heading-based normal and `k_forearm_rest_gap_mm` 5 mm). Also `sidearmSlot`, `sidearmHarnessState`, `meleeBladeReachPose`, `meleeBladePose` (extends over `k_melee_extend_fraction` 0.2 of the swing from `k_melee_folded_length` 200 mm), and `weaponBoxPoses`.
- Melee swing: `meleeSwingProgress` (`weapon_progress.hpp`), 250 ms swing and 700 ms cooldown (`unbound/common/weapon/melee.hpp`, `weapons.hpp`), hits resolved at commit (STATUS "Melee"). The left arm holds `k_melee` while the swing progress is below 1 (`humanArmPoses`, `meleeHandPoint`, `detail::meleeHandDirection`). `render/melee_trail.cpp` `buildMeleeTrail`; `render/entity_effects.cpp` `addMeleeSwing`; `render/renderer.cpp` `drawMeleeSwing`.
- Drawn link: `render/entity_effects.{hpp,cpp}` `SidearmHarnessDraw`, `sidearmHarnessDraw`, `addSidearmHarness`, `addCarrierArms`; colour `k_sidearm_harness_color` in `render/entity_visual_tuning.hpp`.
- Forearm hull: `render/suit_mesh.cpp` `forearmHull(a, b, radius, end_radius, elbow_radius, layout)` with `k_band_end_inset_share` 0.5, `k_hull_arc` 0.75, `k_hull_facets` 6, side `orthogonalUnit({1, -1, 0}, axis)`, built in the forearm bone's frame (`partMesh`, `localPoint(part.a, joint)`), left = right mirrored in x (`suit_mesh.hpp` `\detail`, "`k_forearm`" clause).
- Bones: `posedSkeleton` (`skeleton_pose.hpp`) builds the forearm bone with `detail::poseArm` -> `detail::limbFrames` (`skeleton_frame.hpp`) from the torso skeleton's rest joints. `restPointOn` and `boneDirection` carry rest body-frame geometry on a bone.
- Clearance model: `src/unbound/animation/sidearm_model.{hpp,cpp}`, `sidearm_model_test.cc`, `sidearm_harness_pose_test.cc`, and `tools/arm_layout/search_main.cpp` `search --sidearm`.
- STATUS.md "Hands/arms" bullet ("side arm under the right forearm (`sidearm_harness.hpp`, `sidearm_model.hpp`)") and "Melee". PLAYTEST P-ARM-24 (side-arm snap) and P-ARM-01's melee sub-bullet.
- Issues: closes `docs/issues/high-26-10-19-07-sidearm-harness-clearance.md` (code links: `weapon_motion.hpp` `idleWeaponPose` `\todo`, and `sidearm_model.hpp`, deleted). Touches `low-26-09-20-11-melee-art-and-latch.md` item (b) ("No suit shows its melee weapon at rest"): the orchestrator removes (b) at merge. The coder edits no other issue file.

## Design

### Modules and files

| File | Change |
|---|---|
| `unbound/modelling/suit/forearm_hull.hpp` (new, target `//unbound/modelling:forearm_hull`, deps `:suit`, `//unbound/common:suit`, `:units`, `:vec3`) | `ForearmHull`, `forearmHull`, ridge point, direction and normal; the three hull constants moved from `suit_mesh.cpp`. |
| `unbound/modelling/suit/sidearm_harness.hpp` -> renamed `unbound/modelling/suit/forearm_mounts.hpp` (target `:sidearm_harness` -> `:forearm_mounts`) | Keeps `StrapSection`, `k_sidearm_strap_section`, `k_sidearm_hinge_radius`; adds `k_melee_rail_section`; deletes `SidearmRestRule`, `k_sidearm_rest`, `k_sidearm_seat_gap`. Header comment rewritten (forearm mounts: the side arm's link, the melee rail). |
| `unbound/modelling/weapon/weapon_geometry.hpp` | `k_melee_grip_half_extents`; `k_melee_folded_length` = its full length; `weaponFoldedHalfExtents(k_melee / k_shock_lance)` returns the grip. `static_assert` of the grip against every suit's palm width in `unbound/modelling/suit/suit_geometry.hpp` next to the trigger-box asserts. |
| `src/unbound/render/suit_mesh.cpp` | `forearmHull` builds its `TubeShellShape` from `forearmHull(suit, k_right)` (the right part; left mirrored as now); mesh unchanged. `suit_mesh.hpp` `k_forearm` clause names `forearmHull` instead of restating the formula. |
| `src/unbound/animation/forearm_mount.hpp` (new, target `:forearm_mount`, deps `:skeleton_frame`, `//unbound/modelling:forearm_hull`, `//unbound/modelling:forearm_mounts`, `//unbound/modelling:suit`, `//unbound/modelling:weapon`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/common:weapon`) | Bone-carried rest geometry: `forearmMountPoint`, `forearmRidgeBox`, `sidearmRestBox`, `meleeRestBox`, `meleeRailBox`, `HandAxes`, `meleeGrabHandAxes`. Must not include `human_arm_pose.hpp` (`:human_arm` depends on it). |
| `src/unbound/animation/human_arm_pose.hpp` (`:human_arm` gains `:forearm_mount`, `//unbound/modelling:forearm_hull`; `:sidearm_harness` -> `:forearm_mounts`) | `forearmBone`; the new side-arm API (`sidearmAttachPoint`, `sidearmInHandBox`, `sidearmPivot`, `SidearmSnapPose`, `sidearmSnapPose`, `sidearmDrawHandShare`, `sidearmPutAwayHandShare`); `meleeGripInHandBox`; the put-back constants and shares; the melee rules of `humanArmPoses`; the put-away's `r` -> `k_sidearm_open_end`. Old link API deleted. |
| `src/unbound/animation/skeleton_pose.hpp` | `detail::poseArm` takes the forearm from `forearmBone` (bit-identical). |
| `src/unbound/animation/weapon_progress.hpp` | `k_melee_grab_end`, `k_melee_stow_duration`, `meleeArcProgress`, `meleeStowProgress`. |
| `src/unbound/animation/weapon_motion.hpp` (`:weapon` gains `:forearm_mount`, `:skeleton`) | `idleWeaponPose` side-arm and melee cases; `sidearmHandShare` (replaces `sidearmHarnessState`); `sidearmSnapPoseOf`; `meleeSlotBox`; `weaponBoxPoses` side-arm and melee slots; `meleeBladeReachPose` / `meleeBladePose` take the arc progress; `k_melee_extend_fraction` 1/18. Delete `detail::forearmRestPose`, `k_forearm_rest_gap_mm`. |
| `src/unbound/render/melee_trail.{hpp,cpp}` | Trail over the arc progress. |
| `src/unbound/render/entity_effects.{hpp,cpp}`, `entity_visual_tuning.hpp`, `render/BUILD.bazel` | `sidearmHarnessDraw` from `sidearmSnapPoseOf`; new `MeleeRailDraw`, `meleeRailDraw`, `addMeleeRail`; `addCarrierArms` draws link, then rail, then tubes. `k_sidearm_harness_color` renamed `k_forearm_mount_color` (same value). `addMeleeSwing` and `renderer.cpp` `drawMeleeSwing` unchanged: they call `buildMeleeTrail`. |
| Deleted | `src/unbound/animation/sidearm_model.{hpp,cpp}`, `sidearm_model_test.cc`, `sidearm_harness_pose_test.cc`, their BUILD targets; `tools/arm_layout/search_main.cpp` `--sidearm` mode (usage text, `sidearmKindName`, the report) and its BUILD dep; `docs/issues/high-26-10-19-07-sidearm-harness-clearance.md` and its code links. |
| `tools/scene_viewer/scenes/sidearm_a_snap.sh`, `fold_b_melee.sh` | Comments and frames rewritten for the new motion (see "Playtest steps"). |

Dependency direction: every new edge lies inside an allowed package edge (`animation -> modelling`, `render:suit_mesh -> modelling`, `render:entity_effects -> modelling`, animation-internal). No rule line is added. `scripts/unused_deps.py --check` must pass after the renames and deletions. Presentation only: no sim, wire, map-format, config or key change. `stepWorld` is untouched. The new code is untyped double maths on `Vec3<Length>` / `Vec3<double>` like its neighbours.

### Geometry (the coder implements exactly this; every function's Doxygen in the sketch restates it)

Frames. Rest body frame: x right, y forward, z up (`FrameOffsetMm` order, what `boneDirection` maps). Weapon boxes: `WeaponBoxPose{center, forward, right, up, half_extents}` with `half_extents` (x along right, y along up, z along forward) = `weaponFrameVec(...)`, `up == cross(right, forward)`. A bone carries a rest point `p` as `bone.origin + boneDirection(bone, p - hull.elbow)` and a direction `d` as `boneDirection(bone, d)`. `hull.elbow` is the forearm bone's rest joint, so this equals `restPointOn` for integer points.

Hull ridge (S1). The hull's tube shell has a facet boundary at theta = 0, i.e. along `side`. That outer edge line is the ridge: the pinky side of the ready hand, "the line between pinky and elbow". It is straight on the cone, its outer radius linear in the along-coordinate. A plane through it with the ridge normal `n` touches the faceted hull along that line and nowhere else (the facets fall away 22.5 degrees each side). That is the "zero distance" contact.

Ridge box (S2, S4). A box of half extents `h` lies with its `+up` face on that plane, its `up` face's centre line on the ridge, and the top edge of its front face centred on the hull's front-edge ridge point `F`. In the rest frame: `forward = v`, `up = -n`, `right = cross(forward, up)`, `center = F + n*h.y - v*h.z`. For the side arm the front face is the muzzle (forward = toward the hand), the top on the armour, the grip pointing away. At a straight wrist the box's axes match the in-hand box's within the ridge's taper tilt (2.7 deg on the light), so the snap is close to a pure arc.

Side-arm attach point (S3). The centre of the trigger box's bottom face's rear edge: the grip's lower back.

Side-arm pin (S3). The pin is a fixed point on the right ridge, computed in the rest frame against a reference straight-wristed hand (wrist at the rest hand joint, `hand_forward` the hull axis, `hand_up` world up). It is the ridge point equidistant from the attach point at rest `A_r` and in that reference hand `A_h`: `P0 = F + v * dot(M - F, d) / dot(v, d)`, with `d = A_h - A_r` and `M` the midpoint. The pin is carried by the bone, so it never slides along the arm. Hand estimates: light shotgun-sized side arm 84 mm, thumper 120 mm, heavy shotgun 147 mm from the elbow. That is inside `[0, front_along]` on every suit; the test asserts it per suit and side arm.

Arc (S3). At hand share `s`, the attach point turns about the pin from `r0 = A_r - P` toward `r1 = A_h - P` (the actual hand's attach point) by `s * phi` in the plane of `r0` and `r1`. Its distance to the pin goes linearly from `|r0|` to `|r1|`, equal when the wrist is straight (one circle). The gun's axes blend from the rest box's to the in-hand box's by `blendWeaponPose`. The strap runs from the pin to the attach point. The settled gun stays `heldWeaponPose` (the in-hand box equals it on a settled grip, as today).

Side-arm schedule (S3), `t = slotSwitchProgress` (20 ms draw), `t_s = slotStowProgress` (150 ms put-away), `ease = armReadyEase`:
- Draw: hand reaches and opens `[0, 1/2)` (unchanged hand rule); gun at rest. Gun arcs in `[1/2, 9/10)`, share `ease((t - 1/2) / (2/5))`. Hand closes `[9/10, 1)` (`sidearmDrawOpenShare`, unchanged values).
- Put-away: hand opens `[0, 1/15)`; gun in hand. Gun arcs back `[1/15, 1/3)`, share `1 - ease((t_s - 1/15) / (1/3 - 1/15))`. The right hand leaves the grip at `1/15` (was 2/15; `humanArmPoses` put-away `r = k_sidearm_open_end`); `sidearmPutAwayOpenShare` uses `r = 1/15`.

Melee grip and rail (S4). The grip is `k_melee_grip_half_extents` = (right 15, forward 50, up 10): the blade axis is `forward`, and the thin `up` is normal to the armour ("lie flatly"). It is a ridge box on the left hull. The rail is a ridge box of half extents `(8/2, 3/2, 50)`: it covers the grip's ridge stretch and lies inside the grip (the unmodelled clasp, accepted).

Melee grab hand (S5). In the left hull's rest frame: `forward = n` (the pinky side, 90 deg off the ridge, D2) and `up = (0, 0, 1)` made orthogonal, both carried by the left forearm bone. The wrist is the hold arm's own wrist, so only the hand turns and the forearm bone (and with it the rail) does not move. The grip in a closed left hand: `forward` = the left hand's thumb side `cross(hand_forward, hand_up)`, `up = -hand_forward`, the face toward the palm on the palm's inner face. With the 90-deg grab hand its axes equal the rested grip's within the taper tilt, so the slide is a straight line (centre lerp) forward, slightly out and under the palm.

Melee schedule (S5), `q = meleeSwingProgress`, `g = q / k_melee_grab_end`, `a = meleeArcProgress(q)`, `p = meleeStowProgress`:
- Grab `q < 1/10` (25 ms) reuses the side-arm draw's shape on `g`. Over `g < 1/2` the hand axes turn from the hold's to the grab axes by `ease(g / (1/2))` and the hand opens (`sidearmDrawOpenShare(g)`). The grip slides, share `sidearmDrawHandShare(g)`. The hand closes over `[9/10, 1)` of `g`.
- Arc `1/10 <= q < 1`: today's arc with `a` in place of the swing progress. The blade grows from the grip's length (100 mm) to full reach over `a < 1/18` (12.5 ms).
- Put-back `p < 1` (50 ms after the swing, inside the 450 ms cooldown tail). `p < 1/2`: the closed hand travels from the arc end to the grab pose (blend, solved), the grip in it. `[1/2, 3/5)`: the hand opens. `[3/5, 9/10)`: the grip slides back onto the rail. `[9/10, 1)`: the hand turns back to its hold and closes to the hold's grip.

### Numbers and their sources

| Constant | Value | Source / home |
|---|---|---|
| `k_forearm_hull_end_inset_share`, `k_forearm_hull_arc`, `k_forearm_hull_facets` | 1/2, 3/4, 6 | existing `suit_mesh.cpp` values (`k_band_end_inset_share` stays for the other bands), moved to `forearm_hull.hpp` |
| `k_sidearm_reach_end`, `k_sidearm_open_end`, `k_sidearm_swing_back_end` | 1/2, 1/15, `k_tube_in_end` | existing, `human_arm_pose.hpp` |
| `k_sidearm_swing_end` | 9/10 (was 4/5) | the old seat end: one arc replaces swing + seat (brief: "a single circular motion") |
| `k_sidearm_strap_section`, `k_sidearm_hinge_radius` | 12 x 4 mm, 6 mm | existing, `forearm_mounts.hpp` |
| `k_melee_rail_section` | 8 x 3 mm | engineering ("thin metal rail", thinner than the link strap), `forearm_mounts.hpp` |
| `k_melee_grip_half_extents` | (15, 50, 10) mm | engineering: `right` = the melee box's, `forward` covers the heavy's palm width (96 mm), `up` flat (brief: "lie flatly"); `weapon_geometry.hpp` |
| `k_melee_folded_length` | `2 * k_melee_grip_half_extents.forward` (100 mm) | derived |
| `k_melee_grab_end` | 1/10 of the swing (25 ms) | developer (D3), `weapon_progress.hpp` |
| `k_melee_extend_fraction` | 1/18 of the arc (12.5 ms; was 0.2 of the swing) | developer (D3: "practically momentarily"), `weapon_motion.hpp` |
| `k_melee_stow_duration` | 50 ms | developer (D3), `weapon_progress.hpp`; `static_assert` it fits every melee weapon's `meleeCooldown(w) - meleeOf(w).swing` |
| `k_melee_stow_return_end`, `k_melee_stow_open_end`, `k_melee_stow_slide_end` | 1/2, 3/5, 9/10 | engineering (the side-arm draw's 9/10 shape mirrored), `human_arm_pose.hpp` |
| grab bend | 90 deg (the grab hand's forward is the ridge normal) | developer (D2) |

Code comments name these as "engineering" or state the relation; never a plan name or date.

### Public API sketch

`unbound/modelling/suit/forearm_hull.hpp`:

```cpp
/// \brief Share of the forearm's wrist radius by which the hull stops short of the wrist: 1/2.
inline constexpr double k_forearm_hull_end_inset_share = 0.5;
/// \brief Share of the circumference the hull wraps: 3/4.
inline constexpr double k_forearm_hull_arc = 0.75;
/// \brief Facets of the hull: 6.
inline constexpr int k_forearm_hull_facets = 6;

/// \brief One forearm's armour hull in the rest body frame (mm; x right, y forward, z up).
///   `elbow`: the axis start (the core forearm's `a`, the forearm bone's rest joint); `axis`: unit,
///   toward the wrist; `side`: unit, orthogonal to `axis`, from the axis to the ridge (the hull's
///   centre line, the ready hand's pinky side); `front_along`: the hull's front (wrist-side) edge,
///   along `axis` from `elbow`; `elbow_outer_radius` / `front_outer_radius`: the outer surface's
///   distance from the axis at `elbow` and at the front edge; `thickness`: the plate; `tip`: how
///   far the hull's V reaches behind `elbow` along `-axis`.
struct ForearmHull {
    Vec3<Length> elbow;
    Vec3<double> axis;
    Vec3<double> side;
    Length front_along;
    Length elbow_outer_radius;
    Length front_outer_radius;
    Length thickness;
    Length tip;
};

/// \brief The forearm armour hull of `suit` on `side`.
/// \pre `suit` valid; `side` is `k_left` or `k_right`.
/// \detail `k_right`, from the right `k_forearm` part of `suitCoreBody(suit)` (`a`, `b`, radius
///   `r`, end radius `R_b`), `L = |b - a|`, `t = armorLayout(suit).plate_thickness`: `elbow = a`;
///   `axis = (b - a) / L`; `side` = `(1, -1, 0)` minus its `axis` component, normalised;
///   `front_along = L - min(R_b * k_forearm_hull_end_inset_share, L / 3)`; `elbow_outer_radius =
///   r + t`; `front_outer_radius = r + (R_b - r) * front_along / L + t`; `thickness = t`; `tip` the
///   core radius of the right `k_elbow_joint` part. `k_left`: the `k_right` hull with `elbow.x`,
///   `axis.x`, `side.x` negated, every length equal. Relations: `elbow ==
///   suitSkeleton(suit).joint[k_right_forearm]` (`k_left_forearm` for the left);
///   `0 < front_along < L`; `front_outer_radius < elbow_outer_radius` on every suit; `side.z == 0`.
///   Pure, deterministic.
[[nodiscard]] ForearmHull forearmHull(suit::SuitType suit, BodySide side);

/// \brief The ridge point at `along` (any sign) from `hull.elbow`: `elbow + axis * along + side *
///   (elbow_outer_radius + (front_outer_radius - elbow_outer_radius) * along / front_along)`.
///   Linear in `along`. `forearmRidgePoint(hull, -hull.tip)` and `forearmRidgePoint(hull,
///   hull.front_along)` are outer vertices of that side's `k_forearm` armour mesh
///   (render/suit_mesh.hpp) in the bone's rest frame. Pure.
[[nodiscard]] Vec3<Length> forearmRidgePoint(ForearmHull const& hull, Length along);

/// \brief `unit(forearmRidgePoint(hull, front_along) - forearmRidgePoint(hull, 0))`: unit,
///   `dot(., axis) > 0`. Pure.
[[nodiscard]] Vec3<double> forearmRidgeDirection(ForearmHull const& hull);

/// \brief The ridge's outward normal: `side` minus its `forearmRidgeDirection` component,
///   normalised. Unit, orthogonal to the ridge direction, `dot(., side) > 0`, `z == 0`. Pure.
[[nodiscard]] Vec3<double> forearmRidgeNormal(ForearmHull const& hull);
```

`unbound/modelling/suit/forearm_mounts.hpp` (renamed): unchanged `StrapSection`, `k_sidearm_strap_section`, `k_sidearm_hinge_radius`, plus:

```cpp
/// \brief The melee grip's rail on the left forearm armour: 8 mm wide, 3 mm thick (engineering:
///   thin, below the side arm's strap).
inline constexpr StrapSection k_melee_rail_section{.width = 8 * mm, .thickness = 3 * mm};
```

`unbound/modelling/weapon/weapon_geometry.hpp`:

```cpp
/// \brief The melee grip, the whole melee weapon at rest: half extents (right 15, forward 50,
///   up 10); `forward` the blade axis, flat across `up`; its length covers every suit's palm width
///   (`2 * suitHand(suit).palm_half.right <= 2 * forward`, static_asserted in suit_geometry.hpp).
inline constexpr FrameOffsetMm k_melee_grip_half_extents{
    .right = 15 * mm, .forward = 50 * mm, .up = 10 * mm};
/// \brief The blade's length when it starts to extend: the grip's, `2 *
///   k_melee_grip_half_extents.forward`.
inline constexpr MilliMeterI32 k_melee_folded_length = 2 * k_melee_grip_half_extents.forward;
// weaponFoldedHalfExtents: `k_melee` and `k_shock_lance` -> `k_melee_grip_half_extents` (doc updated).
```

`src/unbound/animation/forearm_mount.hpp`:

```cpp
/// \brief `rest_point`, a point of `hull`'s rest body frame, carried by the posed forearm bone of
///   the same side: `forearm.origin + boneDirection(forearm, (rest_point - hull.elbow) in mm)`.
///   With the rest bone (`origin == hull.elbow`, unit body axes) it is `rest_point`; turning or
///   translating `forearm` moves it rigidly. Pure.
/// \pre `forearm` orthonormal.
[[nodiscard]] Vec3<Length> forearmMountPoint(BoneFrame const& forearm, ForearmHull const& hull,
                                             Vec3<Length> const& rest_point);

/// \brief A box of half extents `half` (x right, y up, z forward) lying on `hull`'s ridge, its
///   front face at the hull's front edge, carried by `forearm`.
/// \pre `forearm` orthonormal; `half` non-negative.
/// \detail Rest frame: `v = forearmRidgeDirection(hull)`, `n = forearmRidgeNormal(hull)`, `F =
///   forearmRidgePoint(hull, hull.front_along)`; `forward = v`, `up = -n`, `right = cross(forward,
///   up)` (so `up == cross(right, forward)`), `center = F + n * half.y - v * half.z`; then the
///   centre by `forearmMountPoint`, each axis by `boneDirection(forearm, .)`; `half_extents =
///   half`. Consequences: the `+up` face's centre `center + up * half.y` lies on the carried ridge
///   line, the `+up` face lies in the plane through that line with normal the carried `n`, and the
///   front face's top-edge centre `center + up * half.y + forward * half.z` is the carried `F`.
///   Pure.
[[nodiscard]] WeaponBoxPose forearmRidgeBox(ForearmHull const& hull, Vec3<Length> const& half,
                                            BoneFrame const& forearm);

/// \brief The rested side arm `w`: `forearmRidgeBox(forearmHull(suit, k_right),
///   weaponFrameVec(weaponFoldedHalfExtents(w)), right_forearm)`: muzzle face at the right hull's
///   front edge pointing toward the hand, top face on the ridge, grip away from the arm.
/// \pre `suit` valid; `weapon::describe(w).category == k_side_arm`; `right_forearm` orthonormal.
[[nodiscard]] WeaponBoxPose sidearmRestBox(suit::SuitType suit, weapon::WeaponType w,
                                           BoneFrame const& right_forearm);

/// \brief The rested melee grip of `w`: `forearmRidgeBox(forearmHull(suit, k_left),
///   weaponFrameVec(weaponFoldedHalfExtents(w)), left_forearm)` (the grip, flat on the left ridge).
/// \pre `suit` valid; `w` is `k_melee` or `k_shock_lance`; `left_forearm` orthonormal.
[[nodiscard]] WeaponBoxPose meleeRestBox(suit::SuitType suit, weapon::WeaponType w,
                                         BoneFrame const& left_forearm);

/// \brief The melee rail: `forearmRidgeBox(forearmHull(suit, k_left), (k_melee_rail_section.width
///   / 2, k_melee_rail_section.thickness / 2, k_melee_grip_half_extents.forward), left_forearm)`:
///   the rested grip's ridge stretch, inside the rested grip (the grip's clasp is not modelled).
/// \pre `suit` valid; `left_forearm` orthonormal.
[[nodiscard]] WeaponBoxPose meleeRailBox(suit::SuitType suit, BoneFrame const& left_forearm);

/// \brief A hand's two axes.
struct HandAxes {
    Vec3<double> forward;
    Vec3<double> up;
};

/// \brief The left hand's axes when it takes the melee grip, bent 90 degrees to the pinky side:
///   in the rest frame of `H = forearmHull(suit, k_left)`, `forward = forearmRidgeNormal(H)`, `up
///   = (0, 0, 1)`; each carried by `boneDirection(left_forearm, .)`. Unit and orthogonal;
///   `dot(forward, boneDirection(left_forearm, forearmRidgeDirection(H))) == 0`. Pure.
/// \pre `suit` valid; `left_forearm` orthonormal.
[[nodiscard]] HandAxes meleeGrabHandAxes(suit::SuitType suit, BoneFrame const& left_forearm);
```

`src/unbound/animation/human_arm_pose.hpp` (new or changed; everything named in "Current state" for the old link is deleted):

```cpp
/// \brief The posed forearm bone of `arm` (that `side`'s arm) over the torso skeleton `torso`:
///   `detail::limbFrames(U, {U.origin, E.origin, W.origin}, {arm.shoulder, arm.elbow,
///   arm.wrist}).second` with `U`, `E`, `W` that side's upper-arm, forearm and hand bones of
///   `torso`. With `torso = torsoSkeletonPose(state, aim.frame, motion)` and `arm` that side of
///   `humanArmPoses(state, aim, now, motion, presentation)` it equals `posedSkeleton(state, aim,
///   now, motion, presentation).bones[k_<side>_forearm]` bit for bit (`detail::poseArm` builds the
///   forearm through it). Depends only on the three joints, never on the hand axes. Pure.
/// \pre as `detail::poseArm`; `side` is `k_left` or `k_right`.
[[nodiscard]] BoneFrame forearmBone(SkeletonPose const& torso, HumanArmPose const& arm,
                                    BodySide side);

/// \brief Where the side arm's link holds `w` posed as `box`: the centre of the bottom face's
///   rear edge of `w`'s trigger box (the grip's lower back): `box.center + box.right * o.x +
///   box.up * (o.y - k_weapon_trigger_half_extents.up) + box.forward * (o.z -
///   k_weapon_trigger_half_extents.forward)`, `o = weaponFrameVec(weaponTriggerBox(w,
///   k_side_arm)->offset)`. Reads only `box`'s centre and axes; moves rigidly with `box`. Pure.
/// \pre `weapon::describe(w).category == k_side_arm`; `box`'s axes orthonormal.
[[nodiscard]] Vec3<Length> sidearmAttachPoint(WeaponBoxPose const& box, weapon::WeaponType w);

/// \brief The side arm `w` closed in the right hand of `arm`: `forward = arm.hand_forward`,
///   `right = arm.hand_up`, `up = cross(right, forward)`, half extents
///   `weaponFrameVec(weaponFoldedHalfExtents(w))`, centred so that `gripPalmPoint(box, w, suit,
///   k_right) == palmCenter(suit, arm)`. Reads only `arm`'s wrist and hand axes. Pure.
/// \pre `arm`'s hand axes unit and orthogonal; `weapon::describe(w).category == k_side_arm`;
///   `suit` valid.
[[nodiscard]] WeaponBoxPose sidearmInHandBox(suit::SuitType suit, weapon::WeaponType w,
                                             HumanArmPose const& arm);

/// \brief The link's pin on the right forearm armour, carried by `right_forearm`: the ridge point
///   equidistant from `w`'s attach point at rest and in a straight-wristed hand.
/// \pre `suit` valid; `weapon::describe(w).category == k_side_arm`; `right_forearm` orthonormal.
/// \detail In the rest frame of `H = forearmHull(suit, k_right)` with the rest bone `I` (`origin
///   = H.elbow`, unit body axes): `A_r = sidearmAttachPoint(sidearmRestBox(suit, w, I), w)`; the
///   reference arm `shoulder = joint[k_right_upper_arm]`, `elbow = H.elbow`, `wrist =
///   joint[k_right_hand]` (`joint = suitSkeleton(suit).joint`), `hand_forward = H.axis`, `hand_up =
///   (0, 0, 1)`; `A_h = sidearmAttachPoint(sidearmInHandBox(suit, w, reference), w)`; `F =
///   forearmRidgePoint(H, H.front_along)`, `v = forearmRidgeDirection(H)`, `d = A_h - A_r`, `M =
///   (A_r + A_h) / 2`; `P0 = F + v * dot(M - F, d) / dot(v, d)`. Returns
///   `forearmMountPoint(right_forearm, H, P0)`. Relations: `|P0 - A_r| == |P0 - A_h|` (1e-6 mm);
///   `P0` on the ridge line; for every suit and every side-arm weapon `dot(v, d) > 0` and `0 <=
///   dot(P0 - H.elbow, H.axis) <= H.front_along` (the pin lies between the elbow and the hull's
///   front edge). Pure.
[[nodiscard]] Vec3<Length> sidearmPivot(suit::SuitType suit, weapon::WeaponType w,
                                        BoneFrame const& right_forearm);

/// \brief The side arm on its link: the gun's box, the strap's box and the pin.
struct SidearmSnapPose {
    WeaponBoxPose gun;
    WeaponBoxPose strap;
    Vec3<Length> pivot;
};

/// \brief The side arm `w` at `hand_share` between its rest on `right_forearm` (0) and the right
///   hand of `right_arm` (1), turned about the link's pin.
/// \pre as `sidearmPivot`; `right_arm`'s hand axes unit and orthogonal; `hand_share` finite
///   (clamped to [0, 1]); `|A_r - P| >= 1 mm` and `|A_h - P| >= 1 mm` (below; true on every pose
///   the game makes, otherwise undefined).
/// \detail `R = sidearmRestBox(suit, w, right_forearm)`, `B = sidearmInHandBox(suit, w,
///   right_arm)`, `P = sidearmPivot(suit, w, right_forearm)`, `A_r = sidearmAttachPoint(R, w)`,
///   `A_h = sidearmAttachPoint(B, w)`, `r0 = A_r - P`, `r1 = A_h - P`, `s = clamp(hand_share, 0,
///   1)`, `n'`, `v'` the ridge normal and direction of `forearmHull(suit, k_right)` carried by
///   `boneDirection(right_forearm, .)`.
///   - `k = unit(cross(r0, r1))`; when `|cross(r0, r1)| < 1e-9 * |r0| * |r1|`: `k =
///     unit(cross(r0, n'))`, or `unit(cross(r0, v'))` when that is shorter than `1e-9 * |r0|`;
///     `phi = atan2(|cross(r0, r1)|, dot(r0, r1))` in [0, pi].
///   - `A = P + Rot(k, s * phi)(r0 / |r0|) * ((1 - s) * |r0| + s * |r1|)`, `Rot(k, a)(x) = x cos a
///     + cross(k, x) sin a + k dot(k, x) (1 - cos a)`.
///   - `gun`: the axes of `blendWeaponPose(R, B, s)`, `R`'s half extents, the centre for which
///     `sidearmAttachPoint(gun, w) == A`.
///   - `strap`: `forward = unit(A - P)`, `up` = `k` minus its `forward` component, normalised,
///     `right = cross(forward, up)`, `center = (P + A) / 2`, half extents
///     `(k_sidearm_strap_section.width / 2, k_sidearm_strap_section.thickness / 2, |A - P| / 2)`.
///   - `pivot = P`.
///   Consequences: `s = 0` gives `gun == R` and `s = 1` gives `gun == B` (centres 1e-6 mm, axes
///   1e-9); `|A - P| == (1 - s) * |r0| + s * |r1|`; `dot(A - P, k) == 0` for every `s` (the
///   attach point moves in one plane through the pin); when `|r0| == |r1|` it moves on a circle
///   about the pin; one rigid motion applied to both `right_forearm` and `right_arm` moves `gun`,
///   `strap` and `pivot` by it. Pure, deterministic.
[[nodiscard]] SidearmSnapPose sidearmSnapPose(suit::SuitType suit, weapon::WeaponType w,
                                              BoneFrame const& right_forearm,
                                              HumanArmPose const& right_arm, double hand_share);

/// \brief The draw's progress at which the side arm is in the hand and the hand starts to close:
///   9/10 (18 ms of 20).
inline constexpr double k_sidearm_swing_end = 9.0 / 10.0;

/// \brief The side arm's hand share in the draw at progress `t` (`ease = armReadyEase`): 0 for
///   `t <= k_sidearm_reach_end`; `ease((t - k_sidearm_reach_end) / (k_sidearm_swing_end -
///   k_sidearm_reach_end))` below `k_sidearm_swing_end`; 1 from there. Continuous,
///   non-decreasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmDrawHandShare(double t);

/// \brief The side arm's hand share in the put-away at progress `t`: 1 for `t <=
///   k_sidearm_open_end`; `1 - ease((t - k_sidearm_open_end) / (k_sidearm_swing_back_end -
///   k_sidearm_open_end))` below `k_sidearm_swing_back_end`; 0 from there. Continuous,
///   non-increasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmPutAwayHandShare(double t);

// sidearmDrawOpenShare: unchanged rule; its 9/10 is now `k_sidearm_swing_end`.
// sidearmPutAwayOpenShare(t, e): `r = k_sidearm_open_end` (1/15) in place of the deleted
//   `k_sidearm_unseat_end`; `\pre e > k_sidearm_open_end`.

/// \brief The melee grip of `w` closed in the left hand of `left_arm` (`f = hand_forward`, `u =
///   hand_up`): `forward = cross(f, u)` (the left hand's thumb side), `up = -f`, `right =
///   cross(forward, up)` (`== -u`), `center = palmCenter(suit, left_arm) - u *
///   (suitHand(suit).palm_half.up + h.x)`, half extents `h = weaponFrameVec(weaponFoldedHalfExtents
///   (w))`. Its face toward the palm lies on the palm's inner face. Moves rigidly with the hand.
///   Pure.
/// \pre `left_arm`'s hand axes unit and orthogonal; `suit` valid; `w` is `k_melee` or
///   `k_shock_lance`.
[[nodiscard]] WeaponBoxPose meleeGripInHandBox(suit::SuitType suit, weapon::WeaponType w,
                                               HumanArmPose const& left_arm);

/// \brief The put-back's progress at which the closed left hand is back at the grab pose: 1/2.
inline constexpr double k_melee_stow_return_end = 1.0 / 2.0;
/// \brief The put-back's progress at which the left hand is open: 3/5.
inline constexpr double k_melee_stow_open_end = 3.0 / 5.0;
/// \brief The put-back's progress at which the grip is back on its rail: 9/10.
inline constexpr double k_melee_stow_slide_end = 9.0 / 10.0;

/// \brief The grip's hand share in the put-back at progress `p`: 1 for `p <= 3/5`; `1 - ease((p -
///   3/5) / (9/10 - 3/5))` below 9/10; 0 from 9/10. Continuous, non-increasing. Pure.
[[nodiscard]] double meleeStowGripShare(double p);

/// \brief The left hand's open share in the put-back at `p`: 0 below 1/2; `ease((p - 1/2) / (3/5
///   - 1/2))` below 3/5; 1 below 9/10; `1 - ease((p - 9/10) / (1 - 9/10))` below 1; 0 at 1. In [0,
///   1], continuous, 0 at 0 and 1. Pure.
[[nodiscard]] double meleeStowOpenShare(double p);
```

`humanArmPoses` `\detail`, the "Melee" paragraph is replaced by this rule. It is implemented as written: solve the arms as today without any melee rule, then override the left arm.

> Melee. Let `L_h` be the left arm the rules above give, solved (the hold arm, with its hold and grip), `Fb = forearmBone(torso, L_h, k_left)`, `X = meleeGrabHandAxes(suit, Fb)`, `q = meleeSwingProgress(state)`, `p = meleeStowProgress(state)`, `o = suitHand(suit).wrist_to_palm`, the grab target `G_t` = palm `L_h.wrist + X.forward * o`, axes `X`, `k_fist`.
> - Grab, `q < k_melee_grab_end`, `g = q / k_melee_grab_end`: the left arm is `L_h`'s shoulder, elbow and wrist exactly. Its hand axes are those of `detail::slerpedHand({palmCenter(suit, L_h), L_h.hand_forward, L_h.hand_up, L_h.grip}, G_t, ease(min(1, g / k_sidearm_reach_end)), chest.right)`, and the palm is `wrist + forward * o`. Hold `k_melee`; grip `L_h.grip` for `g < k_sidearm_reach_end`, `k_fist` from there; `open_share = sidearmDrawOpenShare(g)`.
> - Arc, `k_melee_grab_end <= q < 1`, `a = meleeArcProgress(q)`: as before with `a`: target `fist_along(meleeHandPoint(state, a, motion), detail::meleeHandDirection(state, a))`, solved with the default left hint, `k_melee`, `k_fist`, `open_share` 0.
> - Put-back, `p < 1`: for `p < k_melee_stow_return_end` the target is `detail::blendedHand(arc end, G_t, ease(p / k_melee_stow_return_end), chest.right)`. Arc end is the arc's target at `a = 1`. The arm is solved with the default left hint, `k_melee`, `k_fist`, `open_share` 0. On `[k_melee_stow_return_end, k_melee_stow_slide_end)`: `L_h`'s joints with axes `X`, `k_melee`, `k_fist`, `open_share = meleeStowOpenShare(p)`. On `[k_melee_stow_slide_end, 1)`: `L_h`'s joints, axes slerped from `X` to `L_h`'s by `ease((p - k_melee_stow_slide_end) / (1 - k_melee_stow_slide_end))`, `k_melee`, grip `L_h.grip`, `open_share = meleeStowOpenShare(p)`.
> The melee rules override a reload's, a laser's or an outgoing gun's left hand. The left arm is continuous in time except at `q = k_melee_grab_end` (the hand cuts from the grab pose to the arc start) and at `p = k_melee_stow_return_end` (the solved elbow may step onto `L_h`'s); neither is promised otherwise. While the grab runs, and from `p >= k_melee_stow_return_end`, `forearmBone(torso, left, k_left) == Fb` exactly.

Doc consequences the coder updates: `HumanArmPose::open_share` (adds the left arm in the melee grab and put-back); `HandHold::k_melee` ("the left hand takes, swings and puts back the melee weapon"). Every clause that today excludes "a melee swing in flight" also excludes "a put-back running (`meleeStowProgress` a value `< 1`)": `humanArmPoses`' settled-hold equality, `settledHoldArms`, `wristLaserBox`, `wristLaserPoint`, `posedSkeleton`'s heading exception (grep `meleeSwingProgress(state)` in docs). The latched-yaw exception holds during the arc and the put-back's first half only.

`src/unbound/animation/weapon_progress.hpp`:

```cpp
/// \brief Share of the melee swing the left hand takes to grab the grip off its rail: 1/10 (25 ms
///   of the 250 ms swing); the arc runs over the rest.
inline constexpr double k_melee_grab_end = 1.0 / 10.0;

/// \brief How long the left hand takes to put the grip back after the swing: 50 ms, inside every
///   melee weapon's cooldown tail (`meleeCooldown(w) - meleeOf(w).swing >= k_melee_stow_duration`
///   for `k_melee` and `k_shock_lance`, static_asserted).
inline constexpr NanosecondI64 k_melee_stow_duration = 50'000'000 * ns;

/// \brief The arc's progress at swing progress `q`: `clamp((q - k_melee_grab_end) / (1 -
///   k_melee_grab_end), 0, 1)`: 0 through the grab, 1 at `q = 1`, linear between. Pure.
[[nodiscard]] constexpr double meleeArcProgress(double q);

/// \brief The put-back's progress: `nullopt` when `state.live.melee.cooldown_remaining <= 0`,
///   when `meleeOf(w).swing <= 0`, or while the swing runs (`elapsed < swing`); otherwise
///   `clamp((elapsed - swing) / k_melee_stow_duration, 0, 1)`, with `elapsed = meleeCooldown(w) -
///   cooldown_remaining` and `w` the melee slot's occupant. So at `elapsed == swing` it is 0 while
///   `meleeSwingProgress` is 1. Pure.
[[nodiscard]] std::optional<double> meleeStowProgress(PlayerState const& state);
```

`src/unbound/animation/weapon_motion.hpp`:

```cpp
/// \brief How much of the arc the drawn blade takes to grow from `k_melee_folded_length` to its
///   full reach: 1/18 (12.5 ms of the 225 ms arc).
inline constexpr double k_melee_extend_fraction = 1.0 / 18.0;

// meleeBladeReachPose(state, arc_progress), meleeBladePose(state, arc_progress),
// meleeHandPoint(state, arc_progress, motion), detail::meleeHandDirection(state, arc_progress):
// the parameter is the arc's progress (`meleeArcProgress`), formulas unchanged; meleeBladePose's
// extension is `min(1, arc_progress / k_melee_extend_fraction)`.

/// \brief The hand share of `state`'s side arm (`sidearmSlot`): `nullopt` without one; that slot
///   current with `t = slotSwitchProgress(state, now) < 1` -> `sidearmDrawHandShare(t)`; current
///   and settled -> 1; the just-left previous slot (`presentation.previous_slot`, differing from
///   the current slot) with `t_out = slotStowProgress(state, presentation, now) < 1` ->
///   `sidearmPutAwayHandShare(t_out)`; otherwise 0. Pure.
/// \pre as `weaponBoxPoses`.
[[nodiscard]] std::optional<double> sidearmHandShare(PlayerState const& state,
                                                     AgentPresentation const& presentation,
                                                     TickPoint now);

/// \brief The side arm on the drawn right arm: `nullopt` without a side arm; else
///   `sidearmSnapPose(suit, w, forearmBone(T, A.right, k_right), A.right, *sidearmHandShare(state,
///   presentation, now))` with `w` the weapon in `sidearmSlot(state)`, `T =
///   torsoSkeletonPose(state, aim.frame, motion)`, `A = humanArmPoses(state, aim, now, motion,
///   presentation)`. Pure.
/// \pre as `weaponBoxPoses`.
[[nodiscard]] std::optional<SidearmSnapPose> sidearmSnapPoseOf(
    PlayerState const& state, WeaponAim const& aim, TickPoint now, BodyMotion const& motion = {},
    AgentPresentation const& presentation = {});

/// \brief The melee slot's drawn box.
/// \pre as `weaponBoxPoses`; the melee slot holds `k_melee` or `k_shock_lance`.
/// \detail `T = torsoSkeletonPose(state, aim.frame, motion)`, `L = humanArmPoses(state, aim, now,
///   motion, presentation).left`, `Fb = forearmBone(T, L, k_left)`, `R = meleeRestBox(suit, w,
///   Fb)`, `G* = meleeGripInHandBox(suit, w, L')` with `L'` = `L`'s joints and the axes
///   `meleeGrabHandAxes(suit, Fb)`, `q = meleeSwingProgress(state)`, `p =
///   meleeStowProgress(state)`:
///   - `q < k_melee_grab_end`: `blendWeaponPose(R, G*, sidearmDrawHandShare(q /
///     k_melee_grab_end))` (the grip slides in a straight line off the rail into the bent hand);
///   - `q < 1`: `meleeBladePose(state, meleeArcProgress(q))`;
///   - `p < k_melee_stow_return_end`: `meleeGripInHandBox(suit, w, L)` (blade in, grip in the
///     returning hand);
///   - `p < 1`: `blendWeaponPose(R, G*, meleeStowGripShare(p))`;
///   - otherwise `R`.
///   So `R` exactly before the grab's grip share leaves 0, `G*` from its share 1 to the arc, `R`
///   again once the put-back ends. Pure.
[[nodiscard]] WeaponBoxPose meleeSlotBox(PlayerState const& state, WeaponAim const& aim,
                                         TickPoint now, BodyMotion const& motion = {},
                                         AgentPresentation const& presentation = {});
```

`idleWeaponPose`: `k_side_arm` -> `sidearmRestBox(suit, w, forearmBone(T, A.right, k_right))`; `k_melee` -> `meleeRestBox(suit, w, forearmBone(T, A.left, k_left))` (`T`, `A` as above). The melee rest's clearance contract and the side-arm "measured, not met" sentence are deleted, along with the `\todo ISSUE 26-10-19-07` line. The precondition's `det >= 1/8` clause is deleted. `weaponBoxPoses`: the melee slot -> `meleeSlotBox(...)`. The side-arm slot is drawing or leaving -> `sidearmSnapPoseOf(...)->gun`; current and settled -> `heldWeaponPose(state, aim)` (unchanged); otherwise its idle pose. Its `\pre` loses the `sidearmLink` clause.

`src/unbound/render/melee_trail.hpp` `buildMeleeTrail`: empty when `meleeSwingProgress(state)` is `nullopt` or `a = meleeArcProgress(q)` is 0. Otherwise up to `N = k_melee_trail_segment_count` slabs at `a_i = a * i / N`, each `meleeBladeReachPose(state, a_i)` with the trail half thickness. Alpha `k_melee_trail_alpha * max(0, 1 - age / k_melee_trail_window_ns)`, `age = (a - a_i) * swing * (1 - k_melee_grab_end) + max(0, elapsed - swing)`. Zero-alpha slabs are omitted; alphas are non-increasing from the newest.

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief The side arm's link: when `sidearmSnapPoseOf(state, aim, now, motion, presentation)` is
///   engaged (`p`): `{p.strap, p.pivot, k_sidearm_hinge_radius, k_forearm_mount_color}`; nullopt
///   otherwise (no side arm). From state alone, so a joined client draws the same. Pure.
/// \pre `aim.frame` unit; as `humanArmPoses`.
[[nodiscard]] std::optional<SidearmHarnessDraw> sidearmHarnessDraw(...);   // same signature

/// \brief What `addMeleeRail` draws: the rail's box and colour.
struct MeleeRailDraw {
    unbound::WeaponBoxPose rail;
    SDL_FColor color;
};

/// \brief The melee rail on the drawn left forearm: when the melee slot holds a weapon,
///   `{meleeRailBox(suit, forearmBone(T, A.left, k_left)), k_forearm_mount_color}` (`T`, `A` as
///   `sidearmSnapPoseOf`); nullopt when the melee slot holds `k_none`. From state alone. Pure.
/// \pre as `sidearmHarnessDraw`.
[[nodiscard]] std::optional<MeleeRailDraw> meleeRailDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion);

/// \brief Emits `meleeRailDraw(...)` when engaged: one `addOrientedBox` (centre, half extents,
///   axes, colour); nothing otherwise. The 2D renderer draws no rail.
/// \pre as `meleeRailDraw`.
void addMeleeRail(unbound::render3d::EntityRenderer& entity_renderer,
                  unbound::PlayerState const& state,
                  unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
                  unbound::TickPoint now, unbound::BodyMotion const& motion);
// addCarrierArms: the side arm's link, then the melee rail (every model), then the tubes, ...
```

## Acceptance criteria

Every criterion holds for each suit (light, medium, heavy), each side-arm weapon (pistol, shotgun, thumper, ball launcher) and each melee weapon (blade, shock lance), at view pitches -89, -45, 0, 45 and 89 deg unless it says otherwise.
1. The right and left `k_forearm` armour meshes of `buildSuitMeshes` are unchanged (existing `suit_mesh_test` passes untouched). `forearmRidgePoint(hull, -tip)` and `forearmRidgePoint(hull, front_along)` are vertices of that side's armour mesh (1e-3 mm, bone rest frame).
2. With the side arm not current and no switch running, `weaponBoxPoses`' side-arm box equals `sidearmRestBox(suit, w, posedSkeleton(...).bones[k_right_forearm])` (1e-6 mm). Its `+up` face centre lies on the posed right ridge line (1e-6 mm). Its front face's top-edge centre is the posed front-edge ridge point. Its forward has a positive dot with the posed forearm direction (elbow -> wrist).
3. Turning only a hand's axes (same shoulder, elbow, wrist) leaves that side's rest box unchanged (on the right also the pin): the rest follows the bone, not the hand.
4. `sidearmPivot`'s rest-frame pin is equidistant from the rest and reference attach points and lies between the elbow and the hull's front edge along the axis.
5. Side-arm draw: hand share 0 for `t <= 1/2` (gun == rest box), 1 from `t >= 9/10` (gun == `sidearmInHandBox` of the drawn right arm), and at `t == 1` the slot's box is `heldWeaponPose`. The hand-share functions are continuous, and `sidearmSnapPose` is continuous in its share: shares `s` and `s + 1e-6` give gun centres within 1e-3 mm. Put-away: 1 for `t_s <= 1/15`, 0 from `t_s >= 1/3`.
6. `sidearmSnapPose`'s attach point keeps `dot(A - P, k) == 0` and `|A - P|` linear in the share. The strap runs from the pin to the attach point.
7. With no swing and no put-back, the melee slot's box equals `meleeRestBox(suit, w, posedSkeleton(...).bones[k_left_forearm])` on every hold of the left arm (ready, steady, laser, the heavy's large gun). `meleeRailDraw`'s box lies on the same ridge stretch.
8. Melee grab: at `q = 0` the melee box is the rest box. At grab share 1 (`g >= 9/10`) it is `meleeGripInHandBox` of the drawn left arm, whose hand is the grab hand: forward orthogonal to the posed left ridge direction, wrist equal to the hold's. Through the grab the posed left forearm bone equals the hold's.
9. Arc: for `k_melee_grab_end <= q < 1` the melee box equals `meleeBladePose(state, meleeArcProgress(q))`, and its tip stays on the sim's reach once `meleeArcProgress(q) >= k_melee_extend_fraction`. The trail is empty during the grab.
10. Put-back: for `p` in `[3/5, 9/10)` the box moves from the in-hand grip to the rest box; from `p >= 9/10` it is the rest box. At the end (`p == 1` or `nullopt`) the left arm equals the hold arm (`humanArmPoses` with no melee rule), bit for bit.
11. `humanArmPoses` equals `settledHoldArms` bit for bit whenever the switch is settled, no reload runs, no swing is in flight and no put-back runs. The right arm never depends on the melee state.
12. The old symbols are gone: `SidearmRestRule`, `k_sidearm_rest`, `k_sidearm_seat_gap`, `SidearmHarnessState`, `SidearmLink`, `sidearmLink`, `sidearmHarnessPose`, `SidearmHarnessPose`, `sidearmSeatOffset`, `sidearmDrawHarness`, `sidearmPutAwayHarness`, `sidearmHarnessState`, `k_sidearm_seat_end`, `k_sidearm_unseat_end`, `detail::forearmRestPose`, `k_forearm_rest_gap_mm`, `sidearm_model`, `search --sidearm`. Also gone: `docs/issues/high-26-10-19-07-sidearm-harness-clearance.md` and every link to it.
13. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests from the headers only. Assert relations; never pin a hull radius, a pin position in mm, a schedule fraction beyond the documented bounds, or a colour value. Sample suits x weapons x pitches as in the acceptance criteria.

- `forearmHull`: per suit and side, the `\detail` relations (`elbow` equals the skeleton's forearm joint; unit, orthogonal `axis`/`side`; `0 < front_along < L` with `L` the core forearm's length; taper; `side.z == 0`). The left hull is the right one mirrored in x. Precondition `k_center` is undefined (not tested).
- `forearmRidgePoint` / `Direction` / `Normal`: linear in `along` (three points collinear); at `along = 0` the distance to the axis is `elbow_outer_radius`, at `front_along` `front_outer_radius`; the direction is unit with positive `axis` component; the normal is unit, orthogonal to the direction, positive on `side`, `z == 0`. The mesh-vertex relation of criterion 1 (render test, beside `suit_mesh_test`).
- `forearmMountPoint`: the rest bone gives the identity; a rotated and translated bone moves the point rigidly (distances to `bone.origin` kept).
- `forearmRidgeBox`: the three face relations of its `\detail` for arbitrary `half` (including a zero axis) and arbitrary bones; axes orthonormal and right-handed (`up == cross(right, forward)`).
- `sidearmRestBox`, `meleeRestBox`, `meleeRailBox`: each equals `forearmRidgeBox` of its documented inputs; the rail's ridge stretch equals the rested grip's (`+up` face centres equal, rail half length equals the grip's).
- `meleeGrabHandAxes`: unit, orthogonal, forward orthogonal to the carried ridge direction; with the rest bone `up` is world up and forward points to the left side (`x < 0`).
- `forearmBone`: equals `posedSkeleton(...).bones[k_*_forearm]` bit for bit on settled holds, a side-arm draw, a tube switch and a melee grab, for both sides; independent of `arm.hand_forward` / `hand_up`.
- `sidearmAttachPoint`: equals the documented trigger-box point (bottom-rear edge centre: it lies on the trigger box's bottom face plane and its rear face plane); rigid under box motion.
- `sidearmInHandBox`: `gripPalmPoint(box, w, suit, k_right) == palmCenter(suit, arm)`; axes as documented; equals `heldWeaponPose` (1e-6 mm) for a settled side-arm hold.
- `sidearmPivot`: equidistance; on the ridge line; along-range `[0, front_along]` for every suit x side arm; carried rigidly by the bone.
- `sidearmSnapPose`: share classes `< 0`, 0, (0, 1), 1, `> 1` (clamped ends equal 0 and 1); endpoint equalities; `dot(A - P, k) == 0`; `|A - P|` linear in the share; strap end points `P` and `A` (`center -/+ forward * half_extents.z`), strap axes orthonormal; rigid covariance. The degenerate branch: a constructed arm whose `A_h - P` is parallel to `A_r - P` yields finite, orthonormal output. The `|A - P| < 1 mm` precondition violation is undefined (not tested).
- `sidearmDrawHandShare`, `sidearmPutAwayHandShare`, `meleeStowGripShare`, `meleeStowOpenShare`, `sidearmPutAwayOpenShare` (new `r`): values at and around each documented bound, monotonicity, continuity, range [0, 1]. Do not test the eased values between bounds.
- `meleeArcProgress`: 0 on [0, `k_melee_grab_end`], 1 at 1, linear between (midpoint relation).
- `meleeStowProgress`: `nullopt` with cooldown 0, during the swing; 0 at `elapsed == swing`; 1 from `swing + k_melee_stow_duration` while cooldown remains.
- `sidearmHandShare`, `sidearmSnapPoseOf`, `meleeSlotBox`, `idleWeaponPose`, `weaponBoxPoses` (side-arm and melee slots): the case lists of their `\detail` (criteria 2, 5, 7-10).
- `humanArmPoses` melee rules: grab keeps the hold's three joints; grab hand at grab share 1 equals the `G_t` axes; arc unchanged relative to `meleeHandPoint(state, a)`; put-back endpoints and the joint equality from `p >= 1/2`; `open_share` of the left arm in [0, 1] and 0 outside the grab and put-back; criterion 11.
- `buildMeleeTrail`: empty during the grab; slab count and age monotonicity over the arc; fades over the cooldown tail.
- `sidearmHarnessDraw` / `meleeRailDraw`: equal their documented compositions; `nullopt` without a side arm / with `k_none` in the melee slot.
- Smoke (one test through the app's entry points, `weaponBoxPoses`, `sidearmHarnessDraw`, `meleeRailDraw`, `humanArmPoses`): medium suit, loadout `melee, pistol, chaingun_s`, settled on `chaingun_s`. (1) The pistol's box is its rest box on the posed right forearm, the rail on the left. (2) A switch to the pistol: sample the 20 ms draw in 1 ms steps; the box starts at rest, ends at `heldWeaponPose`, the strap always joins the pin to the gun's attach point. (3) Settled on the pistol, commit a melee swing (set `melee.cooldown_remaining` to the cooldown): sample the swing and the put-back in 5 ms steps; the melee box goes rest -> in-hand grip -> blade -> in-hand grip -> rest, and the left arm returns to its hold.
- Must not be tested: hull radii, pin coordinates, any eased value between bounds, `k_forearm_mount_color`'s value, the strap/rail section numbers, the grab's 25 ms or the put-back's 50 ms as literals (use `k_melee_grab_end`, `k_melee_stow_duration` relations), any clearance (out of scope).

## Playtest steps

Build `bazel build //tools/scene_viewer` first. `V=bazel-bin/tools/scene_viewer/scene_viewer`. Every shot is 1280x720. In-game confirmation: `./play`, slow to 5 % with Keypad -, Keypad * resets. The orchestrator replaces P-ARM-24 and P-ARM-01's melee bullet with these.

1. Side-arm rest (`tools/scene_viewer/scenes/sidearm_a_snap.sh`, sequences `rest_small`, `rest_melee`, `rest_impaler`; mesh and body, each suit, side / front / first).
   - Correct: the pistol lies along the outer (pinky) side of the right forearm armour. Its top is on the armour's centre line, its muzzle at the armour's front edge pointing at the hand, its grip pointing away from the arm. A grey strap runs from a pin on the armour ridge to the back of the grip.
   - Wrong: a gap between gun and armour in mesh mode, the gun under the forearm behind the wrist, the gun tilted with the hand.
   - Over-corrected: the gun sunk into the armour in mesh mode.
   - Accepted: in body mode it sits a little inside the thicker forearm; a long side arm reaches past the elbow.
2. Rest follows the bone (in game, each suit, pistol plus a small gun drawn; look from -89 to +89 deg slowly, third person side).
   - Correct: the pistol stays on the forearm armour at every pitch while the right hand bends on the small gun's grip.
   - Wrong: the pistol turns with the wrist or leaves the forearm.
3. Draw (`sidearm_a_snap.sh` `draw_melee`, `draw_small`, `draw_up75`, `draw_down75`; frames 310-330).
   - Correct: 310-320 the arm comes forward and the hand opens. 320-328 the pistol swings in one arc about the pin, the strap turning about it, into the open palm. 328-330 the hand closes. At full speed it is an instant snap.
   - Wrong: two separate motions (swing, then a sideways slide), the pin moving along the arm, the strap stretching visibly on a straight wrist, frames 320-328 identical.
   - Accepted: the pistol passes through the forearm, hand, body or thrusters on the way.
4. Put-away (`put_away`, frames 310-460).
   - Correct: the hand opens, the pistol arcs back onto the forearm armour by about 360, then the hand turns to its next pose.
   - Wrong: a flip of the hand, the pistol landing anywhere but its rest.
   - Repeat 1, 3 and 4 with `--weapons melee,shotgun`, `melee,thumper`, `melee,ball_launcher`: each lands on the armour with its muzzle at the front edge.
5. Melee rest (`$V --suit <s> --suit-model mesh --weapons melee,pistol --camera side --distance 1500 --do "switch:1@0" --at 300`, then `--camera front`; repeat with `--suit-model body`, and with `--weapons shock_lance,pistol`).
   - Correct: a short flat grip (10 cm) lies along the outer side of the left forearm armour, its front at the armour's front edge.
   - Wrong: a 20 cm stub, a blade, the grip off the arm.
   - Also check with the left hand steadying a small gun (medium `melee,pistol,chaingun_m`, `switch:2@0`) and with the wrist laser held (in game, V): the grip stays on the left forearm.
6. Melee grab, arc and put-back (`tools/scene_viewer/scenes/fold_b_melee.sh`, rewritten: each suit, mesh and body, side and front, `--weapons melee,pistol --do "switch:0@0,fire@300" --at 300,305,310,315,320,325,330,335,340,360,450,555,560,570,580,590,600,620`).
   - Correct: in the first 25 ms after the commit the left hand bends sideways to the pinky side and opens. The grip slides straight forward off the thin rail into the palm, and the hand closes. The swing then starts with the blade out almost at once (one frame). About 250 ms after the commit the blade is gone. The closed hand comes back beside the forearm, opens, the grip slides back onto the rail, and the hand turns back.
   - Wrong: no grab (the blade appears at the arc start), the grip moving sideways rather than forward, the blade growing over many frames, the grip popping back with no slide.
   - Accepted: the hand jumps from the grab pose to the arc start; a small elbow step on the way back; clipping anywhere.
   - In game (5 %, E): the same, and the trail starts only when the arc does.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own; commit per step.
1. `forearm_hull.hpp` + target; `suit_mesh.cpp` reads it (delete its `k_hull_arc`, `k_hull_facets`; keep `k_band_end_inset_share` for the other bands); the hull tests. Mesh bit-identical.
2. Rename `sidearm_harness.hpp` -> `forearm_mounts.hpp` (target and every dep), add `k_melee_rail_section`; nothing else changes yet (the old rest rule stays for one step).
3. `forearm_mount.hpp` + target; `forearmBone` in `human_arm_pose.hpp` with `detail::poseArm` calling it; tests for both. No behaviour change.
4. Side-arm geometry beside the old link: `sidearmAttachPoint` (public; rename the old `detail::sidearmAttachPoint` to `detail::sidearmEnvelopeAttachPoint` until step 5 deletes it), `sidearmInHandBox` made public (the old link's calls follow the rename), `sidearmPivot`, `SidearmSnapPose`, `sidearmSnapPose`. Tests of these. No caller yet; no schedule change.
5. Side-arm switch-over: `k_sidearm_swing_end` = 9/10, `sidearmDrawHandShare`, `sidearmPutAwayHandShare`, `sidearmPutAwayOpenShare` and the `humanArmPoses` put-away on `k_sidearm_open_end`. `weapon_motion.hpp` gets `sidearmHandShare`, `sidearmSnapPoseOf`, and the side-arm cases of `idleWeaponPose` and `weaponBoxPoses`. `entity_effects` `sidearmHarnessDraw` and the colour rename. Delete the old link API and its constants, `SidearmRestRule`/`k_sidearm_rest`/`k_sidearm_seat_gap`, `sidearm_model` and both old side-arm test files, `search --sidearm`, the issue file and its links. Adapt `weapon_motion_test`, `entity_effects_test`, `large_arm_pose_test` and any other test naming removed symbols to the new contract. Update `sidearm_a_snap.sh`'s comments.
6. Melee data and timing: `k_melee_grip_half_extents`, `k_melee_folded_length`, `weaponFoldedHalfExtents`, the palm-width `static_assert`; `k_melee_grab_end`, `k_melee_stow_duration` (+ its `static_assert`), `meleeArcProgress`, `meleeStowProgress`; tests. No caller yet.
7. Melee switch-over: `meleeGripInHandBox`, the put-back constants and shares, and the `humanArmPoses` melee rules with their doc consequences. `meleeBladeReachPose`/`meleeBladePose`/`meleeHandPoint`/`meleeHandDirection` take the arc progress, and `k_melee_extend_fraction` becomes 1/18. `meleeSlotBox`, `idleWeaponPose`'s melee case, `weaponBoxPoses`' melee slot; `buildMeleeTrail`. `meleeRailDraw`/`addMeleeRail` and `addCarrierArms`. Delete `detail::forearmRestPose` and `k_forearm_rest_gap_mm`. Adapt the melee tests (`weapon_motion_test`, `melee_trail_test`, `app/human_arm_pose_test`, `large_arm_pose_test`, `motion_relations_test`, `weapon_clearance_test` where they pin the old rest or the old swing timing). Rewrite `fold_b_melee.sh`.

Steps 1-3 touch files disjoint from other open plans' usual areas (modelling suit, render suit_mesh). Steps 4-7 touch `human_arm_pose.hpp` and `weapon_motion.hpp`, so they cannot run in parallel with any plan editing those headers or `humanArmPoses`.

Docs for the orchestrator at merge (not the coder): STATUS "Hands/arms" and "Melee" bullets; MAP (`modelling/suit`: `forearm_hull.hpp`, `forearm_mounts.hpp`; animation "Weapons": `forearm_mount.hpp`, `sidearm_model.hpp` removed; `tools/arm_layout` modes); PLAYTEST (P-ARM-24 and P-ARM-01 melee bullet replaced by the steps above); the follow-up issue and 26-09-20-11 (b) as stated in "Out of scope" and "Current state".

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`forearm_mount.hpp` does not include `human_arm_pose.hpp`; `:weapon` -> `:skeleton` -> `:human_arm` -> `:forearm_mount`).
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; no sim, wire or state change).
- [x] Acceptance criteria and test contract cover every "In" scope line (S1: 1; S2: 2-3; S3: 4-6; S4: 7; S5: 8-11; S6: 9; S7: 12).
- [x] Open questions empty.
