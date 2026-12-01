/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/contact_shadow.hpp"

#include <array>

#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound::render {

namespace {

constexpr std::array<double, 2> k_refine_steps_mm{10.0, 1.0};

/// \brief The distance below `feet_mm` to the first solid sample: `clearanceAlong` straight down
///   at `k_contact_shadow_step_mm` within `k_contact_shadow_range_mm`, then the same march from
///   the last air sample at each step of `k_refine_steps_mm` across the previous step, so the
///   result is the surface to within the last refine step. `nullopt` when the coarse march hits
///   nothing.
std::optional<double> surfaceDepthMm(GameMap const& map, Vec3<double> const& feet_mm) {
    Vec3<double> const down{0.0, 0.0, -1.0};
    ClearanceHit const coarse = clearanceAlong(map, feet_mm, down, k_contact_shadow_range_mm,
                                               k_contact_shadow_step_mm, 0.0);
    if (!coarse.hit) return std::nullopt;
    double depth_mm = coarse.distance_mm;
    double previous_step_mm = k_contact_shadow_step_mm;
    for (double const refine_step_mm : k_refine_steps_mm) {
        if (depth_mm <= 0.0) break;
        double const air_depth_mm = depth_mm - previous_step_mm;
        Vec3<double> const air_point{feet_mm.x, feet_mm.y, feet_mm.z - air_depth_mm};
        ClearanceHit const fine =
            clearanceAlong(map, air_point, down, previous_step_mm, refine_step_mm, 0.0);
        if (fine.hit) depth_mm = air_depth_mm + fine.distance_mm;
        previous_step_mm = refine_step_mm;
    }
    return depth_mm;
}

}  // namespace

std::optional<ContactShadow> contactShadow(PlayerState const& state, GameMap const& map) {
    Vec3i const feet = toRenderVec3i(state.live.body.position);
    Vec3<double> const feet_mm{static_cast<double>(feet.x), static_cast<double>(feet.y),
                               static_cast<double>(feet.z)};
    std::optional<double> const depth_mm = surfaceDepthMm(map, feet_mm);
    if (!depth_mm.has_value()) return std::nullopt;
    double const fraction = *depth_mm / k_contact_shadow_range_mm;
    double const capsule_radius_mm = toMillimetersF64(suit::describe(state.spawn.suit_type).radius);
    ContactShadow shadow;
    shadow.center_mm =
        Vec3d{feet_mm.x, feet_mm.y, feet_mm.z - *depth_mm + k_contact_shadow_lift_mm};
    shadow.radius_mm = capsule_radius_mm * (1.0 + fraction * k_contact_shadow_spread);
    shadow.alpha = k_contact_shadow_alpha * static_cast<float>(1.0 - fraction);
    return shadow;
}

}  // namespace unbound::render
