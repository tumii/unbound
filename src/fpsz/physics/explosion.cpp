#include "src/fpsz/physics/explosion.hpp"

#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/suit.hpp"

namespace fpsz {

namespace {

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

Vec3d toVec3d(Vec3Point<ExactLength> const& v) {
    return Vec3d{static_cast<double>(v.x.numerical_value_in(mm)),
                 static_cast<double>(v.y.numerical_value_in(mm)),
                 static_cast<double>(v.z.numerical_value_in(mm))};
}

Vec3d toVec3d(Vec3<ExactSpeed> const& v) {
    return Vec3d{static_cast<double>(v.x.numerical_value_in(mm / s)),
                 static_cast<double>(v.y.numerical_value_in(mm / s)),
                 static_cast<double>(v.z.numerical_value_in(mm / s))};
}

Vec3<ExactSpeed> toExactSpeedVec(Vec3d const& v) {
    return {roundToMm(v.x) * (mm / s), roundToMm(v.y) * (mm / s), roundToMm(v.z) * (mm / s)};
}

// Velocity change (impulse / mass) this explosion imparts to a target of
// `target_mass` sitting at `target_position` -- zero at and beyond the
// blast radius, linearly increasing to peak_impulse/target_mass at the
// explosion's exact center.
Vec3d explosionVelocityDelta(Explosion const& explosion, double peak_impulse,
                             Vec3d const& target_position, KilogramF64 target_mass) {
    if (explosion.radius_mm <= 0.0) return Vec3d{};
    Vec3d const center = toVec3d(explosion.position);
    Vec3d const offset = target_position - center;
    double const distance = std::sqrt(dot(offset, offset));
    if (distance >= explosion.radius_mm) return Vec3d{};

    double const falloff = 1.0 - distance / explosion.radius_mm;
    double const impulse_magnitude = peak_impulse * falloff;
    Vec3d const direction = distance > 1e-6 ? offset * (1.0 / distance) : Vec3d{0.0, 0.0, 1.0};
    // Unwrapped to a raw double: impulse/velocity aren't quantity-typed
    // yet themselves (this pass converts mass first).
    double const mass_value = target_mass.numerical_value_in(kg);
    return direction * (impulse_magnitude / mass_value);
}

// Damage at `target_position`, falling off differently than the impulse
// above per the user's spec: full peak_damage out to *half* the blast
// radius (not just at the exact center), then a linear taper from there
// to exactly 0 at the full radius.
double explosionDamageAtDistance(Explosion const& explosion, double peak_damage,
                                 Vec3d const& target_position) {
    if (explosion.radius_mm <= 0.0) return 0.0;
    Vec3d const center = toVec3d(explosion.position);
    Vec3d const offset = target_position - center;
    double const distance = std::sqrt(dot(offset, offset));
    if (distance >= explosion.radius_mm) return 0.0;

    double const half_radius_mm = explosion.radius_mm * 0.5;
    if (distance <= half_radius_mm) return peak_damage;
    double const falloff =
        (explosion.radius_mm - distance) / (explosion.radius_mm - half_radius_mm);
    return peak_damage * falloff;
}

}  // namespace

template <typename Suit>
void applyExplosionForce(Explosion const& explosion, double peak_impulse, double peak_damage,
                         PlayerState* ego, Suit const& suit,
                         std::vector<ProjectileState>* projectiles) {
    Vec3d const ego_delta =
        explosionVelocityDelta(explosion, peak_impulse, toVec3d(ego->position), suit.mass());
    Vec3d const ego_v = toVec3d(ego->velocity) + ego_delta;
    ego->velocity = toExactSpeedVec(ego_v);

    double const ego_damage =
        explosionDamageAtDistance(explosion, peak_damage, toVec3d(ego->position));
    applyDamage(*ego, static_cast<std::int32_t>(std::llround(ego_damage)),
                explosion.spawn_timestamp_ns);

    for (ProjectileState& p : *projectiles) {
        ProjectilePhysicsProperties const properties = physicsPropertiesForProjectile(p.kind);
        Vec3d const delta =
            explosionVelocityDelta(explosion, peak_impulse, toVec3d(p.position), properties.mass);
        if (dot(delta, delta) <= 0.0) continue;
        Vec3d const new_v = toVec3d(p.velocity) + delta;
        p.velocity = toExactSpeedVec(new_v);
    }
}

template void applyExplosionForce<LightSuit>(Explosion const&, double, double, PlayerState*,
                                             LightSuit const&, std::vector<ProjectileState>*);
template void applyExplosionForce<MediumSuit>(Explosion const&, double, double, PlayerState*,
                                              MediumSuit const&, std::vector<ProjectileState>*);
template void applyExplosionForce<HeavySuit>(Explosion const&, double, double, PlayerState*,
                                             HeavySuit const&, std::vector<ProjectileState>*);

}  // namespace fpsz
