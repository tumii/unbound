/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/free_flight.hpp"

#include <cmath>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {

FlightPoint freeFlightStep(Vec3<Length> const& position, Vec3<Speed> const& velocity,
                           weapon::ProjectileDescription const& physics) {
    static constexpr Vec3<Acceleration> k_gravity_accel{0.0 * mm / (s * s), 0.0 * mm / (s * s),
                                                        -k_gravity};
    Speed const speed = magnitude(velocity);
    Vec3<Acceleration> const air_drag_accel = velocity * (-physics.air_drag * speed);
    Vec3<Acceleration> const accel =
        physics.affected_by_gravity ? k_gravity_accel + air_drag_accel : air_drag_accel;

    Vec3<Speed> const new_velocity = velocity + accel * k_physics_tick;
    return FlightPoint{position + new_velocity * k_physics_tick, new_velocity};
}

StoredFlightPoint storedFlightStep(StoredFlightPoint const& from,
                                   weapon::ProjectileDescription const& physics) {
    FlightPoint const next =
        freeFlightStep(Vec3<Length>{from.position.x, from.position.y, from.position.z},
                       Vec3<Speed>{from.velocity}, physics);
    return StoredFlightPoint{{std::llround(next.position.x.numerical_value_in(mm)) * mm,
                              std::llround(next.position.y.numerical_value_in(mm)) * mm,
                              std::llround(next.position.z.numerical_value_in(mm)) * mm},
                             {std::llround(next.velocity.x.numerical_value_in(mm / s)) * (mm / s),
                              std::llround(next.velocity.y.numerical_value_in(mm / s)) * (mm / s),
                              std::llround(next.velocity.z.numerical_value_in(mm / s)) * (mm / s)}};
}

}  // namespace unbound
