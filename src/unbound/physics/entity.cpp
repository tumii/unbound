/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/entity.hpp"

namespace unbound {

Vec3<Acceleration> airDragAccel(PerMilliMeterF64 air_drag, Vec3<Speed> const& velocity) {
    Speed const speed = magnitude(velocity);
    return velocity * (-air_drag * speed);
}

}  // namespace unbound
