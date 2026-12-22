/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_description.hpp"

// The contact-free flight of a round, shared by the projectile step and the ballistic aim.
namespace unbound {

/// \brief A flying round's position and velocity between two contacts, unrounded.
struct FlightPoint {
    Vec3<Length> position;
    Vec3<Speed> velocity;
};

/// \brief One contact-free tick of a round of `physics` from `position` at `velocity`.
/// \detail accel = (0, 0, -k_gravity) when `physics.affected_by_gravity`, plus velocity *
///   (-physics.air_drag * |velocity|); velocity += accel * k_physics_tick; then position += the
///   new velocity * k_physics_tick. Nothing collides and nothing is rounded. Pure.
[[nodiscard]] FlightPoint freeFlightStep(Vec3<Length> const& position, Vec3<Speed> const& velocity,
                                         weapon::ProjectileDescription const& physics);

/// \brief A flying round's position and velocity as the world state stores them.
struct StoredFlightPoint {
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
};

/// \brief freeFlightStep from a stored point, stored again: each component rounded to the nearest
///   whole mm or mm/s, halves away from zero.
/// \detail Equals what stepProjectile stores for a free round that touches nothing, stays inside
///   the map, is not held to a slice, does not settle into a hover and is not slowed below
///   k_zero_velocity_threshold. Pure.
[[nodiscard]] StoredFlightPoint storedFlightStep(StoredFlightPoint const& from,
                                                 weapon::ProjectileDescription const& physics);

}  // namespace unbound
