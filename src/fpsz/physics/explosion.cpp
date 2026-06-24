#include "src/fpsz/physics/explosion.hpp"

#include <cmath>
#include <cstdlib>

#include "src/fpsz/physics/suit.hpp"

namespace fpsz {

namespace {

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

Vec3d toVec3d(Vec3i const& v) {
    return Vec3d{static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z)};
}

Vec3d toVec3d(Vec3iVel const& v) {
    return Vec3d{static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z)};
}

// Velocity change (impulse / mass) this explosion imparts to a target of
// `target_mass_kg` sitting at `target_position` -- zero at and beyond
// the blast radius, linearly increasing to peak_impulse/target_mass_kg
// at the explosion's exact center.
Vec3d explosionVelocityDelta(Explosion const& explosion, double peak_impulse,
                             Vec3d const& target_position, double target_mass_kg) {
    if (explosion.radius_mm <= 0.0) return Vec3d{};
    Vec3d const center = toVec3d(explosion.position);
    Vec3d const offset = target_position - center;
    double const distance = std::sqrt(dot(offset, offset));
    if (distance >= explosion.radius_mm) return Vec3d{};

    double const falloff = 1.0 - distance / explosion.radius_mm;
    double const impulse_magnitude = peak_impulse * falloff;
    Vec3d const direction = distance > 1e-6 ? offset * (1.0 / distance) : Vec3d{0.0, 0.0, 1.0};
    return direction * (impulse_magnitude / target_mass_kg);
}

}  // namespace

template <typename Suit>
void applyExplosionForce(Explosion const& explosion, double peak_impulse, PlayerState* ego,
                         Suit const& suit, std::vector<ProjectileState>* projectiles) {
    Vec3d const ego_delta =
        explosionVelocityDelta(explosion, peak_impulse, toVec3d(ego->position), suit.massKg());
    Vec3d const ego_v = toVec3d(ego->velocity) + ego_delta;
    ego->velocity = Vec3iVel{roundToMm(ego_v.x), roundToMm(ego_v.y), roundToMm(ego_v.z)};

    for (ProjectileState& p : *projectiles) {
        ProjectilePhysicsProperties const properties = physicsPropertiesForWeapon(p.kind);
        Vec3d const delta = explosionVelocityDelta(explosion, peak_impulse, toVec3d(p.position),
                                                   properties.mass_kg);
        if (dot(delta, delta) <= 0.0) continue;
        Vec3d const new_v = toVec3d(p.velocity) + delta;
        p.velocity = Vec3iVel{roundToMm(new_v.x), roundToMm(new_v.y), roundToMm(new_v.z)};
    }
}

template void applyExplosionForce<LightSuit>(Explosion const&, double, PlayerState*,
                                             LightSuit const&, std::vector<ProjectileState>*);
template void applyExplosionForce<MediumSuit>(Explosion const&, double, PlayerState*,
                                              MediumSuit const&, std::vector<ProjectileState>*);
template void applyExplosionForce<HeavySuit>(Explosion const&, double, PlayerState*,
                                             HeavySuit const&, std::vector<ProjectileState>*);

}  // namespace fpsz
