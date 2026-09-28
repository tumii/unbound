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
#include "src/unbound/pose/arm_rig.hpp"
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

/// \brief Whether `slot` is the just-left previous slot of a switch still in flight.
bool isLeavingSlot(PlayerState const& state, std::size_t slot, double progress) {
    return state.slots.previous != state.slots.current && slot == state.slots.previous &&
           progress < 1.0;
}

/// \brief The folded pair member of `carrierArmPoses`' documentation: the waypoint `joint[1]`,
///   then a flat zigzag rising by `rise` over four segments.
std::array<Vec3<Length>, 6> foldedPair(Vec3<Length> const& root,
                                       detail::HeadingBasis const& heading, double side_sign,
                                       Length length, Length radius, Length rise) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    double const length_mm = length.numerical_value_in(mm);
    double const radius_mm = radius.numerical_value_in(mm);
    double const step_up_mm = rise.numerical_value_in(mm) / 4.0;
    Length const back = std::sqrt(length_mm * length_mm - radius_mm * radius_mm) * mm;
    Length const along = std::sqrt(length_mm * length_mm - step_up_mm * step_up_mm) * mm;
    std::array<Vec3<Length>, 6> joints{};
    joints[0] = root;
    joints[1] = root + heading.right * (radius * side_sign) - heading.horizontal * back;
    for (std::size_t k = 1; k <= 4; ++k) {
        double const sigma = k % 2 == 1 ? 1.0 : -1.0;
        joints[k + 1] =
            joints[k] + heading.horizontal * (along * sigma) + world_up * (step_up_mm * mm);
    }
    return joints;
}

/// \brief The reaching member's hint of `carrierArmPoses`' documentation: a zigzag from `start`
///   to `target` whose odd joints stand off the chord toward `away` (backward, away from the pack,
///   made orthogonal to the chord), every segment exactly `length` long.
/// \pre `|target - start| <= 4 * length`.
std::array<Vec3<Length>, 5> reachHint(Vec3<Length> const& start, Vec3<Length> const& target,
                                      detail::HeadingBasis const& heading, double side_sign,
                                      Length length) {
    Vec3<Length> const chord = target - start;
    double const chord_mm = magnitude(chord).numerical_value_in(mm);
    double const length_mm = length.numerical_value_in(mm);
    Vec3<double> const along = chord_mm < 1e-9 ? heading.horizontal * -1.0 : normalized(chord);
    Vec3<double> const backward = heading.horizontal * -1.0;
    Vec3<double> away = backward - along * dot(backward, along);
    if (magnitude(away) < 1e-9) {
        Vec3<double> const outward = heading.right * side_sign;
        away = outward - along * dot(outward, along);
    }
    away = normalized(away);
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

}  // namespace

CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim, TickPoint now) {
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    SuitGeometry const& geometry = suitGeometry(state.suit_type);
    CarrierArms const& carriers = geometry.carriers;
    BodyProportions const& p = geometry.body_proportions;
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const boxes =
        weaponBoxPoses(state, aim, now);
    double const progress = slotSwitchProgress(state, now);

    CarrierArmPoses result;
    auto const add_pair = [&](CarrierArmGeometry const& pair, Category carrier, double fold_sign) {
        if (pair.segment_count == 0) return;
        Length const length = MilliMeterF64{pair.segment_length};
        Length const radius = MilliMeterF64{pair.segment_radius};
        Length const rise = MilliMeterF64{p.backpack_half.up * 2 / 3} * fold_sign;
        std::optional<std::size_t> const slot = carriedSlot(state, carrier);
        std::optional<WeaponBoxPose> box;
        if (slot.has_value()) {
            bool const current = *slot == state.slots.current;
            bool const leaving = isLeavingSlot(state, *slot, progress);
            bool const holds = current ? progress <= 0.5 : (!leaving || progress >= 0.5);
            if (holds) box = boxes[*slot];
        }
        std::array<Length, 4> const lengths{length, length, length, length};
        for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
            double const sign = side == BodySide::k_right ? 1.0 : -1.0;
            FrameOffsetMm const root_offset =
                side == BodySide::k_right ? pair.root : mirroredAcrossRight(pair.root);
            Vec3<Length> const root = detail::bodyPoint(state, heading, root_offset);
            std::array<Vec3<Length>, 6> joints =
                foldedPair(root, heading, sign, length, radius, rise);
            if (box.has_value()) {
                Vec3<Length> const target =
                    box->center + box->forward * (box->half_extents.z * sign);
                if (magnitude(target - joints[1]) <= 4.0 * length) {
                    std::array<Vec3<Length>, 5> const hint =
                        reachHint(joints[1], target, heading, sign, length);
                    ChainPosture const solved = solveChain(joints[1], target, lengths, hint);
                    for (std::size_t k = 1; k <= 4; ++k) joints[k + 1] = solved.joint[k];
                }
            }
            result.arms[result.count++] = CarrierArmPose{.carrier = carrier,
                                                         .side = side,
                                                         .joint = joints,
                                                         .segment_count = pair.segment_count,
                                                         .segment_radius = radius};
        }
    };
    add_pair(carriers.small_pair, Category::k_small, -1.0);
    add_pair(carriers.medium_pair, Category::k_medium, 1.0);

    CarrierArmGeometry const& large = carriers.large_arm;
    if (large.segment_count > 0) {
        std::optional<std::size_t> const slot = carriedSlot(state, Category::k_large);
        std::array<Vec3<Length>, 6> joints{};
        if (slot.has_value() && boxes[*slot].has_value()) {
            WeaponBoxPose const& box = *boxes[*slot];
            Length const z = box.half_extents.z;
            Length g = -z;
            bool const current = *slot == state.slots.current;
            if (current || isLeavingSlot(state, *slot, progress)) {
                Length const g_star = firingGripParameter(
                    state, aim.frame, -1.0,
                    firingWeaponPose(state, aim, static_cast<InventorySlot>(*slot)));
                g = -z + (g_star + z) * (current ? progress : 1.0 - progress);
            }
            ChainPosture const posture = weaponArmPose(state, aim.frame, -1.0, box, g);
            joints = {posture.joint[0], posture.joint[1], posture.joint[2],
                      Vec3<Length>{},   Vec3<Length>{},   Vec3<Length>{}};
        } else {
            std::array<Vec3<Length>, 4> const idle =
                armForward(weaponArmRoot(state, aim.frame, -1.0), aim.frame,
                           armKeyframeDirections(ArmKeyframe::k_weapon_idle, state.suit_type, -1.0),
                           detail::weaponArmSegmentLengths(state.suit_type), 2);
            joints = {idle[0], idle[1], idle[2], Vec3<Length>{}, Vec3<Length>{}, Vec3<Length>{}};
        }
        result.arms[result.count++] =
            CarrierArmPose{.carrier = Category::k_large,
                           .side = BodySide::k_left,
                           .joint = joints,
                           .segment_count = large.segment_count,
                           .segment_radius = MilliMeterF64{large.segment_radius}};
    }
    return result;
}

}  // namespace unbound
