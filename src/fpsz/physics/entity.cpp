#include "src/fpsz/physics/entity.hpp"

#include <cmath>

#include "src/fpsz/physics/suit.hpp"

namespace fpsz {

template <PhysicsEntityType Entity>
Vec3d airDragAccel(Entity const&, Vec3d const& velocity) {
    double const speed = std::sqrt(dot(velocity, velocity));
    return velocity * (-Entity::airDragCoeff() * speed);
}

template Vec3d airDragAccel<LightSuit>(LightSuit const&, Vec3d const&);
template Vec3d airDragAccel<MediumSuit>(MediumSuit const&, Vec3d const&);
template Vec3d airDragAccel<HeavySuit>(HeavySuit const&, Vec3d const&);

}  // namespace fpsz
