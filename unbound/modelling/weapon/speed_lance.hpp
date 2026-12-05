/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// The speed lance's geometry facts as integer data: its length, how far its tip is out along the
// view, and the point under the left arm it passes through. The sim's reach test and the drawn
// lance read these same numbers.
namespace unbound {
inline namespace modelling {

/// \brief The speed lance's length, butt to tip.
inline constexpr MilliMeterI32 k_speed_lance_length = 3000 * mm;

/// \brief How far the lance's tip is from the eye, along the view.
inline constexpr MilliMeterI32 k_speed_lance_tip_distance = 3000 * mm;

/// \brief How far below the shoulder joint the lance passes under the left arm.
inline constexpr MilliMeterI32 k_speed_lance_tuck_drop = 150 * mm;

/// \brief The point the speed lance passes under `suit`'s left arm, in the aim frame (`forward`
///   the view direction, `right` the viewer's right, `up` completing it) with its origin at the
///   eye: the body-frame point `(right = -shoulder_half_width, forward = 0, up = shoulder_up -
///   k_speed_lance_tuck_drop)` of `suitGeometry(suit).body_proportions` minus
///   `eyeRestPoint(body_proportions)`, componentwise. Pure integer arithmetic.
/// \pre `suit` valid (`< suit::SuitType::k_count`).
/// \detail `right < 0` for every suit (the left side). `up < 0` for every suit (below the eye).
[[nodiscard]] constexpr FrameOffsetMm speedLanceTuckOffset(suit::SuitType suit) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    FrameOffsetMm const eye = eyeRestPoint(p);
    return FrameOffsetMm{.right = -p.shoulder_half_width - eye.right,
                         .forward = -eye.forward,
                         .up = p.shoulder_up - k_speed_lance_tuck_drop - eye.up};
}

}  // namespace modelling
}  // namespace unbound
