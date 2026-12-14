/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/explosion.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "src/unbound/physics/blast_push_rule.hpp"
#include "src/unbound/physics/buckler_block.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/explosion_cover.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/round_mass.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/deployable.hpp"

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

/// \brief The blast centre of `explosion` in mm, as the cover query takes it.
Vec3<double> coverCentre(Explosion const& explosion) {
    Vec3d const c = toVec3d(explosion.position);
    return Vec3<double>{c.x, c.y, c.z};
}

/// \brief Velocity change (mm/s) `explosion` imparts to a body of `target_mass` at
///   `target_position`: `explosionFalloff · coverage · peak_impulse / target_mass` along the unit
///   vector from the centre to the target (`+z` within 1e-6 mm of the centre); zero where the
///   falloff times `coverage` is 0.
Vec3d explosionVelocityDelta(Explosion const& explosion, MomentumF64 peak_impulse,
                             Vec3d const& target_position, KilogramF64 target_mass,
                             double coverage) {
    double const falloff = explosionFalloff(explosion, target_position) * coverage;
    if (falloff <= 0.0) return Vec3d{};
    Vec3d const offset = target_position - toVec3d(explosion.position);
    double const distance = std::sqrt(dot(offset, offset));
    Vec3d const direction = distance > 1e-6 ? offset * (1.0 / distance) : Vec3d{0.0, 0.0, 1.0};
    double const velocity_delta_mm_per_s =
        (peak_impulse * falloff / target_mass).numerical_value_in(mm / s);
    return direction * velocity_delta_mm_per_s;
}

/// \brief Velocity change (mm/s) `explosion` imparts to `agent` under BlastPushRule::k_tribes2:
///   `falloff · peak_impulse / agent_mass` along the unit vector from the centre to
///   bucklerCentreMm(agent) (`+z` within 1e-6 mm); zero where `falloff` is 0.
Vec3d agentTribes2VelocityDelta(Explosion const& explosion, MomentumF64 peak_impulse,
                                PlayerState const& agent, KilogramF64 agent_mass, double falloff) {
    if (falloff <= 0.0) return Vec3d{};
    Vec3<double> const offset = bucklerCentreMm(agent) - coverCentre(explosion);
    double const distance = std::sqrt(dot(offset, offset));
    Vec3d const direction = distance > 1e-6 ? Vec3d{offset.x, offset.y, offset.z} * (1.0 / distance)
                                            : Vec3d{0.0, 0.0, 1.0};
    double const velocity_delta_mm_per_s =
        (peak_impulse * falloff / agent_mass).numerical_value_in(mm / s);
    return direction * velocity_delta_mm_per_s;
}

}  // namespace

void applyExplosionForce(Explosion const& explosion, MomentumF64 peak_impulse, double blast_yield,
                         std::uint64_t source_owner, std::uint8_t source_team,
                         std::vector<PlayerState>* agents,
                         std::vector<ProjectileState>* projectiles,
                         std::vector<DamageEvent>* damage_out, bool friendly_fire,
                         std::vector<DeployableState>* deployables,
                         std::vector<DeployableDamageEvent>* deployable_damage_out,
                         std::vector<BucklerBlockEvent>* block_out, GameMap const* cover_map) {
    double const centre_hitpoints = bluntHitpoints(peak_impulse) + blast_yield;
    bool const shock = explosionPayload(explosion) == weapon::PayloadType::k_shock;
    for (PlayerState& agent : *agents) {
        KilogramF64 const agent_mass = suit::describe(agent.spawn.suit_type).mass;
        Vec3d const agent_position = toVec3d(agent.live.body.position);
        // ISSUE 26-12-14-05 The blast push rule is process state, not a stepWorld input
        bool const tribes2 = blastPushRule() == BlastPushRule::k_tribes2;
        double const open_falloff =
            tribes2 ? explosionFalloffAt(explosionRadius(explosion),
                                         agentBlastDistanceMm(agent, coverCentre(explosion)) * mm)
                    : explosionFalloff(explosion, agent_position);
        double const coverage =
            cover_map != nullptr && open_falloff > 0.0
                ? blastCoverage(*cover_map, coverCentre(explosion), agentCoverColumn(agent))
                : 1.0;
        Vec3d const delta = tribes2 ? agentTribes2VelocityDelta(explosion, peak_impulse, agent,
                                                                agent_mass, open_falloff * coverage)
                                    : explosionVelocityDelta(explosion, peak_impulse,
                                                             agent_position, agent_mass, coverage);
        agent.live.body.velocity = toExactSpeedVec(toVec3d(agent.live.body.velocity) + delta);

        if (!damageLands(source_owner, source_team, agent, friendly_fire)) continue;
        double const falloff = open_falloff * coverage;
        double damage = 0.0;
        if (shock) {
            if (falloff > 0.0) {
                damage = falloff * bluntHitpoints(peak_impulse) +
                         static_cast<double>(shockHitpoints(agent.live.vitals.energy, falloff));
                agent.live.vitals.overcharge_remaining_ns =
                    std::max(agent.live.vitals.overcharge_remaining_ns, k_overcharge_ns);
            }
        } else {
            damage = falloff * centre_hitpoints;
        }
        Vec3d const blast = toVec3d(explosion.position);
        Vec3<double> const toward_blast_mm =
            Vec3<double>{blast.x, blast.y, blast.z} - bucklerCentreMm(agent);
        std::int32_t const shield_before = agent.live.vitals.shield;
        FrontalDamage const frontal =
            applyFrontalDamage(agent, static_cast<std::int32_t>(std::llround(damage)),
                               toward_blast_mm, explosion.spawn_timestamp);
        std::int32_t const removed = frontal.removed;
        if (block_out != nullptr && frontal.absorbed > 0) {
            Vec3<double> const centre = bucklerCentreMm(agent);
            block_out->push_back(BucklerBlockEvent{
                source_owner, agent.spawn.agent_id, frontal.absorbed,
                Vec3Point<ExactLength>{std::llround(centre.x) * mm, std::llround(centre.y) * mm,
                                       std::llround(centre.z) * mm},
                explosion.source_weapon, frontal.dropped});
        }
        Vec3d const toward_blast = toVec3d(explosion.position) - agent_position;
        Vec3<double> const toward_blast_flat{toward_blast.x, toward_blast.y, 0.0};
        if (damage_out != nullptr && removed > 0) {
            damage_out->push_back(
                DamageEvent{source_owner, agent.spawn.agent_id, removed, agent.live.body.position,
                            Vec3<ExactSpeed>{}, DamageSource::k_explosion, explosion.source_weapon,
                            FlagDropKind::k_none, false, agent.live.vitals.shield < shield_before,
                            damageYawToward(toward_blast_flat)});
        }
    }

    for (ProjectileState& p : *projectiles) {
        if (p.live.motion != ProjectileMotion::k_free || p.live.should_despawn ||
            p.live.armed_remaining_ns > 0 * ns ||
            projectileBody(p) == weapon::ProjectileType::k_shockwave) {
            continue;
        }
        bool const is_flag = projectileBody(p) == weapon::ProjectileType::k_flag;
        Vec3<Length> const base = toLengthVec(flagPoleBaseOf(p.live.position));
        Vec3d delta =
            is_flag ? flagBlastVelocityDelta(explosion, peak_impulse, base)
                    : explosionVelocityDelta(explosion, peak_impulse, toVec3d(p.live.position),
                                             weapon::roundMass(p.spawn.weapon), 1.0);
        if (dot(delta, delta) <= 0.0) continue;
        if (cover_map != nullptr) {
            if (is_flag) {
                delta = delta *
                        blastCoverage(*cover_map, coverCentre(explosion), flagCoverColumn(base));
                if (dot(delta, delta) <= 0.0) continue;
            } else {
                Vec3d const at = toVec3d(p.live.position);
                if (!blastLineClear(*cover_map, coverCentre(explosion),
                                    Vec3<double>{at.x, at.y, at.z})) {
                    continue;
                }
            }
        }
        Vec3d const new_v = toVec3d(p.live.velocity) + delta;
        p.live.velocity = toExactSpeedVec(new_v);
    }

    // Deployables never move (no impulse): only the splash damage side applies, at the nearest
    // point of the deployable's own solid to the blast centre -- a wide box close to the blast
    // takes full centre damage even though its centre may be far away.
    if (deployables == nullptr) return;
    for (DeployableState& deployable : *deployables) {
        // A deployable already at 0 hitpoints this tick (e.g. a chain-reacting mine another
        // explosion in this same pass already zeroed) takes no further damage and emits no event.
        if (deployable.live.hitpoints <= 0) continue;
        std::array<StructurePrimitive, 1> const solid{deployableSolid(deployable)};
        NearestSurface const nearest = nearestStructureSurface(
            solid, toLengthVec(explosion.position), explosionRadius(explosion));
        if (!nearest.found) continue;
        if (!damageLands(source_team, deployable.spawn.team_id, friendly_fire)) continue;
        double const falloff = explosionFalloff(explosion, toVec3d(nearest.point));
        double const coverage = cover_map != nullptr && falloff > 0.0
                                    ? blastCoverage(*cover_map, coverCentre(explosion),
                                                    deployableCoverColumn(deployable))
                                    : 1.0;
        double const damage = falloff * coverage * centre_hitpoints;
        std::int32_t const removed = applyDeployableDamage(
            deployable, static_cast<std::int32_t>(std::llround(damage)), explosion.spawn_timestamp);
        if (deployable_damage_out != nullptr && removed > 0) {
            deployable_damage_out->push_back(
                DeployableDamageEvent{source_owner, deployable.spawn.id, removed});
        }
    }
}

}  // namespace unbound
