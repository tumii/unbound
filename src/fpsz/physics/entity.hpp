#pragma once

#include <concepts>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/core/vec3.hpp"

namespace fpsz {

// Static-polymorphism interface for any dynamic body in the simulation (a
// player suit, a projectile, ...) -- CRTP, not virtual dispatch, per this
// project's "never use runtime polymorphism" rule. `Derived` must provide
// mass(), airDragCoeff(), and collisionVolume() as static constexpr
// functions; this base has no data members of its own (the concrete suit/
// projectile classes own all their tunables) and exists for two things:
// (1) documenting the handful of properties every entity genuinely shares,
// forwarded here so callers can go through either the concrete class or
// this base interchangeably, and (2) pairing with PhysicsEntityType below
// so generic code can require "any entity" without depending on a specific
// concrete type.
//
// Deliberately NOT included here: movement-only concepts (jump impulse, run
// speed, friction, dash, energy) -- a projectile has no use for "jump
// impulse," so those live as plain accessors on the suit classes themselves
// (suit.hpp), consumed by movement.hpp's templates directly rather than
// forced into this shared interface.
template <typename Derived>
class PhysicsEntity {
   public:
    static constexpr KilogramF64 mass() { return Derived::mass(); }
    static constexpr PerMilliMeterF64 airDragCoeff() { return Derived::airDragCoeff(); }
    static constexpr auto collisionVolume() { return Derived::collisionVolume(); }
};

// Structural contract for "any function generic over a dynamic body" --
// the standard CRTP+concept pairing: anything that publicly derives from
// PhysicsEntity<T> (as every concrete entity does) automatically satisfies
// this, giving call sites a clear "constraint not satisfied" error instead
// of a wall of CRTP template-instantiation failures when the wrong type is
// passed.
template <typename T>
concept PhysicsEntityType = std::derived_from<T, PhysicsEntity<T>>;

// Shape lookup for code that's already templated on a concrete entity type
// -- the generic replacement for the old per-suit collisionVolumeForSuit-
// style switches (see suit.hpp's history): `volumeOf<LightSuit>()` instead
// of `LightSuit{}.collisionVolume()`. Works for any PhysicsEntityType, not
// just suits, so it's equally usable once weapons/projectiles get the same
// treatment.
template <PhysicsEntityType Entity>
constexpr auto volumeOf() {
    return Entity::collisionVolume();
}

// Quadratic-in-speed aerodynamic drag (F = k * v^2, folding
// 0.5*rho*Cd*A/mass into one coefficient, expressed directly as an
// acceleration). Same formula for every entity -- only airDragCoeff()
// varies -- so this is a free function, not a PhysicsEntity member: it's an
// algorithm over an entity's data, not part of the data contract itself.
// Defined in entity.cpp with explicit instantiation for the closed set of
// known suits, so the body isn't re-parsed at every call site (same
// convention as movement.hpp/movement.cpp).
template <PhysicsEntityType Entity>
Vec3<Acceleration> airDragAccel(Entity const& entity, Vec3<Speed> const& velocity);

}  // namespace fpsz
