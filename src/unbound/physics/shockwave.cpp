#include "src/unbound/physics/shockwave.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/suit.hpp"

namespace unbound {

namespace {

Vec3d toVec3d(Vec3<Length> const& v) {
    return Vec3d{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                 v.z.numerical_value_in(mm)};
}

Vec3d toVec3d(Vec3<ExactSpeed> const& v) {
    return Vec3d{static_cast<double>(v.x.numerical_value_in(mm / s)),
                 static_cast<double>(v.y.numerical_value_in(mm / s)),
                 static_cast<double>(v.z.numerical_value_in(mm / s))};
}

Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3<ExactSpeed> toExactSpeedVec(Vec3d const& v) {
    return {static_cast<Millimeters>(std::llround(v.x)) * (mm / s),
            static_cast<Millimeters>(std::llround(v.y)) * (mm / s),
            static_cast<Millimeters>(std::llround(v.z)) * (mm / s)};
}

/// \brief The pole base of a flag round centred at `centre`: lowered by the flag body radius.
Vec3<Length> flagRoundBase(Vec3<Length> const& centre) {
    Length const radius = weapon::describe(weapon::ProjectileType::k_flag).radius;
    return centre - Vec3<Length>{0.0 * mm, 0.0 * mm, radius};
}

/// \brief The centre of mass of a flag whose pole base is `base`.
Vec3d flagCentreOfMass(Vec3<Length> const& base) {
    return toVec3d(base) + Vec3d{0.0, 0.0, k_flag_com_height_mm.numerical_value_in(mm)};
}

/// \brief The velocity change (mm/s) a push of `impulse` along `direction` gives a flag.
Vec3d flagPushDelta(MomentumF64 impulse, Vec3d const& direction) {
    KilogramF64 const flag_mass = weapon::describe(weapon::ProjectileType::k_flag).mass;
    double const speed = (impulse / flag_mass).numerical_value_in(mm / s) * k_flag_impulse_scale;
    return direction * speed;
}

/// \brief Whether `id` is among the first `count` entries of `ids`.
template <std::size_t N>
bool listed(std::array<std::uint64_t, N> const& ids, std::uint8_t count, std::uint64_t id) {
    return std::find(ids.begin(), ids.begin() + count, id) != ids.begin() + count;
}

/// \brief Indices of `items` sorted ascending by `key(item)` (stable).
template <typename T, typename Key>
std::vector<std::size_t> orderBy(std::vector<T> const& items, Key key) {
    std::vector<std::size_t> order(items.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(
        order, [&](std::size_t a, std::size_t b) { return key(items[a]) < key(items[b]); });
    return order;
}

/// \brief One part's pushes on the agents (see `applyShockwavePushes`).
void pushAgents(ProjectileState& part, std::vector<PlayerState>& agents,
                std::vector<std::size_t> const& agent_order, SessionRules const& rules,
                TickPoint now, Length radius, MomentumF64 impulse,
                std::vector<DamageEvent>& damage_out) {
    ShockwaveHits& hits = part.live.shockwave_hits;
    Vec3<Length> const start = toLengthVec(part.live.prev_position);
    Vec3<Length> const end = toLengthVec(part.live.position);
    Vec3d const centre = toVec3d(end);
    Vec3d const velocity = toVec3d(part.live.velocity);
    for (std::size_t const a : agent_order) {
        if (hits.agent_count >= hits.agents.size()) return;
        PlayerState& agent = agents[a];
        std::uint64_t const id = agent.spawn.agent_id;
        if (agent.live.vitals.armor <= 0) continue;
        if (agent.live.vitals.spawn_hold_remaining_ns > 0 * ns) continue;
        if (listed(hits.agents, hits.agent_count, id)) continue;
        if (id == part.spawn.owner && hits.bounces < 1) continue;
        Capsule const volume = suitCapsule(agent.spawn.suit_type);
        Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
        Vec3<Length> bottom_prev;
        Vec3<Length> top_prev;
        Vec3<Length> bottom_now;
        Vec3<Length> top_now;
        capsuleAxisEndpoints(toLengthVec(agent.live.body.prev_position) + center_offset, volume,
                             bottom_prev, top_prev);
        Vec3<Length> const capsule_centre = toLengthVec(agent.live.body.position) + center_offset;
        capsuleAxisEndpoints(capsule_centre, volume, bottom_now, top_now);
        double hit_t = 0.0;
        Vec3<double> normal{};
        Length penetration{};
        if (!sweptSphereCapsuleOverlap(start, end, radius, bottom_prev, bottom_now, top_prev,
                                       top_now, volume.radius_mm, &hit_t, &normal, &penetration)) {
            continue;
        }
        hits.agents[hits.agent_count++] = id;
        KilogramF64 const mass = suit::describe(agent.spawn.suit_type).mass;
        Vec3d const direction = shockwavePushDirection(velocity, centre, toVec3d(capsule_centre));
        double const delta = (impulse / mass).numerical_value_in(mm / s);
        agent.live.body.velocity =
            toExactSpeedVec(toVec3d(agent.live.body.velocity) + direction * delta);
        if (rules.shockwave_damage_percent == 0) continue;
        if (!damageLands(part.spawn.owner, part.spawn.owner_team, agent, rules.friendly_fire)) {
            continue;
        }
        double const share = static_cast<double>(rules.shockwave_damage_percent) / 100.0;
        auto const demanded =
            static_cast<std::int32_t>(std::llround(share * bluntHitpoints(impulse)));
        std::int32_t const shield_before = agent.live.vitals.shield;
        std::int32_t const removed = applyDamage(agent, demanded, now);
        if (removed <= 0) continue;
        Vec3d const toward_part = centre - toVec3d(capsule_centre);
        damage_out.push_back(
            DamageEvent{part.spawn.owner, id, removed, agent.live.body.position, part.live.velocity,
                        DamageSource::k_projectile, part.spawn.weapon, FlagDropKind::k_none, false,
                        agent.live.vitals.shield < shield_before,
                        damageYawToward(Vec3<double>{toward_part.x, toward_part.y, 0.0})});
    }
}

/// \brief One part's pushes on the free flag rounds (see `applyShockwavePushes`).
void pushFlagRounds(ProjectileState& part, std::vector<ProjectileState>& projectiles,
                    std::vector<std::size_t> const& order, Length radius, MomentumF64 impulse) {
    ShockwaveHits& hits = part.live.shockwave_hits;
    Vec3<Length> const start = toLengthVec(part.live.prev_position);
    Vec3<Length> const end = toLengthVec(part.live.position);
    Vec3d const velocity = toVec3d(part.live.velocity);
    for (std::size_t const i : order) {
        if (hits.flag_count >= hits.flags.size()) return;
        ProjectileState& flag = projectiles[i];
        if (projectileBody(flag) != weapon::ProjectileType::k_flag) continue;
        if (flag.live.motion != ProjectileMotion::k_free || flag.live.should_despawn) continue;
        if (listed(hits.flags, hits.flag_count, flag.spawn.id)) continue;
        Vec3<Length> const base_start = flagRoundBase(toLengthVec(flag.live.prev_position));
        Vec3<Length> const base_end = flagRoundBase(toLengthVec(flag.live.position));
        if (!sweptSphereFlagHit(start, end, radius, base_start, base_end).has_value()) continue;
        hits.flags[hits.flag_count++] = flag.spawn.id;
        Vec3d const direction =
            shockwavePushDirection(velocity, toVec3d(end), flagCentreOfMass(base_end));
        flag.live.velocity =
            toExactSpeedVec(toVec3d(flag.live.velocity) + flagPushDelta(impulse, direction));
    }
}

/// \brief One part's pushes on the planted flags (see `applyShockwavePushes`).
void pushPlantedFlags(ProjectileState& part, std::span<FlagState const> flags, Length radius,
                      MomentumF64 impulse, std::vector<PlantedFlagPush>& planted_out) {
    ShockwaveHits& hits = part.live.shockwave_hits;
    Vec3<Length> const start = toLengthVec(part.live.prev_position);
    Vec3<Length> const end = toLengthVec(part.live.position);
    Vec3d const velocity = toVec3d(part.live.velocity);
    for (std::size_t i = 0; i < flags.size(); ++i) {
        if (hits.flag_count >= hits.flags.size()) return;
        FlagState const& flag = flags[i];
        if (flag.live.phase != FlagPhase::k_dropped) continue;
        std::uint64_t const key = flagProjectileId(i, flag.live.launches);
        if (listed(hits.flags, hits.flag_count, key)) continue;
        Vec3<Length> const base = toLengthVec(flag.live.position);
        if (!sweptSphereFlagHit(start, end, radius, base, base).has_value()) continue;
        hits.flags[hits.flag_count++] = key;
        Vec3d const direction =
            shockwavePushDirection(velocity, toVec3d(end), flagCentreOfMass(base));
        planted_out.push_back(PlantedFlagPush{.flag_index = i,
                                              .velocity_delta = flagPushDelta(impulse, direction),
                                              .owner = part.spawn.owner});
    }
}

}  // namespace

Vec3d shockwavePushDirection(Vec3d const& velocity, Vec3d const& centre, Vec3d const& target) {
    Vec3d const along = normalized(velocity);
    Vec3d const offset = target - centre;
    if (dot(offset, offset) <= 0.0) return along;
    Vec3d const sum = along + normalized(offset);
    if (std::sqrt(dot(sum, sum)) < 1e-6) return along;
    return normalized(sum);
}

void applyShockwavePushes(std::vector<ProjectileState>& projectiles,
                          std::vector<PlayerState>& agents, std::span<FlagState const> flags,
                          SessionRules const& rules, TickPoint now,
                          std::vector<DamageEvent>& damage_out,
                          std::vector<PlantedFlagPush>& planted_out) {
    std::vector<std::size_t> const round_order =
        orderBy(projectiles, [](ProjectileState const& p) { return p.spawn.id; });
    std::vector<std::size_t> const agent_order =
        orderBy(agents, [](PlayerState const& a) { return a.spawn.agent_id; });
    for (std::size_t const i : round_order) {
        ProjectileState& part = projectiles[i];
        if (projectileBody(part) != weapon::ProjectileType::k_shockwave) continue;
        if (part.live.motion != ProjectileMotion::k_free || part.live.should_despawn ||
            part.live.left_map_at.has_value()) {
            continue;
        }
        Length const radius = projectileRadius(part, now);
        MomentumF64 const impulse = shockwavePush(part, now);
        pushAgents(part, agents, agent_order, rules, now, radius, impulse, damage_out);
        pushFlagRounds(part, projectiles, round_order, radius, impulse);
        pushPlantedFlags(part, flags, radius, impulse, planted_out);
    }
}

}  // namespace unbound
