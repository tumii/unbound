#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <utility>

#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/gripper.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The geometric facts of every suit, in integer mm and whole degrees: the eye height, the
// thrusters, the utility arm, the five firing positions, the weapon carrier arms and their
// hand-over and swing anchors, the static body (body.hpp) and the proportions it and the
// attachments are derived from, plus which firing position each carrier class uses. Three frames
// are used;
// every field says which: the body frame (origin at the feet, `right`/`forward` along the
// horizontal heading, `up` world up, independent of pitch), the aim frame (origin at the eye,
// `forward` the aim direction) and the weapon frame (weapon_geometry.hpp). Constexpr data and
// lookups only.
namespace unbound {
inline namespace modelling {

/// \brief Where a round, grapple cast or thrown item leaves the suit. `k_hand`: two-handed hold
///   in front of the right chest (small and medium carriers); `k_left_shoulder`: over the left
///   shoulder (large carrier); `k_right_shoulder`: over the right shoulder (arm slot, grapple
///   cast); `k_throw`: the utility arm's release point (thrown arm items, flag throw);
///   `k_sidearm`: the right hand stretched forward (sidearm carrier).
enum class FiringMount : U8 {
    k_hand,
    k_left_shoulder,
    k_right_shoulder,
    k_throw,
    k_sidearm,
    k_count
};

/// \brief The utility arm: `root` in the body frame; segments `segment_lengths` (joint 1, between
///   the two short ones, is a hinge) drawn with `segment_radius`; `idle_tilt_back` how far segment
///   1 of the idle utility arm (and of the heavy's large arm's `k_weapon_idle` keyframe) leans back
///   from vertical; segment 2 then points straight back and segment 3 (or the hanging weapon)
///   straight down (the `k_idle` and `k_weapon_idle` keyframes of animation/arm_rig.hpp). The
///   keyframe places the large weapon hanging at rest (`hangingWeaponPose`, the front end of its
///   bottom face on the keyframe's effector); the resting large arm itself is solved with the
///   `k_weapon_fire` elbow hint (pose's `carrierArmPoses`) onto the front of that weapon's
///   bottom face for a smaller gun on the large carrier, so its effector is on the keyframe's
///   effector, and onto the claw anchor at the rail's front (`railClawAnchor`) for a `k_large`
///   weapon, so its effector lies off the keyframe's effector by the claws' offset; in both cases
///   its elbow may sit off the keyframe.
/// \detail `idle_tilt_back` is the smallest multiple of 5 degrees in [0, 45] (backlog
///   fix-arms-part-deux "45 deg should be enough", PLAN-weapon-stow-and-equip) for which, at level
///   aim and yaw 0, with the stows of every weapon `carrierClass` can put on the suit's small
///   carrier (side arm, small) and medium carrier (side arm, small, medium) except the ball
///   launcher (`swingKeyframe(..., k_stow)` of animation/handover_pose.hpp, folded envelope, each
///   with its drawn trigger box as a second solid), every stow solid grown by 10 mm: (a) no point
///   of the idle utility arm's three segment axes, grown by `segment_radius` + 10 mm, enters a stow
///   solid; (b) the hanging railgun (`hangingWeaponPose` on side +1,
///   `weaponBoxHalfExtents(k_railgun)`) with its trigger box and, on a suit with a large carrier,
///   every large weapon hanging on side -1 (`weaponFoldedHalfExtents`) with its rail
///   (`weaponRail`): every gun box and trigger box, grown by 10 mm, enters no stow solid, every
///   rail (not grown) overlaps no stow solid (not grown), and none of them has a point strictly
///   inside a `suitBody` part. The rail's own rule is a developer decision (2026-10-01, clause
///   (b) stop of PLAN-large-weapon-rail): "the gun boxes keep the 10 mm + 10 mm margin; the rail
///   only has to not overlap a stow solid". Measured 2026-10-01 on the heavy: the hanging rail of
///   the chaingun, disc, shuriken and grenade launchers L and the mortar lies about 1.56 mm from
///   the chaingun M's medium stow, so it would not clear the stow grown by 10 mm either;
///   (c) segments 1 and 2 of the idle arm keep `head_radius + segment_radius + 20 mm` from the head
///   centre.
///
///   The stow layout that makes the rule solvable on every suit (developer 2026-09-29, "first
///   segment may be 45 degree back, medium stow may be lowered ... or allow clipping of weapon
///   into backpack; in any case, except the ball launcher"): the medium stow's top face sits
///   `k_medium_stow_drop` below the pack's top, because the utility root on the pack's top rear
///   edge would otherwise sit inside every medium stow at any tilt; the small stow is rolled with
///   its grip (and trigger box) facing back, away from the pack (developer: "rotating the gun such
///   that the grip points backwards"; on the light's narrow pack bottom the trigger would
///   otherwise stick out of the pack's side); the medium stow keeps its grip toward the pack,
///   where the trigger box lies hidden inside the pack's upper, wider part, because rolled it
///   would reach into the heavy's hanging large weapons at every tilt unless the stows sank about
///   70 mm into the pack. No stow sinks into the pack. The ball launcher (a 310 mm cube folded, a
///   development tool) is exempt: no tilt clears it.
struct ArmGeometry {
    FrameOffsetMm root;
    std::array<MilliMeterI32, 3> segment_lengths;
    MilliMeterI32 segment_radius;
    DegreeI32 idle_tilt_back;
};

/// \brief The utility arm's segments, root to hand: {200, 200, 400} mm on every suit (backlog
///   fix-arms "short-short-long", shortened to "20/20/40" by fix-arms-part-deux,
///   PLAN-suit-pack-and-arms). The heavy's large arm is the first two segments.
inline constexpr std::array<MilliMeterI32, 3> k_utility_arm_segment_lengths{200 * mm, 200 * mm,
                                                                            400 * mm};

/// \brief The utility arm's (and the heavy's large arm's) drawn segment radius, every suit: the
///   artwork's ~100 mm-thick arm (docs/art/core/core_medium_suit_draft.png), capped by the light's
///   head clearance: its root is 170 mm behind the head centre and the head radius is 130 mm,
///   which leaves 40 mm; minus a 5 mm margin.
inline constexpr MilliMeterI32 k_utility_arm_segment_radius = 35 * mm;

/// \brief The fling-end tip relative to the arm root at level aim, body frame: segments 1 and 2
///   in line (`l12 = k_utility_arm_segment_lengths[0] + [1]`, 400 mm) along `(sin 35 deg, cos 35
///   deg sin 10 deg, cos 35 deg cos 10 deg)` (35 degrees right, then 10 degrees forward; the pose
///   module's `k_arm_throw_tilt_deg` and `k_arm_release_lean_deg`, re-derived 2026-09-29,
///   PLAN-suit-pack-and-arms), segment 3 (`l3 = k_utility_arm_segment_lengths[2]`, 400 mm)
///   straight ahead: `(round(l12 sin 35), l3 + round(l12 cos 35 sin 10), round(l12 cos 35 cos
///   10)) = (229, 457, 323)` mm.
inline constexpr FrameOffsetMm k_arm_release_offset{
    .right = 229 * mm, .forward = 457 * mm, .up = 323 * mm};

/// \brief One carrier arm in the body frame: `root` (for a pair: the right member's; the left
///   member's is `mirroredAcrossRight(root)`), `segment_count` segments of `segment_length` drawn
///   with `segment_radius`. `segment_count == 0`: the suit has no such carrier (then
///   `segment_length` and `segment_radius` are 0 as well).
struct CarrierArmGeometry {
    FrameOffsetMm root;
    U8 segment_count;
    MilliMeterI32 segment_length;
    MilliMeterI32 segment_radius;
    constexpr bool operator==(CarrierArmGeometry const&) const = default;
};

/// \brief A suit's carrier arms: the small and medium pairs (5 segments per member) and the
///   large arm (2 segments). Present iff the suit's `capacity.small`/`medium`/`large` is non-zero.
struct CarrierArms {
    CarrierArmGeometry small_pair;
    CarrierArmGeometry medium_pair;
    CarrierArmGeometry large_arm;
    constexpr bool operator==(CarrierArms const&) const = default;
};

/// \brief Segments of each member of the small and medium carrier-arm pairs (draft "5 short
///   segments").
inline constexpr U8 k_carrier_pair_segment_count = 5;

/// \brief Segments of the large carrier arm.
inline constexpr U8 k_carrier_large_segment_count = 2;

/// \brief The gap between a stowed gun's pack-side face and the pack's rear face (draft "weapons
///   bottom lies on the backpack"; 5 mm keeps the faces from z-fighting).
inline constexpr MilliMeterI32 k_stow_gap = 5 * mm;

/// \brief How far below the pack's top face the medium stow's top face sits:
///   `k_utility_arm_segment_radius + 20 mm`, so the utility arm's root on the pack's top rear edge
///   keeps its segment radius plus the `idle_tilt_back` rule's two 10 mm margins off every medium
///   stow (developer 2026-09-29, "medium stow may be lowered").
inline constexpr MilliMeterI32 k_medium_stow_drop = k_utility_arm_segment_radius + 20 * mm;

/// \brief The carrier arms of proportions `p` for capacity `capacity` (`L = bodyLandmarks(p)`):
///   roots small pair `(backpackHalfRightAt(p, u_s), L.backpack_forward, u_s)` with `u_s =
///   L.backpack_bottom`, medium pair the same with `u_m = L.backpack_top`, large arm
///   `(-(backpack_half.right*4/5), L.backpack_forward + backpack_half.forward, L.backpack_top)`:
///   the pairs on the backpack's side edges (the drawn trapezoid's half width), the small pair at
///   the bottom edge and the medium pair at the top edge (PLAN-weapon-stow-and-equip fix round 2,
///   developer 2026-09-29, "move pair roots": their first segments and folds run below and above
///   the stowed guns), the
///   large arm on its top front edge near the left corner (re-derived 2026-09-29 for the 200/200
///   large arm, PLAN-suit-pack-and-arms; the pitch ranges over which the heavy's large arm now
///   reaches each L weapon's drawn claw anchor are documented on pose's `carrierArmPoses`).
///   `segment_count` `k_carrier_pair_segment_count`, `k_carrier_pair_segment_count`,
///   `k_carrier_large_segment_count`; segment lengths `lengths[0]`, `lengths[1]` and, for the large
///   arm, `k_utility_arm_segment_lengths[0]` (it is the utility arm's first two segments;
///   `lengths[2]` is ignored); radii `arm_radius/4`, `arm_radius*3/10`,
///   `k_utility_arm_segment_radius`. A carrier whose capacity (`small`, `medium`, `large`) is 0
///   keeps its root and has `segment_count`, `segment_length` and `segment_radius` 0. Pure
///   integer arithmetic (`/` truncates toward zero).
[[nodiscard]] constexpr CarrierArms derivedCarrierArms(
    BodyProportions const& p, suit::WeaponCapacity const& capacity,
    std::array<MilliMeterI32, 3> const& lengths) {
    BodyLandmarks const land = bodyLandmarks(p);
    auto const carrier = [](U8 count, FrameOffsetMm root, U8 segments, MilliMeterI32 length,
                            MilliMeterI32 radius) {
        if (count == 0) {
            return CarrierArmGeometry{.root = root,
                                      .segment_count = 0,
                                      .segment_length = 0 * mm,
                                      .segment_radius = 0 * mm};
        }
        return CarrierArmGeometry{.root = root,
                                  .segment_count = segments,
                                  .segment_length = length,
                                  .segment_radius = radius};
    };
    MilliMeterI32 const small_up = land.backpack_bottom;
    MilliMeterI32 const medium_up = land.backpack_top;
    return CarrierArms{
        .small_pair = carrier(capacity.small,
                              {.right = backpackHalfRightAt(p, small_up),
                               .forward = land.backpack_forward,
                               .up = small_up},
                              k_carrier_pair_segment_count, lengths[0], p.arm_radius / 4),
        .medium_pair = carrier(capacity.medium,
                               {.right = backpackHalfRightAt(p, medium_up),
                                .forward = land.backpack_forward,
                                .up = medium_up},
                               k_carrier_pair_segment_count, lengths[1], p.arm_radius * 3 / 10),
        .large_arm = carrier(capacity.large,
                             {.right = -(p.backpack_half.right * 4 / 5),
                              .forward = land.backpack_forward + p.backpack_half.forward,
                              .up = land.backpack_top},
                             k_carrier_large_segment_count, k_utility_arm_segment_lengths[0],
                             k_utility_arm_segment_radius),
    };
}

/// \brief The hand-over anchor of `p`: `(shoulder_half_width + 2 * (arm_radius * 6 / 5),
///   bodyLandmarks(p).backpack_forward / 2, bodyLandmarks(p).chest_center_up)` -- the inner face
///   of a gun the small pair hands to the right hand (and, mirrored, the medium pair to the left
///   hand), beside the right flank `2 * (arm_radius * 6 / 5)` outside the shoulder joint, half-way
///   between the backpack's depth centre and the body's centre plane, at chest height. Pure integer
///   arithmetic (`/` truncates).
/// \detail PLAN-weapon-stow-and-equip (developer 2026-09-29, "move H"): the smallest move of the
///   former anchor (backpack depth centre, abdomen height) among the landmark heights and depths
///   tried for which the right fist (`fistGripPoint`) on every small-carrier gun (ball launcher
///   included) at the hand-over key lies within `upper_arm_length + forearm_length` of the right
///   shoulder joint on every suit (margins then 95, 63 and 18 mm for the ball launcher on the
///   light, medium and heavy; with the PLAN-human-proportions bodies the smallest margins are 203,
///   220 and 207 mm, the grenade launcher S); the former anchor left it 77..336 mm out of reach.
///   Since PLAN-human-hands the rule reads on the right wrist of that grip (the palm on
///   animation's `gripPalmPoint`, the wrist `hand.wrist_to_palm` behind it along the gun's
///   `forward`); the anchor still keeps it, the smallest margins 140, 149 and 132 mm (light,
///   medium, heavy; the grenade launcher S), measured with a throwaway probe on 2026-09-30.
[[nodiscard]] constexpr FrameOffsetMm derivedHandover(BodyProportions const& p) {
    BodyLandmarks const land = bodyLandmarks(p);
    return {.right = p.shoulder_half_width + 2 * (p.arm_radius * 6 / 5),
            .forward = land.backpack_forward / 2,
            .up = land.chest_center_up};
}

/// \brief The swing anchor beside the right hip: `(hip_half_width + hip_joint_radius +
///   k_stow_gap, 0, bodyLandmarks(p).hip_up)` -- the plane a gun swung down past the right hip
///   keeps its top face on, at the hip joints' height. Pure integer arithmetic.
[[nodiscard]] constexpr FrameOffsetMm derivedSwing(BodyProportions const& p) {
    return {.right = p.hip_half_width + p.hip_joint_radius + k_stow_gap,
            .forward = 0 * mm,
            .up = bodyLandmarks(p).hip_up};
}

/// \brief The gap the steep-aim rule keeps between the hand on a gun's grip and the front of the
///   body at a vertical aim (engineering choice, PLAN-steep-aim-standoff).
inline constexpr MilliMeterI32 k_steep_aim_margin = 20 * mm;

/// \brief How far a firing mount stands out in front of the shoulder line at a vertical aim, in
///   addition to its own lever: `up` at straight up, `down` at straight down. Never negative.
struct SteepStandoff {
    MilliMeterI32 up;
    MilliMeterI32 down;
    constexpr bool operator==(SteepStandoff const&) const = default;
};

/// \brief The standoff of a mount with firing offset `offset` on a body `p` whose eye is
///   `eye_height` above the feet, for a held gun whose envelope is `held_half_up` high (half
///   extent). Pure, integer arithmetic.
/// \detail `clear = held_half_up + 2 * k_weapon_trigger_half_extents.up + k_steep_aim_margin`;
///   `lift = offset.up + eye_height - p.shoulder_up`; `down = max(0, p.chest_half.forward + clear -
///   lift)`; `up = max(0, max(p.chest_half.forward, p.head_radius) + clear + lift)`.
///   So at straight down the barrel line is `max(lift, p.chest_half.forward + clear)` in front of
///   the shoulder line, and at straight up `max(-lift, max(p.chest_half.forward, p.head_radius) +
///   clear)`. Only `offset.up` of `offset` and only `shoulder_up`, `chest_half.forward` and
///   `head_radius` of `p` are read. Both results are `>= 0` for every input.
/// \pre `held_half_up >= 0` (a negative value is undefined).
[[nodiscard]] constexpr SteepStandoff derivedSteepStandoff(BodyProportions const& p,
                                                           MilliMeterI32 eye_height,
                                                           FrameOffsetMm offset,
                                                           MilliMeterI32 held_half_up) {
    MilliMeterI32 const clear =
        held_half_up + 2 * k_weapon_trigger_half_extents.up + k_steep_aim_margin;
    MilliMeterI32 const lift = offset.up + eye_height - p.shoulder_up;
    MilliMeterI32 const front_up = std::max(p.chest_half.forward, p.head_radius);
    return {.up = std::max(0 * mm, front_up + clear + lift),
            .down = std::max(0 * mm, p.chest_half.forward + clear - lift)};
}

/// \brief The steep standoffs of every firing mount of a suit with proportions `p`, eye height
///   `eye_height`, firing offsets `firing` and carrier capacity `capacity`, indexed by
///   `FiringMount`. Pure, integer arithmetic.
/// \detail `k_sidearm`: `derivedSteepStandoff(p, eye_height, firing[k_sidearm],
///   weaponClassTarget(k_side_arm).up)`. `k_hand`: `derivedSteepStandoff(p, eye_height,
///   firing[k_hand], weaponClassTarget(c).up)` with `c = k_medium` when `capacity.medium > 0`, else
///   `k_small` (the largest class the hand mount's carriers hold). `k_left_shoulder`,
///   `k_right_shoulder`, `k_throw`: `{0, 0}`.
[[nodiscard]] constexpr std::array<SteepStandoff, static_cast<std::size_t>(FiringMount::k_count)>
derivedSteepStandoffs(
    BodyProportions const& p, MilliMeterI32 eye_height,
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> const& firing,
    suit::WeaponCapacity const& capacity) {
    weapon::WeaponCategoryType const hand_class = capacity.medium > 0
                                                      ? weapon::WeaponCategoryType::k_medium
                                                      : weapon::WeaponCategoryType::k_small;
    std::array<SteepStandoff, static_cast<std::size_t>(FiringMount::k_count)> steep{};
    steep[toUnderlying(FiringMount::k_hand)] = derivedSteepStandoff(
        p, eye_height, firing[toUnderlying(FiringMount::k_hand)], weaponClassTarget(hand_class).up);
    steep[toUnderlying(FiringMount::k_sidearm)] =
        derivedSteepStandoff(p, eye_height, firing[toUnderlying(FiringMount::k_sidearm)],
                             weaponClassTarget(weapon::WeaponCategoryType::k_side_arm).up);
    return steep;
}

/// \brief Capacity of `SuitGeometry::thrusters`; `thruster_entries` says how many are used.
inline constexpr std::size_t k_max_thrusters = 16;

/// \brief Every geometric fact of one suit. `eye_height` is the eye's height above the feet on
///   the capsule axis. `thrusters` holds `thruster_entries` thruster pods in mirror pairs (mains,
///   then shoulder pods, then boot pods; see `derivedThrusters`), centres in the body frame; the
///   entries past `thruster_entries` are zero. `arm` is the utility arm. `firing[m]` is
///   the point the round leaves from for mount `m`, in the aim frame (origin at the eye,
///   `forward` the aim direction). `steep[m]` is mount `m`'s steep-aim standoff
///   (`derivedSteepStandoffs`; see `firingSteepStandoff`). `body_proportions` are the body's
///   integer proportions and `body` its parts
///   (`buildBody(body_proportions, eye_height)`), in the body frame; `core_body` the un-inflated
///   layer of the same parts (PLAN-mannequin-skeleton). `skeleton` is its rest
///   skeleton (`buildSkeleton(body_proportions, eye_height)`), in the body frame. `carriers` are
///   the weapon carrier arms, in the body frame. `handover` is the hand-over anchor
///   (`derivedHandover(body_proportions)`) and `swing` the swing anchor beside the right hip
///   (`derivedSwing(body_proportions)`), both in the body frame. `hand` is the human right hand
///   (`buildHand(body_proportions)`), in the hand frame (hand.hpp).
struct SuitGeometry {
    suit::SuitType type;
    MilliMeterI32 eye_height;
    std::array<ThrusterGeometry, k_max_thrusters> thrusters;
    U8 thruster_entries;
    ArmGeometry arm;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing;
    std::array<SteepStandoff, static_cast<std::size_t>(FiringMount::k_count)> steep;
    BodyProportions body_proportions;
    std::array<BodyPart, k_body_part_max> body;
    std::array<BodyPart, k_body_part_max> core_body;
    Skeleton skeleton;
    CarrierArms carriers;
    FrameOffsetMm handover;
    FrameOffsetMm swing;
    HandGeometry hand;
};

/// \brief The pod layout of one suit (see `derivedThrusters`): `main_pairs_per_set` mirror
///   pairs of mains per set, a second (raised) set iff `raised_mains`, 1 or 2 shoulder pods
///   and 0, 1 or 2 boot pods per side, one ball radius for all.
struct ThrusterLayout {
    U8 main_pairs_per_set;
    bool raised_mains;
    U8 shoulder_pods_per_side;
    U8 boot_pods_per_side;
    MilliMeterI32 pod_radius;
};

/// \brief Number of pods `layout` gives: `2 * (main_pairs_per_set * (raised_mains ? 2 : 1) +
///   shoulder_pods_per_side + boot_pods_per_side)`.
[[nodiscard]] constexpr U8 thrusterEntries(ThrusterLayout layout) {
    I32 const mains = I32{layout.main_pairs_per_set} * (layout.raised_mains ? 2 : 1);
    return static_cast<U8>(
        2 * (mains + I32{layout.shoulder_pods_per_side} + I32{layout.boot_pods_per_side}));
}

/// \brief The pods derived from `p` and `layout`, in mirror pairs (entry `2q` the left twin,
///   `2q + 1` the right; the left is `mirroredAcrossRight` of the right; same role and
///   radius): mains, then shoulders, then boots. Pure integer arithmetic (`/` truncates).
/// \pre `main_pairs_per_set >= 1`; `shoulder_pods_per_side` is 1 or 2; `boot_pods_per_side`
///   is 0, 1 or 2; `pod_radius > 0`; `thrusterEntries(layout) <= k_max_thrusters`. Anything
///   else is undefined.
/// \detail With `L = bodyLandmarks(p)`, `r = pod_radius`, `W = backpack_half.right`, the right
///   twins are:
///   - Mains (`k_main`), `k = 0 .. m - 1`, `m = main_pairs_per_set * (raised_mains ? 2 : 1)`:
///     `d = raised_mains ? 4 * r / 3 : 2 * r`, `right = r + k * d`; with `raised_mains` odd `k`
///     is raised and `j = k / 2`, otherwise every `k` is lower and `j = k`; lower:
///     `forward = L.backpack_forward`, `up = L.backpack_bottom - (main_pairs_per_set - 1 - j) *
///     (r / 2)`; raised: `forward = L.backpack_rear`, `up` the lower formula plus `r`.
///   - Shoulders: 1 per side: `k_shoulder` at `(W + r, L.backpack_forward, L.backpack_top - r)`
///     (outboard of the pack's top corner, so its flame clears the pack straight down; developer
///     2026-10-02); 2 per side: `k_shoulder_top` at `(W - r, L.backpack_forward, L.backpack_top +
///     r / 2)`, then `k_shoulder_flank` at `(W + r, L.backpack_forward, L.backpack_top - r)`.
///   - Boots: at least 1 per side: `k_boot_shin` at `(hip_half_width, -leg_radius, (knee_up +
///     ankle_up) / 2)`; 2: then `k_boot_ankle` at `(hip_half_width + max(leg_radius,
///     foot_half.right) + r / 2, 0, ankle_up + r)`.
///   Every radius is `r`; every entry past `thrusterEntries(layout)` is `{}`.
///   Sources (PLAN-thruster-pods, developer 2026-10-01): the heavy's mains are two staggered V's,
///   from the axis outward lower inner, raised inner, lower outer, raised outer, the raised set
///   "raised in both height from the ground and distance from the backpack" (behind the pack's
///   rear face, superseding the 2026-09-29 "no nozzle reaches behind the rear face" for these);
///   the medium's are the lower row only, a cut-off V; the heavy's shoulder pods sit diagonally
///   over the pack's top corner; boot pods ride the shin's rear and (heavy) the outer ankle.
[[nodiscard]] constexpr std::array<ThrusterGeometry, k_max_thrusters> derivedThrusters(
    BodyProportions const& p, ThrusterLayout layout) {
    BodyLandmarks const land = bodyLandmarks(p);
    MilliMeterI32 const r = layout.pod_radius;
    MilliMeterI32 const top_half_width = p.backpack_half.right;
    std::array<ThrusterGeometry, k_max_thrusters> thrusters{};
    std::size_t next = 0;
    auto const add_pair = [&](FrameOffsetMm right_center, ThrusterRole role) {
        thrusters[next++] = {.center = mirroredAcrossRight(right_center),
                             .radius = r,
                             .side = ThrusterSide::k_left,
                             .role = role};
        thrusters[next++] = {
            .center = right_center, .radius = r, .side = ThrusterSide::k_right, .role = role};
    };
    I32 const pairs = layout.main_pairs_per_set;
    I32 const main_count = pairs * (layout.raised_mains ? 2 : 1);
    MilliMeterI32 const spacing = layout.raised_mains ? 4 * r / 3 : 2 * r;
    for (I32 k = 0; k < main_count; ++k) {
        bool const raised = layout.raised_mains && k % 2 == 1;
        I32 const j = layout.raised_mains ? k / 2 : k;
        MilliMeterI32 const lower_up = land.backpack_bottom - ((pairs - 1 - j) * (r / 2));
        add_pair({.right = r + (k * spacing),
                  .forward = raised ? land.backpack_rear : land.backpack_forward,
                  .up = raised ? lower_up + r : lower_up},
                 ThrusterRole::k_main);
    }
    if (layout.shoulder_pods_per_side == 1) {
        add_pair({.right = top_half_width + r,
                  .forward = land.backpack_forward,
                  .up = land.backpack_top - r},
                 ThrusterRole::k_shoulder);
    } else {
        add_pair({.right = top_half_width - r,
                  .forward = land.backpack_forward,
                  .up = land.backpack_top + (r / 2)},
                 ThrusterRole::k_shoulder_top);
        add_pair({.right = top_half_width + r,
                  .forward = land.backpack_forward,
                  .up = land.backpack_top - r},
                 ThrusterRole::k_shoulder_flank);
    }
    if (layout.boot_pods_per_side >= 1) {
        add_pair({.right = p.hip_half_width,
                  .forward = -p.leg_radius,
                  .up = (p.knee_up + p.ankle_up) / 2},
                 ThrusterRole::k_boot_shin);
    }
    if (layout.boot_pods_per_side == 2) {
        add_pair({.right = p.hip_half_width + std::max(p.leg_radius, p.foot_half.right) + (r / 2),
                  .forward = 0 * mm,
                  .up = p.ankle_up + r},
                 ThrusterRole::k_boot_ankle);
    }
    return thrusters;
}

/// \brief The bone that carries `g`: `k_chest` for `k_main`, `k_shoulder`, `k_shoulder_top`,
///   `k_shoulder_flank`; for `k_boot_shin` and `k_boot_ankle` `k_left_shin` when
///   `g.center.right < 0`, else `k_right_shin`.
[[nodiscard]] constexpr Bone thrusterBone(ThrusterGeometry const& g) {
    switch (g.role) {
        case ThrusterRole::k_boot_shin:
        case ThrusterRole::k_boot_ankle:
            return g.center.right < 0 * mm ? Bone::k_left_shin : Bone::k_right_shin;
        case ThrusterRole::k_main:
        case ThrusterRole::k_shoulder:
        case ThrusterRole::k_shoulder_top:
        case ThrusterRole::k_shoulder_flank:
            return Bone::k_chest;
    }
    return Bone::k_chest;
}

/// \brief The utility-arm root of `p`: `(capacity.large > 0 ? backpack_half.right * 4 / 5 : 0,
///   bodyLandmarks(p).backpack_rear, bodyLandmarks(p).backpack_top)` -- the backpack's top rear
///   edge at its centre, or, on a suit with a large carrier, right of centre at the same lateral
///   distance from the body centre as the large arm's root on the left (`derivedCarrierArms`),
///   mirrored (developer playtest 2026-09-30, "same offset from center as the heavy-slot arm").
///   Pure integer arithmetic (`/` truncates toward zero).
[[nodiscard]] constexpr FrameOffsetMm derivedArmRoot(BodyProportions const& p,
                                                     suit::WeaponCapacity const& capacity) {
    BodyLandmarks const land = bodyLandmarks(p);
    return {.right = capacity.large > 0 ? p.backpack_half.right * 4 / 5 : 0 * mm,
            .forward = land.backpack_rear,
            .up = land.backpack_top};
}

/// \brief The throw release point in the aim frame (origin at the eye) of an arm rooted at `root`:
///   `(root.right + k_arm_release_offset.right, root.forward + k_arm_release_offset.forward,
///   root.up + k_arm_release_offset.up - eye_height)`, i.e. `root + k_arm_release_offset` moved
///   from the body frame to the eye. Pure integer arithmetic.
[[nodiscard]] constexpr FrameOffsetMm derivedThrowOffset(FrameOffsetMm root,
                                                         MilliMeterI32 eye_height) {
    return {.right = root.right + k_arm_release_offset.right,
            .forward = root.forward + k_arm_release_offset.forward,
            .up = root.up + k_arm_release_offset.up - eye_height};
}

/// \brief The literal inputs of one `SuitGeometry` row; everything else is derived.
struct SuitGeometryInputs {
    suit::SuitType type;
    MilliMeterI32 eye_height;
    BodyProportions body_proportions;
    ThrusterLayout thrusters;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing;
    std::array<MilliMeterI32, 3> carrier_segment_lengths;
    DegreeI32 idle_tilt_back;
};

/// \brief The row of `in` (`capacity = suit::describe(type).capacity`): `type`, `eye_height`,
///   `body_proportions` and `firing` copied, except `firing[k_throw] = derivedThrowOffset(arm.root,
///   eye_height)` (the input entry is ignored); `steep = derivedSteepStandoffs(body_proportions,
///   eye_height, firing, capacity)` (of the input `firing`; the throw entry plays no part);
///   `thrusters = derivedThrusters(body_proportions, in.thrusters)` with `thruster_entries =
///   thrusterEntries(in.thrusters)`; `arm.root =
///   derivedArmRoot(body_proportions, capacity)`, `arm.segment_lengths =
///   k_utility_arm_segment_lengths`, `arm.segment_radius = k_utility_arm_segment_radius`,
///   `arm.idle_tilt_back = idle_tilt_back`; `body = buildBody(body_proportions, eye_height)`;
///   `core_body = body`;
///   `skeleton = buildSkeleton(body_proportions, eye_height)`;
///   `carriers = derivedCarrierArms(body_proportions, capacity, carrier_segment_lengths)`;
///   `handover = derivedHandover(body_proportions)`; `swing = derivedSwing(body_proportions)`;
///   `hand = buildHand(body_proportions)`.
/// \pre `in.type` valid (as `suit::describe`).
[[nodiscard]] constexpr SuitGeometry makeSuitGeometry(SuitGeometryInputs const& in) {
    suit::SuitDescription const& description = suit::describe(in.type);
    FrameOffsetMm const arm_root = derivedArmRoot(in.body_proportions, description.capacity);
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing = in.firing;
    firing[toUnderlying(FiringMount::k_throw)] = derivedThrowOffset(arm_root, in.eye_height);
    return SuitGeometry{
        .type = in.type,
        .eye_height = in.eye_height,
        .thrusters = derivedThrusters(in.body_proportions, in.thrusters),
        .thruster_entries = thrusterEntries(in.thrusters),
        .arm = {.root = arm_root,
                .segment_lengths = k_utility_arm_segment_lengths,
                .segment_radius = k_utility_arm_segment_radius,
                .idle_tilt_back = in.idle_tilt_back},
        .firing = firing,
        .steep = derivedSteepStandoffs(in.body_proportions, in.eye_height, in.firing,
                                       description.capacity),
        .body_proportions = in.body_proportions,
        .body = buildBody(in.body_proportions, in.eye_height),
        .core_body = buildBody(in.body_proportions, in.eye_height),
        .skeleton = buildSkeleton(in.body_proportions, in.eye_height),
        .carriers = derivedCarrierArms(in.body_proportions, suit::describe(in.type).capacity,
                                       in.carrier_segment_lengths),
        .handover = derivedHandover(in.body_proportions),
        .swing = derivedSwing(in.body_proportions),
        .hand = buildHand(in.body_proportions),
    };
}

/// \brief The literal inputs of every `SuitGeometry` row, indexed by `SuitType`. Every
///   `firing[k_throw]` entry is `{}` (static_asserted): `makeSuitGeometry` writes the derived
///   throw offset there.
inline constexpr std::array
    k_suit_geometry_inputs =
        std::to_array<SuitGeometryInputs>(
            {
                SuitGeometryInputs{
                    .type = suit::SuitType::k_light,
                    .eye_height = 1650 * mm,
                    .body_proportions =
                        {
                            .head_radius = 130 * mm,
                            .neck_radius = 55 * mm,
                            .shoulder_up = 1470 * mm,
                            .shoulder_half_width = 200 * mm,
                            .shoulder_joint_radius = 60 * mm,
                            .upper_arm_length = 330 * mm,
                            .forearm_length = 265 * mm,
                            .arm_radius = 50 * mm,
                            .chest_half = {.right = 180 * mm, .forward = 120 * mm, .up = 170 * mm},
                            .abdomen_half = {.right = 145 * mm,
                                             .forward = 100 * mm,
                                             .up = 110 * mm},
                            .hip_half_width = 100 * mm,
                            .hip_joint_radius = 70 * mm,
                            .knee_up = 510 * mm,
                            .ankle_up = 90 * mm,
                            .leg_radius = 65 * mm,
                            .foot_half = {.right = 55 * mm, .forward = 120 * mm, .up = 45 * mm},
                            .foot_forward = 50 * mm,
                            .backpack_half = {.right = 140 * mm,
                                              .forward = 35 * mm,
                                              .up = 190 * mm},
                            .backpack_bottom_half_right = 110 * mm,
                        },
                    .thrusters = {.main_pairs_per_set = 1,
                                  .raised_mains = false,
                                  .shoulder_pods_per_side = 1,
                                  .boot_pods_per_side = 0,
                                  .pod_radius = 35 * mm},
                    .firing = {{
                        {.right = 150 * mm, .forward = 550 * mm, .up = -150 * mm},
                        {.right = -210 * mm, .forward = 400 * mm, .up = 305 * mm},
                        {.right = 250 * mm, .forward = 400 * mm, .up = 100 * mm},
                        {},
                        {.right = 105 * mm, .forward = 710 * mm, .up = -115 * mm},
                    }},
                    .carrier_segment_lengths = {{100 * mm, 0 * mm, 0 * mm}},
                    .idle_tilt_back = 20 * deg,
                },
                SuitGeometryInputs{
                    .type = suit::SuitType::k_medium,
                    .eye_height = 1850 * mm,
                    .body_proportions =
                        {
                            .head_radius = 145 * mm,
                            .neck_radius = 70 * mm,
                            .shoulder_up = 1620 * mm,
                            .shoulder_half_width = 250 * mm,
                            .shoulder_joint_radius = 80 * mm,
                            .upper_arm_length = 360 * mm,
                            .forearm_length = 305 * mm,
                            .arm_radius = 65 * mm,
                            .chest_half = {.right = 225 * mm, .forward = 150 * mm, .up = 185 * mm},
                            .abdomen_half = {.right = 180 * mm,
                                             .forward = 125 * mm,
                                             .up = 120 * mm},
                            .hip_half_width = 125 * mm,
                            .hip_joint_radius = 90 * mm,
                            .knee_up = 570 * mm,
                            .ankle_up = 110 * mm,
                            .leg_radius = 85 * mm,
                            .foot_half = {.right = 80 * mm, .forward = 150 * mm, .up = 55 * mm},
                            .foot_forward = 60 * mm,
                            .backpack_half = {.right = 215 * mm,
                                              .forward = 50 * mm,
                                              .up = 220 * mm},
                            .backpack_bottom_half_right = 170 * mm,
                        },
                    .thrusters = {.main_pairs_per_set = 2,
                                  .raised_mains = false,
                                  .shoulder_pods_per_side = 1,
                                  .boot_pods_per_side = 1,
                                  .pod_radius = 40 * mm},
                    .firing = {{
                        {.right = 170 * mm, .forward = 600 * mm, .up = -170 * mm},
                        {.right = -270 * mm, .forward = 370 * mm, .up = 270 * mm},
                        {.right = 300 * mm, .forward = 450 * mm, .up = 110 * mm},
                        {},
                        {.right = 165 * mm, .forward = 740 * mm, .up = -165 * mm},
                    }},
                    .carrier_segment_lengths = {{110 * mm, 180 * mm, 0 * mm}},
                    .idle_tilt_back = 20 * deg,
                },
                SuitGeometryInputs{
                    .type = suit::SuitType::k_heavy,
                    .eye_height = 2050 * mm,
                    .body_proportions =
                        {
                            .head_radius = 150 * mm,
                            .neck_radius = 90 * mm,
                            .shoulder_up = 1780 * mm,
                            .shoulder_half_width = 310 * mm,
                            .shoulder_joint_radius = 105 * mm,
                            .upper_arm_length = 400 * mm,
                            .forearm_length = 325 * mm,
                            .arm_radius = 85 * mm,
                            .chest_half = {.right = 280 * mm, .forward = 215 * mm, .up = 200 * mm},
                            .abdomen_half = {.right = 225 * mm,
                                             .forward = 180 * mm,
                                             .up = 135 * mm},
                            .hip_half_width = 155 * mm,
                            .hip_joint_radius = 115 * mm,
                            .knee_up = 625 * mm,
                            .ankle_up = 130 * mm,
                            .leg_radius = 110 * mm,
                            .foot_half = {.right = 110 * mm, .forward = 180 * mm, .up = 65 * mm},
                            .foot_forward = 70 * mm,
                            .backpack_half = {.right = 300 * mm,
                                              .forward = 65 * mm,
                                              .up = 250 * mm},
                            .backpack_bottom_half_right = 240 * mm,
                        },
                    .thrusters = {.main_pairs_per_set = 2,
                                  .raised_mains = true,
                                  .shoulder_pods_per_side = 2,
                                  .boot_pods_per_side = 2,
                                  .pod_radius = 45 * mm},
                    .firing = {{
                        {.right = 200 * mm, .forward = 650 * mm, .up = -200 * mm},
                        {.right = -344 * mm, .forward = 305 * mm, .up = 245 * mm},
                        {.right = 350 * mm, .forward = 500 * mm, .up = 120 * mm},
                        {},
                        {.right = 230 * mm, .forward = 770 * mm, .up = -205 * mm},
                    }},
                    .carrier_segment_lengths = {{130 * mm, 210 * mm, 0 * mm}},
                    .idle_tilt_back = 40 * deg,
                },
            });

/// \brief One row per suit, indexed by `SuitType`.
/// \detail static_asserted invariants, per row:
///   - `type` equals the row's index.
///   - `describe(type).height / 2 < eye_height < describe(type).height`.
///   - `0 < backpack_bottom_half_right <= backpack_half.right`.
///   - Thrusters (the row's input `thrusters` layout): `thruster_entries ==
///     thrusterEntries(layout) <= k_max_thrusters`, equal to `2 * describe(type).thruster_count`;
///     every entry past it is zero. Entries come in mirror pairs (entry `2q` side `k_left`, `2q +
///     1` side `k_right` with `right > 0`, the left the `mirroredAcrossRight` of the right, equal
///     role and radius); every radius equals `pod_radius > 0`. The order is mains, then the
///     shoulder roles, then the boot roles. Any two entries' centres are at least the sum of
///     their radii apart. Lower mains have `forward == backpack_forward` and `up <=
///     backpack_bottom`; raised mains have `forward == backpack_rear`. Every `k_shoulder` and
///     `k_shoulder_flank` centre has `right >= backpack_half.right + radius` (its sphere outside
///     the pack's top width). Boot centres have `ankle_up < up < knee_up`.
///   - `arm.segment_lengths == k_utility_arm_segment_lengths` and
///     `arm.segment_radius == k_utility_arm_segment_radius`; `arm.idle_tilt_back` is a multiple of
///     5 degrees in [0, 45].
///   - `arm.root.forward < 0` and `describe(type).height / 2 < arm.root.up < eye_height`.
///   - `firing[k_hand]`: `right > 0`, `up < 0`, `forward > 0`. Both shoulders: `up > 0`,
///     `forward > 0`. For the hand and both shoulders, `|right| < describe(type).radius`.
///   - `firing[k_throw].right > 0` and `firing[k_throw] == derivedThrowOffset(arm.root,
///     eye_height)`.
///   - `firing[k_sidearm]`: `right > 0`, `up < 0`, `forward > firing[k_hand].forward`, `|right| <
///     describe(type).radius`.
///   - `steep`: the clauses documented on `firingSteepStandoff`.
///   - Body: `body == buildBody(body_proportions, eye_height)`, so exactly `k_body_part_max`
///     parts with kinds and sides in the documented order; every left part is
///     `mirroredAcrossRight` of its right counterpart (`a`, `b`; same shape, radius and half
///     extents); the foot box bottom is at `up == 0`; the head top `eye_height + head_radius <=
///     describe(type).height`; every sphere, capsule and cylinder radius is > 0 and every capsule
///     and cylinder has `a != b`; every part except forearms and wrist joints lies within
///     `describe(type).radius` of the vertical axis, checked on its axis-aligned bound (for each
///     of its points, `|right|` plus the radius or half extent and `|forward|` plus the radius or
///     half extent are both `<= radius`); the elbow is below the shoulder and the wrist forward
///     of the elbow; the backpack's front face is at or behind the chest's back face plus 20 mm.
///   - Skeleton: the clauses documented on `suitSkeleton`.
///   - Attachments: `arm.root == (describe(type).capacity.large > 0 ? backpack_half.right * 4 / 5 :
///   0,
///     backpack_rear, backpack_top)` (`derivedArmRoot`); the large arm's root is
///     `(-(backpack_half.right*4/5), backpack_forward + backpack_half.forward, backpack_top)`; both
///     pair roots have `right == backpackHalfRightAt(body_proportions, root.up)`; `handover ==
///     derivedHandover(body_proportions)`; `swing == derivedSwing(body_proportions)`.
///   - Carriers: `small_pair`, `medium_pair`, `large_arm` are present (`segment_count` 5, 5, 2)
///     exactly when `describe(type).capacity.small`, `.medium`, `.large` is non-zero, else
///     `segment_count == 0`; a present carrier's radius is > 0 and < its segment length; roots
///     `small_pair.root.up < medium_pair.root.up <= arm.root.up` and `small_pair.root.right > 0`;
///     a present pair's segment length is a multiple of 10 mm and greater than
///     `backpack_half.forward + 2 * segment_radius` (its first segment ends behind the backpack);
///     when both pairs are present, the small pair's segment length is at most the medium pair's
///     and its radius strictly smaller; a present large arm has `segment_length ==
///     k_utility_arm_segment_lengths[0]` and `segment_radius == k_utility_arm_segment_radius`.
///     Every input row's `carrier_segment_lengths[2]` is 0 (the large arm's length is not an
///     input).
///   - Proportions (PLAN-human-proportions), with `H = describe(type).height`, `L =
///     bodyLandmarks(body_proportions)`: `H / 2 <= L.hip_up` and `100 * L.hip_up <= 54 * H`; the
///     thigh `L.hip_up - knee_up` and the shin `knee_up - ankle_up` differ by at most a tenth of
///     the longer; `forearm_length < upper_arm_length`; `30 * H <= 100 * (upper_arm_length +
///     forearm_length) <= 36 * H`; `100 * 2 * (shoulder_half_width + shoulder_joint_radius) <= 40
///     * H`; `hip_half_width < shoulder_half_width`; `abdomen_half.right < chest_half.right <
///     shoulder_half_width`; `leg_radius <= hip_half_width`.
///
///   Across rows, light to medium to heavy: for the hand, the right shoulder and the sidearm every
///   component's magnitude is non-decreasing; `shoulder_half_width`, `hip_half_width`,
///   `chest_half.right`, `upper_arm_length` and `forearm_length` are strictly increasing;
///   `chest_half.forward`, `arm_radius` and `leg_radius` are non-decreasing.
///
///   The body may be narrower than the capsule: no relation ties a body width to
///   `describe(type).radius` from below.
///
///   Sources: the eye height is the capsule height minus 150 mm; the hand and right-shoulder
///   firing positions are the developer-approved table (2026-09-27); the left-shoulder (large)
///   position is computed (2026-09-29, PLAN-weapon-stow-and-equip, developer: the large arm's fire
///   keyframe holds the trigger) with a throwaway probe from this construction: with `E_f` the
///   effector of `armForward(large root, level yaw-0 aim, armKeyframeDirections(k_weapon_fire,
///   suit, -1), lengths, 2)` in the body frame and `(x_L, y_L, z_L) =
///   weaponClassTarget(k_large)`, `firing[k_left_shoulder] = E_f + F * (z_L + z_L * 2/3) + U *
///   (y_L + k_weapon_trigger_half_extents.up) - (0, 0, eye_height)`, rounded to 5 mm per
///   component on the light and medium: the muzzle anchor of a class-target large box whose
///   trigger centre sits on `E_f` at level aim. The point is rigid to the large arm's root and
///   the keyframe's directions do not depend on the proportions, so PLAN-human-proportions
///   (2026-09-30) moved the probe's values by the root's move (`forward` by the decrease of
///   `chest_half.forward`: 0, 30, 35 mm; `up` by the rise of `chest_center_up`: 0, 15, 30 mm):
///   light (-211.7, 400.0, 303.9) -> (-210, 400, 305), medium (-271.7, 370.0, 268.9) -> (-270,
///   370, 270); the heavy (-339.7, 305.0, 243.9) is set to (-344, 305, 245), its `right` kept 4.3
///   mm outward of the construction and still within the 5 mm trigger relation (chosen 2026-09-29
///   because at -340 the impaler L's limbs dipped 1.7 mm into the head at +20 degrees); the throw
///   position is derived
///   (`derivedThrowOffset`: the utility arm's fling-end tip, `k_arm_release_offset` from its root,
///   PLAN-utility-arm-rig); the body proportions are those of a person of the suit's height
///   (PLAN-human-proportions, developer-approved table 2026-09-30, "Human frame, pack kept"; the
///   body is narrower than the capsule by decision, "Keep capsule, narrow body"): shoulder half
///   width 200, 250, 310 and shoulder joint radius 60, 80, 105; upper arm 330, 360, 400 and
///   forearm 265, 305, 325 (together about 33 % of the height; the medium's split is 360/305
///   instead of the table's 365/295 because the left hand passes an outgoing medium gun 59 mm from
///   its shoulder, which `upper_arm_length - forearm_length` must stay below); arm radius 50, 65,
///   85; chest half width 180, 225, 280 and half depth 120, 150, 215 (the light keeps 120 so the
///   utility arm root stays 170 mm behind the head centre, `k_utility_arm_segment_radius`; the
///   heavy is 215 instead of the table's 190 because the pulled-in flag's pole and the drawn large
///   weapon need the pack that far back to clear the capsule and the head); chest half height 170,
///   185, 200 and abdomen half height 110, 120, 135, which put the hip at 52 % of the height (940,
///   1040, 1140); abdomen half width 145, 180, 225 (four fifths of the chest's) and half depth
///   100, 125, 180 (five sixths of the chest's, rounded to 5); hip half width 100, 125, 155; hip
///   joint radius 70, 90, 115 (`leg_radius + 5`); knee height 510, 570, 625 (about 28.4 %); leg
///   radius 65, 85, 110; head, neck, shoulder height, ankle and feet as PLAN-suit-body-model chose
///   them; the backpack's by developer decision (2026-09-29,
///   PLAN-suit-pack-and-arms: the depth halved, the top half width 5/4 of the former half width
///   rounded to 5 mm, the bottom half width the former one); thrusters and the utility-arm root are
///   derived from them (`derivedThrusters`, `derivedArmRoot`); the thruster layouts are
///   PLAN-thruster-pods' (developer 2026-10-01, "Keep 2x": the pod count is twice the CSV
///   `#thrusters`), their pod radii 35, 40, 45 mm one pod model per suit (the light keeps its
///   former 35; the medium's 40 is the largest multiple of 5 mm that keeps its outer main inside
///   the bottom face's half width; the heavy's 45 the largest for which its eight mains keep the
///   pairwise clearance with its pack depth); the utility arm's segments and
///   radius are the same on every suit (`k_utility_arm_segment_lengths`,
///   `k_utility_arm_segment_radius`); `idle_tilt_back` follows the rule on
///   `ArmGeometry::idle_tilt_back` (computed by that rule with a throwaway probe, 2026-09-29,
///   PLAN-weapon-stow-and-equip: light 20, medium 20, heavy 40 degrees, limited then by the rolled
///   small stows' trigger boxes against the hanging segment 3 on the light and medium and by the
///   medium stows against the hanging large weapons on the heavy; the rule gives the same three
///   values for the PLAN-human-proportions bodies); the sidearm position is a planner
///   computation (2026-09-28, PLAN-held-weapon-poses) for the proportions of that day: the
///   pistol's grip at 80 % of the then `upper_arm_length + forearm_length` from the right shoulder
///   joint, half the then `shoulder_half_width` right of the axis, 30 mm above the shoulder,
///   rounded to 5 mm; PLAN-human-proportions kept the hand, right-shoulder and sidearm positions
///   (points in front of the eye, within the right arm's reach of the new bodies). The carrier
///   roots and the hand-over and swing anchors are derived (`derivedCarrierArms`,
///   `derivedHandover`, `derivedSwing`); the pair segment lengths (light 100; medium 110, 180;
///   heavy 130, 210 mm; re-solved by the rule for the PLAN-human-proportions bodies, 2026-09-30,
///   with the pair roots on the pack's bottom and top side edges)
///   are each the smallest multiple of 10
///   mm greater than `backpack_half.forward + 2 * segment_radius` (the first segment ends behind
///   the pack) for which, for every weapon `carrierClass` can put on the pair except the ball
///   launcher (a development tool, exempt like its stow, orchestrator decision 2026-09-29; small
///   pair: side arm and small; medium pair: side arm, small and medium), every target the pair
///   holds
///   (`carrierArmPoses`: the stow's front and aft ends at rest; the equip's aft end at the
///   `k_hip_down` and `k_hand_over` keys; the unequip's front end at the `k_hand_back` and
///   `k_hip_up` keys; mirrored for the medium pair) lies within 9/10 of four segments from the
///   holding member's waypoint `joint[1]` at level aim, the medium pair's length at least the
///   small pair's (draft "the minimum length necessary"). The large arm is the utility arm's
///   first two segments (`k_utility_arm_segment_lengths[0]`).
inline constexpr std::array k_suit_geometries = std::to_array<SuitGeometry>({
    makeSuitGeometry(k_suit_geometry_inputs[0]),
    makeSuitGeometry(k_suit_geometry_inputs[1]),
    makeSuitGeometry(k_suit_geometry_inputs[2]),
});

/// \brief `k_suit_geometries[t]`.
/// \pre `t` is `k_light`, `k_medium` or `k_heavy` (as `suit::describe`).
[[nodiscard]] constexpr SuitGeometry const& suitGeometry(suit::SuitType t) {
    return k_suit_geometries[toUnderlying(t)];
}

/// \brief The first `suitGeometry(t).thruster_entries` pods in `derivedThrusters` order: light
///   4 (2 mains, 2 shoulder), medium 8 (4 mains, 2 shoulder, 2 shin), heavy 16 (8 mains, 2 top,
///   2 flank, 2 shin, 2 ankle); always `2 * describe(t).thruster_count`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted on `k_suit_geometries`): the size relation above; mirror
///   pairs; every radius the row's `pod_radius`; any two pods' centres at least the sum of their
///   radii apart; lower mains at `forward == backpack_forward` and `up <= backpack_bottom`,
///   raised mains at `forward == backpack_rear`; `k_shoulder` and `k_shoulder_flank` pods at
///   `|right| >= backpack_half.right + radius`; boot pods strictly between `ankle_up` and
///   `knee_up`.
[[nodiscard]] constexpr std::span<ThrusterGeometry const> suitThrusters(suit::SuitType t) {
    SuitGeometry const& geometry = suitGeometry(t);
    return std::span<ThrusterGeometry const>(geometry.thrusters.data(), geometry.thruster_entries);
}

/// \brief `suitGeometry(t).body`: the 26 body parts of `t`, in `buildBody` order.
/// \pre as `suitGeometry`.
/// \detail Beyond `buildBody`'s own guarantees, per suit (static_asserted on
///   `k_suit_geometries`):
///   - the head top (`eye_height + head_radius`) is at most `describe(t).height`;
///   - every part except forearms and wrist joints lies within `describe(t).radius` of the vertical
///     axis;
///   - the backpack lies behind the chest.
///   The suit's thrusters, utility-arm root, carrier arms and swing anchors are derived from the
///   same proportions: the mains under the backpack's bottom face (the heavy's raised set on its
///   rear face), the shoulder pods on its top outer edges (the heavy's diagonally over its top
///   corners), the boot pods (medium, heavy) on the shins' rear between knee and ankle and (heavy)
///   on the outer ankles, the arm root on the backpack's top rear edge (right of centre on a suit
///   with a large carrier), the small carrier pair on the backpack's bottom side edges and the
///   medium pair on its top side edges, the large arm on its top front edge near the left corner,
///   the hand-over anchor beside the right flank and the swing anchor beside the right hip.
[[nodiscard]] constexpr std::span<BodyPart const> suitBody(suit::SuitType t) {
    return std::span<BodyPart const>(suitGeometry(t).body);
}

/// \brief `suitGeometry(t).core_body`: the un-inflated mannequin of `t`, in `suitBody` order
///   (PLAN-mannequin-skeleton).
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr std::span<BodyPart const> suitCoreBody(suit::SuitType t) {
    return std::span<BodyPart const>(suitGeometry(t).core_body);
}

/// \brief `suitGeometry(t).skeleton`: `buildSkeleton(body_proportions, eye_height)` of `t`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted on `k_suit_geometries`), with `body = suitBody(t)` and
///   `bones = bodyPartBones(part.kind, part.side)` for each part:
///   - every capsule and cylinder part has `a == joint[bones.bone]` and `b ==
///     joint[bones.end_bone]`;
///   - every `k_shoulder_joint`, `k_elbow_joint`, `k_wrist_joint`, `k_hip_joint` and
///     `k_knee_joint` part has `a == joint[bones.bone]`;
///   - every left joint is `mirroredAcrossRight` of its `mirroredBone` twin;
///   - every joint's `up` is in `[0, describe(t).height]`;
///   - the joints' `up` increase strictly along `k_abdomen`, `k_chest`, `k_neck`, `k_head`, and
///     decrease strictly along thigh, shin, foot on each side. This is a property of the suit
///     table, not of `buildSkeleton` for arbitrary proportions.
[[nodiscard]] constexpr Skeleton const& suitSkeleton(suit::SuitType t) {
    return suitGeometry(t).skeleton;
}

/// \brief `suitGeometry(t).hand`: `buildHand(body_proportions)` of `t`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted on `k_suit_geometries`): `palm_half.right >=
///   k_weapon_trigger_half_extents.up` (the palm covers the grip's height); the mitt's
///   `proximal_length >= 2 * k_weapon_trigger_half_extents.right + half_thickness` (the fingers
///   reach around the grip); the mitt's `proximal_length - half_thickness >
///   k_weapon_trigger_half_extents.right + palm_half.up` (a gripping hand's trigger box centre lies
///   between the palm and the mitt's distal segment, `humanArmPoses`); every length, half width
///   and half thickness is > 0, and so is every `palm_half` component; `wrist_to_palm >
///   palm_half.forward`.
[[nodiscard]] constexpr HandGeometry const& suitHand(suit::SuitType t) {
    return suitGeometry(t).hand;
}

/// \brief `suitGeometry(t).firing[m]`.
/// \pre as `suitGeometry`; `m != FiringMount::k_count`.
[[nodiscard]] constexpr FrameOffsetMm firingOffset(suit::SuitType t, FiringMount m) {
    return suitGeometry(t).firing[toUnderlying(m)];
}

/// \brief `suitGeometry(t).steep[m]`: how far mount `m` of suit `t` stands out in front of the
///   shoulder line at a vertical aim, in addition to its own lever (read by physics'
///   `firingPoint`; PLAN-steep-aim-standoff, developer 2026-09-30, "Move the firing point out").
/// \pre as `suitGeometry`; `m != FiringMount::k_count`.
/// \detail `k_sidearm`: `derivedSteepStandoff(body_proportions, eye_height, firing[k_sidearm],
///   weaponClassTarget(k_side_arm).up)`. `k_hand`: the same with `firing[k_hand]` and
///   `weaponClassTarget(c).up`, `c = k_medium` when `describe(t).capacity.medium > 0`, else
///   `k_small`. `k_left_shoulder`, `k_right_shoulder`, `k_throw`: `{0, 0}`.
///   Per suit (static_asserted): both values of `k_hand` and `k_sidearm` are > 0.
[[nodiscard]] constexpr SteepStandoff firingSteepStandoff(suit::SuitType t, FiringMount m) {
    return suitGeometry(t).steep[toUnderlying(m)];
}

/// \brief The firing mount of a carrier of class `category`: side arm -> `k_sidearm`; small,
///   medium -> `k_hand`; large -> `k_left_shoulder`; arm -> `k_right_shoulder`; melee, none, count
///   -> `k_hand` (placeholder; a melee weapon is never fired). Never `k_throw`.
[[nodiscard]] constexpr FiringMount firingMount(weapon::WeaponCategoryType category) {
    switch (category) {
        case weapon::WeaponCategoryType::k_side_arm:
            return FiringMount::k_sidearm;
        case weapon::WeaponCategoryType::k_large:
            return FiringMount::k_left_shoulder;
        case weapon::WeaponCategoryType::k_arm:
            return FiringMount::k_right_shoulder;
        case weapon::WeaponCategoryType::k_small:
        case weapon::WeaponCategoryType::k_medium:
        case weapon::WeaponCategoryType::k_melee:
        case weapon::WeaponCategoryType::k_none:
        case weapon::WeaponCategoryType::k_count:
            break;
    }
    return FiringMount::k_hand;
}

/// \brief The utility arm's gripper: `handGripper(suitGeometry(t).arm.segment_radius)`
///   (PLAN-robot-grippers).
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted): `grasp_offset` is below every segment length of the arm (a
///   two-segment weapon arm ends on its second segment).
[[nodiscard]] constexpr GripperGeometry utilityGripper(suit::SuitType t) {
    return handGripper(suitGeometry(t).arm.segment_radius);
}

/// \brief The gripper of `t`'s carrier of class `category`: `clampGripper(segment_radius)` of the
///   small or medium pair, `handGripper(segment_radius)` of the large arm (PLAN-robot-grippers).
/// \pre as `suitGeometry`; `category` is `k_small`, `k_medium` or `k_large` and that carrier is
///   present on `t` (`segment_count > 0`).
/// \detail Per suit and present carrier (static_asserted): `grasp_offset` is below the carrier's
///   `segment_length`.
[[nodiscard]] constexpr GripperGeometry carrierGripper(suit::SuitType t,
                                                       weapon::WeaponCategoryType category) {
    CarrierArms const& carriers = suitGeometry(t).carriers;
    switch (category) {
        case weapon::WeaponCategoryType::k_small:
            return clampGripper(carriers.small_pair.segment_radius);
        case weapon::WeaponCategoryType::k_medium:
            return clampGripper(carriers.medium_pair.segment_radius);
        default:
            break;
    }
    return handGripper(carriers.large_arm.segment_radius);
}

}  // namespace modelling

namespace detail {

/// \brief `|length|`.
[[nodiscard]] constexpr MilliMeterI32 magnitudeMm(MilliMeterI32 length) {
    return length < 0 * mm ? -length : length;
}

/// \brief The kind of the part at `index` of every body, in the documented order.
[[nodiscard]] constexpr BodyPartKind documentedBodyPartKind(std::size_t index) {
    if (index < k_body_center_part_count) return static_cast<BodyPartKind>(index);
    std::size_t const side_index = (index - k_body_center_part_count) % k_body_side_part_count;
    return static_cast<BodyPartKind>(toUnderlying(BodyPartKind::k_shoulder_joint) + side_index);
}

/// \brief The side of the part at `index` of every body, in the documented order.
[[nodiscard]] constexpr BodySide documentedBodySide(std::size_t index) {
    if (index < k_body_center_part_count) return BodySide::k_center;
    return index < k_body_center_part_count + k_body_side_part_count ? BodySide::k_left
                                                                     : BodySide::k_right;
}

/// \brief Whether `point` widened by `extent` stays within `radius` of the vertical axis on
///   both horizontal axes.
[[nodiscard]] constexpr bool withinAxisBound(FrameOffsetMm point, MilliMeterI32 extent_right,
                                             MilliMeterI32 extent_forward, MilliMeterI32 radius) {
    return magnitudeMm(point.right) + extent_right <= radius &&
           magnitudeMm(point.forward) + extent_forward <= radius;
}

/// \brief Whether `kind` is a part that sits on its bone's joint: a `k_*_joint` sphere.
[[nodiscard]] constexpr bool isJointCenteredKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_shoulder_joint || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_wrist_joint || kind == BodyPartKind::k_hip_joint ||
           kind == BodyPartKind::k_knee_joint;
}

/// \brief Whether `row.skeleton` keeps every clause documented on `suitSkeleton`, and equals
///   `buildSkeleton(row.body_proportions, row.eye_height)`.
[[nodiscard]] constexpr bool skeletonHolds(SuitGeometry const& row) {
    std::array<FrameOffsetMm, k_bone_count> const& joint = row.skeleton.joint;
    if (row.skeleton != buildSkeleton(row.body_proportions, row.eye_height)) return false;
    for (BodyPart const& part : row.body) {
        BodyPartBones const bones = bodyPartBones(part.kind, part.side);
        bool const segment =
            part.shape == BodyPartShape::k_capsule || part.shape == BodyPartShape::k_cylinder;
        if (segment && (part.a != joint[toUnderlying(bones.bone)] ||
                        part.b != joint[toUnderlying(bones.end_bone)])) {
            return false;
        }
        if (isJointCenteredKind(part.kind) && part.a != joint[toUnderlying(bones.bone)]) {
            return false;
        }
    }
    MilliMeterI32 const height = suit::describe(row.type).height;
    for (std::size_t i = 0; i < k_bone_count; ++i) {
        Bone const twin = mirroredBone(static_cast<Bone>(i));
        if (twin != static_cast<Bone>(i) &&
            joint[i] != mirroredAcrossRight(joint[toUnderlying(twin)])) {
            return false;
        }
        if (joint[i].up < 0 * mm || joint[i].up > height) return false;
    }
    auto const up_of = [&](Bone bone) { return joint[toUnderlying(bone)].up; };
    if (!(up_of(Bone::k_abdomen) < up_of(Bone::k_chest) &&
          up_of(Bone::k_chest) < up_of(Bone::k_neck) &&
          up_of(Bone::k_neck) < up_of(Bone::k_head))) {
        return false;
    }
    for (Bone const thigh : {Bone::k_left_thigh, Bone::k_right_thigh}) {
        Bone const shin = static_cast<Bone>(toUnderlying(thigh) + 1);
        Bone const foot = static_cast<Bone>(toUnderlying(thigh) + 2);
        if (!(up_of(thigh) > up_of(shin) && up_of(shin) > up_of(foot))) return false;
    }
    return true;
}

/// \brief Whether `row.body_proportions` keeps every per-row clause of the "Proportions"
///   paragraph documented on `k_suit_geometries`.
[[nodiscard]] constexpr bool proportionsHold(SuitGeometry const& row) {
    MilliMeterI32 const height = suit::describe(row.type).height;
    BodyProportions const& p = row.body_proportions;
    MilliMeterI32 const hip_up = bodyLandmarks(p).hip_up;
    if (!(height <= 2 * hip_up && 100 * hip_up <= 54 * height)) return false;
    MilliMeterI32 const thigh = hip_up - p.knee_up;
    MilliMeterI32 const shin = p.knee_up - p.ankle_up;
    if (!(10 * magnitudeMm(thigh - shin) <= std::max(thigh, shin))) return false;
    if (!(p.forearm_length < p.upper_arm_length)) return false;
    MilliMeterI32 const arm = p.upper_arm_length + p.forearm_length;
    if (!(30 * height <= 100 * arm && 100 * arm <= 36 * height)) return false;
    if (!(100 * 2 * (p.shoulder_half_width + p.shoulder_joint_radius) <= 40 * height)) {
        return false;
    }
    if (!(p.hip_half_width < p.shoulder_half_width && p.abdomen_half.right < p.chest_half.right &&
          p.chest_half.right < p.shoulder_half_width)) {
        return false;
    }
    return p.leg_radius <= p.hip_half_width;
}

/// \brief Whether the proportions keep the across-row clause documented on `k_suit_geometries`
///   from `smaller` to `larger`: `shoulder_half_width`, `hip_half_width`, `chest_half.right`,
///   `upper_arm_length` and `forearm_length` strictly increasing; `chest_half.forward`,
///   `arm_radius` and `leg_radius` non-decreasing.
[[nodiscard]] constexpr bool proportionsGrowWithSuit(SuitGeometry const& smaller,
                                                     SuitGeometry const& larger) {
    BodyProportions const& a = smaller.body_proportions;
    BodyProportions const& b = larger.body_proportions;
    return a.shoulder_half_width < b.shoulder_half_width && a.hip_half_width < b.hip_half_width &&
           a.chest_half.right < b.chest_half.right && a.upper_arm_length < b.upper_arm_length &&
           a.forearm_length < b.forearm_length && a.chest_half.forward <= b.chest_half.forward &&
           a.arm_radius <= b.arm_radius && a.leg_radius <= b.leg_radius;
}

/// \brief Whether `row.body` keeps every body clause documented on `k_suit_geometries`, the
///   skeleton clauses (`skeletonHolds`) and the proportion clauses (`proportionsHold`) included.
[[nodiscard]] constexpr bool bodyHolds(SuitGeometry const& row) {
    suit::SuitDescription const& suit_row = suit::describe(row.type);
    BodyProportions const& p = row.body_proportions;
    std::array<BodyPart, k_body_part_max> const& body = row.body;
    if (body != buildBody(p, row.eye_height)) return false;
    if (!skeletonHolds(row)) return false;
    if (!proportionsHold(row)) return false;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body[i];
        if (part.kind != documentedBodyPartKind(i) || part.side != documentedBodySide(i)) {
            return false;
        }
        bool const segment =
            part.shape == BodyPartShape::k_capsule || part.shape == BodyPartShape::k_cylinder;
        if (part.shape != BodyPartShape::k_box && !(part.radius > 0 * mm)) return false;
        if (segment && part.a == part.b) return false;
        if (part.kind == BodyPartKind::k_forearm || part.kind == BodyPartKind::k_wrist_joint)
            continue;
        MilliMeterI32 const extent_right =
            part.shape == BodyPartShape::k_box ? part.half_extents.right : part.radius;
        MilliMeterI32 const extent_forward =
            part.shape == BodyPartShape::k_box ? part.half_extents.forward : part.radius;
        if (!withinAxisBound(part.a, extent_right, extent_forward, suit_row.radius)) return false;
        if (segment && !withinAxisBound(part.b, extent_right, extent_forward, suit_row.radius)) {
            return false;
        }
    }
    std::size_t const left = k_body_center_part_count;
    std::size_t const right = k_body_center_part_count + k_body_side_part_count;
    for (std::size_t i = 0; i < k_body_side_part_count; ++i) {
        BodyPart const& l = body[left + i];
        BodyPart const& r = body[right + i];
        if (l.a != mirroredAcrossRight(r.a) || l.b != mirroredAcrossRight(r.b) ||
            l.shape != r.shape || l.radius != r.radius || l.half_extents != r.half_extents) {
            return false;
        }
    }
    auto const part_of = [&](BodyPartKind kind) -> BodyPart const& {
        return body[right + toUnderlying(kind) - toUnderlying(BodyPartKind::k_shoulder_joint)];
    };
    BodyPart const& foot = part_of(BodyPartKind::k_foot);
    if (foot.a.up != foot.half_extents.up) return false;
    if (row.eye_height + p.head_radius > suit_row.height) return false;
    if (!(part_of(BodyPartKind::k_elbow_joint).a.up <
          part_of(BodyPartKind::k_shoulder_joint).a.up)) {
        return false;
    }
    if (!(part_of(BodyPartKind::k_wrist_joint).a.forward >
          part_of(BodyPartKind::k_elbow_joint).a.forward)) {
        return false;
    }
    BodyPart const& chest = body[toUnderlying(BodyPartKind::k_chest)];
    BodyPart const& backpack = body[toUnderlying(BodyPartKind::k_backpack)];
    return backpack.a.forward + backpack.half_extents.forward <=
           chest.a.forward - chest.half_extents.forward + 20 * mm;
}
/// \brief Whether `carrier` is present exactly when `count > 0`, with `segments` segments, and a
///   present carrier's radius is > 0 and < its segment length.
[[nodiscard]] constexpr bool carrierPresenceHolds(CarrierArmGeometry const& carrier, U8 count,
                                                  U8 segments) {
    if (count == 0) return carrier.segment_count == 0;
    return carrier.segment_count == segments && carrier.segment_radius > 0 * mm &&
           carrier.segment_radius < carrier.segment_length;
}

/// \brief Whether `row.carriers` keeps the carrier clauses documented on
///   `k_suit_geometries`.
[[nodiscard]] constexpr bool carriersHold(SuitGeometry const& row) {
    suit::WeaponCapacity const& capacity = suit::describe(row.type).capacity;
    CarrierArms const& carriers = row.carriers;
    if (!carrierPresenceHolds(carriers.small_pair, capacity.small, k_carrier_pair_segment_count) ||
        !carrierPresenceHolds(carriers.medium_pair, capacity.medium,
                              k_carrier_pair_segment_count) ||
        !carrierPresenceHolds(carriers.large_arm, capacity.large, k_carrier_large_segment_count)) {
        return false;
    }
    if (!(carriers.small_pair.root.up < carriers.medium_pair.root.up &&
          carriers.medium_pair.root.up <= row.arm.root.up)) {
        return false;
    }
    if (!(carriers.small_pair.root.right > 0 * mm)) return false;
    if (carriers.small_pair.segment_count > 0 && carriers.medium_pair.segment_count > 0 &&
        !(carriers.small_pair.segment_length <= carriers.medium_pair.segment_length &&
          carriers.small_pair.segment_radius < carriers.medium_pair.segment_radius)) {
        return false;
    }
    BodyProportions const& p = row.body_proportions;
    for (CarrierArmGeometry const& pair : {carriers.small_pair, carriers.medium_pair}) {
        if (pair.segment_count == 0) continue;
        if (pair.segment_length.numerical_value_in(mm) % 10 != 0 ||
            !(pair.segment_length > p.backpack_half.forward + 2 * pair.segment_radius)) {
            return false;
        }
    }
    if (carriers.large_arm.segment_count > 0 &&
        (carriers.large_arm.segment_length != k_utility_arm_segment_lengths[0] ||
         carriers.large_arm.segment_radius != k_utility_arm_segment_radius)) {
        return false;
    }
    BodyLandmarks const top = bodyLandmarks(row.body_proportions);
    if (carriers.large_arm.root !=
        FrameOffsetMm{.right = -(row.body_proportions.backpack_half.right * 4 / 5),
                      .forward = top.backpack_forward + row.body_proportions.backpack_half.forward,
                      .up = top.backpack_top}) {
        return false;
    }
    for (CarrierArmGeometry const& pair : {carriers.small_pair, carriers.medium_pair}) {
        if (pair.root.right != backpackHalfRightAt(p, pair.root.up)) return false;
    }
    return true;
}

/// \brief The order rank of `role` in a suit's thruster table: mains 0, shoulder roles 1, boot
///   roles 2.
[[nodiscard]] constexpr I32 thrusterRoleRank(ThrusterRole role) {
    switch (role) {
        case ThrusterRole::k_main:
            return 0;
        case ThrusterRole::k_shoulder:
        case ThrusterRole::k_shoulder_top:
        case ThrusterRole::k_shoulder_flank:
            return 1;
        case ThrusterRole::k_boot_shin:
        case ThrusterRole::k_boot_ankle:
            return 2;
    }
    return 0;
}

/// \brief Whether `row.thrusters`, built from `layout`, keep the thruster clauses documented on
///   `k_suit_geometries` (entry count, zero tail, mirror pairs, radius, order, pairwise
///   clearance, main, outboard shoulder and boot placement).
[[nodiscard]] constexpr bool thrustersHold(SuitGeometry const& row, ThrusterLayout layout) {
    BodyProportions const& p = row.body_proportions;
    BodyLandmarks const land = bodyLandmarks(p);
    std::size_t const entries = thrusterEntries(layout);
    if (entries > k_max_thrusters || row.thruster_entries != entries) return false;
    if (entries != 2 * static_cast<std::size_t>(suit::describe(row.type).thruster_count)) {
        return false;
    }
    if (!(layout.pod_radius > 0 * mm)) return false;
    std::array<ThrusterGeometry, k_max_thrusters> const& t = row.thrusters;
    for (std::size_t i = entries; i < k_max_thrusters; ++i) {
        if (t[i] != ThrusterGeometry{}) return false;
    }
    for (std::size_t i = 0; i + 1 < entries; i += 2) {
        ThrusterGeometry const& left = t[i];
        ThrusterGeometry const& right = t[i + 1];
        if (left.side != ThrusterSide::k_left || right.side != ThrusterSide::k_right ||
            !(right.center.right > 0 * mm) || left.center != mirroredAcrossRight(right.center) ||
            left.role != right.role || left.radius != layout.pod_radius ||
            right.radius != layout.pod_radius) {
            return false;
        }
    }
    for (std::size_t i = 1; i < entries; ++i) {
        if (thrusterRoleRank(t[i].role) < thrusterRoleRank(t[i - 1].role)) return false;
    }
    for (std::size_t i = 0; i < entries; ++i) {
        for (std::size_t k = i + 1; k < entries; ++k) {
            I64 const dr = (t[i].center.right - t[k].center.right).numerical_value_in(mm);
            I64 const df = (t[i].center.forward - t[k].center.forward).numerical_value_in(mm);
            I64 const du = (t[i].center.up - t[k].center.up).numerical_value_in(mm);
            I64 const reach = (t[i].radius + t[k].radius).numerical_value_in(mm);
            if ((dr * dr) + (df * df) + (du * du) < reach * reach) return false;
        }
    }
    for (std::size_t i = 0; i < entries; ++i) {
        ThrusterGeometry const& pod = t[i];
        if (pod.role == ThrusterRole::k_main) {
            bool const raised = layout.raised_mains && (i / 2) % 2 == 1;
            if (raised && pod.center.forward != land.backpack_rear) return false;
            if (!raised && (pod.center.forward != land.backpack_forward ||
                            pod.center.up > land.backpack_bottom)) {
                return false;
            }
        }
        if ((pod.role == ThrusterRole::k_shoulder || pod.role == ThrusterRole::k_shoulder_flank) &&
            pod.center.right < p.backpack_half.right + pod.radius &&
            pod.center.right > -(p.backpack_half.right + pod.radius)) {
            return false;
        }
        if ((pod.role == ThrusterRole::k_boot_shin || pod.role == ThrusterRole::k_boot_ankle) &&
            !(p.ankle_up < pod.center.up && pod.center.up < p.knee_up)) {
            return false;
        }
    }
    return true;
}

/// \brief Whether `row.steep` keeps the clauses documented on `firingSteepStandoff`: it equals
///   `derivedSteepStandoffs` of the row's own data, the hand and sidearm entries are positive in
///   both fields and every other entry is `{0, 0}`.
[[nodiscard]] constexpr bool steepHolds(SuitGeometry const& row) {
    if (row.steep != derivedSteepStandoffs(row.body_proportions, row.eye_height, row.firing,
                                           suit::describe(row.type).capacity)) {
        return false;
    }
    for (std::size_t i = 0; i < row.steep.size(); ++i) {
        auto const mount = static_cast<FiringMount>(i);
        SteepStandoff const standoff = row.steep[i];
        if (mount == FiringMount::k_hand || mount == FiringMount::k_sidearm) {
            if (!(standoff.up > 0 * mm && standoff.down > 0 * mm)) return false;
        } else if (standoff != SteepStandoff{}) {
            return false;
        }
    }
    return true;
}

/// \brief Whether `row` keeps every per-row invariant documented on `k_suit_geometries`.
[[nodiscard]] constexpr bool suitGeometryRowHolds(SuitGeometry const& row, std::size_t index) {
    suit::SuitDescription const& suit_row = suit::describe(row.type);
    MilliMeterI32 const radius = suit_row.radius;
    if (toUnderlying(row.type) != index) return false;
    if (!(suit_row.height < 2 * row.eye_height && row.eye_height < suit_row.height)) return false;

    BodyProportions const& p = row.body_proportions;
    if (!(p.backpack_bottom_half_right > 0 * mm) ||
        p.backpack_bottom_half_right > p.backpack_half.right) {
        return false;
    }
    if (!thrustersHold(row, k_suit_geometry_inputs[index].thrusters)) return false;

    if (row.arm.segment_lengths != k_utility_arm_segment_lengths ||
        row.arm.segment_radius != k_utility_arm_segment_radius) {
        return false;
    }
    I32 const tilt_deg = row.arm.idle_tilt_back.numerical_value_in(deg);
    if (tilt_deg < 0 || tilt_deg > 45 || tilt_deg % 5 != 0) return false;
    if (!(row.arm.root.forward < 0 * mm) || !(suit_row.height < 2 * row.arm.root.up) ||
        !(row.arm.root.up < row.eye_height)) {
        return false;
    }

    FrameOffsetMm const hand = row.firing[toUnderlying(FiringMount::k_hand)];
    FrameOffsetMm const left = row.firing[toUnderlying(FiringMount::k_left_shoulder)];
    FrameOffsetMm const right = row.firing[toUnderlying(FiringMount::k_right_shoulder)];
    FrameOffsetMm const thrown = row.firing[toUnderlying(FiringMount::k_throw)];
    FrameOffsetMm const sidearm = row.firing[toUnderlying(FiringMount::k_sidearm)];
    if (!(hand.right > 0 * mm && hand.up < 0 * mm && hand.forward > 0 * mm)) return false;
    if (!(left.up > 0 * mm && left.forward > 0 * mm && right.up > 0 * mm &&
          right.forward > 0 * mm)) {
        return false;
    }
    if (!(magnitudeMm(hand.right) < radius && magnitudeMm(left.right) < radius &&
          magnitudeMm(right.right) < radius)) {
        return false;
    }
    if (!(thrown.right > 0 * mm)) return false;
    if (!(sidearm.right > 0 * mm && sidearm.up < 0 * mm && sidearm.forward > hand.forward &&
          magnitudeMm(sidearm.right) < radius)) {
        return false;
    }

    BodyLandmarks const land = bodyLandmarks(p);
    FrameOffsetMm const expected_root{
        .right = suit_row.capacity.large > 0 ? p.backpack_half.right * 4 / 5 : 0 * mm,
        .forward = land.backpack_rear,
        .up = land.backpack_top};
    if (row.arm.root != expected_root || row.arm.root != derivedArmRoot(p, suit_row.capacity)) {
        return false;
    }
    if (thrown != derivedThrowOffset(row.arm.root, row.eye_height)) return false;
    if (row.handover != derivedHandover(p) || row.swing != derivedSwing(p)) return false;
    if (!carriersHold(row)) return false;
    if (!steepHolds(row)) return false;
    return bodyHolds(row);
}

/// \brief Whether `row.hand` equals `buildHand(row.body_proportions)` and keeps every clause
///   documented on `suitHand`.
[[nodiscard]] constexpr bool handHolds(SuitGeometry const& row) {
    HandGeometry const& hand = row.hand;
    if (hand != buildHand(row.body_proportions)) return false;
    if (!(hand.palm_half.right > 0 * mm && hand.palm_half.forward > 0 * mm &&
          hand.palm_half.up > 0 * mm)) {
        return false;
    }
    for (DigitGeometry const& digit : hand.digits) {
        if (!(digit.proximal_length > 0 * mm && digit.distal_length > 0 * mm &&
              digit.half_width > 0 * mm && digit.half_thickness > 0 * mm)) {
            return false;
        }
    }
    DigitGeometry const& mitt = hand.digits[toUnderlying(Digit::k_mitt)];
    return hand.palm_half.right >= k_weapon_trigger_half_extents.up &&
           mitt.proximal_length >=
               (2 * k_weapon_trigger_half_extents.right) + mitt.half_thickness &&
           mitt.proximal_length - mitt.half_thickness >
               k_weapon_trigger_half_extents.right + hand.palm_half.up &&
           hand.wrist_to_palm > hand.palm_half.forward;
}

/// \brief Whether every hand, right-shoulder and sidearm firing component's magnitude is
///   non-decreasing from `smaller` to `larger`.
[[nodiscard]] constexpr bool firingGrowsWithSuit(SuitGeometry const& smaller,
                                                 SuitGeometry const& larger) {
    for (FiringMount const mount :
         {FiringMount::k_hand, FiringMount::k_right_shoulder, FiringMount::k_sidearm}) {
        FrameOffsetMm const a = smaller.firing[toUnderlying(mount)];
        FrameOffsetMm const b = larger.firing[toUnderlying(mount)];
        if (magnitudeMm(a.right) > magnitudeMm(b.right) ||
            magnitudeMm(a.forward) > magnitudeMm(b.forward) ||
            magnitudeMm(a.up) > magnitudeMm(b.up)) {
            return false;
        }
    }
    return true;
}

}  // namespace detail

static_assert(k_suit_geometries.size() == toUnderlying(suit::SuitType::k_count),
              "one suit geometry per SuitType");
static_assert(
    [] {
        for (SuitGeometryInputs const& in : k_suit_geometry_inputs) {
            if (in.firing[toUnderlying(FiringMount::k_throw)] != FrameOffsetMm{}) return false;
        }
        return true;
    }(),
    "the throw offset is derived: every input row leaves firing[k_throw] empty");
static_assert(
    [] {
        for (SuitGeometryInputs const& in : k_suit_geometry_inputs) {
            if (in.carrier_segment_lengths[2] != 0 * mm) return false;
        }
        return true;
    }(),
    "the large arm's length is the utility arm's: every input row leaves it 0");
static_assert(
    [] {
        for (std::size_t i = 0; i < k_suit_geometries.size(); ++i) {
            if (!detail::suitGeometryRowHolds(k_suit_geometries[i], i)) return false;
            if (i > 0 &&
                !(detail::firingGrowsWithSuit(k_suit_geometries[i - 1], k_suit_geometries[i]) &&
                  detail::proportionsGrowWithSuit(k_suit_geometries[i - 1],
                                                  k_suit_geometries[i]))) {
                return false;
            }
        }
        return true;
    }(),
    "every suit geometry row keeps the documented invariants");
static_assert(
    [] {
        for (SuitGeometry const& row : k_suit_geometries) {
            if (!detail::handHolds(row)) return false;
        }
        return true;
    }(),
    "every suit's hand is buildHand of its proportions and keeps the suitHand relations: the palm "
    "covers the grip, the fingers reach around it and past the trigger box's centre, every size is "
    "positive and the palm lies ahead "
    "of the wrist");

static_assert(
    [] {
        for (std::size_t i = 0; i < k_suit_geometries.size(); ++i) {
            auto const t = static_cast<suit::SuitType>(i);
            GripperGeometry const utility = utilityGripper(t);
            for (MilliMeterI32 const length : suitGeometry(t).arm.segment_lengths) {
                if (!(utility.grasp_offset < length)) return false;
            }
            CarrierArms const& carriers = suitGeometry(t).carriers;
            std::array<std::pair<CarrierArmGeometry, weapon::WeaponCategoryType>, 3> const arms{{
                {carriers.small_pair, weapon::WeaponCategoryType::k_small},
                {carriers.medium_pair, weapon::WeaponCategoryType::k_medium},
                {carriers.large_arm, weapon::WeaponCategoryType::k_large},
            }};
            for (auto const& [arm, category] : arms) {
                if (arm.segment_count == 0) continue;
                if (!(carrierGripper(t, category).grasp_offset < arm.segment_length)) return false;
            }
        }
        return true;
    }(),
    "every gripper's grasp point lies within its arm's last segment: grasp_offset is below every "
    "utility arm segment and below each present carrier's segment length");

}  // namespace unbound
