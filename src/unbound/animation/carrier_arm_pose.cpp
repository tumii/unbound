#include "src/unbound/animation/carrier_arm_pose.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/handover_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {
namespace {

using Category = weapon::WeaponCategoryType;

/// \brief The first numbered slot whose carrier is `carrier`, if any.
std::optional<std::size_t> carriedSlot(PlayerState const& state, Category carrier) {
    for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
         i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
        if (carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                         static_cast<InventorySlot>(i)) == carrier) {
            return i;
        }
    }
    return std::nullopt;
}

/// \brief Whether `slot` is the just-left previous slot (`presentation.previous_slot`) of a switch
///   still in flight.
bool isLeavingSlot(PlayerState const& state, AgentPresentation const& presentation,
                   std::size_t slot, double progress) {
    return presentation.previous_slot != state.live.slots.current &&
           slot == presentation.previous_slot && progress < 1.0;
}

/// \brief The unit part of `v` orthogonal to the unit `axis`; `fallback` when that part is
///   shorter than 1e-9.
Vec3<double> orthogonalUnit(Vec3<double> const& v, Vec3<double> const& axis,
                            Vec3<double> const& fallback) {
    Vec3<double> const across = v - axis * dot(v, axis);
    double const length = magnitude(across);
    return length < 1e-9 ? fallback : across * (1.0 / length);
}

/// \brief The polyline `P_0 .. P_n` and chain-plane normal of a holding member of
///   `carrierPairMemberPose`'s documentation, or nothing when its target is beyond reach and
///   `solve_beyond_reach` is false. `P[0]` and `P[1]` are set by the caller.
struct HeldChain {
    std::array<Vec3<Length>, k_carrier_pair_max_segments + 1> polyline;
    Vec3<double> normal;
    bool within_reach;
};

/// \brief The holding chain of `carrierPairMemberPose` (see its documentation) from the waypoint
///   `waypoint` onto `target` with stand-off index `standoff`.
std::optional<HeldChain> heldChain(BoneFrame const& chest, double side_sign,
                                   Vec3<Length> const& waypoint, Vec3<Length> const& target,
                                   std::size_t segments, Length length, Length thickness,
                                   std::uint8_t standoff, bool solve_beyond_reach) {
    std::size_t const free = segments - 1;
    Vec3<double> const outward = chest.right * side_sign;
    Vec3<double> const backward = chest.forward * -1.0;
    Vec3<Length> const chord = target - waypoint;
    double const chord_mm = magnitude(chord).numerical_value_in(mm);
    Vec3<double> const along = chord_mm < 1e-9 ? backward : normalized(chord);
    Vec3<double> const base =
        orthogonalUnit(backward, along, orthogonalUnit(outward, along, chest.up));
    Vec3<double> const binormal = cross(along, base);
    double const step = static_cast<double>((standoff + 1) / 2) * (standoff % 2 == 1 ? 1.0 : -1.0);
    double const angle =
        step * 2.0 * std::numbers::pi_v<double> / static_cast<double>(k_carrier_standoff_count);
    Vec3<double> const away = base * std::cos(angle) + binormal * std::sin(angle);
    Vec3<double> hinge = normalized(cross(along, away));
    if (dot(hinge, outward) < 0.0) hinge = hinge * -1.0;
    double const shift_mm = static_cast<double>(free) * thickness.numerical_value_in(mm);
    double const tilt = chord_mm < 1e-9 ? 1.0 : std::min(1.0, shift_mm / chord_mm);
    Vec3<double> const normal = along * tilt + hinge * std::sqrt(1.0 - (tilt * tilt));
    Vec3<Length> const shifted = target - normal * (shift_mm * mm);
    Vec3<Length> const shifted_chord = shifted - waypoint;
    double const shifted_mm = magnitude(shifted_chord).numerical_value_in(mm);
    double const length_mm = length.numerical_value_in(mm);
    bool const within_reach = shifted_mm <= static_cast<double>(free) * length_mm;
    if (!within_reach && !solve_beyond_reach) return std::nullopt;
    Vec3<double> const shifted_along = shifted_mm < 1e-9 ? away : normalized(shifted_chord);
    double const spacing_mm = shifted_mm / static_cast<double>(free);
    Length const offset =
        std::sqrt(std::max(0.0, (length_mm * length_mm) - (spacing_mm * spacing_mm))) * mm;
    std::array<Length, k_carrier_pair_max_segments - 1> lengths{};
    std::array<Vec3<Length>, k_carrier_pair_max_segments> hint{};
    for (std::size_t k = 0; k <= free; ++k) {
        if (k < free) lengths[k] = length;
        double const stand_off = k % 2 == 1 && k < free ? 1.0 : 0.0;
        hint[k] = waypoint + shifted_along * (spacing_mm * static_cast<double>(k) * mm) +
                  away * (offset * stand_off);
    }
    ChainPosture const solved =
        solveChain(waypoint, shifted, std::span<Length const>(lengths.data(), free),
                   std::span<Vec3<Length> const>(hint.data(), free + 1));
    HeldChain chain{.polyline = {}, .normal = normal, .within_reach = within_reach};
    for (std::size_t k = 0; k <= free; ++k) chain.polyline[k + 1] = solved.joint[k];
    return chain;
}

}  // namespace

bool carrierPairFoldsUp(suit::SuitType suit, MilliMeterI32 root_up) {
    BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
    return 2 * root_up < land.backpack_bottom + land.backpack_top;
}

CarrierArmPose carrierPairMemberPose(BoneFrame const& chest, Category carrier, BodySide side,
                                     Vec3<Length> const& root, CarrierArmGeometry const& pair,
                                     bool fold_up, std::optional<Vec3<Length>> const& target,
                                     std::uint8_t standoff, bool solve_beyond_reach) {
    double const side_sign = side == BodySide::k_right ? 1.0 : -1.0;
    std::size_t const segments = pair.segment_count;
    Length const length = MilliMeterF64{pair.segment_length};
    Length const radius = MilliMeterF64{pair.segment_radius};
    Length const thickness = MilliMeterF64{pair.link_thickness};
    double const length_mm = length.numerical_value_in(mm);
    double const radius_mm = radius.numerical_value_in(mm);
    Vec3<double> const outward = chest.right * side_sign;
    Vec3<Length> const waypoint =
        root + outward * radius -
        chest.forward * (std::sqrt((length_mm * length_mm) - (radius_mm * radius_mm)) * mm);

    std::array<Vec3<Length>, k_carrier_pair_max_segments + 1> polyline{};
    Vec3<double> normal = outward;
    bool holding = false;
    std::optional<HeldChain> held;
    if (target.has_value()) {
        held = heldChain(chest, side_sign, waypoint, *target, segments, length, thickness, standoff,
                         solve_beyond_reach);
    }
    if (held.has_value()) {
        polyline = held->polyline;
        normal = held->normal;
        holding = held->within_reach;
    } else {
        Vec3<double> const fold = fold_up ? chest.up : chest.up * -1.0;
        polyline[1] = waypoint;
        for (std::size_t k = 1; k + 1 <= segments; ++k) {
            double const sigma = k % 2 == 1 ? 1.0 : -1.0;
            polyline[k + 1] = polyline[k] + fold * (length * sigma);
        }
    }
    polyline[0] = root;
    polyline[1] = waypoint;

    CarrierArmPose pose{.carrier = carrier,
                        .side = side,
                        .joint = {},
                        .segment_count = pair.segment_count,
                        .segment_radius = radius,
                        .holding = holding,
                        .link_end = {},
                        .link_normal = {},
                        .link_thickness = thickness};
    for (std::size_t k = 0; k < segments; ++k) {
        Vec3<Length> const pin_shift = normal * (thickness * static_cast<double>(k));
        pose.joint[k] = polyline[k] + pin_shift;
        pose.link_end[k] = polyline[k + 1] + pin_shift;
        Vec3<double> const axis = normalized(pose.link_end[k] - pose.joint[k]);
        pose.link_normal[k] =
            orthogonalUnit(normal, axis, orthogonalUnit(chest.up, axis, chest.forward));
    }
    pose.joint[segments] = pose.link_end[segments - 1];
    return pose;
}

CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                                BodyMotion const& motion, AgentPresentation const& presentation) {
    SkeletonPose const skeleton = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = skeleton.bones[toUnderlying(Bone::k_chest)];
    SuitGeometry const& geometry = suitGeometry(state.spawn.suit_type);
    CarrierArms const& carriers = geometry.carriers;
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const boxes =
        weaponBoxPoses(state, aim, now, motion, presentation);
    double const progress = slotSwitchProgress(state, now);
    double const stow_progress = slotStowProgress(state, presentation, now);
    bool const side_arm_draw =
        carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                     static_cast<InventorySlot>(state.live.slots.current)) == Category::k_side_arm;

    CarrierArmPoses result;
    auto const add_pair = [&](CarrierArmGeometry const& pair, Category carrier) {
        if (pair.segment_count == 0) return;
        std::optional<std::size_t> const slot = carriedSlot(state, carrier);
        std::optional<WeaponBoxPose> box;
        bool at_rest = false;
        bool left_holds = false;
        bool right_holds = false;
        bool solve_beyond_reach = false;
        if (slot.has_value() && boxes[*slot].has_value()) {
            box = boxes[*slot];
            if (*slot == state.live.slots.current) {
                right_holds = progress <= 0.5;
            } else if (isLeavingSlot(state, presentation, *slot, stow_progress)) {
                if (side_arm_draw) {
                    right_holds = true;
                    solve_beyond_reach = true;
                } else if (returnsBesideOwnFlank(state, presentation,
                                                 static_cast<InventorySlot>(*slot))) {
                    right_holds = stow_progress >= 0.5;
                } else {
                    left_holds = stow_progress >= 0.5;
                }
            } else {
                at_rest = true;
                left_holds = true;
                right_holds = true;
            }
        }
        double const front_side = carrier == Category::k_medium ? 1.0 : -1.0;
        bool const fold_up = carrierPairFoldsUp(state.spawn.suit_type, pair.root.up);
        std::uint8_t const standoff = at_rest ? pair.rest_standoff : pair.key_standoff;
        for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
            double const sign = side == BodySide::k_right ? 1.0 : -1.0;
            FrameOffsetMm const root_offset =
                side == BodySide::k_right ? pair.root : mirroredAcrossRight(pair.root);
            Vec3<Length> const root =
                restPointOn(state.spawn.suit_type, skeleton, Bone::k_chest, root_offset);
            std::optional<Vec3<Length>> target;
            if (box.has_value() && (side == BodySide::k_right ? right_holds : left_holds)) {
                double const end = sign == front_side ? 1.0 : -1.0;
                target = box->center + box->forward * (box->half_extents.z * end);
            }
            result.arms[result.count++] =
                carrierPairMemberPose(chest, carrier, side, root, pair, fold_up, target, standoff,
                                      solve_beyond_reach && side == BodySide::k_right);
        }
    };
    add_pair(carriers.small_pair, Category::k_small);
    add_pair(carriers.medium_pair, Category::k_medium);

    CarrierArmGeometry const& large = carriers.large_arm;
    if (large.segment_count > 0) {
        std::optional<std::size_t> const slot = carriedSlot(state, Category::k_large);
        std::array<Vec3<Length>, k_carrier_pair_max_segments + 1> joints{};
        bool const holding = slot.has_value() && boxes[*slot].has_value();
        if (holding) {
            bool const current = *slot == state.live.slots.current;
            double const draw = current ? progress
                                : isLeavingSlot(state, presentation, *slot, stow_progress)
                                    ? 1.0 - stow_progress
                                    : 0.0;
            ArmReadyPose const ready =
                armReadyPose(state, aim, -1.0, state.spawn.loadout.weapons[*slot], draw, motion);
            joints = {ready.joint[0], ready.joint[1], ready.joint[2],
                      Vec3<Length>{}, Vec3<Length>{}, Vec3<Length>{}};
        } else {
            std::array<Vec3<Length>, 4> const idle = armForward(
                weaponArmRoot(state, aim.frame, -1.0, motion), chest,
                armKeyframeDirections(ArmKeyframe::k_weapon_idle, state.spawn.suit_type, -1.0),
                detail::weaponArmSegmentLengths(state.spawn.suit_type), 2);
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
