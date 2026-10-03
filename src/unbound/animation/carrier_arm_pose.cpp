#include "src/unbound/animation/carrier_arm_pose.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/handover_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

using Category = weapon::WeaponCategoryType;

/// \brief How many stand-off directions `reachWithCandidates` tries (every 15 degrees about the
///   chord).
constexpr std::size_t k_carrier_hint_candidates = 24;

/// \brief How far (mm) a reaching member should stay outside the other carriers' stows for a
///   candidate to count as clear.
constexpr double k_carrier_rest_margin_mm = 5.0;

/// \brief Samples per segment (minus one) `reachWithCandidates` scores a candidate on.
constexpr int k_carrier_score_samples = 40;

/// \brief The first numbered slot whose carrier is `carrier`, if any.
std::optional<std::size_t> carriedSlot(PlayerState const& state, Category carrier) {
    for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
         i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
        if (carrierClass(state.suit_type, state.loadout.weapons, static_cast<InventorySlot>(i)) ==
            carrier) {
            return i;
        }
    }
    return std::nullopt;
}

/// \brief Whether `slot` is the just-left previous slot of a switch still in flight.
bool isLeavingSlot(PlayerState const& state, std::size_t slot, double progress) {
    return state.slots.previous != state.slots.current && slot == state.slots.previous &&
           progress < 1.0;
}

/// \brief The folded pair member of `carrierArmPoses`' documentation in the chest frame `chest`:
///   the waypoint `joint[1]`, then a flat zigzag rising by `rise` over four segments.
std::array<Vec3<Length>, 6> foldedPair(Vec3<Length> const& root, BoneFrame const& chest,
                                       double side_sign, Length length, Length radius,
                                       Length rise) {
    double const length_mm = length.numerical_value_in(mm);
    double const radius_mm = radius.numerical_value_in(mm);
    double const step_up_mm = rise.numerical_value_in(mm) / 4.0;
    Length const back = std::sqrt(length_mm * length_mm - radius_mm * radius_mm) * mm;
    Length const along = std::sqrt(length_mm * length_mm - step_up_mm * step_up_mm) * mm;
    std::array<Vec3<Length>, 6> joints{};
    joints[0] = root;
    joints[1] = root + chest.right * (radius * side_sign) - chest.forward * back;
    for (std::size_t k = 1; k <= 4; ++k) {
        double const sigma = k % 2 == 1 ? 1.0 : -1.0;
        joints[k + 1] = joints[k] + chest.forward * (along * sigma) + chest.up * (step_up_mm * mm);
    }
    return joints;
}

/// \brief The reaching member's hint of `carrierArmPoses`' documentation: five points from `start`
///   to `target` spaced evenly along the chord, the second and fourth standing off it by `sqrt(L^2
///   - (d/4)^2)` along `away` (unit, orthogonal to the chord), so every hint segment is `L` long.
/// \pre `|target - start| <= 4 * length`.
std::array<Vec3<Length>, 5> reachHint(Vec3<Length> const& start, Vec3<Length> const& target,
                                      Vec3<double> const& away, Length length) {
    Vec3<Length> const chord = target - start;
    double const chord_mm = magnitude(chord).numerical_value_in(mm);
    double const length_mm = length.numerical_value_in(mm);
    Vec3<double> const along = chord_mm < 1e-9 ? away : normalized(chord);
    double const quarter_mm = chord_mm / 4.0;
    Length const offset =
        std::sqrt(std::max(0.0, length_mm * length_mm - quarter_mm * quarter_mm)) * mm;
    std::array<Vec3<Length>, 5> hint{};
    for (std::size_t k = 0; k <= 4; ++k) {
        double const stand_off = k % 2 == 1 ? 1.0 : 0.0;
        hint[k] = start + along * (quarter_mm * static_cast<double>(k) * mm) +
                  away * (offset * stand_off);
    }
    return hint;
}

/// \brief How deep (mm) `p` lies inside `box` (<= 0 outside).
double boxDepthMm(WeaponBoxPose const& box, Vec3<Length> const& p) {
    Vec3<Length> const d = p - box.center;
    return std::min({(box.half_extents.x - abs(dot(d, box.right))).numerical_value_in(mm),
                     (box.half_extents.y - abs(dot(d, box.up))).numerical_value_in(mm),
                     (box.half_extents.z - abs(dot(d, box.forward))).numerical_value_in(mm)});
}

/// \brief The deepest (mm) any sample of `joints[1..5]`' segments (`k_carrier_score_samples + 1`
///   per segment) lies inside any of `boxes`; very negative when `boxes` is empty.
double chainDepthMm(std::array<Vec3<Length>, 6> const& joints,
                    std::span<WeaponBoxPose const> boxes) {
    double depth = -1e300;
    for (std::size_t seg = 1; seg <= 4; ++seg) {
        for (int i = 0; i <= k_carrier_score_samples; ++i) {
            Vec3<Length> const p = joints[seg] + (joints[seg + 1] - joints[seg]) *
                                                     (static_cast<double>(i) /
                                                      static_cast<double>(k_carrier_score_samples));
            for (WeaponBoxPose const& box : boxes) depth = std::max(depth, boxDepthMm(box, p));
        }
    }
    return depth;
}

/// \brief The reaching member of `carrierArmPoses`' documentation: `joints` with `[2..5]` solved
///   from the waypoint `joints[1]` onto `target` for each candidate stand-off direction in turn
///   (built from the chest frame `chest`); the first candidate that clears `torso`, the width
///   bound (when set, measured along `chest.right` from `chest.origin`) and `other_rests` is
///   returned, else the one with the smallest `(max(0, torso-or-width violation), other-rest
///   depth)` (lexicographic, earliest on ties). When the waypoint itself lies within
///   `k_carrier_rest_margin_mm` of the inside of an `other_rests` box no candidate can clear, and
///   the first candidate is returned without trying the others.
std::array<Vec3<Length>, 6> reachWithCandidates(std::array<Vec3<Length>, 6> const& joints,
                                                Vec3<Length> const& target, BoneFrame const& chest,
                                                double side_sign, Length length,
                                                std::span<WeaponBoxPose const> torso,
                                                std::span<WeaponBoxPose const> other_rests,
                                                std::optional<double> width_bound_mm) {
    std::array<Length, 4> const lengths{length, length, length, length};
    Vec3<Length> const chord = target - joints[1];
    Vec3<double> const along =
        magnitude(chord).numerical_value_in(mm) < 1e-9 ? chest.forward * -1.0 : normalized(chord);
    Vec3<double> const backward = chest.forward * -1.0;
    Vec3<double> base = backward - along * dot(backward, along);
    if (magnitude(base) < 1e-9) {
        Vec3<double> const outward = chest.right * side_sign;
        base = outward - along * dot(outward, along);
    }
    base = normalized(base);
    Vec3<double> const binormal = cross(along, base);
    bool waypoint_blocked = false;
    for (WeaponBoxPose const& box : other_rests) {
        if (boxDepthMm(box, joints[1]) + k_carrier_rest_margin_mm > 0.0) waypoint_blocked = true;
    }
    std::size_t const candidates = waypoint_blocked ? 1 : k_carrier_hint_candidates;
    std::array<Vec3<Length>, 6> best = joints;
    double best_primary = 0.0;
    double best_secondary = 0.0;
    bool have_best = false;
    for (std::size_t k = 0; k < candidates; ++k) {
        double const step = static_cast<double>((k + 1) / 2) * (k % 2 == 1 ? 1.0 : -1.0);
        double const angle = step * 2.0 * std::numbers::pi_v<double> /
                             static_cast<double>(k_carrier_hint_candidates);
        Vec3<double> const away = base * std::cos(angle) + binormal * std::sin(angle);
        ChainPosture const solved =
            solveChain(joints[1], target, lengths, reachHint(joints[1], target, away, length));
        std::array<Vec3<Length>, 6> candidate = joints;
        for (std::size_t j = 1; j <= 4; ++j) candidate[j + 1] = solved.joint[j];
        double primary = std::max(0.0, chainDepthMm(candidate, torso));
        if (width_bound_mm.has_value()) {
            for (std::size_t j = 1; j <= 5; ++j) {
                double const lateral =
                    std::abs(dot(candidate[j] - chest.origin, chest.right).numerical_value_in(mm));
                primary = std::max(primary, lateral - *width_bound_mm);
            }
        }
        double const secondary =
            std::max(0.0, chainDepthMm(candidate, other_rests) + k_carrier_rest_margin_mm);
        if (primary <= 0.0 && secondary <= 0.0) return candidate;
        if (!have_best || primary < best_primary ||
            (primary == best_primary && secondary < best_secondary)) {
            best = candidate;
            best_primary = primary;
            best_secondary = secondary;
            have_best = true;
        }
    }
    return best;
}

}  // namespace

Vec3<Length> railClawAnchor(WeaponBoxPose const& box, weapon::WeaponType type, Length g) {
    FrameOffsetMm const grip = weaponGripHalfExtents(type);
    RailClawGeometry const claw =
        railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section);
    Length const g_max = MilliMeterF64{grip.forward - claw.saddle_half.forward};
    Length const below_gun =
        MilliMeterF64{-(grip.up + (2 * k_weapon_rail_half_section.up)) + claw.hub_offset.up};
    return box.center + box.forward * std::clamp(g, -g_max, g_max) + box.up * below_gun;
}

CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                                BodyMotion const& motion) {
    SkeletonPose const skeleton = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = skeleton.bones[toUnderlying(Bone::k_chest)];
    SuitGeometry const& geometry = suitGeometry(state.suit_type);
    CarrierArms const& carriers = geometry.carriers;
    BodyProportions const& p = geometry.body_proportions;
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const boxes =
        weaponBoxPoses(state, aim, now, motion);
    double const progress = slotSwitchProgress(state, now);
    double const stow_progress = slotStowProgress(state, now);
    bool const side_arm_draw =
        carrierClass(state.suit_type, state.loadout.weapons,
                     static_cast<InventorySlot>(state.slots.current)) == Category::k_side_arm;

    std::array<WeaponBoxPose, 3> torso_boxes{};
    std::size_t torso_count = 0;
    for (BodyPartKind const kind :
         {BodyPartKind::k_chest, BodyPartKind::k_abdomen, BodyPartKind::k_backpack}) {
        BodyPart const& part = geometry.body[static_cast<std::size_t>(kind)];
        Bone const bone = bodyPartBones(kind, BodySide::k_center).bone;
        BoneFrame const& frame = skeleton.bones[toUnderlying(bone)];
        torso_boxes[torso_count++] =
            WeaponBoxPose{restPointOn(state.suit_type, skeleton, bone, part.a), frame.forward,
                          frame.right, frame.up, weaponFrameVec(part.half_extents)};
    }
    std::span<WeaponBoxPose const> const torso(torso_boxes.data(), torso_count);

    CarrierArmPoses result;
    auto const add_pair = [&](CarrierArmGeometry const& pair, Category carrier, double fold_sign) {
        if (pair.segment_count == 0) return;
        Length const length = MilliMeterF64{pair.segment_length};
        Length const radius = MilliMeterF64{pair.segment_radius};
        Length const rise = MilliMeterF64{2 * pair.segment_radius} * fold_sign;
        std::optional<std::size_t> const slot = carriedSlot(state, carrier);
        std::optional<WeaponBoxPose> box;
        bool front_holds = false;
        bool aft_holds = false;
        bool held_from_start = false;
        if (slot.has_value() && boxes[*slot].has_value()) {
            box = boxes[*slot];
            bool const current = *slot == state.slots.current;
            bool const leaving = isLeavingSlot(state, *slot, stow_progress);
            if (current) {
                front_holds = progress <= 0.0;
                aft_holds = progress <= 0.5;
            } else if (leaving) {
                held_from_start = side_arm_draw;
                if (side_arm_draw) {
                    aft_holds = true;
                } else if (returnsBesideOwnFlank(state, static_cast<InventorySlot>(*slot))) {
                    aft_holds = stow_progress >= 0.5;
                } else {
                    front_holds = stow_progress >= 0.5;
                }
            } else {
                front_holds = true;
                aft_holds = true;
            }
        }
        double const front_side = carrier == Category::k_medium ? 1.0 : -1.0;
        bool const at_rest = slot.has_value() && *slot != state.slots.current &&
                             !isLeavingSlot(state, *slot, stow_progress);
        double const stow_half_length_mm =
            box.has_value() ? box->half_extents.z.numerical_value_in(mm) : 0.0;
        double const width_bound_mm =
            std::max(static_cast<double>(p.backpack_half.right.numerical_value_in(mm)),
                     stow_half_length_mm) +
            static_cast<double>((2 * pair.segment_radius).numerical_value_in(mm));
        std::array<WeaponBoxPose, k_inventory_slot_count> rest_boxes{};
        std::size_t rest_count = 0;
        for (std::size_t other = static_cast<std::size_t>(InventorySlot::k_weapon_1);
             other <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++other) {
            if (!boxes[other].has_value()) continue;
            Category const other_carrier = carrierClass(state.suit_type, state.loadout.weapons,
                                                        static_cast<InventorySlot>(other));
            if (other_carrier == carrier ||
                (other_carrier != Category::k_small && other_carrier != Category::k_medium)) {
                continue;
            }
            rest_boxes[rest_count++] = *boxes[other];
        }
        std::span<WeaponBoxPose const> const other_rests(rest_boxes.data(), rest_count);
        for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
            double const sign = side == BodySide::k_right ? 1.0 : -1.0;
            FrameOffsetMm const root_offset =
                side == BodySide::k_right ? pair.root : mirroredAcrossRight(pair.root);
            Vec3<Length> const root =
                restPointOn(state.suit_type, skeleton, Bone::k_chest, root_offset);
            std::array<Vec3<Length>, 6> joints =
                foldedPair(root, chest, sign, length, radius, rise);
            bool const holds_front = sign == front_side;
            bool holding = false;
            if (box.has_value() && (holds_front ? front_holds : aft_holds)) {
                Vec3<Length> const target =
                    box->center + box->forward * (box->half_extents.z * (holds_front ? 1.0 : -1.0));
                bool const within_reach = magnitude(target - joints[1]) <= 4.0 * length;
                if (within_reach || held_from_start) {
                    holding = within_reach;
                    joints = reachWithCandidates(
                        joints, target, chest, sign, length, torso, other_rests,
                        at_rest ? std::optional<double>{width_bound_mm} : std::nullopt);
                }
            }
            result.arms[result.count++] = CarrierArmPose{.carrier = carrier,
                                                         .side = side,
                                                         .joint = joints,
                                                         .segment_count = pair.segment_count,
                                                         .segment_radius = radius,
                                                         .holding = holding};
        }
    };
    add_pair(carriers.small_pair, Category::k_small, 1.0);
    add_pair(carriers.medium_pair, Category::k_medium, -1.0);

    CarrierArmGeometry const& large = carriers.large_arm;
    if (large.segment_count > 0) {
        std::optional<std::size_t> const slot = carriedSlot(state, Category::k_large);
        std::array<Vec3<Length>, 6> joints{};
        bool const holding = slot.has_value() && boxes[*slot].has_value();
        if (holding) {
            WeaponBoxPose const& box = *boxes[*slot];
            bool const current = *slot == state.slots.current;
            double const slide = current                                      ? progress
                                 : isLeavingSlot(state, *slot, stow_progress) ? 1.0 - stow_progress
                                                                              : 0.0;
            weapon::WeaponType const weapon = state.loadout.weapons[*slot];
            bool const rides_rail = weapon::describe(weapon).category == Category::k_large;
            MilliMeterI32 const rail_half_length = weaponGripHalfExtents(weapon).forward;
            MilliMeterI32 const saddle_half_length =
                railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section)
                    .saddle_half.forward;
            Vec3<Length> const rest_grip =
                rides_rail ? railClawAnchor(box, weapon,
                                            MilliMeterF64{rail_half_length - saddle_half_length})
                           : armGripPoint(box, box.half_extents.z);
            Vec3<Length> const drawn_grip =
                rides_rail ? railClawAnchor(box, weapon, MilliMeterF64{-(rail_half_length * 2 / 3)})
                           : triggerGripPoint(box, weapon);
            ChainPosture const posture = weaponArmPoseAt(
                state, aim.frame, -1.0, rest_grip + (drawn_grip - rest_grip) * slide, motion);
            joints = {posture.joint[0], posture.joint[1], posture.joint[2],
                      Vec3<Length>{},   Vec3<Length>{},   Vec3<Length>{}};
        } else {
            std::array<Vec3<Length>, 4> const idle =
                armForward(weaponArmRoot(state, aim.frame, -1.0, motion), chest,
                           armKeyframeDirections(ArmKeyframe::k_weapon_idle, state.suit_type, -1.0),
                           detail::weaponArmSegmentLengths(state.suit_type), 2);
            joints = {idle[0], idle[1], idle[2], Vec3<Length>{}, Vec3<Length>{}, Vec3<Length>{}};
        }
        result.arms[result.count++] =
            CarrierArmPose{.carrier = Category::k_large,
                           .side = BodySide::k_left,
                           .joint = joints,
                           .segment_count = large.segment_count,
                           .segment_radius = MilliMeterF64{large.segment_radius},
                           .holding = holding};
    }
    return result;
}

}  // namespace unbound
