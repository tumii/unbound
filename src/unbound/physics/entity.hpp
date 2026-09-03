#pragma once

#include <concepts>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"

namespace unbound {

/// \brief Static-polymorphism interface for any dynamic body in the simulation (a player suit, a
///   projectile, ...) -- CRTP, not virtual dispatch, per this project's "never use runtime
///   polymorphism" rule.
/// \detail `Derived` must provide mass(), airDragCoeff(), and collisionVolume() as static constexpr
///   functions; this base has no data members (the concrete classes own all their tunables) and
///   exists to (1) document the properties every entity shares and (2) pair with PhysicsEntityType
///   below so generic code can require "any entity" without naming a concrete type. Deliberately
///   NOT included: movement-only concepts (jump impulse, run speed, friction, dash, energy) -- a
///   projectile has no use for those, so they live as plain accessors on the suit classes
///   (suit.hpp), consumed by movement.hpp's templates directly.
template <typename Derived>
class PhysicsEntity {
   public:
    static constexpr KilogramF64 mass() { return Derived::mass(); }
    static constexpr PerMilliMeterF64 airDragCoeff() { return Derived::airDragCoeff(); }
    static constexpr auto collisionVolume() { return Derived::collisionVolume(); }
};

/// \brief Structural contract for "any function generic over a dynamic body": anything publicly
///   deriving from PhysicsEntity<T> satisfies this.
/// \detail Gives call sites a clear "constraint not satisfied" error instead of a wall of CRTP
///   template-instantiation failures when the wrong type is passed.
template <typename T>
concept PhysicsEntityType = std::derived_from<T, PhysicsEntity<T>>;

/// \brief Shape lookup for code that's already templated on a concrete entity type:
///   `volumeOf<LightSuit>()` instead of `LightSuit{}.collisionVolume()`.
/// \detail Works for any PhysicsEntityType, not just suits.
template <PhysicsEntityType Entity>
constexpr auto volumeOf() {
    return Entity::collisionVolume();
}

/// \brief Quadratic-in-speed aerodynamic drag (F = k * v^2, folding 0.5*rho*Cd*A/mass into one
///   coefficient, expressed directly as an acceleration) on `entity` moving at `velocity`.
/// \detail Same formula for every entity -- only airDragCoeff() varies -- so it's a free function
///   (an algorithm over entity data), not a PhysicsEntity member. Defined in entity.cpp with
///   explicit instantiation for the closed set of known suits (same convention as movement.cpp).
template <PhysicsEntityType Entity>
Vec3<Acceleration> airDragAccel(Entity const& entity, Vec3<Speed> const& velocity);

}  // namespace unbound
