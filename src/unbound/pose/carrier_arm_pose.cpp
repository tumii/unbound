#include "src/unbound/pose/carrier_arm_pose.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/arm_chain.hpp"
#include "src/unbound/pose/body_frame.hpp"
#include "src/unbound/pose/weapon_motion.hpp"
#include "src/unbound/pose/weapon_progress.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using Category = weapon::WeaponCategoryType;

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

/// \brief The drawn box of the first numbered slot whose carrier is `carrier`, if any.
std::optional<WeaponBoxPose> carriedBox(
    PlayerState const& state,
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const& boxes,
    Category carrier) {
    std::optional<std::size_t> const slot = carriedSlot(state, carrier);
    if (!slot.has_value()) return std::nullopt;
    return boxes[*slot];
}

/// \brief The body-frame `(right, forward)` of world point `p` for `state` at `heading`.
std::array<double, 2> planOf(PlayerState const& state, detail::HeadingBasis const& heading,
                             Vec3<Length> const& p) {
    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    Vec3<Length> const rel = p - feet;
    return {dot(rel, heading.right).numerical_value_in(mm),
            dot(rel, heading.horizontal).numerical_value_in(mm)};
}

/// \brief The folded pair member of `carrierArmPoses`' documentation: a flat zigzag in the
///   vertical plane `outward` beside `root`, along the heading.
std::array<Vec3<Length>, 4> foldedPair(Vec3<Length> const& root,
                                       detail::HeadingBasis const& heading,
                                       Vec3<Length> const& outward, Length length, Length rise) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    double const length_mm = length.numerical_value_in(mm);
    double const step_up_mm = rise.numerical_value_in(mm) * 0.5;
    double const outward_mm = magnitude(outward).numerical_value_in(mm);
    Length const step_up = step_up_mm * mm;
    Length const along = std::sqrt(length_mm * length_mm - step_up_mm * step_up_mm) * mm;
    Length const back = std::sqrt(length_mm * length_mm - outward_mm * outward_mm) * mm;
    Vec3<Length> const joint_1 = root + outward - heading.horizontal * back;
    Vec3<Length> const joint_2 = joint_1 + heading.horizontal * along + world_up * step_up;
    Vec3<Length> const effector = joint_2 - heading.horizontal * along + world_up * step_up;
    return {root, joint_1, joint_2, effector};
}

/// \brief One pair member reaching `target` from `root` on body side `side_sign` (+1 right, -1
///   left) by the flank construction of `carrierArmPoses`' documentation.
std::array<Vec3<Length>, 4> reachingPair(PlayerState const& state,
                                         detail::HeadingBasis const& heading,
                                         BodyProportions const& p, Vec3<Length> const& root,
                                         Vec3<Length> const& target, Length length,
                                         double side_sign) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    BodyLandmarks const land = bodyLandmarks(p);
    double const back_face =
        (land.backpack_forward - p.backpack_half.forward).numerical_value_in(mm);
    double const front_face = p.chest_half.forward.numerical_value_in(mm);
    double const target_forward = planOf(state, heading, target)[1];
    double const toward_front =
        std::clamp((target_forward - back_face) / (front_face - back_face), 0.0, 1.0);
    double const outward_weight =
        k_carrier_outward_weight_back +
        (k_carrier_outward_weight_front - k_carrier_outward_weight_back) * toward_front;
    Vec3<double> const to_target = normalized(target - root);
    Vec3<double> const preferred = normalized(heading.right * (side_sign * outward_weight) +
                                              to_target + world_up * k_carrier_lift_weight);
    Length const reach_of_two = 2.0 * length;
    auto const first_joint = [&](double t) {
        return root + normalized(preferred * (1.0 - t) + to_target * t) * length;
    };
    double t = 0.0;
    if (magnitude(target - first_joint(0.0)) > reach_of_two) {
        double lo = 0.0;
        double hi = 1.0;
        for (int i = 0; i < 40; ++i) {
            double const mid = (lo + hi) * 0.5;
            if (magnitude(target - first_joint(mid)) > reach_of_two) {
                lo = mid;
            } else {
                hi = mid;
            }
        }
        t = hi;
    }
    Vec3<Length> const joint_1 = first_joint(t);
    Vec3<Length> const middle = joint_1 + (target - joint_1) * 0.5;
    std::array<double, 2> const middle_plan = planOf(state, heading, middle);
    Vec3<double> const away = heading.right * middle_plan[0] + heading.horizontal * middle_plan[1];
    Vec3<double> const hint =
        (magnitude(away) < 1e-6 ? heading.right * side_sign : normalized(away)) +
        world_up * k_carrier_lift_weight;
    TwoBonePosture const rest = solveTwoBone(joint_1, target, length, length, hint);
    return {root, joint_1, rest.joint, rest.effector};
}

}  // namespace

CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim, TickPoint now) {
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    SuitGeometry const& geometry = suitGeometry(state.suit_type);
    CarrierArms const& carriers = geometry.carriers;
    BodyProportions const& p = geometry.body_proportions;
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const boxes =
        weaponBoxPoses(state, aim, now);

    CarrierArmPoses result;
    auto const add_pair = [&](CarrierArmGeometry const& pair, Category carrier, double fold_sign) {
        if (pair.segment_count == 0) return;
        Length const length = MilliMeterF64{pair.segment_length};
        Length const rise = MilliMeterF64{p.backpack_half.up * 2 / 3} * fold_sign;
        std::optional<std::size_t> const slot = carriedSlot(state, carrier);
        bool const handed_over = slot.has_value() && *slot == state.slots.current &&
                                 slotSwitchProgress(state, now) >= 1.0;
        std::optional<WeaponBoxPose> const box =
            handed_over ? std::nullopt : carriedBox(state, boxes, carrier);
        for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
            double const sign = side == BodySide::k_right ? 1.0 : -1.0;
            FrameOffsetMm const root_offset =
                side == BodySide::k_right ? pair.root : mirroredAcrossRight(pair.root);
            Vec3<Length> const root = detail::bodyPoint(state, heading, root_offset);
            double const end = side == BodySide::k_left ? -1.0 : 1.0;
            std::array<Vec3<Length>, 4> const joints =
                box.has_value()
                    ? reachingPair(state, heading, p, root,
                                   box->center + box->forward * (box->half_extents.z * end), length,
                                   sign)
                    : foldedPair(root, heading,
                                 heading.right * (sign * MilliMeterF64{pair.segment_radius}),
                                 length, rise);
            result.arms[result.count++] =
                CarrierArmPose{.carrier = carrier,
                               .side = side,
                               .joint = joints,
                               .segment_count = pair.segment_count,
                               .segment_radius = MilliMeterF64{pair.segment_radius}};
        }
    };
    add_pair(carriers.small_pair, Category::k_small, -1.0);
    add_pair(carriers.medium_pair, Category::k_medium, 1.0);

    CarrierArmGeometry const& large = carriers.large_arm;
    if (large.segment_count > 0) {
        Length const length = MilliMeterF64{large.segment_length};
        Vec3<Length> const root = detail::bodyPoint(state, heading, large.root);
        std::optional<WeaponBoxPose> const box = carriedBox(state, boxes, Category::k_large);
        Vec3<Length> const target =
            box.has_value()
                ? box->center - box->forward * box->half_extents.z - box->up * box->half_extents.y
                : root - heading.horizontal * length;
        TwoBonePosture const posture =
            solveTwoBone(root, target, length, length, world_up - heading.right);
        result.arms[result.count++] =
            CarrierArmPose{.carrier = Category::k_large,
                           .side = BodySide::k_left,
                           .joint = {posture.root, posture.joint, posture.effector, Vec3<Length>{}},
                           .segment_count = large.segment_count,
                           .segment_radius = MilliMeterF64{large.segment_radius}};
    }
    return result;
}

}  // namespace unbound
