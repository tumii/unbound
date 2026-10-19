#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

// The side arm's wrist harness: a thin strap hinged on the thumb side of the right wrist that
// holds the side arm on top of the right forearm and flips it about the wrist into the open hand.
// Plain data and a constexpr lookup; the poses built on it are animation/human_arm_pose.hpp's
// (`sidearmHarnessPose`). Lengths in the right hand's frame (`hand_forward`, the thumb side
// `cross(hand_up, hand_forward)`, `hand_up`).
namespace unbound {
inline namespace modelling {

/// \brief The side arm's wrist harness: a hinge `pivot_forward` along the right hand's
///   `hand_forward` from the wrist and `pivot_up` along its thumb side (`cross(hand_up,
///   hand_forward)`), its axis the hand's `hand_up` (the back-of-hand normal); `rest_angle` the
///   turn about that axis from the in-hand pose to the rest on top of the forearm. Every row:
///   `pivot_forward` a multiple of 5 in [-80, 40], `pivot_up` a multiple of 5 in [0, 80],
///   `rest_angle` a multiple of 5 in [120, 230] (static_asserted).
struct SidearmHarness {
    MilliMeterI32 pivot_forward;
    MilliMeterI32 pivot_up;
    DegreeI32 rest_angle;
    constexpr bool operator==(SidearmHarness const&) const = default;
};

/// \brief Whether `h` lies in the harness ranges of `SidearmHarness` (each value a multiple of 5
///   within its range). Pure.
[[nodiscard]] constexpr bool sidearmHarnessAdmissible(SidearmHarness const& h) {
    I32 const forward = h.pivot_forward.numerical_value_in(mm);
    I32 const up = h.pivot_up.numerical_value_in(mm);
    I32 const angle = h.rest_angle.numerical_value_in(deg);
    return forward % 5 == 0 && forward >= -80 && forward <= 40 && up % 5 == 0 && up >= 0 &&
           up <= 80 && angle % 5 == 0 && angle >= 120 && angle <= 230;
}

/// \brief The harness of each suit, indexed by `suit::SuitType` (light, medium, heavy): the
///   output of `bazel run //tools/arm_layout:search -- --sidearm`.
///   The rows leave asserted violations of the side-arm model (measured, not met).
/// \todo ISSUE 26-10-19-07 Side-arm harness clearance not met
inline constexpr std::array<SidearmHarness, 3> k_sidearm_harness_rows{{
    {.pivot_forward = -30 * mm, .pivot_up = 80 * mm, .rest_angle = 150 * deg},
    {.pivot_forward = -20 * mm, .pivot_up = 80 * mm, .rest_angle = 160 * deg},
    {.pivot_forward = -45 * mm, .pivot_up = 80 * mm, .rest_angle = 135 * deg},
}};

static_assert(sidearmHarnessAdmissible(k_sidearm_harness_rows[0]));
static_assert(sidearmHarnessAdmissible(k_sidearm_harness_rows[1]));
static_assert(sidearmHarnessAdmissible(k_sidearm_harness_rows[2]));

/// \brief `suit`'s harness row (`k_sidearm_harness_rows[suit]`).
/// \pre `suit` valid.
[[nodiscard]] constexpr SidearmHarness sidearmHarness(suit::SuitType suit) {
    return k_sidearm_harness_rows[static_cast<std::size_t>(suit)];
}

/// \brief A flat strap's section: `width` across, `thickness` along its flat normal.
struct StrapSection {
    MilliMeterI32 width;
    MilliMeterI32 thickness;
};

/// \brief The harness strap's section, 8 x 3 mm.
inline constexpr StrapSection k_sidearm_strap_section{.width = 8 * mm, .thickness = 3 * mm};

/// \brief The drawn hinge sphere's radius, 4 mm.
inline constexpr MilliMeterI32 k_sidearm_hinge_radius = 4 * mm;

}  // namespace modelling
}  // namespace unbound
