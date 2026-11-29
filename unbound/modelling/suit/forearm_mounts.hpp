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

/// \brief The side arm's ring: the centreline width of the flat loop (its straight back bar's
///   length and its round front end's diameter), 14 mm.
inline constexpr MilliMeterI32 k_sidearm_ring_width = 14 * mm;

/// \brief The radius of the ring's round bar, 3 mm.
inline constexpr MilliMeterI32 k_sidearm_ring_bar_radius = 3 * mm;

/// \brief The melee grip's rail on the left forearm armour: 8 mm wide, 3 mm thick (engineering:
///   thin, like the side arm's ring).
inline constexpr StrapSection k_melee_rail_section{.width = 8 * mm, .thickness = 3 * mm};

}  // namespace modelling
}  // namespace unbound
