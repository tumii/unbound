#pragma once

#include <cmath>

#include "src/fpsz/physics/collision.hpp"

namespace fpsz {

// Static-polymorphism interface for any dynamic body in the simulation
// (a player suit, a projectile, ...) -- CRTP, not virtual dispatch, per
// this project's "never use runtime polymorphism" rule. `Derived` must
// implement massKg(), airDragCoeff(), and collisionVolume(); this base
// has no data members of its own (the concrete suit/projectile classes
// own all their tunables) and exists for two things: (1) documenting
// the handful of properties every entity genuinely shares, and (2)
// implementing, once, behavior whose *formula* is the same for every
// entity even though the inputs differ (e.g. air drag) -- today that
// formula was hand-duplicated separately in physics_world.cpp's step()
// and projectile.cpp's stepProjectile().
//
// Deliberately NOT included here: movement-only concepts (jump impulse,
// run speed, friction, dash, energy) -- a projectile has no use for
// "jump impulse," so those live as plain accessors on the suit classes
// themselves (suit.hpp), consumed by movement.hpp's templates directly
// rather than forced into this shared interface.
template <typename Derived>
class PhysicsEntity {
   public:
    double massKg() const { return derived().massKg(); }
    double airDragCoeff() const { return derived().airDragCoeff(); }
    CollisionVolume collisionVolume() const { return derived().collisionVolume(); }

    // Quadratic-in-speed aerodynamic drag (F = k * v^2, folding
    // 0.5*rho*Cd*A/mass into one coefficient, expressed directly as an
    // acceleration). Same formula for every entity -- only
    // airDragCoeff() varies.
    Vec3d airDragAccel(Vec3d const& velocity) const {
        double const speed = std::sqrt(dot(velocity, velocity));
        return velocity * (-airDragCoeff() * speed);
    }

   private:
    Derived const& derived() const { return static_cast<Derived const&>(*this); }
};

}  // namespace fpsz
