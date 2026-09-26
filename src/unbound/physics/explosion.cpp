#include "src/unbound/physics/explosion.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/shock.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/surface_contact.hpp"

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

// Runtime SuitType -> mass, so the blast can be applied to every agent
// (ego + bots, mixed suits). Local per-call-site dispatch, per this
// project's "dispatch at call sites" convention.
KilogramF64 massForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::mass();
        case SuitType::k_medium:
            return MediumSuit::mass();
        case SuitType::k_heavy:
            return HeavySuit::mass();
    }
    return LightSuit::mass();
}

// Velocity change (impulse / mass) this explosion imparts to a target of
// `target_mass` sitting at `target_position` -- zero at and beyond the
// blast radius, linearly increasing to peak_impulse/target_mass at the
// explosion's exact center.
Vec3d explosionVelocityDelta(Explosion const& explosion, MomentumF64 peak_impulse,
                             Vec3d const& target_position, KilogramF64 target_mass) {
    // Blast falloff is worked in the raw mm-double space toVec3d already uses
    // for positions/impulse; unwrap the typed radius once at this boundary.
    double const radius_mm = explosionRadius(explosion).numerical_value_in(mm);
    if (radius_mm <= 0.0) return Vec3d{};
    Vec3d const center = toVec3d(explosion.position);
    Vec3d const offset = target_position - center;
    double const distance = std::sqrt(dot(offset, offset));
    if (distance >= radius_mm) return Vec3d{};

    double const falloff = 1.0 - distance / radius_mm;
    MomentumF64 const impulse_magnitude = peak_impulse * falloff;
    Vec3d const direction = distance > 1e-6 ? offset * (1.0 / distance) : Vec3d{0.0, 0.0, 1.0};
    // impulse / mass -> mm/s velocity delta, dimensionally checked by mp-units.
    double const velocity_delta_mm_per_s =
        (impulse_magnitude / target_mass).numerical_value_in(mm / s);
    return direction * velocity_delta_mm_per_s;
}

// The falloff FRACTION (not yet scaled by any peak_damage) at `target_position`, per the user's
// spec: 1.0 out to *half* the blast radius (not just at the exact center), then a linear taper
// from there to exactly 0 at the full radius -- shared by explosionDamageAtDistance's ordinary
// (explosive/kinetic) peak_damage scaling and applyExplosionForce's k_shock branch, which instead
// feeds this same fraction into shockHitpoints.
double explosionDamageFalloffFraction(Explosion const& explosion, Vec3d const& target_position) {
    double const radius_mm = explosionRadius(explosion).numerical_value_in(mm);
    if (radius_mm <= 0.0) return 0.0;
    Vec3d const center = toVec3d(explosion.position);
    Vec3d const offset = target_position - center;
    double const distance = std::sqrt(dot(offset, offset));
    if (distance >= radius_mm) return 0.0;

    double const half_radius_mm = radius_mm * 0.5;
    if (distance <= half_radius_mm) return 1.0;
    return (radius_mm - distance) / (radius_mm - half_radius_mm);
}

// Damage at `target_position`: `peak_damage * explosionDamageFalloffFraction(...)` -- see that
// function's own comment for the falloff shape.
double explosionDamageAtDistance(Explosion const& explosion, double peak_damage,
                                 Vec3d const& target_position) {
    return peak_damage * explosionDamageFalloffFraction(explosion, target_position);
}

}  // namespace

void applyExplosionForce(Explosion const& explosion, MomentumF64 peak_impulse, double peak_damage,
                         std::uint64_t source_owner, std::uint8_t source_team,
                         std::vector<PlayerState>* agents,
                         std::vector<ProjectileState>* projectiles,
                         std::vector<DamageEvent>* damage_out, bool friendly_fire,
                         std::vector<DeployableState>* deployables,
                         std::vector<DeployableDamageEvent>* deployable_damage_out) {
    // The source weapon's push (100 = unscaled) scales the impulse BEFORE the falloff --
    // damage_percent (below) is a separate, independent scale on peak_damage only.
    MomentumF64 const scaled_peak_impulse =
        peak_impulse * (explosionPushPercent(explosion) / 100.0);
    // Every agent (ego + bots) catches the falloff impulse + damage, scaled
    // by its own suit mass -- so a blast near a bot knocks it back and hurts
    // it, not just the player.
    for (PlayerState& agent : *agents) {
        KilogramF64 const agent_mass = massForSuitType(agent.suit_type);
        Vec3d const delta = explosionVelocityDelta(explosion, scaled_peak_impulse,
                                                   toVec3d(agent.position), agent_mass);
        Vec3d const agent_v = toVec3d(agent.velocity) + delta;
        agent.velocity = toExactSpeedVec(agent_v);

        if (!damageLands(source_owner, source_team, agent, friendly_fire)) continue;
        double damage = 0.0;
        if (explosionPayload(explosion) == weapon::PayloadType::k_shock) {
            double const fraction =
                explosionDamageFalloffFraction(explosion, toVec3d(agent.position));
            if (fraction > 0.0) {
                damage = static_cast<double>(shockHitpoints(agent.energy, fraction));
                agent.overcharge_remaining_ns =
                    std::max(agent.overcharge_remaining_ns, k_overcharge_ns);
            }
        } else {
            double const scaled_peak_damage = peak_damage * (explosion.damage_percent / 100.0);
            damage =
                explosionDamageAtDistance(explosion, scaled_peak_damage, toVec3d(agent.position));
        }
        std::int32_t const removed = applyDamage(
            agent, static_cast<std::int32_t>(std::llround(damage)), explosion.spawn_timestamp);
        if (removed > 0) {
            Vec3d const toward_blast = toVec3d(explosion.position) - toVec3d(agent.position);
            recordDamageDirection(agent, Vec3<double>{toward_blast.x, toward_blast.y, 0.0});
        }
        if (damage_out != nullptr && removed > 0) {
            damage_out->push_back(DamageEvent{source_owner, agent.agent_id, removed, agent.position,
                                              Vec3<ExactSpeed>{}, 0.0 * kg,
                                              DamageSource::k_explosion, explosion.source_weapon});
        }
    }

    for (ProjectileState& p : *projectiles) {
        if (p.motion != ProjectileMotion::k_free || p.armed_remaining_ns > 0 * ns) continue;
        weapon::ProjectileDescription const properties = weapon::describe(projectileBody(p));
        Vec3d const delta = explosionVelocityDelta(explosion, scaled_peak_impulse,
                                                   toVec3d(p.position), properties.mass);
        if (dot(delta, delta) <= 0.0) continue;
        Vec3d const new_v = toVec3d(p.velocity) + delta;
        p.velocity = toExactSpeedVec(new_v);
    }

    // Deployables never move (no impulse): only the splash damage side applies, at the nearest
    // point of the deployable's own solid to the blast centre -- a wide box close to the blast
    // takes full peak damage even though its centre may be far away.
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
        double const scaled_peak_damage = peak_damage * (explosion.damage_percent / 100.0);
        double const damage =
            explosionDamageAtDistance(explosion, scaled_peak_damage, toVec3d(nearest.point));
        std::int32_t const removed = applyDeployableDamage(
            deployable, static_cast<std::int32_t>(std::llround(damage)), explosion.spawn_timestamp);
        if (deployable_damage_out != nullptr && removed > 0) {
            deployable_damage_out->push_back(
                DeployableDamageEvent{source_owner, deployable.id, removed});
        }
    }
}

}  // namespace unbound
