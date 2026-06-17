#pragma once

#include <cstdint>

namespace fpsz {

// Game state is stored as integer millimeters / millimeters-per-second,
// per the project's determinism rule: state is always rounded to this
// resolution at tick boundaries.
using Millimeters = std::int64_t;
using MillimetersPerSecond = std::int64_t;

// x = horizontal ground axis, z = vertical ("up") axis. Named to mirror
// the eventual 3D state (x, y, z) where y (depth) is simply unused here,
// so adding the third axis later is a field-add, not a field-rename.
struct Vec2i {
    Millimeters x = 0;
    Millimeters z = 0;
};

struct Vec2iVel {
    MillimetersPerSecond x = 0;
    MillimetersPerSecond z = 0;
};

}  // namespace fpsz
