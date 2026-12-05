/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <concepts>

#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

/// \brief Static-polymorphism interface for a projectile body class -- CRTP, not virtual dispatch,
///   per this project's "never use runtime polymorphism" rule.
/// \detail `Derived` must provide mass(), airDragCoeff(), and collisionVolume() as static constexpr
///   functions; this base has no data members (the concrete classes own all their tunables) and
///   exists to (1) document the properties every such body shares and (2) pair with
///   PhysicsEntityType below so generic code can require "any entity" without naming a concrete
///   type. Suits are not entities: a suit is a row of the suit table (`suit::describe`), read at
///   runtime from `AgentSpawn::suit_type`.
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

/// \brief Quadratic drag acceleration on a body with drag coefficient `air_drag` moving at
///   `velocity`: `-air_drag * |velocity| * velocity`. Zero for zero velocity; always opposite to
///   `velocity`; magnitude `air_drag * |velocity|^2`.
/// \detail Folds 0.5*rho*Cd*A/mass into the one coefficient, expressed directly as an acceleration.
Vec3<Acceleration> airDragAccel(PerMilliMeterF64 air_drag, Vec3<Speed> const& velocity);

}  // namespace unbound
