/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/state/agent.hpp"

// The contact shadow: a soft dark disc on the ground under a suit drawn from meshes, darkest and
// smallest while it stands, fainter and wider the higher it flies, gone above
// k_contact_shadow_range_mm. Pure pose math for the 3D backend; no SDL, no GPU.
namespace unbound::render {

/// \brief How far below the feet the shadow cast looks for solid ground (mm); no shadow above it.
inline constexpr double k_contact_shadow_range_mm = 6000.0;

/// \brief The march step of the shadow cast (mm).
inline constexpr double k_contact_shadow_step_mm = 100.0;

/// \brief How far the disc sits above the hit point (mm): above the terrain, below the ski dish.
inline constexpr double k_contact_shadow_lift_mm = 20.0;

/// \brief The disc's alpha with the feet on the ground.
inline constexpr float k_contact_shadow_alpha = 0.35f;

/// \brief How much wider the disc is at the range's end, as a fraction of the capsule radius.
inline constexpr double k_contact_shadow_spread = 0.5;

/// \brief A suit's shadow patch on the ground: a horizontal disc centred on `center_mm`.
struct ContactShadow {
    Vec3d center_mm;
    double radius_mm = 0.0;
    float alpha = 0.0f;
};

/// \brief The shadow under `state`, or `nullopt` when no solid lies within
///   `k_contact_shadow_range_mm` below its feet.
/// \pre `state.spawn.suit_type` valid.
/// \detail With the feet `F = state.live.body.position` (whole mm): `hit = clearanceAlong(map, F,
///   (0, 0, -1), k_contact_shadow_range_mm, k_contact_shadow_step_mm, 0)`
///   (world/jet_clearance.hpp). No hit: `nullopt`. Otherwise `h` is the depth below `F` of the
///   top of the solid that hit found, to within 1 mm: `hit.distance_mm` (0 when the feet are
///   inside or on solid), refined by marching the step it fell in again at 10 mm and then the
///   10 mm it fell in at 1 mm, so `h <= hit.distance_mm` and `F.z - h` is the solid's top surface
///   (terrain or structure) within 1 mm, not a step deep inside it. With `q = h /
///   k_contact_shadow_range_mm` in [0, 1]: `center = F - (0, 0, h) + (0, 0,
///   k_contact_shadow_lift_mm)`; `radius = describe(state.spawn.suit_type).radius * (1 + q *
///   k_contact_shadow_spread)`; `alpha = k_contact_shadow_alpha * (1 - q)`. So a standing suit
///   has the darkest and smallest patch under its feet, a flying suit a fainter and wider one on
///   the ground (or the structure) below it, and none above the range; the patch's radius grows
///   and its alpha falls monotonically with `h`. The first march samples only every
///   `k_contact_shadow_step_mm`, so a solid thinner than the step can fall between two samples and
///   be marched past: a suit flying over a thin slab then gets its patch on whatever solid lies
///   below the slab within the range, or none. Depends on `state` only through its position and
///   suit. Pure.
[[nodiscard]] std::optional<ContactShadow> contactShadow(PlayerState const& state,
                                                         GameMap const& map);

}  // namespace unbound::render
