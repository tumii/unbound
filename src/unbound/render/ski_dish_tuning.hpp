/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The ski dish's tuning: plain constants, apart from render/ski_dish.hpp's pose functions, so the
// 3D entity renderer can size its shared cap mesh without depending on physics or world.
// render/ski_dish.hpp re-exports this header.
#include <cstdint>

namespace unbound::render {

/// Omnidirectional dish radius, in suit capsule radii (draft: "maybe twice the models radius").
inline constexpr double k_ski_dish_omni_radius_scale = 2.0;
/// Directional dish radius along the steer axis, in suit capsule radii (draft: "maybe 3x").
inline constexpr double k_ski_dish_long_radius_scale = 3.0;
/// Directional dish radius across the steer axis, in suit capsule radii (draft: "exactly
/// model-capsules radius").
inline constexpr double k_ski_dish_short_radius_scale = 1.0;
/// The gap kept between the disc's bottom and the ridden surface, mm: the ski layer's +-10 mm
/// hover band, so the lens spans the cushion without dipping into the surface. Engineering.
/// \todo ISSUE 26-10-03-01 Fix ski dish and lens art defects
inline constexpr double k_ski_disc_surface_gap_mm = 10.0;
/// The thinnest the lens is drawn when the feet sink into the cushion (landing, a dip), mm: thin
/// enough to stay above the terrain a few centimetres under the soles, thick enough to read from
/// above. Engineering.
inline constexpr double k_ski_disc_min_thickness_mm = 20.0;
/// The smallest short radius skiDiscGroundFit shrinks a lens to on concave ground, mm: the light
/// suit's capsule radius, so the lens still reads around the soles of every suit. Engineering.
inline constexpr double k_ski_disc_min_radius_mm = 300.0;
/// The rim height of one half of the lens (rim radius 1), scaled per axis when drawn.
inline constexpr double k_ski_dish_mesh_height = 0.25;
/// The dish's alpha: translucent, so the body and the ground read through it.
inline constexpr float k_ski_dish_alpha = 0.45f;
/// Beyond this vertical distance from the feet, the layer-0 ground sample is not the surface
/// under the feet (caves, slabs), and the dish lies level instead.
inline constexpr double k_ski_dish_ground_tolerance_mm = 500.0;
/// How long a shown dish stays at full alpha after its agent stops skiing, in ns: bridges the
/// landing ticks on which the sim reports `skiing` false and short hops over crests.
inline constexpr std::int64_t k_ski_dish_hold_ns = 100'000'000;
/// How long the dish then fades linearly to nothing, in ns. Hold plus fade (150 ms) bounds how
/// long a dish outlives a released ski key.
inline constexpr std::int64_t k_ski_dish_fade_ns = 50'000'000;
/// Time constant of the dish's shape blend (radii and long axis), ns: 50 ms, snappy but not
/// instant. Engineering.
inline constexpr std::int64_t k_ski_dish_shape_time_constant_ns = 50'000'000;
/// A presentation-time gap of at least this snaps the dish shape to its target, ns.
inline constexpr std::int64_t k_ski_dish_shape_snap_ns = 1'000'000'000;

}  // namespace unbound::render
