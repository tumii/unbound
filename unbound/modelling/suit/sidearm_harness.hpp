#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

// The side arm's link: a small hinged parallel link pinned under the right forearm (on its pinky
// side, about mid-forearm), its pin axis normal to the plane of ulna and radius. It holds the side
// arm under the forearm, muzzle forward, and swings it forward and up, level, beside the open palm,
// where the link slides along its pin to seat the grip in the hand. Plain data and a constexpr
// lookup; the poses built on it are animation/human_arm_pose.hpp's (`sidearmHarnessPose`).
namespace unbound {
inline namespace modelling {

/// \brief The side arm's link: a pin `pivot_back` behind the right wrist along the forearm and
///   `pivot_below` from the forearm's axis toward its pinky side, its axis normal to the plane of
///   ulna and radius; `rest_angle` the link's turn from the in-hand pose down and back to the rest
///   under the forearm. Every row: multiples of 5, `pivot_back` in [80, 200] mm, `pivot_below` in
///   [0, 120] mm, `rest_angle` in [90, 210] degrees (static_asserted).
struct SidearmHarness {
    MilliMeterI32 pivot_back;
    MilliMeterI32 pivot_below;
    DegreeI32 rest_angle;
    constexpr bool operator==(SidearmHarness const&) const = default;
};

/// \brief Whether `h` lies in the ranges of `SidearmHarness` (each value a multiple of 5 within
///   its range). Pure.
[[nodiscard]] constexpr bool sidearmHarnessAdmissible(SidearmHarness const& h) {
    I32 const back = h.pivot_back.numerical_value_in(mm);
    I32 const below = h.pivot_below.numerical_value_in(mm);
    I32 const angle = h.rest_angle.numerical_value_in(deg);
    return back % 5 == 0 && back >= 80 && back <= 200 && below % 5 == 0 && below >= 0 &&
           below <= 120 && angle % 5 == 0 && angle >= 90 && angle <= 210;
}

/// \brief The link of each suit, indexed by `suit::SuitType` (light, medium, heavy): the output of
///   `bazel run -c opt //tools/arm_layout:search -- --sidearm`.
/// \todo ISSUE 26-10-19-07 Side-arm harness clearance not met
inline constexpr std::array<SidearmHarness, 3> k_sidearm_harness_rows{{
    {.pivot_back = 200 * mm, .pivot_below = 120 * mm, .rest_angle = 185 * deg},
    {.pivot_back = 200 * mm, .pivot_below = 115 * mm, .rest_angle = 180 * deg},
    {.pivot_back = 180 * mm, .pivot_below = 120 * mm, .rest_angle = 180 * deg},
}};

static_assert(sidearmHarnessAdmissible(k_sidearm_harness_rows[0]));
static_assert(sidearmHarnessAdmissible(k_sidearm_harness_rows[1]));
static_assert(sidearmHarnessAdmissible(k_sidearm_harness_rows[2]));

/// \brief `suit`'s row (`k_sidearm_harness_rows[suit]`).
/// \pre `suit` valid.
[[nodiscard]] constexpr SidearmHarness sidearmHarness(suit::SuitType suit) {
    return k_sidearm_harness_rows[static_cast<std::size_t>(suit)];
}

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
