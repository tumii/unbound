/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/shockwave.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>

#include "src/unbound/physics/buckler_block.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/late_judge.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/buckler.hpp"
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

/// \brief The velocity change (mm/s) a push of `impulse` along `direction` gives a flag that
///   receives the share `share` of a free body's push.
Vec3d flagPushDelta(MomentumF64 impulse, Vec3d const& direction, double share) {
    KilogramF64 const flag_mass = weapon::describe(weapon::ProjectileType::k_flag).mass;
    double const speed = (impulse / flag_mass).numerical_value_in(mm / s) * share;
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

/// \brief One sweep of a shockwave part: its swept segment, the radius and push it is judged
///   with, the bounce count the owner rule reads, and how long before `now` (seconds) it
///   happened; agents and free flag rounds are moved back by that time along their velocity as
///   it was before this tick's shot recoil (`agent_velocities` by agent index,
///   `round_velocities` by projectile index, mm/s). A late sweep carries its tick (`late_tick`):
///   an agent with a `frameAgent(frames, late_tick, now, id)` entry is tested at that entry
///   instead of moved back, and each push it gives the part's owner is appended to
///   `owner_pushes` (when given).
struct Sweep {
    Vec3<Length> start;
    Vec3<Length> end;
    Length radius;
    MomentumF64 impulse;
    std::uint8_t bounces = 0;
    SecondF64 back = 0.0 * s;
    std::span<Vec3d const> agent_velocities;
    std::span<Vec3d const> round_velocities;
    std::optional<TickPoint> late_tick;
    std::span<LateJudgeFrame const> frames;
    std::vector<LateImpulse>* owner_pushes = nullptr;
};

/// \brief `point` moved back along `velocity` (mm/s) by `back`; `point` itself when `back` is 0.
Vec3<Length> movedBack(Vec3<Length> const& point, Vec3d const& velocity, SecondF64 back) {
    double const back_s = back.numerical_value_in(s);
    if (back_s == 0.0) return point;
    Vec3d const offset = velocity * back_s;
    return point - Vec3<Length>{offset.x * mm, offset.y * mm, offset.z * mm};
}

/// \brief One sweep's pushes on the agents (see `applyShockwavePushes`).
void pushAgents(ProjectileState& part, Sweep const& sweep, std::vector<PlayerState>& agents,
                std::vector<std::size_t> const& agent_order, SessionRules const& rules,
                TickPoint now, std::vector<DamageEvent>& damage_out,
                std::vector<BucklerBlockEvent>* block_out) {
    ShockwaveHits& hits = part.live.shockwave_hits;
    Vec3d const centre = toVec3d(sweep.end);
    Vec3d const velocity = toVec3d(part.live.velocity);
    // A capsule whose swept box misses this one cannot touch the sweep at any sample (aabbsMeet).
    Aabb const sweep_box =
        sweptSphereAabb(sweep.start, sweep.end, sweep.radius + k_sweep_box_pad_mm * mm);
    for (std::size_t const a : agent_order) {
        if (hits.agent_count >= hits.agents.size()) return;
        PlayerState& agent = agents[a];
        std::uint64_t const id = agent.spawn.agent_id;
        if (agent.live.vitals.armor <= 0) continue;
        if (agent.live.vitals.spawn_hold_remaining_ns > 0 * ns) continue;
        if (listed(hits.agents, hits.agent_count, id)) continue;
        if (id == part.spawn.owner && sweep.bounces < 1) continue;
        Capsule const volume = suitCapsule(agent.spawn.suit_type);
        Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
        PlayerState const* const framed = sweep.late_tick.has_value()
                                              ? frameAgent(sweep.frames, *sweep.late_tick, now, id)
                                              : nullptr;
        Vec3d const agent_velocity = framed != nullptr ? Vec3d{} : sweep.agent_velocities[a];
        SecondF64 const back = framed != nullptr ? 0.0 * s : sweep.back;
        AgentBody const& body = framed != nullptr ? framed->live.body : agent.live.body;
        Vec3<Length> bottom_prev;
        Vec3<Length> top_prev;
        Vec3<Length> bottom_now;
        Vec3<Length> top_now;
        capsuleAxisEndpoints(
            movedBack(toLengthVec(body.prev_position) + center_offset, agent_velocity, back),
            volume, bottom_prev, top_prev);
        Vec3<Length> const capsule_centre =
            movedBack(toLengthVec(body.position) + center_offset, agent_velocity, back);
        capsuleAxisEndpoints(capsule_centre, volume, bottom_now, top_now);
        if (!aabbsMeet(sweep_box, sweptCapsuleAabb(bottom_prev, bottom_now, top_prev, top_now,
                                                   volume.radius_mm))) {
            continue;
        }
        double hit_t = 0.0;
        Vec3<double> normal{};
        Length penetration{};
        if (!sweptSphereCapsuleOverlap(sweep.start, sweep.end, sweep.radius, bottom_prev,
                                       bottom_now, top_prev, top_now, volume.radius_mm, &hit_t,
                                       &normal, &penetration)) {
            continue;
        }
        hits.agents[hits.agent_count++] = id;
        KilogramF64 const mass = suit::describe(agent.spawn.suit_type).mass;
        Vec3d const direction = shockwavePushDirection(velocity, centre, toVec3d(capsule_centre));
        double const delta = (sweep.impulse / mass).numerical_value_in(mm / s);
        Vec3<ExactSpeed> const pushed_from = agent.live.body.velocity;
        agent.live.body.velocity =
            toExactSpeedVec(toVec3d(agent.live.body.velocity) + direction * delta);
        if (sweep.late_tick.has_value() && sweep.owner_pushes != nullptr &&
            id == part.spawn.owner) {
            sweep.owner_pushes->push_back(LateImpulse{
                id, *sweep.late_tick, Vec3<Speed>{agent.live.body.velocity - pushed_from},
                LateImpulseStage::k_after_step});
        }
        if (!damageLands(part.spawn.owner, part.spawn.owner_team, agent, rules.friendly_fire)) {
            continue;
        }
        auto const demanded =
            static_cast<std::int32_t>(std::llround(bluntHitpoints(sweep.impulse)));
        std::int32_t const shield_before = agent.live.vitals.shield;
        Vec3d const toward_part = centre - toVec3d(capsule_centre);
        FrontalDamage const frontal = applyFrontalDamage(
            agent, demanded, Vec3<double>{toward_part.x, toward_part.y, toward_part.z}, now);
        std::int32_t const removed = frontal.removed;
        if (block_out != nullptr && frontal.absorbed > 0) {
            Vec3<double> const buckler_centre = bucklerCentreMm(agent);
            block_out->push_back(
                BucklerBlockEvent{part.spawn.owner, agent.spawn.agent_id, frontal.absorbed,
                                  Vec3Point<ExactLength>{std::llround(buckler_centre.x) * mm,
                                                         std::llround(buckler_centre.y) * mm,
                                                         std::llround(buckler_centre.z) * mm},
                                  part.spawn.weapon, frontal.dropped});
        }
        if (removed <= 0) continue;
        damage_out.push_back(DamageEvent{
            part.spawn.owner, id, removed, agent.live.body.position, part.live.velocity,
            DamageSource::k_projectile, part.spawn.weapon, FlagDropKind::k_none, false,
            agent.live.vitals.shield < shield_before,
            damageYawToward(Vec3<double>{toward_part.x, toward_part.y, 0.0}), part.spawn.id});
    }
}

/// \brief One sweep's pushes on the free flag rounds (see `applyShockwavePushes`).
void pushFlagRounds(ProjectileState& part, Sweep const& sweep,
                    std::vector<ProjectileState>& projectiles,
                    std::vector<std::size_t> const& order) {
    ShockwaveHits& hits = part.live.shockwave_hits;
    Vec3d const velocity = toVec3d(part.live.velocity);
    for (std::size_t const i : order) {
        if (hits.flag_count >= hits.flags.size()) return;
        ProjectileState& flag = projectiles[i];
        if (projectileBody(flag) != weapon::ProjectileType::k_flag) continue;
        if (flag.live.motion != ProjectileMotion::k_free || flag.live.should_despawn) continue;
        if (listed(hits.flags, hits.flag_count, flag.spawn.id)) continue;
        Vec3d const& flag_velocity = sweep.round_velocities[i];
        Vec3<Length> const base_start = movedBack(
            flagRoundBase(toLengthVec(flag.live.prev_position)), flag_velocity, sweep.back);
        Vec3<Length> const base_end =
            movedBack(flagRoundBase(toLengthVec(flag.live.position)), flag_velocity, sweep.back);
        if (!sweptSphereFlagHit(sweep.start, sweep.end, sweep.radius, base_start, base_end)
                 .has_value()) {
            continue;
        }
        hits.flags[hits.flag_count++] = flag.spawn.id;
        Vec3d const direction =
            shockwavePushDirection(velocity, toVec3d(sweep.end), flagCentreOfMass(base_end));
        flag.live.velocity =
            toExactSpeedVec(toVec3d(flag.live.velocity) +
                            flagPushDelta(sweep.impulse, direction, k_flag_impulse_scale));
    }
}

/// \brief One sweep's pushes on the planted flags (see `applyShockwavePushes`); planted flags
///   are tested where they are, never moved back.
void pushPlantedFlags(ProjectileState& part, Sweep const& sweep, std::span<FlagState const> flags,
                      std::vector<PlantedFlagPush>& planted_out) {
    ShockwaveHits& hits = part.live.shockwave_hits;
    Vec3d const velocity = toVec3d(part.live.velocity);
    for (std::size_t i = 0; i < flags.size(); ++i) {
        if (hits.flag_count >= hits.flags.size()) return;
        FlagState const& flag = flags[i];
        if (flag.live.phase != FlagPhase::k_dropped) continue;
        std::uint64_t const key = flagProjectileId(i, flag.live.launches);
        if (listed(hits.flags, hits.flag_count, key)) continue;
        Vec3<Length> const base = toLengthVec(flag.live.position);
        if (!sweptSphereFlagHit(sweep.start, sweep.end, sweep.radius, base, base).has_value()) {
            continue;
        }
        hits.flags[hits.flag_count++] = key;
        Vec3d const direction =
            shockwavePushDirection(velocity, toVec3d(sweep.end), flagCentreOfMass(base));
        planted_out.push_back(PlantedFlagPush{
            .flag_index = i,
            .velocity_delta = flagPushDelta(sweep.impulse, direction, k_planted_flag_impulse_scale),
            .owner = part.spawn.owner});
    }
}

/// \brief Judges `sweep` of `part` against the agents, the free flag rounds and the planted
///   flags, in that order (see `applyShockwavePushes`).
void judgeSweep(ProjectileState& part, Sweep const& sweep,
                std::vector<ProjectileState>& projectiles, std::vector<PlayerState>& agents,
                std::span<FlagState const> flags, std::vector<std::size_t> const& round_order,
                std::vector<std::size_t> const& agent_order, SessionRules const& rules,
                TickPoint now, std::vector<DamageEvent>& damage_out,
                std::vector<PlantedFlagPush>& planted_out,
                std::vector<BucklerBlockEvent>* block_out) {
    pushAgents(part, sweep, agents, agent_order, rules, now, damage_out, block_out);
    pushFlagRounds(part, sweep, projectiles, round_order);
    pushPlantedFlags(part, sweep, flags, planted_out);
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

void applyShockwavePushes(
    std::vector<ProjectileState>& projectiles, std::vector<PlayerState>& agents,
    std::span<FlagState const> flags, SessionRules const& rules, TickPoint now,
    std::span<LateShockwaveSweep const> late_sweeps, std::span<ShotRecoil const> shot_recoils,
    std::vector<DamageEvent>& damage_out, std::vector<PlantedFlagPush>& planted_out,
    std::vector<BucklerBlockEvent>* block_out, std::span<LateJudgeFrame const> late_frames,
    std::vector<LateImpulse>* late_owner_pushes) {
    std::vector<std::size_t> const round_order =
        orderBy(projectiles, [](ProjectileState const& p) { return p.spawn.id; });
    std::vector<std::size_t> const agent_order =
        orderBy(agents, [](PlayerState const& a) { return a.spawn.agent_id; });
    std::vector<Vec3d> agent_velocities;
    agent_velocities.reserve(agents.size());
    for (PlayerState const& agent : agents) {
        Vec3<ExactSpeed> velocity = agent.live.body.velocity;
        for (ShotRecoil const& recoil : shot_recoils) {
            if (recoil.agent_id == agent.spawn.agent_id)
                velocity = velocity - recoil.velocity_delta;
        }
        agent_velocities.push_back(toVec3d(velocity));
    }
    std::vector<Vec3d> round_velocities;
    round_velocities.reserve(projectiles.size());
    for (ProjectileState const& round : projectiles) {
        round_velocities.push_back(toVec3d(round.live.velocity));
    }
    std::vector<LateShockwaveSweep> own_sweeps;
    for (std::size_t const i : round_order) {
        ProjectileState& part = projectiles[i];
        if (projectileBody(part) != weapon::ProjectileType::k_shockwave) continue;
        own_sweeps.clear();
        for (LateShockwaveSweep const& late : late_sweeps) {
            if (late.round_id == part.spawn.id) own_sweeps.push_back(late);
        }
        std::ranges::stable_sort(own_sweeps, {}, &LateShockwaveSweep::tick);
        for (LateShockwaveSweep const& late : own_sweeps) {
            Sweep const sweep{.start = toLengthVec(late.from),
                              .end = toLengthVec(late.to),
                              .radius = projectileRadius(part, late.tick),
                              .impulse = shockwavePush(part, late.tick),
                              .bounces = late.bounces,
                              .back = mp_units::value_cast<double>(now - late.tick),
                              .agent_velocities = agent_velocities,
                              .round_velocities = round_velocities,
                              .late_tick = late.tick,
                              .frames = late_frames,
                              .owner_pushes = late_owner_pushes};
            judgeSweep(part, sweep, projectiles, agents, flags, round_order, agent_order, rules,
                       now, damage_out, planted_out, block_out);
        }
        if (part.live.motion != ProjectileMotion::k_free || part.live.should_despawn ||
            part.live.left_map_at.has_value()) {
            continue;
        }
        Sweep const sweep{.start = toLengthVec(part.live.prev_position),
                          .end = toLengthVec(part.live.position),
                          .radius = projectileRadius(part, now),
                          .impulse = shockwavePush(part, now),
                          .bounces = part.live.shockwave_hits.bounces,
                          .back = 0.0 * s,
                          .agent_velocities = agent_velocities,
                          .round_velocities = round_velocities};
        judgeSweep(part, sweep, projectiles, agents, flags, round_order, agent_order, rules, now,
                   damage_out, planted_out, block_out);
    }
}

}  // namespace unbound
