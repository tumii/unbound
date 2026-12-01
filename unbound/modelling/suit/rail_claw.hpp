/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/gripper.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

// The static claw set the heavy's large arm ends in while it carries a large weapon,
// as integer data derived from the arm's segment radius and the rail's
// cross-section (`k_weapon_rail_half_section`, weapon_geometry.hpp). The posed boxes are
// animation/gripper_pose.hpp (`railClawPose`).
namespace unbound {
inline namespace modelling {

/// \brief The static claw set the heavy's large arm ends in while it carries a large weapon, in
///   the claw frame: origin on the rail's bottom-face centre line, the weapon's right/up/forward
///   axes, `up` toward the gun. `saddle_half`/`saddle_offset`: the plate under the rail;
///   `jaw_half` and the four `jaw_offset`s (right-front, right-rear, left-front, left-rear): the
///   jaws along the rail's side faces; `hub_radius`/`hub_offset`: the sphere the arm's last
///   segment ends in.
struct RailClawGeometry {
    FrameOffsetMm saddle_half;
    FrameOffsetMm saddle_offset;
    FrameOffsetMm jaw_half;
    std::array<FrameOffsetMm, 4> jaw_offset;
    MilliMeterI32 hub_radius;
    FrameOffsetMm hub_offset;
    constexpr bool operator==(RailClawGeometry const&) const = default;
};

/// \brief The claw set for an arm of `segment_radius` (`r`) on a rail of half section `q`:
///   `jaw_half = (r/6, r*2/5, q.up + r*2/5)`; `saddle_half = (max(q.right + 2*jaw_half.right,
///   handGripper(r).hub_radius + jaw_half.right), 2*r, r*2/5)`; `saddle_offset = (0, 0,
///   -saddle_half.up)`; `jaw_offset = (±(q.right + jaw_half.right), ±(saddle_half.forward -
///   jaw_half.forward), q.up - saddle_half.up)` in the order right-front, right-rear, left-front,
///   left-rear (right `+`, front `+`); `hub_radius = 2*saddle_half.up`; `hub_offset = (0, 0,
///   -2*saddle_half.up)`. Every triple is (right, forward, up). Integer arithmetic, quotients
///   truncated in the order written; `q.forward` is not read.
/// \detail Consequences (static_asserted for r = `k_utility_arm_segment_radius`, q =
///   `k_weapon_rail_half_section`): every jaw's inner face lies on a rail side face
///   (`|jaw_offset.right| - jaw_half.right == q.right`); the jaws span from the saddle's bottom
///   face to the rail's top face (`jaw_offset.up - jaw_half.up == -2*saddle_half.up` and
///   `jaw_offset.up + jaw_half.up == 2*q.up`); the saddle's top face is the rail's bottom face
///   (`saddle_offset.up + saddle_half.up == 0`); the hub sphere's top touches the rail's bottom
///   face (`hub_offset.up + hub_radius == 0`); the jaws lie within the saddle's length
///   (`|jaw_offset.forward| + jaw_half.forward == saddle_half.forward`); the saddle is wider than
///   the rail (`saddle_half.right > q.right`) and wider than `handGripper(r)`'s hub
///   (`saddle_half.right > handGripper(r).hub_radius`). The equalities hold for every `r` and
///   `q`; the saddle is at least the gripper hub's radius plus a jaw wider than the arm's centre
///   line, and wider than the rail, by construction. Pure, constexpr.
/// \pre `segment_radius > 0`; `q.right > 0`, `q.up > 0`.
[[nodiscard]] constexpr RailClawGeometry railClaw(MilliMeterI32 segment_radius,
                                                  FrameOffsetMm const& q) {
    FrameOffsetMm const jaw_half{.right = segment_radius / 6,
                                 .forward = segment_radius * 2 / 5,
                                 .up = q.up + (segment_radius * 2 / 5)};
    MilliMeterI32 const clamp_width = q.right + (2 * jaw_half.right);
    MilliMeterI32 const hub_width = handGripper(segment_radius).hub_radius + jaw_half.right;
    FrameOffsetMm const saddle_half{.right = clamp_width > hub_width ? clamp_width : hub_width,
                                    .forward = 2 * segment_radius,
                                    .up = segment_radius * 2 / 5};
    MilliMeterI32 const jaw_right = q.right + jaw_half.right;
    MilliMeterI32 const jaw_forward = saddle_half.forward - jaw_half.forward;
    MilliMeterI32 const jaw_up = q.up - saddle_half.up;
    return RailClawGeometry{
        .saddle_half = saddle_half,
        .saddle_offset = {.right = 0 * mm, .forward = 0 * mm, .up = -saddle_half.up},
        .jaw_half = jaw_half,
        .jaw_offset = {{{.right = jaw_right, .forward = jaw_forward, .up = jaw_up},
                        {.right = jaw_right, .forward = -jaw_forward, .up = jaw_up},
                        {.right = -jaw_right, .forward = jaw_forward, .up = jaw_up},
                        {.right = -jaw_right, .forward = -jaw_forward, .up = jaw_up}}},
        .hub_radius = 2 * saddle_half.up,
        .hub_offset = {.right = 0 * mm, .forward = 0 * mm, .up = -(2 * saddle_half.up)}};
}

static_assert(railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section)
                      .saddle_half.forward == k_rail_grip_saddle_half_length,
              "the rail grip's saddle half length is the claw set's");

}  // namespace modelling

namespace detail {

/// \brief True when `railClaw(segment_radius, q)` has every consequence its `\detail` states.
[[nodiscard]] constexpr bool railClawClampsTheRail(MilliMeterI32 segment_radius,
                                                   FrameOffsetMm const& q) {
    RailClawGeometry const c = railClaw(segment_radius, q);
    for (FrameOffsetMm const& jaw : c.jaw_offset) {
        MilliMeterI32 const side = jaw.right < 0 * mm ? -jaw.right : jaw.right;
        MilliMeterI32 const along = jaw.forward < 0 * mm ? -jaw.forward : jaw.forward;
        if (side - c.jaw_half.right != q.right) return false;
        if (jaw.up - c.jaw_half.up != -2 * c.saddle_half.up) return false;
        if (jaw.up + c.jaw_half.up != 2 * q.up) return false;
        if (along + c.jaw_half.forward != c.saddle_half.forward) return false;
    }
    return c.saddle_offset.up + c.saddle_half.up == 0 * mm &&
           c.hub_offset.up + c.hub_radius == 0 * mm && c.saddle_half.right > q.right &&
           c.saddle_half.right > handGripper(segment_radius).hub_radius;
}

/// \brief True when every rail `weaponRail(type, carrier)` engages on a robot carrier (`k_arm`,
///   `k_large`) is at least as long as the claws' saddle: its `half_extents.forward >=
///   railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section).saddle_half.forward`, so
///   the claws can sit on every rail-carried gun without leaving it.
[[nodiscard]] constexpr bool everyRailHoldsTheClaws() {
    MilliMeterI32 const saddle =
        railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section).saddle_half.forward;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        for (weapon::WeaponCategoryType const carrier :
             {weapon::WeaponCategoryType::k_arm, weapon::WeaponCategoryType::k_large}) {
            std::optional<WeaponPart> const rail = weaponRail(type, carrier);
            if (rail.has_value() && rail->half_extents.forward < saddle) return false;
        }
    }
    return true;
}

}  // namespace detail

static_assert(detail::everyRailHoldsTheClaws(),
              "every rail a robot carrier's gun rides is at least as long as the claws' saddle");

static_assert(detail::railClawClampsTheRail(k_utility_arm_segment_radius,
                                            k_weapon_rail_half_section),
              "the large arm's claws clamp the rail: jaws on its side faces, saddle and hub under "
              "it, broader than the rail and the hand gripper's hub");

}  // namespace unbound
