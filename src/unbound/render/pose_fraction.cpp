/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/pose_fraction.hpp"

#include <algorithm>

#include "unbound/kinematics/tuning.hpp"

namespace unbound::render {

double poseFraction(FrameScene const& s) {
    return std::clamp(
        static_cast<double>(s.pose_ns - s.snapshot_ns) / static_cast<double>(k_physics_tick_ns),
        0.0, 1.0);
}

}  // namespace unbound::render
