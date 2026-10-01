#include "src/unbound/physics/explosion.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/shock.hpp"

namespace unbound {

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

Vec3d toVec3d(Vec3<Length> const& v) {
    return Vec3d{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                 v.z.numerical_value_in(mm)};
}

Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3<ExactSpeed> toExactSpeedVec(Vec3d const& v) {
    return {roundToMm(v.x) * (mm / s), roundToMm(v.y) * (mm / s), roundToMm(v.z) * (mm / s)};
}

// Velocity change (impulse / mass) this explosion imparts to a target of `target_mass` at
// `target_position`: explosionFalloff * peak_impulse / mass along the outward direction.
Vec3d explosionVelocityDelta(Explosion const& explosion, MomentumF64 peak_impulse,
                             Vec3d const& target_position, KilogramF64 target_mass) {
    double const falloff = explosionFalloff(explosion, target_position);
    if (falloff <= 0.0) return Vec3d{};
    Vec3d const offset = target_position - toVec3d(explosion.position);
    double const distance = std::sqrt(dot(offset, offset));
    Vec3d const direction = distance > 1e-6 ? offset * (1.0 / distance) : Vec3d{0.0, 0.0, 1.0};
    double const velocity_delta_mm_per_s =
        (peak_impulse * falloff / target_mass).numerical_value_in(mm / s);
    return direction * velocity_delta_mm_per_s;
}

}  // namespace

double explosionFalloff(Explosion const& explosion, Vec3d const& target_position) {
    double const radius_mm = explosionRadius(explosion).numerical_value_in(mm);
    if (radius_mm <= 0.0) return 0.0;
    Vec3d const offset = target_position - toVec3d(explosion.position);
    double const distance = std::sqrt(dot(offset, offset));
    if (distance >= radius_mm) return 0.0;
    double const half_radius_mm = radius_mm * 0.5;
    if (distance <= half_radius_mm) return 1.0;
    return (radius_mm - distance) / (radius_mm - half_radius_mm);
}

void applyExplosionForce(Explosion const& explosion, MomentumF64 peak_impulse,
                         double explosive_damage, std::uint64_t source_owner,
                         std::uint8_t source_team, std::vector<PlayerState>* agents,
                         std::vector<ProjectileState>* projectiles,
                         std::vector<DamageEvent>* damage_out, bool friendly_fire,
                         std::vector<DeployableState>* deployables,
                         std::vector<DeployableDamageEvent>* deployable_damage_out) {
    double const centre_hitpoints = bluntHitpoints(peak_impulse) + explosive_damage;
    bool const shock = explosionPayload(explosion) == weapon::PayloadType::k_shock;
    for (PlayerState& agent : *agents) {
        KilogramF64 const agent_mass = suit::describe(agent.suit_type).mass;
        Vec3d const agent_position = toVec3d(agent.body.position);
        Vec3d const delta =
            explosionVelocityDelta(explosion, peak_impulse, agent_position, agent_mass);
        agent.body.velocity = toExactSpeedVec(toVec3d(agent.body.velocity) + delta);

        if (!damageLands(source_owner, source_team, agent, friendly_fire)) continue;
        double const falloff = explosionFalloff(explosion, agent_position);
        double damage = 0.0;
        if (shock) {
            if (falloff > 0.0) {
                damage = falloff * bluntHitpoints(peak_impulse) +
                         static_cast<double>(shockHitpoints(agent.vitals.energy, falloff));
                agent.vitals.overcharge_remaining_ns =
                    std::max(agent.vitals.overcharge_remaining_ns, k_overcharge_ns);
            }
        } else {
            damage = falloff * centre_hitpoints;
        }
        std::int32_t const removed = applyDamage(
            agent, static_cast<std::int32_t>(std::llround(damage)), explosion.spawn_timestamp);
        if (removed > 0) {
            Vec3d const toward_blast = toVec3d(explosion.position) - agent_position;
            recordDamageDirection(agent, Vec3<double>{toward_blast.x, toward_blast.y, 0.0});
        }
        if (damage_out != nullptr && removed > 0) {
            damage_out->push_back(DamageEvent{source_owner, agent.agent_id, removed,
                                              agent.body.position, Vec3<ExactSpeed>{},
                                              DamageSource::k_explosion, explosion.source_weapon});
        }
    }

    for (ProjectileState& p : *projectiles) {
        if (p.motion != ProjectileMotion::k_free || p.armed_remaining_ns > 0 * ns) continue;
        weapon::ProjectileDescription const properties = weapon::describe(projectileBody(p));
        Vec3d const delta = projectileBody(p) == weapon::ProjectileType::k_flag
                                ? flagBlastVelocityDelta(explosion, peak_impulse,
                                                         toLengthVec(flagPoleBaseOf(p.position)))
                                : explosionVelocityDelta(explosion, peak_impulse,
                                                         toVec3d(p.position), properties.mass);
        if (dot(delta, delta) <= 0.0) continue;
        Vec3d const new_v = toVec3d(p.velocity) + delta;
        p.velocity = toExactSpeedVec(new_v);
    }

    // Deployables never move (no impulse): only the splash damage side applies, at the nearest
    // point of the deployable's own solid to the blast centre -- a wide box close to the blast
    // takes full centre damage even though its centre may be far away.
    if (deployables == nullptr) return;
    for (DeployableState& deployable : *deployables) {
        // A deployable already at 0 hitpoints this tick (e.g. a chain-reacting mine another
        // explosion in this same pass already zeroed) takes no further damage and emits no event.
        if (deployable.hitpoints <= 0) continue;
        std::array<StructurePrimitive, 1> const solid{deployableSolid(deployable)};
        NearestSurface const nearest = nearestStructureSurface(
            solid, toLengthVec(explosion.position), explosionRadius(explosion));
        if (!nearest.found) continue;
        if (!damageLands(source_team, deployable.team_id, friendly_fire)) continue;
        double const damage =
            explosionFalloff(explosion, toVec3d(nearest.point)) * centre_hitpoints;
        std::int32_t const removed = applyDeployableDamage(
            deployable, static_cast<std::int32_t>(std::llround(damage)), explosion.spawn_timestamp);
        if (deployable_damage_out != nullptr && removed > 0) {
            deployable_damage_out->push_back(
                DeployableDamageEvent{source_owner, deployable.id, removed});
        }
    }
}

}  // namespace unbound
