#include "src/unbound/physics/entity.hpp"

#include <cmath>

#include "src/unbound/physics/suit.hpp"

namespace unbound {

template <PhysicsEntityType Entity>
Vec3<Acceleration> airDragAccel(Entity const&, Vec3<Speed> const& velocity) {
    Speed const speed = magnitude(velocity);
    return velocity * (-Entity::airDragCoeff() * speed);
}

template Vec3<Acceleration> airDragAccel<LightSuit>(LightSuit const&, Vec3<Speed> const&);
template Vec3<Acceleration> airDragAccel<MediumSuit>(MediumSuit const&, Vec3<Speed> const&);
template Vec3<Acceleration> airDragAccel<HeavySuit>(HeavySuit const&, Vec3<Speed> const&);

}  // namespace unbound
