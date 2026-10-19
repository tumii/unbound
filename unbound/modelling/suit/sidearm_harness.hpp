#pragma once

#include "unbound/common/units.hpp"

// The side arm's link: a small hinged parallel link that holds the side arm snug under the right
// forearm, muzzle forward, and swings it down, forward and up, level, beside the open palm, where
// the link slides along its pin to seat the grip in the hand. The rest is a rule
// (`SidearmRestRule`): the pin and the rest angle are computed from it on every arm pose
// (animation/human_arm_pose.hpp `sidearmLink`), so there is no tuned row. Plain data.
namespace unbound {
inline namespace modelling {

/// \brief Where the rested side arm lies, relative to the right forearm: its front `behind_wrist`
///   behind the wrist along the forearm, its top `under_forearm` below the drawn forearm's thickest
///   radius on the pinky side. Negative values move it forward or into the forearm (the model's
///   hand-made breaks).
struct SidearmRestRule {
    MilliMeterI32 behind_wrist;
    MilliMeterI32 under_forearm;
    constexpr bool operator==(SidearmRestRule const&) const = default;
};

/// \brief The shipped rest: 5 mm behind the wrist, 5 mm under the forearm.
inline constexpr SidearmRestRule k_sidearm_rest{.behind_wrist = 5 * mm, .under_forearm = 5 * mm};

/// \brief The clearance between a rising side arm and the palm slab beside it, 2 mm.
inline constexpr MilliMeterI32 k_sidearm_seat_gap = 2 * mm;

/// \brief A flat strap's section: `width` across, `thickness` along its flat normal.
struct StrapSection {
    MilliMeterI32 width;
    MilliMeterI32 thickness;
};

/// \brief The link strap's section, 12 x 4 mm.
inline constexpr StrapSection k_sidearm_strap_section{.width = 12 * mm, .thickness = 4 * mm};

/// \brief The drawn pin sphere's radius, 6 mm.
inline constexpr MilliMeterI32 k_sidearm_hinge_radius = 6 * mm;

}  // namespace modelling
}  // namespace unbound
