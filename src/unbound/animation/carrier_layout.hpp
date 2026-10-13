#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/handover_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// The carrier-pair promise model: one candidate layout of a suit's two carrier pairs and its
// hand-over key, posed in the rest, folded and key states the pairs take, and the violation
// predicates the search tool (`//tools/arm_layout search --pairs`) minimises and the tests assert:
// reach, the links' clearance of the body, the pack, the orbs, the stows, the robot arms and
// their hanging guns, the other pair and the human arms, and the holding human arm at each key.
// Nothing in the game runs it: the runtime poses the pairs without a clearance test
// (`carrierArmPoses`), and this model measures it (not a promise: it still finds violations on
// every suit, see `k_suit_geometries`). The model frame is arm_layout.hpp's (the body
// frame read as world coordinates, `armLayoutState(suit, 0)` with the level aim
// `armLayoutAim(suit, 0)`); a state's body motion is zero but the torso pitch. Test-time and
// tool-time only. Pure, deterministic.
namespace unbound {

/// \brief A candidate pair and key layout of a suit: the small pair's, the medium pair's (all zero
///   for an absent pair) and the hand-over key. Every other input, the link sections and the body
///   included, is read from the suit table.
struct CarrierLayout {
    CarrierPairLayout small;
    CarrierPairLayout medium;
    HandoverKey key;
    constexpr bool operator==(CarrierLayout const&) const = default;
};

/// \brief The table's own layout of `suit`: `{small_pair, medium_pair, handover}` of
///   `k_suit_geometry_inputs[suit]`. Pure.
/// \pre `suit` valid.
[[nodiscard]] CarrierLayout suitCarrierLayout(suit::SuitType suit);

/// \brief The two pairs.
enum class CarrierPairId : U8 { k_small, k_medium };

/// \brief The torso pitches (degrees, `BodyMotion::torso_pitch` in degrees) every pair promise
///   quantifies over: `k_torso_pitch_range.min`, 0 and `k_torso_pitch_range.max` (-13, 0, 25),
///   ascending.
inline constexpr std::array<I32, 3> k_carrier_torso_pitches{
    static_cast<I32>(k_torso_pitch_range.min), 0, static_cast<I32>(k_torso_pitch_range.max)};

/// \brief The guns `pair` holds on `suit` (its reach set): for the small pair every `k_side_arm`
///   and `k_small` weapon, for the medium pair every `k_side_arm`, `k_small` and `k_medium`
///   weapon, in `weapon::WeaponType` order, except `k_ball_launcher` (exempt: its stow overlap is
///   accepted); empty when the suit has no such pair (`describe(suit).capacity`). Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<weapon::WeaponType> carrierReachSet(suit::SuitType suit,
                                                              CarrierPairId pair);

/// \brief What a pair violation is. Link kinds test each link's 41 samples (ends included) from
///   `joint[k]` to `link_end[k]` of a member pose against an obstacle; the pins lie inside the
///   links' end caps (`k_small_pair_link`) and need no samples.
///   - `k_unreached`: the pin-shifted target `T'` lies farther than `9/10 (n - 1) L` from the
///     waypoint (`carrierPairMemberPose`).
///   - `k_link_body`: a sample within `segment_radius` of a drawn body part other than
///     `k_backpack` and the human arm kinds (`k_upper_arm`, `k_elbow_joint`, `k_forearm`,
///     `k_hand`).
///   - `k_link_pack`: a sample within `segment_radius` of the drawn `k_backpack`, samples within
///     `2 segment_radius` of the member's root ignored.
///   - `k_link_orb`: a sample within `segment_radius + r` of the centre of an orb of radius `r`.
///   - `k_link_stow`: a sample within `segment_radius` of a stow solid of the other pair's
///     carrier, or of the member's own gun (its folded box and trigger box where it lies in the
///     state) except samples within `2 segment_radius` of the effector.
///   - `k_link_arm`: a sample within `segment_radius + k_utility_arm_segment_radius` of a robot-arm
///     segment, or within `segment_radius` of a hanging robot-arm gun's part.
///   - `k_link_pair`: a sample within `r_a + r_b` of a link axis of the other member or of the
///     other pair, or within `link_thickness` of the axis of one of the member's own links at
///     least two links away (the member crossing itself; a folded stack's bars lie `2
///     link_thickness` apart and pass).
///   - `k_link_human`: a sample within `segment_radius` of a core human-arm part of any human
///     variant of the state (`carrierPairFamilyViolations`), or of a part of a gun that variant
///     holds or rests on a forearm, the holding hand at a key excepted within `2 segment_radius`
///     of the effector.
///   - `k_hand_reach`, `k_hand_limits`, `k_hand_limb`, `k_hand_gun`: the holding human arm at a
///     key: its wrist target beyond `k_hold_reach_fraction` of the arm's reach (plus 1e-6 mm),
///     and held_arm_model.hpp's `k_limits` (with the greenlight), `k_limb` and `k_arm_gun`
///     (`heldArmPoseViolations`).
///   - `k_key_gun_body`: at a key, a gun sample inside a drawn body part other than the human arm
///     kinds.
enum class CarrierViolationKind : U8 {
    k_unreached,
    k_link_body,
    k_link_pack,
    k_link_orb,
    k_link_stow,
    k_link_arm,
    k_link_pair,
    k_link_human,
    k_hand_reach,
    k_hand_limits,
    k_hand_limb,
    k_hand_gun,
    k_key_gun_body
};

/// \brief One violation: the pair, the gun (`k_none` in the folded state), the key (`k_stow` for
///   the rest and folded states), the torso pitch (degrees), the member side (`k_left`, `k_right`;
///   `k_center` for the `k_hand_*` and `k_key_gun_body` kinds), the kind, and the first obstacle
///   index in its list: a part's index in `suitBody` order (`k_link_body`, `k_link_pack`,
///   `k_key_gun_body`) or in `suitCoreBody` order (`k_link_human`), an orb's in `suitThrusters`
///   order (`k_link_orb`), a stow's in `armLayoutStows(suit)` order or that list's size for the
///   member's own gun (`k_link_stow`), the robot obstacle's in `carrierRobotObstacles` order
///   (`k_link_arm`), 0 the other member, 1 the other pair and 2 the member itself (`k_link_pair`),
///   for `k_link_human` a core part's index or `k_body_part_max` plus a gun part's index in its
///   variant's gun list, 0 otherwise.
///   Totally ordered by the fields in this order.
struct CarrierViolation {
    CarrierPairId pair;
    weapon::WeaponType weapon;
    SwingKey key;
    I32 torso_pitch_deg;
    BodySide member;
    CarrierViolationKind kind;
    std::size_t obstacle;
    auto operator<=>(CarrierViolation const&) const = default;
};

/// \brief One robot-arm obstacle: a segment from `a` to `b` of radius
///   `k_utility_arm_segment_radius` (`segment` true), or a hanging gun's part `part` (an oriented
///   box; a cylinder or frustum part as the box of its larger radial extent).
struct CarrierRobotObstacle {
    bool segment;
    Vec3<Length> a;
    Vec3<Length> b;
    WeaponBoxPose part;
};

/// \brief The robot-arm obstacles of `suit` (`k_link_arm`), model frame at rest (zero motion), in
///   this order: the idle utility arm's three segments (`armForward` of the `k_idle` keyframe from
///   the utility root); for every gun of `armGunSet(suit, +1)`, then of `armGunSet(suit, -1)` (the
///   heavy's large arm), in set order, the hanging weapon arm's two segments and then each part of
///   its hanging gun (`armLayoutHang(suitArmLayout(suit), suit, w, side)`, `weaponPartPoses(gun,
///   w, 0, 1, 0, carrier)` with `carrier` `k_arm` or `k_large`). The union is the obstacle: the
///   arm holds one of the guns or none. At a torso pitch the model carries every obstacle rigidly
///   with the chest. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<CarrierRobotObstacle> carrierRobotObstacles(suit::SuitType suit);

/// \brief The model-frame poses of `pair`'s two members (`[0]` left, `[1]` right) of `layout` on
///   `suit` at torso pitch `torso_pitch_deg`, as `carrierPairMemberPose` makes them with the
///   pair's geometry `derivedCarrierPair(p, 1, layout pair, its link section)`, the chest `Q` of
///   `T = torsoSkeletonPose(armLayoutState(suit, 0), armLayoutAim(suit, 0).frame, {.torso_pitch =
///   torso_pitch_deg in radians})`, roots `restPointOn(suit, T, k_chest, root)` (mirrored for the
///   left member), `carrierPairFoldsUp(suit, root_up)`, and the gun boxes `B =
///   detail::swingKeyframeAt(armLayoutState(suit, 0), T, w, carrier, key,
///   derivedHandover(p, layout.key))` (`carrier` `k_small` or `k_medium`):
///   - `key == k_stow`, `holding`: rest, both members on their own side's end of the stow `B`
///     (the small pair's left member and the medium pair's right member on `B`'s front end, the
///     others on its aft end) with the pair's `rest_standoff`.
///   - `key == k_stow`, not `holding`: both folded (`w` unread).
///   - `k_hand_over` (right member) or `k_hand_back` (left member): that member on its own side's
///     end of `B` with the pair's `key_standoff`, the other member folded (`holding` unread).
///   For the table's layout these are `carrierArmPoses` on `armLayoutState(suit, 0)` with
///   `armLayoutAim(suit, 0)` and that motion within 1e-6 mm: rest with `w` stowed on the pair and
///   another slot current, folded with the pair's slot current and settled (or empty),
///   `k_hand_over` at `t = 1/2` of an equip from the melee slot, `k_hand_back` at `t = 1/2` of an
///   unequip to the melee slot. Pure.
/// \pre `suit` valid and has `pair`; `w` in `carrierReachSet(suit, pair)` when it is read.
[[nodiscard]] std::array<CarrierArmPose, 2> carrierLayoutPose(CarrierLayout const& layout,
                                                              suit::SuitType suit,
                                                              CarrierPairId pair,
                                                              weapon::WeaponType w, SwingKey key,
                                                              bool holding, double torso_pitch_deg);

/// \brief Every key violation (`k_hand_*`, `k_key_gun_body`) of `key` on `suit`: for every present
///   pair, every gun `w` of its reach set, each key `K` of `k_hand_over` and `k_hand_back` and each
///   torso pitch of `k_carrier_torso_pitches`, with the gun box `B` at `K` (as `carrierLayoutPose`)
///   and the holding human arm (the right one at `k_hand_over`, the left one at `k_hand_back`)
///   `detail::solvedArmPose(state, ready arm, detail::gripTarget(B, w, suit, side), hint, k_grip,
///   Q.right)` (`hint = detail::keyElbowHint(Q)`, the elbow straight back, as `humanArmPoses` at
///   the keys), the other arm ready. Member `k_center`, obstacle 0 (a body part's index for
///   `k_key_gun_body`, whose samples are a 9 x 9 x 9 grid through each part of
///   `weaponPartPoses(B, w, 0, 1, 0, carrier)`). Sorted. Depends only on `key`, the body and the
///   joint-limit table, so a gun on both pairs is listed for both. Pure, deterministic.
/// \pre `table.suit == suit`; `table` well formed.
[[nodiscard]] std::vector<CarrierViolation> keyViolations(JointLimitTable const& table,
                                                          HandoverKey key, suit::SuitType suit);

/// \brief The states a pair is checked in.
enum class CarrierStateFamily : U8 { k_rest, k_folded, k_key };

/// \brief The link violations (`k_unreached`, `k_link_*`) of pair `pair` of `layout` on `suit` in
///   `family` over its reach set and the three torso pitches, one per `(pair, gun, key, pitch,
///   member, kind)` with the first obstacle, sorted:
///   - `k_rest`: per gun, both members at rest on its stow (`carrierLayoutPose` with `k_stow`,
///     holding).
///   - `k_folded`: both members folded, once per pitch (gun `k_none`).
///   - `k_key`: per gun and key `K` (`k_hand_over`, `k_hand_back`), the holder on its end at `K`,
///     the other member folded.
///   The obstacles: the body, the pack, the orbs, the other pair's stows (`armLayoutStows` of the
///   other carrier) and the member's own gun where it lies, `carrierRobotObstacles`, the core human
///   arms in every variant of the state, the other member
///   and, when `with_other_pair` and the suit has the other pair, the other pair: folded in
///   `k_folded`, else at rest on each gun of its reach set or folded (any of them clashing
///   counts). All carried by the chest of the posed torso, the gun at a key by the pelvis.
///   Human variants, each with the melee weapon's forearm rest on the left forearm and, unless
///   the drawn gun is a side arm, the largest side arm's forearm rest on the right forearm
///   (`detail::forearmRestPose`): in `k_key` the holding arm as `keyViolations` poses it, the
///   other arm ready; in `k_rest` and `k_folded` (another gun may be drawn or switching) both
///   arms ready, the settled hold (`settledHoldArms` at the level aim) of every `k_side_arm`,
///   `k_small` and `k_medium` gun the suit carries (but the ball launcher) on its own class's
///   carrier with that gun's parts, and the key hold, at both keys of `layout.key` with the gun's
///   parts at the key, of every gun of each present pair's reach set on that pair's carrier. A
///   carrier holds one gun, so in `k_rest` (the pair holds its own gun on the back) the variants
///   of a gun on the pair's own carrier, held or at a key, cannot occur and are left out; in
///   `k_folded` (the pair's own gun may be the drawn or switching one) every variant counts. Pure,
///   deterministic.
/// \pre `suit` valid and has `pair`; `layout` keeps the relations documented on
///   `k_suit_geometries`.
[[nodiscard]] std::vector<CarrierViolation> carrierPairFamilyViolations(CarrierLayout const& layout,
                                                                        suit::SuitType suit,
                                                                        CarrierPairId pair,
                                                                        CarrierStateFamily family,
                                                                        bool with_other_pair);

/// \brief Every violation of `layout` on `suit`: for every present pair the union of
///   `carrierPairFamilyViolations(layout, suit, pair, f, true)` over the three families, plus
///   `keyViolations(table, layout.key, suit)`, sorted. Empty means every pair holds every stow of
///   its reach set, folds and hands over clip-free and in reach, and the holding hand at each key
///   is reachable, within the joint limits (or greenlit) and clip-free, at every torso pitch of
///   `k_carrier_torso_pitches`. Pure, deterministic.
/// \pre `table.suit == suit`; `table` well formed; `layout` keeps the relations documented on
///   `k_suit_geometries`.
/// \todo ISSUE 26-10-12-09 Carrier pair residual clipping accepted until the link meshes
[[nodiscard]] std::vector<CarrierViolation> carrierPairViolations(JointLimitTable const& table,
                                                                  CarrierLayout const& layout,
                                                                  suit::SuitType suit);

}  // namespace unbound
