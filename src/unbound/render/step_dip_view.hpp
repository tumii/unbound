/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>

#include "src/unbound/animation/body_motion_drive.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

// The drawn share of a presentation step dip (kinematics/step_dip.hpp): how far a suit's body and
// the view anchored on it sink after a step-up, bounded by the knee bend its legs absorb.
namespace unbound::render {

/// \brief How far `suit`'s drawn body and its view sink for a presentation step dip of `dip`:
///   `clamp(dip, 0, maxSkiFootLift(suit))` (animation/body_motion_drive.hpp; the knee bend the legs
///   absorb on top of the ski crouch).
/// \pre `suit` valid.
/// \detail 0 for dip <= 0; equal to `dip` while dip <= maxSkiFootLift(suit); never more than
///   maxSkiFootLift(suit); non-decreasing in dip. Pure.
[[nodiscard]] inline Length drawnStepDip(suit::SuitType suit, MilliMeterF64 dip) {
    return std::clamp(Length{dip}, Length{}, maxSkiFootLift(suit));
}

}  // namespace unbound::render
