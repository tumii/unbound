# PLAN-sidearm-ring-link: the side arm's ring link (SA-6)

Status: ready
Pair: normal
Backlog source: docs/backlog/sidearm-improvements.md
Concept sources: guidance/unbound - armors - public summary.csv row `side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time`; guidance/unbound - weapons - public summary.csv side arms `general,"... side arms are mounted to the right arm, always ready"`. No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The side arm's link becomes the ring the draft asks for: "metal bar can be modelled as ring (rectangle back, round front, elongated) penetrating the arm between Elle and Speiche on its back and the side-arms grip at almost its lowest farthest behind point with its front".
The draw follows the draft: "the hand is opened, the sidearm is rotated from its currently correct place on the lower arm bone into the open palm, hand then closes ... after gripping, the gun will still be tilted/snapped into position by the hand, which is fine".
The put-away is "the same in reverse, straighten the gun, let the mechanism take it back, while reaching for another gun".
Today the gun's arc cuts up to 28 mm through the own forearm. The new arc touches neither the body nor the right arm on any measured case (probe below).

## Scope

- In:
  - The pin moves from the forearm armour's ridge into the forearm, on its dorsal side between the bones.
  - The strap box and pin sphere become a ring: a flat stadium loop with a straight back bar through the forearm and a round front end through the grip's lower back corner.
  - The gun's arc ends in a straight-wristed open hand fixed to the forearm (the link hand), so the arc is rigid with the forearm.
  - Draw: the right hand reaches the link hand, the gun arcs in, then the hand closes while turning into the held grip (the settle).
  - Put-away: the hand turns the gun from the held grip into the link hand (straightens it), opens, the gun arcs back, and the hand reaches for the next gun.
  - The 3D renderer draws the ring.
  - Closes ISSUE 26-10-26-07.
- Out:
  - The rest box `sidearmRestBox` (unchanged, decision 11).
  - The melee grab and put-back. They reuse `sidearmDrawHandShare`, `sidearmDrawOpenShare`, `k_sidearm_reach_end` and `k_sidearm_swing_end`; these four stay unchanged.
  - The draw duration (50 ms) and the put-away clock.
  - The 2D renderer (draws no link).
  - The first-person view, thrusters, tubes, another held gun, and the body-mode forearm sink of ISSUE 26-10-26-08: not measured here, the issue stays open for them.
  - ISSUE 26-10-26-11 (untouched).
  - Any hold table or residual.

## Current state

- `src/unbound/animation/sidearm_hand.hpp/.cpp` (target `//src/unbound/animation:human_arm`):
  - `sidearmInHandBox(suit, w, arm)`: reads only the wrist and hand axes of `arm`.
  - `sidearmAttachPoint(box, w)`: the trigger box's bottom rear edge centre.
  - `sidearmPivot(suit, w, right_forearm)`: the point on the right hull's armour ridge line equidistant from the rest attach point and the attach point in the reference straight-wristed hand. The reference arm: wrist `joint[k_right_hand]`, `hand_forward = H.axis`, `hand_up = detail::levelUp(H.axis, H.side)`.
  - `sidearmSnapPose(suit, w, right_forearm, right_arm, hand_share)` returns `{gun, strap, pivot}`:
    - the attach point turns about the pin from the rest box `R` to the in-hand box `B = sidearmInHandBox(suit, w, right_arm)`, its radius lerped;
    - the gun's axes are `blendWeaponPose(R, B, s)`;
    - the strap is a box from pin to attach point, section `k_sidearm_strap_section` (12 x 4 mm).
  - Shares:
    - `k_sidearm_reach_end` 1/2, `k_sidearm_swing_end` 9/10 (draw);
    - `k_sidearm_open_end` 1/15, `k_sidearm_swing_back_end` = `k_tube_in_end` 13/30 (put-away);
    - `sidearmDrawHandShare`, `sidearmPutAwayHandShare`, `sidearmDrawOpenShare`, `sidearmPutAwayOpenShare(t, e)`.
  - `\todo ISSUE 26-10-26-07` on `sidearmPivot`, `\todo ISSUE 26-10-26-08` on `sidearmSnapPose`.
- `unbound/modelling/suit/forearm_mounts.hpp` (target `//unbound/modelling:forearm_mounts`):
  - `StrapSection`, `k_sidearm_strap_section`, `k_sidearm_hinge_radius` (6 mm), `k_melee_rail_section` (stays).
  - Its header comment names `animation/human_arm_pose.hpp` for `sidearmSnapPose`; the function is in `sidearm_hand.hpp`.
- `src/unbound/animation/forearm_mount.hpp`:
  - `forearmMountPoint(forearm, hull, rest_point)` carries a rest point by the posed forearm bone;
  - `sidearmRestBox`;
  - `HandAxes {forward, up}`.
- `unbound/modelling/suit/forearm_hull.hpp` `forearmHull(suit, side)`:
  - `elbow` (= the forearm bone's rest joint), unit `axis` toward the wrist, `side` (outward and down), `front_along`;
  - `elbow_outer_radius = r + t` and `thickness = t`, with `r` the core forearm's radius at the elbow.
- `src/unbound/animation/hand_target.hpp`:
  - `forearmBone(torso, arm, side)` depends only on the three joints, never on the hand axes;
  - `detail::readyArmPose`, `detail::solvedArmPose`, `detail::handFromWrist`, `detail::slerpedHand`, `detail::levelUp`.
- `src/unbound/animation/weapon_motion.hpp`:
  - `sidearmHandShare` gives the snap share: draw `sidearmDrawHandShare(t)`, put-away `sidearmPutAwayHandShare(t_s)`, 1 when carried or drawn from the carry, 0 under the lance.
  - `sidearmSnapPoseOf` calls `sidearmSnapPose(suit, w, forearmBone(T, A.right, k_right), A.right, share)`.
  - `weaponBoxPoses` draws the side-arm slot as `sidearmSnapPoseOf(...)->gun` while drawing or putting away, and as `heldWeaponPose` once settled.
- `src/unbound/animation/human_arm_pose.cpp` (`humanArmPoses` switch rules):
  - Side-arm draw (about lines 356-371): the right target slerps from `start` to the held grip target `right` by `armReadyEase(t / k_sidearm_reach_end)` for `t < 1/2`, and is `right` after. Open share `sidearmDrawOpenShare(t)`.
  - Side-arm put-away (about lines 450-486):
    - `from` = grip on `firingWeaponPose` (or on `handCarryPose` for the carry case), `to` = the incoming hand-over grip or the ready hand;
    - `share` = 0 below `k_sidearm_open_end`, then `armReadyEase((t_s - open_end) / (end - open_end))`;
    - right target `from` while the share is 0, else `slerpedHand(from, to, share, chest.right)`;
    - hint `blendedHint(sidearm_hint, incoming_hint, share)`;
    - open share `sidearmPutAwayOpenShare(t_s, end)`.
- `src/unbound/animation/human_arm_pose.hpp`: the Doxygen of `humanArmPoses` states both rules (bullets "Side-arm draw" and "Side-arm put-away").
- `src/unbound/render/entity_effects.hpp/.cpp`:
  - `SidearmHarnessDraw {strap, hinge, hinge_radius, color}`, `sidearmHarnessDraw`;
  - `addSidearmHarness`: one oriented box and one sphere, in `k_forearm_mount_color`.
  - The orchestrator's critic reported this strap as "the thin grey rod at the right wrist".
- `EntityRenderer::addOrientedCylinder(center_mm, axis, radius_mm, half_length_mm, color, glow = 0)` (`render/entity_renderer.hpp`): it ignores a non-unit axis or a non-positive size.
- Status: `docs/status/animation.md` names the "side-arm snap"; ISSUE 26-10-26-07 (mechanism rework), 26-10-26-08 (snap clearance unmeasured).

## Design

### Probes

Both probes ran on BASE `690a4f0` (`generated/probe/sidearm-ring-1/` and `-2/`). The sanity checks passed:
- today's `sidearmPivot` re-derived within 2e-13 mm;
- `sidearmSnapPose(.., 1)` and `sidearmInHandBox` match each other and `heldWeaponPose` within 4e-13 mm;
- round 2 reproduced round 1's baseline depths.

Grid: 3 suits x 7 side arms x pitches -60..60 step 15 (settled hold arms, zero motion) x arc shares 0..1 step 1/8. The ready arm was checked at pitch 0.
Depth was sampled every 12 mm over the gun's parts (fold 1, trigger box excepted). It was measured against:
- the core body on the torso skeleton (arm parts excepted);
- the right arm's upper-arm and forearm capsules (core radii) and the elbow ball.

- Pin on the dorsal line at depth share 0.5 of the core elbow radius (round 1, A rows):
  - it lies at 0.38 to 0.63 of the forearm's length from the elbow;
  - ring length 170 to 222 mm, arc angle 98 to 114 degrees;
  - the axle `k` is mostly dorsal (`k . dorsal` 0.77 to 0.83, `|k . axis|` at most 0.14): the back bar runs through the forearm from its back to its front, between the bones;
  - a 14 mm back bar stays inside the core forearm by 7.7 to 13.1 mm (centreline).
  - At depth share 1.0 the bar leaves the forearm by up to 19.9 mm; at 0.0 it sits on the axis.
- Arc into the link hand (round 1): depth 0.0 mm on every case, the ready arm included. The settle (hand turning link to held with the gun in it) is 0.0 mm too.
  - Today's arc reaches up to 27.7 mm into the right forearm (medium revolver at +60; light thumper 13.7 at 0).
  - The ring length changes along the arc by at most 1.5 mm, because the posed wrist lies up to 1.5 mm from the rest wrist carried by the forearm bone.
- Arc into the held box with the new pin (round 2, `arc_B`): up to 28.2 mm. Arc into a wrist-straightened hand with its roll kept (`arc_S`): up to 31.4 mm. Both rejected: only an arc end fixed to the forearm clears.
- The settle turns the hand by light 53 to 123 degrees, medium 42 to 86, heavy 140 to 149 (mostly a roll about the barrel). It lasts 20 ms at the end of the draw and 20 ms at the start of the put-away (first planned as 5 and 10 ms; see the hand-follow bound below). Benjamin chose this over the arc that cuts the forearm (2026-11-29).
- In the held pose the ring is up to 31 mm longer or shorter than along the arc; it is drawn at its current length (as today's strap).

### Modules and files

- `unbound/modelling/suit/forearm_mounts.hpp`:
  - removes `k_sidearm_strap_section` and `k_sidearm_hinge_radius`;
  - adds `k_sidearm_ring_width` and `k_sidearm_ring_bar_radius`;
  - fixes the header comment (`StrapSection` stays for the melee rail).
- `src/unbound/animation/sidearm_hand.hpp/.cpp`:
  - the pin's construction;
  - `sidearmLinkHandAxes`, `sidearmRing`, `SidearmRing`;
  - `SidearmSnapPose::ring` replaces `strap`, and the arc ends in the link hand;
  - the put-away shares (`k_sidearm_straighten_end`, `k_sidearm_open_end` moves);
  - `sidearmDrawSettleShare`, `sidearmPutAwayStraightenShare`;
  - `detail::sidearmLinkTarget`.
- `src/unbound/animation/human_arm_pose.cpp/.hpp`: the draw and put-away right-hand rules and their Doxygen.
- `src/unbound/animation/weapon_motion.hpp`: `sidearmHandShare`'s draw case (one call and one Doxygen phrase).
- `src/unbound/render/entity_effects.hpp/.cpp`: `SidearmHarnessDraw` carries the ring; `addSidearmHarness` draws it.
- No new target, no new dependency edge (`:human_arm` already depends on `:forearm_mount`, `//unbound/modelling:forearm_mounts` and `:forearm_hull`; render already on `:weapon` and `:human_arm`). Presentation only: no sim, wire, kernel hash, snapshot or threading change.

### Numbers

- `k_sidearm_ring_width = 14 * mm` (`forearm_mounts.hpp`): the ring's centreline width (the back bar's length and the front end's diameter). Engineering: the trigger box is 30 mm wide, and a 14 mm bar stays 7.7 mm or more inside the core forearm (probe). Judged in pictures.
- `k_sidearm_ring_bar_radius = 3 * mm` (`forearm_mounts.hpp`): the round bar's radius. Engineering. The back bar's surface then stays at least 4.7 mm inside the core forearm.
- `k_sidearm_pin_depth_share = 0.5` (`sidearm_hand.hpp`): the dorsal line's distance from the forearm axis, as a share of the core forearm radius at the elbow (probe round 1).
- `k_sidearm_ring_arc_segments = 6` (`sidearm_hand.hpp`): segments of the round front end; engineering.
- Hand-follow bound (addendum after the first coder run):
  - `resolveHandFollow` (`animation/hand_follow.hpp`) reads any hand turn faster than `k_hand_follow_jump_rad_per_ms` (20 degrees/ms) as a jump.
  - The heavy's settle is up to 149 degrees, eased by smoothstep (peak rate 1.5 times the mean). In 5 ms (settle) or 10 ms (straighten) that breaks the bound: `hand_follow_test` failed on the heavy (draw 2->1, 3->1; put-away 1->2, 1->3; turning inside the window).
  - The coder measured a 20 ms settle, [3/5, 1) of the draw: it clears every draw failure (about 11 degrees/ms mean times 1.5).
  - So both turns take 20 ms:
    - the draw's settle [3/5, 1);
    - the put-away's straighten [0, 2/15).
  - The reach keeps its verified 25 ms. On the draw the gun's arc overlaps the end of the reach.
- Draw (side arm only; the melee keeps `k_sidearm_reach_end`, `k_sidearm_swing_end`, `sidearmDrawHandShare` and `sidearmDrawOpenShare` unchanged):
  - reach [0, 1/2) (`k_sidearm_reach_end`): the hand moves from its start to the link hand, opening;
  - arc [3/10, 3/5) (`k_sidearm_draw_arc_start`, `k_sidearm_draw_arc_end`): the gun swings in by `sidearmDrawArcShare`. It starts while the hand finishes its reach and lands 5 ms after the hand has arrived;
  - [1/2, 3/5): the hand waits open on the link hand;
  - [3/5, 1): the hand closes (`sidearmDrawGripOpenShare`) and settles from the link hand to the held grip by `sidearmDrawSettleShare` (20 ms).
- Put-away:
  - `k_sidearm_straighten_end = 2/15` (20 ms of 150): the hand turns the gun from the held grip into the link hand.
  - `k_sidearm_open_end` 1/15 -> `1/6` (25 ms): the hand opens over [2/15, 1/6), and the gun starts its arc back at 1/6, when the hand also leaves.
  - `k_sidearm_swing_back_end` stays `k_tube_in_end` (13/30), so the arc back takes 40 ms (today 55).
- `weapon_motion.hpp` `sidearmHandShare` takes `sidearmDrawArcShare(t)` for the draw in place of `sidearmDrawHandShare(t)`.

### Public API sketch

`unbound/modelling/suit/forearm_mounts.hpp`:

```cpp
// What the forearm armour carries, as plain data: the side arm's link on the right forearm (a ring
// from a pin inside the forearm's back to the gun's grip, animation/sidearm_hand.hpp
// `sidearmSnapPose`) and the melee grip's rail on the left one (animation/forearm_mount.hpp).

/// \brief The side arm's ring: the centreline width of the flat loop (its straight back bar's
///   length and its round front end's diameter), 14 mm.
inline constexpr MilliMeterI32 k_sidearm_ring_width = 14 * mm;

/// \brief The radius of the ring's round bar, 3 mm.
inline constexpr MilliMeterI32 k_sidearm_ring_bar_radius = 3 * mm;
```

`src/unbound/animation/sidearm_hand.hpp` (new or changed; the four draw declarations used by the melee are unchanged):

```cpp
/// \brief The dorsal line the link's pin lies on: its distance from the right forearm hull's axis
///   as a share of the core forearm radius at the elbow (`hull.elbow_outer_radius -
///   hull.thickness`): 1/2.
inline constexpr double k_sidearm_pin_depth_share = 0.5;

/// \brief The link's pin inside the right forearm, carried by `right_forearm`: the point on the
///   forearm's dorsal line equidistant from `w`'s attach point at rest and in the link hand.
/// \pre `suit` valid; `weapon::describe(w).category == k_side_arm`; `right_forearm` orthonormal.
/// \detail In the rest frame of `H = forearmHull(suit, k_right)` with the rest bone `I` (`origin
///   = H.elbow`, unit body axes):
///   - `A_r = sidearmAttachPoint(sidearmRestBox(suit, w, I), w)`;
///   - the reference arm: `wrist = joint[k_right_hand]` (`joint = suitSkeleton(suit).joint`),
///     `hand_forward = H.axis`, `hand_up = detail::levelUp(H.axis, H.side)`;
///     `A_h = sidearmAttachPoint(sidearmInHandBox(suit, w, reference), w)`;
///   - `D` = `(1, 0, 0)` minus its `H.axis` component, normalised (the forearm's back: outward for
///     a hand held thumb up);
///   - `E = H.elbow + D * (k_sidearm_pin_depth_share * (H.elbow_outer_radius - H.thickness))`;
///   - `d = A_h - A_r`, `M = (A_r + A_h) / 2`;
///   - `P0 = E + H.axis * dot(M - E, d) / dot(H.axis, d)`.
///   Returns `forearmMountPoint(right_forearm, H, P0)`.
///   Relations, for every suit and every side-arm weapon:
///   - `|P0 - A_r| == |P0 - A_h|` (1e-6 mm);
///   - `P0 - E` is parallel to `H.axis`;
///   - `dot(H.axis, d) > 0`;
///   - `0 < dot(P0 - H.elbow, H.axis) < H.front_along`;
///   - with `k0 = unit(cross(A_r - P0, A_h - P0))`, both back-bar ends `P0 +- k0 *
///     k_sidearm_ring_width / 2` lie inside the core right forearm capsule (the `k_forearm` part of
///     `suitCoreBody(suit)`, right side): their distance from its axis segment is below the
///     capsule's radius there.
///   Pure.
[[nodiscard]] Vec3<Length> sidearmPivot(suit::SuitType suit, weapon::WeaponType w,
                                        BoneFrame const& right_forearm);

/// \brief The axes of the link hand, the open right hand the ring hands the side arm to: the
///   reference hand of `sidearmPivot` carried by `right_forearm`: `forward =
///   boneDirection(right_forearm, H.axis)`, `up = boneDirection(right_forearm,
///   detail::levelUp(H.axis, H.side))`, `H = forearmHull(suit, k_right)`. Unit, orthogonal; turn
///   rigidly with `right_forearm`; independent of any hand. Pure.
/// \pre `suit` valid; `right_forearm` orthonormal.
[[nodiscard]] HandAxes sidearmLinkHandAxes(suit::SuitType suit, BoneFrame const& right_forearm);

/// \brief Segments of the ring's round front end: 6.
inline constexpr std::size_t k_sidearm_ring_arc_segments = 6;

/// \brief The ring's centreline as a closed loop of points: the back bar `points[0] ->
///   points[1]`, the right side `points[1] -> points[2]`, the round front end `points[2] .. points[2
///   + k_sidearm_ring_arc_segments]`, the left side back to `points[0]`.
struct SidearmRing {
    std::array<Vec3<Length>, k_sidearm_ring_arc_segments + 3> points;
};

/// \brief The ring from the pin `pivot` to the attach point `attach`, its back bar along `axle`.
/// \pre `|attach - pivot| > k_sidearm_ring_width`; `axle` unit and `|cross(axle, unit(attach -
///   pivot))| >= 1e-3` (otherwise undefined).
/// \detail `u = unit(attach - pivot)`; `q` = `axle` minus its `u` component, normalised; `h =
///   k_sidearm_ring_width / 2`; `C = attach - u * h`. `points[0] = pivot - q * h`, `points[1] =
///   pivot + q * h`, `points[2 + j] = C + (q * cos(pi * j / N) + u * sin(pi * j / N)) * h` for `j =
///   0 .. N`, `N = k_sidearm_ring_arc_segments`. So `points[2 + N / 2] == attach` (the front end
///   passes through the grip at the attach point), `points[2] = C + q * h`, `points[2 + N] = C - q
///   * h`. Every point lies in the plane through `pivot` spanned by `q` and `u`; the back bar is
///   centred on `pivot` and `k_sidearm_ring_width` long; consecutive points of the front end are
///   `h * 2 sin(pi / (2 N))` apart. Pure.
[[nodiscard]] SidearmRing sidearmRing(Vec3<Length> const& pivot, Vec3<Length> const& attach,
                                      Vec3<double> const& axle);

/// \brief The side arm on its link: the gun's box, the ring and the pin.
struct SidearmSnapPose {
    WeaponBoxPose gun;
    SidearmRing ring;
    Vec3<Length> pivot;
};

/// \brief The side arm `w` at `hand_share` between its rest on `right_forearm` (0) and the right
///   hand of `right_arm` (1), its attach point turned about the link's pin.
/// \pre as `sidearmPivot`; `right_arm`'s hand axes unit and orthogonal; `hand_share` finite
///   (clamped to [0, 1]); `|A_r - P| >= 1 mm` and `|A_L - P| >= 1 mm` (true on every pose the game
///   makes, otherwise undefined).
/// \detail `R = sidearmRestBox(suit, w, right_forearm)`; `X = sidearmLinkHandAxes(suit,
///   right_forearm)`; `L` = `right_arm` with `hand_forward = X.forward`, `hand_up = X.up` (its
///   wrist kept); `B_L = sidearmInHandBox(suit, w, L)` (the gun in the link hand); `P =
///   sidearmPivot(suit, w, right_forearm)`; `A_r = sidearmAttachPoint(R, w)`, `A_L =
///   sidearmAttachPoint(B_L, w)`, `r0 = A_r - P`, `r1 = A_L - P`; `s = clamp(hand_share, 0, 1)`.
///   - Axle: `k = unit(cross(r0, r1))`; when `|cross(r0, r1)| < 1e-9 * |r0| * |r1|`: `k =
///     unit(cross(r0, n'))`, or `unit(cross(r0, v'))` when that is shorter than `1e-9 * |r0|`
///     (`n'`, `v'` the ridge normal and direction of `forearmHull(suit, k_right)` carried by
///     `boneDirection(right_forearm, .)`); `phi = atan2(|cross(r0, r1)|, dot(r0, r1))`.
///   - `s < 1`: `A = P + Rot(k, s * phi)(r0 / |r0|) * ((1 - s) * |r0| + s * |r1|)`; `gun`: the axes
///     of `blendWeaponPose(R, B_L, s)`, `R`'s half extents, the centre for which
///     `sidearmAttachPoint(gun, w) == A`.
///   - `s == 1`: `gun = sidearmInHandBox(suit, w, right_arm)` (the gun in the hand as it is: the
///     link hand while the gun arrives, the settling or held hand after).
///   - `ring = sidearmRing(P, sidearmAttachPoint(gun, w), k)`; `pivot = P`.
///   Consequences:
///   - `s = 0` gives `gun == R`; `s -> 1` gives `B_L` (centres 1e-6 mm, axes 1e-9), equal to the
///     `s == 1` gun whenever `right_arm`'s hand axes are `X`;
///   - for `s < 1` the gun depends on `right_arm` only through its wrist;
///   - `dot(A - P, k) == 0` for `s < 1`;
///   - one rigid motion applied to `right_forearm` and `right_arm` moves `gun`, `ring` and `pivot`
///     by it.
///   On the game's arms (`right_arm` the right arm of `humanArmPoses` on a settled side-arm hold,
///   zero motion, pitch in [-60, 60], `right_forearm = forearmBone(T, right_arm, k_right)`), for
///   every side arm, suit and `s` in [0, 1]:
///   - `||A - P| - |A_r - P|| <= 2 mm` for `s < 1` (the ring keeps its length along the arc);
///   - no sample of the gun's parts (`weaponPartPoses(gun, w, 0, 1, 0, k_side_arm)`, the trigger
///     box excepted, a round part as its box with both radial half extents the larger) lies more
///     than 1 mm inside a core body part of `torsoSkeletonPose(state, aim.frame, {})` other than
///     the arm parts (shoulder, upper arm, elbow, forearm, hand), or more than 1 mm inside the
///     right arm's core capsules (shoulder to elbow with `upper_arm_radius`, elbow to wrist with
///     `forearm_radius`) or its elbow ball (`elbow_joint_radius`).
///   Pure, deterministic.
/// \todo ISSUE 26-10-26-08 Side-arm and melee snap clearance unmeasured
[[nodiscard]] SidearmSnapPose sidearmSnapPose(suit::SuitType suit, weapon::WeaponType w,
                                              BoneFrame const& right_forearm,
                                              HumanArmPose const& right_arm, double hand_share);

/// \brief The side-arm draw's progress at which the gun starts its arc about the pin: 3/10 (the
///   hand is still finishing its reach, `k_sidearm_reach_end`).
inline constexpr double k_sidearm_draw_arc_start = 3.0 / 10.0;

/// \brief The side-arm draw's progress at which the gun is in the link hand and the hand starts to
///   close and settle: 3/5. The settle then takes 2/5 of the draw (20 ms of 50), so the hand turns
///   below `k_hand_follow_jump_rad_per_ms` on every suit.
inline constexpr double k_sidearm_draw_arc_end = 3.0 / 5.0;

/// \brief The side arm's hand share (its arc) in the draw at progress `t` (`ease =
///   armReadyEase`): 0 for `t <= k_sidearm_draw_arc_start`; `ease((t - k_sidearm_draw_arc_start)
///   / (k_sidearm_draw_arc_end - k_sidearm_draw_arc_start))` below `k_sidearm_draw_arc_end`; 1 from
///   there. Continuous, non-decreasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmDrawArcShare(double t);

/// \brief The draw's settle share at progress `t`: 0 for `t < k_sidearm_draw_arc_end`;
///   `armReadyEase((t - k_sidearm_draw_arc_end) / (1 - k_sidearm_draw_arc_end))` below 1; 1 from
///   1. Continuous, non-decreasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmDrawSettleShare(double t);

/// \brief The right hand's open share in the side-arm draw at progress `t`:
///   `armReadyEase(t / k_sidearm_reach_end)` below `k_sidearm_reach_end`, 1 on
///   [`k_sidearm_reach_end`, `k_sidearm_draw_arc_end`), `1 - sidearmDrawSettleShare(t)` on
///   [`k_sidearm_draw_arc_end`, 1), 0 from 1. In [0, 1]; continuous; 0 at 0 and 1. Pure.
[[nodiscard]] double sidearmDrawGripOpenShare(double t);

/// \brief The put-away's progress at which the hand has turned the gun from the held grip into the
///   link hand: 2/15 (20 ms of 150, below `k_hand_follow_jump_rad_per_ms` on every suit).
inline constexpr double k_sidearm_straighten_end = 2.0 / 15.0;

/// \brief The put-away's progress at which the hand is fully open and the gun starts its arc
///   back: 1/6 (25 ms of 150); also when the hand leaves for the next gun.
inline constexpr double k_sidearm_open_end = 1.0 / 6.0;

/// \brief The put-away's straighten share at progress `t`: 0 for `t <= 0`; `armReadyEase(t /
///   k_sidearm_straighten_end)` below `k_sidearm_straighten_end`; 1 from there. Continuous,
///   non-decreasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmPutAwayStraightenShare(double t);

/// \brief The side arm's hand share in the put-away at progress `t`: 1 for `t <=
///   k_sidearm_open_end`; `1 - ease((t - k_sidearm_open_end) / (k_sidearm_swing_back_end -
///   k_sidearm_open_end))` below `k_sidearm_swing_back_end`; 0 from there. Continuous,
///   non-increasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmPutAwayHandShare(double t);

/// \brief The right hand's open share in the put-away at progress `t`, its blend ending at `e`:
///   with `q = k_sidearm_straighten_end`, `r = k_sidearm_open_end` and `c = e - (e - r) / 5`: 0
///   below `q` (closed while it straightens the gun), `armReadyEase((t - q) / (r - q))` on [q, r),
///   1 on [r, c), `1 - armReadyEase((t - c) / (e - c))` on [c, e), 0 from `e`. In [0, 1];
///   continuous; 0 at 0, at `q` and at `e`. Pure.
/// \pre `e > k_sidearm_open_end`.
[[nodiscard]] double sidearmPutAwayOpenShare(double t, double e);

namespace detail {

/// \brief The right hand's target on the link hand for a hold whose right target is `held`,
///   solved with the elbow hint `hint`: with `A = solvedArmPose(state, readyArmPose(torso,
///   k_right), held, hint, HandHold::k_grip, side)` and `X = sidearmLinkHandAxes(suit,
///   forearmBone(torso, A, k_right))`: `handFromWrist(suit, A.wrist, X.forward, X.up, held.grip)`.
///   Solving it with the same `hint` gives `A`'s joints again and hand axes `X` (within 1e-9)
///   whenever `A.wrist` lies beyond the arm's inner reach from the shoulder. Pure.
/// \pre `held.forward` and `held.up` unit and orthogonal; `torso` a `torsoSkeletonPose` of
///   `state`; `hint` and `side` non-zero.
[[nodiscard]] HandTarget sidearmLinkTarget(PlayerState const& state, SkeletonPose const& torso,
                                           HandTarget const& held, Vec3<double> const& hint,
                                           Vec3<double> const& side);

}  // namespace detail
```

`k_sidearm_reach_end`, `k_sidearm_swing_end`, `k_sidearm_swing_back_end`, `sidearmDrawHandShare` and `sidearmDrawOpenShare` keep their declarations and values. After this plan the side-arm draw no longer reads `k_sidearm_swing_end`, `sidearmDrawHandShare` or `sidearmDrawOpenShare`; only the melee grab does. Add to each of their briefs one sentence: "Used by the melee grab; the side-arm draw uses `sidearmDrawArcShare` / `sidearmDrawGripOpenShare`."

`src/unbound/animation/weapon_motion.hpp` `sidearmHandShare`: the draw case becomes `t < 1.0 ? sidearmDrawArcShare(t) : 1.0`, and its Doxygen says `sidearmDrawArcShare(t)` where it said `sidearmDrawHandShare(t)`. Nothing else in the file changes.
`sidearmPutAwayOpenShare`'s old Doxygen ("armReadyEase(t / r) below r") is replaced as above.
`sidearmInHandBox`'s Doxygen is unchanged.
Its sentence "so `weaponBoxPoses`' switch from the snap pose's gun to `heldWeaponPose` at `t = 1` is seamless" still holds: at `t = 1` the settle share is 1 and the `s == 1` gun is the held hand's.

`src/unbound/animation/human_arm_pose.hpp` (`humanArmPoses` Doxygen), the two bullets change to:

- **Side-arm draw.** Replace the sentence from "the right hand `k_grip`, its target `detail::slerpedHand(R0, grip(B, weapon, right), ...`" through "from there on" with:
  - The right hand holds `k_grip`. With `G = grip(B, weapon, right)` and `Λ = detail::sidearmLinkTarget(state, T, G, h, K.right)`, where `h` is the right arm's elbow hint of this rule (the settled hold's side-arm pole hint):
    - for `t < k_sidearm_reach_end` (1/2) its target is `detail::slerpedHand(R0, Λ, ease(t / k_sidearm_reach_end), K.right)`: the hand turns into the link hand;
    - on [1/2, `k_sidearm_draw_arc_end`) (3/5) it is `Λ`: the open hand straight on the forearm while the gun lands (its arc runs over [3/10, 3/5));
    - on [3/5, 1) it is `detail::slerpedHand(Λ, G, sidearmDrawSettleShare(t), K.right)`: the hand closes and turns the gun into the hold.
  - So on [1/2, 3/5) the solved right arm's hand axes are `sidearmLinkHandAxes(suit, forearmBone(T, A.right, k_right))` within 1e-9.
  - Its `open_share` is `sidearmDrawGripOpenShare(t)` (opening while it reaches, open while the gun lands, closing during the settle).
  - The text on `R0`, the grip, the elbow hint and the outgoing tube rule stays.
- **Side-arm put-away.** Replace the right-hand part, from "with `r = k_sidearm_open_end` (1/15, ..." through "the incoming tube gun's grip `grip(P.incoming.box, ...)`, equal to `T_in` at `e`)", with:
  - Definitions:
    - `q = k_sidearm_straighten_end` (2/15) and `r = k_sidearm_open_end` (1/6);
    - `e`, `B'`, `w_prev`, `T_in` as before;
    - `G' = grip(B', w_prev, right)`;
    - `Λ = detail::sidearmLinkTarget(state, T, G', h0, K.right)`, with `h0` the elbow hint this rule gives at share 0 (the side-arm hold's pole hint, or the carry's hint in the carry case).
  - For `t_s < e` the right hand holds `k_grip`, with target:
    - `detail::slerpedHand(G', Λ, sidearmPutAwayStraightenShare(t_s), K.right)` for `t_s < q` (the closed hand straightens the gun);
    - `Λ` on [q, r) (the hand opens);
    - `detail::slerpedHand(Λ, T_in, ease((t_s - r) / (e - r)), K.right)` after (the hand turns, it does not lerp).
  - `open_share` is `sidearmPutAwayOpenShare(t_s, e)`.
  - From `t_s >= e` the rules above stand (equal to `T_in` at `e`).
  - The elbow-hint sentence stays with `r` now 1/6.
  - The left-hand part (`k_sidearm_swing_back_end`) is unchanged.

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief What `addSidearmHarness` draws: the ring's centreline loop, its bar radius and colour.
struct SidearmHarnessDraw {
    unbound::SidearmRing ring;
    unbound::Length bar_radius;
    SDL_FColor color;
};

/// \brief The side arm's link: when `sidearmSnapPoseOf(state, aim, now, motion, presentation)` is
///   engaged (`p`): `{p.ring, k_sidearm_ring_bar_radius, k_forearm_mount_color}`; nullopt otherwise
///   (no side arm). From state alone, so a joined client draws the same. Pure.
/// \pre `aim.frame` unit; as `humanArmPoses`.
[[nodiscard]] std::optional<SidearmHarnessDraw> sidearmHarnessDraw(...);  // signature unchanged

/// \brief Emits `sidearmHarnessDraw(...)` when engaged: for each `i` of the ring's
///   `k_sidearm_ring_arc_segments + 3` points, one `addOrientedCylinder` from `points[i]` to
///   `points[(i + 1) % n]` (centre the midpoint, axis the unit direction, radius `bar_radius`, half
///   length half the distance, the colour) and one `addSphere(points[i], bar_radius, colour)` (the
///   bends); nothing otherwise. The 2D renderer draws no link.
/// \pre as `sidearmHarnessDraw`.
void addSidearmHarness(...);  // signature unchanged
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/modelling/suit/forearm_mounts.hpp` | `//unbound/modelling:forearm_mounts` | 191 |
| `src/unbound/animation/sidearm_hand.hpp`, `human_arm_pose.hpp` | `//src/unbound/animation:human_arm` | 188 |
| `src/unbound/render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 23 |
| `src/unbound/animation/weapon_motion.hpp` | `//src/unbound/animation:weapon` | 134 |

- No header that most of the tree includes.
- Size: 8 changed files in 3 modules. The modelling change is one data header in step 1. About 80 to 110 coder turns.
- Not beside a plan that edits `human_arm_pose.cpp` or `sidearm_hand.hpp`.

### Derived data

- None.
- The held pose, the hold tables, `k_hold_cover_residuals`, the kernel hash and the snapshot version are untouched: presentation only, and the settled side arm is unchanged.

### Tests the tester will find broken

The tester rewrites these from the new contract:
- `src/unbound/animation/sidearm_snap_test.cc`:
  - the pivot's ridge relations;
  - the strap tests;
  - `AnInHandAttachPointOnTheRestRayGivesAFiniteOrthonormalPose` (the arc's end no longer depends on the arm's hand axes);
  - the put-away share tests.
- `src/unbound/render/entity_effects_test.cc` around the harness draw (`k_sidearm_hinge_radius`, `strap`).
- `src/unbound/animation/weapon_motion_test.cc`: the snap and draw sections that sample the right target or the open share at the old `k_sidearm_open_end`.
- Any `human_arm_pose` / `hand_carry_test` / `support_hold_test` expectation that the draw's right target is `grip(B)` from 1/2, or that the put-away opens from 0.

## Acceptance criteria

- `forearm_mounts.hpp` defines:
  - `k_sidearm_ring_width` (14 mm) and `k_sidearm_ring_bar_radius` (3 mm);
  - no `k_sidearm_strap_section` and no `k_sidearm_hinge_radius` (`grep -rn` finds neither in `src/` or `unbound/`).
- `sidearmPivot` meets its relations for every suit and every side-arm weapon: equidistance within 1e-6 mm, on the dorsal line, between the elbow and `front_along`, both back-bar ends inside the core forearm capsule.
- `sidearmSnapPose` on the game's arms (settled side-arm hold, zero motion, pitch -60..60 step 15, shares 0..1 step 1/8, every suit and side arm):
  - no gun-part sample deeper than 1 mm in the listed body parts or right-arm capsules;
  - the attach-point distance from the pin within 2 mm of `|A_r - P|` for `s < 1`.
- `sidearmSnapPose(.., s)` for `s < 1` is unchanged when only `right_arm`'s hand axes change. At `s = 1` it equals `sidearmInHandBox(suit, w, right_arm)`.
- `sidearmRing` meets its relations:
  - the plane;
  - the back bar centred on the pin;
  - `points[5] == attach`;
  - the spacing of the front end.
- The share functions meet their Doxygen. `sidearmDrawHandShare`, `sidearmDrawOpenShare`, `k_sidearm_reach_end` and `k_sidearm_swing_end` are unchanged (the melee tests pass unmodified).
- During a side-arm draw at `t` in [1/2, 3/5) the right arm's hand axes equal `sidearmLinkHandAxes(suit, forearmBone(T, A.right, k_right))` within 1e-9, and the drawn side-arm box equals `sidearmSnapPose(...).gun` on the same arm.
- During a put-away at `t_s` in [2/15, 1/6) the right arm's hand axes equal the link hand axes the same way. At `t_s = 0` the right target is the held grip and the open share 0.
- `//src/unbound/animation:hand_follow_test` passes unmodified for every suit: no exclusion added and `k_hand_follow_jump_rad_per_ms` / `_mm_per_ms` unchanged.
- `sidearmHandShare` (`weapon_motion.hpp`) uses `sidearmDrawArcShare` for the draw. The melee grab's code and tests are unchanged.
- `addSidearmHarness` emits `k_sidearm_ring_arc_segments + 3` cylinders and as many spheres per side arm (`entity_effects_test`).
- ISSUE 26-10-26-07's file is deleted and `grep -rn "26-10-26-07"` finds no code link. `sidearmPivot` carries no issue link; the `\todo ISSUE 26-10-26-08` link on `sidearmSnapPose` stays.
- `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check` and `check_docs_refs.py --check` pass.

## Test contract

- `sidearmPivot(suit, w, F)`:
  - classes: each suit x each side-arm weapon; the rest bone and a posed forearm bone.
  - Assert the Doxygen relations; `forearmMountPoint` rigidity (a rigid motion of `F` moves the pin by it).
  - Do not assert the pin's coordinates or its along-axis share (tuning).
- `sidearmLinkHandAxes(suit, F)`:
  - unit and orthogonal;
  - with the rest bone it equals `(H.axis, levelUp(H.axis, H.side))`;
  - rigid with `F`.
- `sidearmRing(P, A, k)`:
  - the Doxygen relations;
  - classes: `k` orthogonal to `A - P`, and `k` at 45 degrees to it (the `q` projection);
  - boundary `|A - P|` just above `k_sidearm_ring_width` (14 mm + 1e-3 mm);
  - a violated precondition is undefined: do not test it.
- `sidearmSnapPose`:
  - ends: `s = 0` gives `R`, `s -> 1` gives `B_L`, `s = 1` gives `sidearmInHandBox(right_arm)`;
  - the share is clamped (-0.5 and 1.7);
  - the plane relation for `s < 1`; continuity in `s` on [0, 1);
  - independence of `right_arm`'s hand axes for `s < 1`;
  - rigidity under one rigid motion;
  - the ring equals `sidearmRing(pivot, attach of gun, k)`.
  - Clearance and ring-length relations on the game's arms: the grid of the acceptance criteria, with depth sampled at 12 mm or finer over the listed parts.
- Shares: each piecewise function at its keys, in [0, 1], monotone where promised, zero slope at the bounds (finite difference). `sidearmDrawGripOpenShare(t) == 1 - sidearmDrawSettleShare(t)` on [3/5, 1]. The draw's arc share is 0 at 3/10 and 1 at 3/5; the put-away's straighten share is 1 at 2/15.
- `detail::sidearmLinkTarget`: re-solving its result with the same hint gives the same joints within 1e-6 mm and hand axes `X` within 1e-9, on settled side-arm hold arms of each suit at pitch -60, 0, 60.
- `humanArmPoses`:
  - draw (current slot side arm, `t` in {0.25, 0.5, 0.55, 0.8, 0.95}): before 1/2 the target turns toward the link target; on [1/2, 3/5) the link-axes relation; at 0.8 the axes lie between link and held (angle to each smaller than between them); at `t = 1` the settled hold.
  - put-away (`t_s` in {0, 0.07, 0.15, 0.3}): held grip at 0, open share 0 at 0.07, link-axes relation at 0.15.
- `sidearmHarnessDraw` / `addSidearmHarness`: the ring of `sidearmSnapPoseOf`, bar radius `k_sidearm_ring_bar_radius`, colour `k_forearm_mount_color`; the primitive count; nullopt without a side arm.
- Smoke scenario: a light pistol drawn from the melee slot through `stepWorld` (as the reload smoke tests do). At every tick of the 50 ms draw and the 150 ms put-away, `weaponBoxPoses`' side-arm box equals `sidearmSnapPoseOf(...)->gun`, finite and orthonormal; after the draw it equals `heldWeaponPose`.
- Do not test: the probe's literal depths or angles, the ring width or bar radius values, the pin's position, or the settle angle.

## Playtest steps

P-ARM-78 (side-arm ring link):

1. Draw:
   `bazel run //tools/scene_viewer -- --suit light --suit-model mesh --weapons sword,pistol --slot 0 --do switch:1@100 --camera side --at 100,120,130,140,150`
   - Correct:
     - at 100 the pistol rests on the forearm, and a thin ring runs from inside the forearm's back to the grip's lower back corner;
     - at 120 the gun is part-way through its swing about that point; at 130 it lies in the open hand, which points straight along the forearm;
     - at 140 the hand is half closed and half turned toward the grip;
     - at 150 the hand is closed on the held pistol.
   - Wrong: the gun passes through the forearm or hand; the ring floats off the arm or ends away from the grip.
   - Over-corrected: a ring so thick it reads as a bracket.
   - Repeat with `--suit heavy` and with `--weapons sword,thumper`.
2. Put-away: the same command with `--do switch:1@100 --do switch:0@300 --at 300,310,320,330,340,350,370`.
   - Correct:
     - at 310 the closed hand is turning the gun;
     - at 320 it holds the gun straight along the forearm;
     - at 330 the hand is open and leaving;
     - at 340 and 350 the gun swings back;
     - at 370 it rests on the forearm.
3. Held: `--weapons sword,pistol --slot 1 --camera side --at 100`, light, medium and heavy, `--do look:0,-45@0` and `look:0,45@0`.
   - Correct: the ring runs from the forearm to the grip at a believable length.
   - Wrong: a ring longer than the forearm or crossing the hand.
4. In play, first person: draw and put away the pistol a few times.
   - Correct: nothing new flickers in view.
   - Wrong: a ring visible across the view.

## Sequencing

1. **Data and link.**
   - `forearm_mounts.hpp`: add `k_sidearm_ring_width` and `k_sidearm_ring_bar_radius`; delete `k_sidearm_strap_section` and `k_sidearm_hinge_radius`; fix the header comment.
   - `sidearm_hand.hpp/.cpp`:
     - `k_sidearm_pin_depth_share` and the new `sidearmPivot`;
     - `sidearmLinkHandAxes`, `k_sidearm_ring_arc_segments`, `SidearmRing`, `sidearmRing`;
     - `SidearmSnapPose::ring` in place of `strap`, the arc to `B_L` and the `s == 1` rule;
     - delete ISSUE 26-10-26-07's `\todo` and the issue file.
   - `entity_effects.hpp/.cpp`: `SidearmHarnessDraw` and `addSidearmHarness` draw the ring.
   - Builds on its own. Until step 2 the drawn hand is not yet on the link hand, so the gun jumps at 9/10 of the draw; tests of that come after step 2.
2. **Shares and hand rules.**
   - `sidearm_hand.hpp/.cpp`:
     - `k_sidearm_draw_arc_start` (3/10), `k_sidearm_draw_arc_end` (3/5);
     - `sidearmDrawArcShare`, `sidearmDrawSettleShare`, `sidearmDrawGripOpenShare`;
     - `k_sidearm_straighten_end` (2/15), `k_sidearm_open_end` (1/6);
     - `sidearmPutAwayStraightenShare`, the new `sidearmPutAwayOpenShare`;
     - `detail::sidearmLinkTarget`;
     - the melee-only sentence on the four unchanged draw declarations.
   - `weapon_motion.hpp`: `sidearmHandShare`'s draw case takes `sidearmDrawArcShare`.
   - `human_arm_pose.cpp`: the draw and put-away right-hand rules (draw open share `sidearmDrawGripOpenShare`); compute `Λ` with the same torso and the same hint the rule's right arm is solved with.
   - `human_arm_pose.hpp`: the Doxygen bullets above.
   - Builds on its own.
3. **Hand-follow gate (addendum).**
   - Run `bazel test //src/unbound/animation:hand_follow_test`. It must pass unmodified on every suit, with no exclusion and no change to `k_hand_follow_jump_*`.
   - The draw side is covered by the coder's measurement of a 20 ms settle.
   - If a put-away case still reads a jump (the first run also showed jumps at +54 to +62 ms of the heavy put-away 1->2 and 1->3, not yet explained), stop. Report to the planner through the orchestrator, per failing case:
     - which hand;
     - which rule is active (straighten, open, leave toward `T_in`, or the incoming tube rule after `e`);
     - the per-millisecond turn angle and palm step at the jump;
     - the two hand targets it blends.
   - Do not change anything else for it.

Not beside any plan editing `human_arm_pose.cpp`, `sidearm_hand.*` or `entity_effects.*`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`generated/probe/sidearm-ring-1/`, `-2/`, BASE `690a4f0`) with passed sanity lines; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
