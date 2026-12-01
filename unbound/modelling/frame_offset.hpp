/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"

// The one offset type of //unbound/modelling: three integer-mm components along named axes. The
// frame an offset lives in (weapon, aim or body) is stated at every field that holds one.
namespace unbound {
inline namespace modelling {

/// \brief An integer-mm offset along three named axes. Which frame (weapon, aim or body; see each
///   field that holds one) is the holder's contract; the struct itself is frame-free.
struct FrameOffsetMm {
    MilliMeterI32 right;
    MilliMeterI32 forward;
    MilliMeterI32 up;
    constexpr bool operator==(FrameOffsetMm const&) const = default;
};

/// \brief `offset` with `right` negated, `forward` and `up` unchanged: the same point on the other
///   side of the forward/up plane. Applying it twice returns `offset`.
[[nodiscard]] constexpr FrameOffsetMm mirroredAcrossRight(FrameOffsetMm offset) {
    return FrameOffsetMm{.right = -offset.right, .forward = offset.forward, .up = offset.up};
}

}  // namespace modelling
}  // namespace unbound
