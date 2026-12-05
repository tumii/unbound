/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// Helpers both helmet styles of `helmet_style_mesh.cpp` call; private to the target.
namespace unbound::render3d::helmet_detail {

/// \brief A point as `(right, forward, up)` millimetres.
using Point = std::array<double, 3>;

/// \brief `v` in millimetres.
inline double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `offset` as `(right, forward, up)` millimetres.
inline Point pointOf(FrameOffsetMm const& offset) {
    return {mmOf(offset.right), mmOf(offset.forward), mmOf(offset.up)};
}

}  // namespace unbound::render3d::helmet_detail
