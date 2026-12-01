/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"

// What the forearm armour carries, as plain data: the side arm's link on the right forearm (a
// ring from a pin inside the forearm's back to the gun's grip, animation/sidearm_hand.hpp
// `sidearmSnapPose`) and the melee grip's rail on the left one (animation/forearm_mount.hpp).
namespace unbound {
inline namespace modelling {

/// \brief A flat strap's section: `width` across, `thickness` along its flat normal.
struct StrapSection {
    MilliMeterI32 width;
    MilliMeterI32 thickness;
};

/// \brief The diameter of the side arm's link's round front end, through the grip's attach
///   point: 14 mm.
inline constexpr MilliMeterI32 k_sidearm_ring_width = 14 * mm;

/// \brief The least distance of each leg of the side arm's link from the link's centre line:
///   55 mm, so the legs pass outside every side arm's body at rest.
inline constexpr MilliMeterI32 k_sidearm_fork_half_width_min = 55 * mm;

/// \brief The gap between a leg's surface and the right forearm armour at its joint: 2 mm.
inline constexpr MilliMeterI32 k_sidearm_fork_joint_gap = 2 * mm;

/// \brief How far before the attach point, along the link, each leg turns in to the round end:
///   10 mm.
inline constexpr MilliMeterI32 k_sidearm_fork_knee = 10 * mm;

/// \brief The radius of the side arm's link's round bar, 3 mm.
inline constexpr MilliMeterI32 k_sidearm_ring_bar_radius = 3 * mm;

/// \brief The melee grip's rail on the left forearm armour: 8 mm wide, 3 mm thick (engineering:
///   thin, like the side arm's ring).
inline constexpr StrapSection k_melee_rail_section{.width = 8 * mm, .thickness = 3 * mm};

}  // namespace modelling
}  // namespace unbound
