#pragma once

// The ski dish's tuning (PLAN-ego-view-polish): plain constants, apart from render/ski_dish.hpp's
// pose functions, so the 3D entity renderer can size its shared cap mesh without depending on
// physics or world. render/ski_dish.hpp re-exports this header.
#include <cstdint>

namespace unbound::render {

/// Omnidirectional dish radius, in suit capsule radii (draft: "maybe twice the models radius").
inline constexpr double k_ski_dish_omni_radius_scale = 2.0;
/// Directional dish radius along the steer axis, in suit capsule radii (draft: "maybe 3x").
inline constexpr double k_ski_dish_long_radius_scale = 3.0;
/// Directional dish radius across the steer axis, in suit capsule radii (draft: "exactly
/// model-capsules radius").
inline constexpr double k_ski_dish_short_radius_scale = 1.0;
/// Dish height, lowest point to rim, in mm (draft: "maybe 20cm high").
inline constexpr double k_ski_dish_height_mm = 200.0;
/// The unit cap's rim height (rim radius 1): a shallow cap, scaled per axis when drawn.
inline constexpr double k_ski_dish_mesh_height = 0.25;
/// The dish's alpha: translucent, so the body and the ground read through it.
inline constexpr float k_ski_dish_alpha = 0.45f;
/// Beyond this vertical distance from the feet, the layer-0 ground sample is not the surface
/// under the feet (caves, slabs), and the dish lies level instead.
inline constexpr double k_ski_dish_ground_tolerance_mm = 500.0;
/// Clearance kept between the dish surface and the drawn layer-0 terrain when the dish is lifted
/// out of it, so it never z-fights the ground it lies on.
inline constexpr double k_ski_dish_ground_clearance_mm = 30.0;
/// How long a shown dish stays at full alpha after its agent stops skiing, in ns: bridges the
/// landing ticks on which the sim reports `skiing` false and short hops over crests.
inline constexpr std::int64_t k_ski_dish_hold_ns = 100'000'000;
/// How long the dish then fades linearly to nothing, in ns. Hold plus fade (150 ms) bounds how
/// long a dish outlives a released ski key.
inline constexpr std::int64_t k_ski_dish_fade_ns = 50'000'000;
/// Time constant of the dish's shape blend (radii and long axis), ns: 50 ms, snappy but not
/// instant (developer 2026-10-01). Engineering.
inline constexpr std::int64_t k_ski_dish_shape_time_constant_ns = 50'000'000;
/// A presentation-time gap longer than this snaps the dish shape to its target, ns.
inline constexpr std::int64_t k_ski_dish_shape_snap_ns = 1'000'000'000;

}  // namespace unbound::render
