#include "src/unbound/pose/carrier_arm_pose.hpp"

#include <array>
#include <cstddef>
#include <numbers>
#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/arm_chain.hpp"
#include "src/unbound/pose/body_frame.hpp"
#include "src/unbound/pose/weapon_motion.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using Category = weapon::WeaponCategoryType;

/// \brief The chain spec of one pair member with segments of `segment_length`: bends <= 160 deg
///   at both hinges, a 170 deg root cone about world down, a 40 rad/s rate cap.
ArmChainSpec carrierPairSpec(Length segment_length) {
    double const deg_to_rad = std::numbers::pi_v<double> / 180.0;
    return ArmChainSpec{
        .segment_length = {segment_length, segment_length, segment_length},
        .bend_max_rad = {160.0 * deg_to_rad, 160.0 * deg_to_rad},
        .root_cone_half_angle_rad = 170.0 * deg_to_rad,
        .rest_direction = Vec3<double>{0.0, 0.0, -1.0},
        .max_rate_rad_s = 40.0,
    };
}

/// \brief The drawn box of the first numbered slot whose carrier is `carrier`, if any.
std::optional<WeaponBoxPose> carriedBox(
    PlayerState const& state,
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const& boxes,
    Category carrier) {
    for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
         i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
        if (carrierClass(state.suit_type, state.loadout.weapons, static_cast<InventorySlot>(i)) ==
            carrier) {
            return boxes[i];
        }
    }
    return std::nullopt;
}

/// \brief One pair member of `geometry` rooted at `root` reaching for `target`, seeded by the
///   straight-down chain.
CarrierArmPose pairMember(CarrierArmGeometry const& geometry, Category carrier, BodySide side,
                          Vec3<Length> const& root, Vec3<Length> const& target) {
    Length const length = MilliMeterF64{geometry.segment_length};
    Vec3<double> const world_down{0.0, 0.0, -1.0};
    ArmPosture const hint{{root, root + world_down * length, root + world_down * (2.0 * length),
                           root + world_down * (3.0 * length)}};
    ArmPosture const posture = solvePosture(carrierPairSpec(length), root, target, hint);
    return CarrierArmPose{.carrier = carrier,
                          .side = side,
                          .joint = posture.joint,
                          .segment_count = geometry.segment_count,
                          .segment_radius = MilliMeterF64{geometry.segment_radius}};
}

}  // namespace

CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim, TickPoint now) {
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    CarrierArms const& carriers = suitGeometry(state.suit_type).carriers;
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const boxes =
        weaponBoxPoses(state, aim, now);

    CarrierArmPoses result;
    auto const add_pair = [&](CarrierArmGeometry const& geometry, Category carrier) {
        if (geometry.segment_count == 0) return;
        Length const length = MilliMeterF64{geometry.segment_length};
        std::optional<WeaponBoxPose> const box = carriedBox(state, boxes, carrier);
        for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
            double const sign = side == BodySide::k_right ? 1.0 : -1.0;
            FrameOffsetMm const root_offset =
                side == BodySide::k_right ? geometry.root : mirroredAcrossRight(geometry.root);
            Vec3<Length> const root = detail::bodyPoint(state, heading, root_offset);
            Vec3<Length> const target =
                box.has_value() ? box->center + box->right * (box->half_extents.x * sign)
                                : root - heading.horizontal * length - world_up * length;
            result.arms[result.count++] = pairMember(geometry, carrier, side, root, target);
        }
    };
    add_pair(carriers.small_pair, Category::k_small);
    add_pair(carriers.medium_pair, Category::k_medium);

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
