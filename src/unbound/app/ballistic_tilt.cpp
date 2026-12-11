/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/ballistic_tilt.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/render/crosshair_weapon.hpp"
#include "unbound/common/types.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

namespace unbound::app {

namespace {

[[nodiscard]] Vec3d toMmDoubles(Vec3Point<ExactLength> const& point) {
    Vec3<Length> const p = toLength(point);
    return Vec3d{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                 p.z.numerical_value_in(mm)};
}

[[nodiscard]] Vec3<double> velocityMmPerSecond(PlayerState const& agent) {
    Vec3<Speed> const v{agent.live.body.velocity};
    return {v.x.numerical_value_in(mm / s), v.y.numerical_value_in(mm / s),
            v.z.numerical_value_in(mm / s)};
}

[[nodiscard]] double distanceMm(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    Vec3d const pa = toMmDoubles(a);
    Vec3d const pb = toMmDoubles(b);
    return std::hypot(pa.x - pb.x, pa.y - pb.y, pa.z - pb.z);
}

[[nodiscard]] std::uint64_t nextProjectileId(PlayerState const& agent) {
    return (agent.spawn.agent_id << 32) | agent.live.projectiles_spawned;
}

[[nodiscard]] BallisticTilt tiltOf(PlayerState const& agent, BallisticLaunch const& launch) {
    return BallisticTilt{agent.spawn.agent_id, toMmDoubles(launch.aim_point), launch.elevation_rad,
                         toMmDoubles(agent.live.body.position), launch.reaches};
}

}  // namespace

std::optional<BallisticLaunch> drawnBallisticLaunch(std::span<PlayerState const> agents,
                                                    GameMap const& map,
                                                    MovementConstraint const& constraint,
                                                    PlayerState const& agent) {
    return ballisticLaunch(agents, map, constraint, agent, agent.live.slots.current,
                           nextProjectileId(agent));
}

std::vector<BallisticTilt> ballisticTilts(std::span<PlayerState const> agents, GameMap const& map,
                                          MovementConstraint const& constraint) {
    std::vector<BallisticTilt> tilts;
    for (PlayerState const& agent : agents) {
        std::optional<BallisticLaunch> const launch =
            drawnBallisticLaunch(agents, map, constraint, agent);
        if (launch.has_value()) tilts.push_back(tiltOf(agent, *launch));
    }
    return tilts;
}

bool BallisticTiltCache::current(TickPoint tick) const {
    return m_tick.has_value() && *m_tick == tick;
}

std::vector<BallisticTilt> const& BallisticTiltCache::tilts() const { return m_tilts; }

std::vector<BallisticTilt> const& BallisticTiltCache::update(TickPoint tick,
                                                             std::span<PlayerState const> agents,
                                                             GameMap const& map,
                                                             MovementConstraint const& constraint) {
    if (current(tick)) return m_tilts;
    std::vector<Solve> solves;
    std::vector<BallisticTilt> tilts;
    for (PlayerState const& agent : agents) {
        std::optional<Vec3Point<ExactLength>> const mark =
            ballisticMark(agents, map, constraint, agent, agent.live.slots.current);
        if (!mark.has_value()) continue;
        weapon::WeaponType const weapon = agent.spawn.loadout.weapons[agent.live.slots.current];
        Vec3<double> const velocity = velocityMmPerSecond(agent);
        auto const previous = std::ranges::find_if(
            m_solves, [&](Solve const& solve) { return solve.agent_id == agent.spawn.agent_id; });
        bool reuse = false;
        if (previous != m_solves.end() && previous->weapon == weapon &&
            distanceMm(*mark, previous->launch.mark) < k_tilt_reuse_mark_mm) {
            Vec3<double> const dv = velocity - previous->velocity_mm_per_s;
            Vec3Point<ExactLength> const muzzle =
                tickStartLaunchBasis(agent, fireLaunchBasis(agent, previous->launch.aim_point,
                                                            nextProjectileId(agent)))
                    .origin;
            reuse = distanceMm(muzzle, previous->launch.muzzle) < k_tilt_reuse_muzzle_mm &&
                    std::hypot(dv.x, dv.y, dv.z) < k_tilt_reuse_velocity_mm_per_s;
        }
        std::optional<BallisticLaunch> const launch =
            reuse ? std::optional{previous->launch}
                  : drawnBallisticLaunch(agents, map, constraint, agent);
        if (!launch.has_value()) continue;
        solves.push_back(Solve{agent.spawn.agent_id, weapon,
                               reuse ? previous->velocity_mm_per_s : velocity, *launch});
        tilts.push_back(tiltOf(agent, *launch));
    }
    m_solves = std::move(solves);
    m_tilts = std::move(tilts);
    m_tick = tick;
    return m_tilts;
}

void BallisticTiltCache::reset() {
    m_tick.reset();
    m_tilts.clear();
    m_solves.clear();
}

std::optional<std::uint64_t> crosshairOwner(FrameScene const& scene) {
    if (scene.follow_active) {
        return scene.follow_first_person ? std::optional{scene.follow_state.spawn.agent_id}
                                         : std::nullopt;
    }
    return scene.ego_has_body ? std::optional{scene.ego.spawn.agent_id} : std::nullopt;
}

std::optional<double> crosshairLaunchElevation(std::span<BallisticTilt const> tilts,
                                               std::optional<std::uint64_t> owner_id) {
    if (!owner_id.has_value()) return std::nullopt;
    for (BallisticTilt const& tilt : tilts) {
        if (tilt.agent_id == *owner_id) return tilt.elevation_rad;
    }
    return std::nullopt;
}

bool crosshairOutOfReach(std::span<BallisticTilt const> tilts,
                         std::optional<std::uint64_t> owner_id) {
    if (!owner_id.has_value()) return false;
    for (BallisticTilt const& tilt : tilts) {
        if (tilt.agent_id == *owner_id) return !tilt.reaches;
    }
    return false;
}

std::optional<double> MaxRangeElevationCache::elevation(weapon::WeaponType weapon) {
    std::optional<std::optional<double>>& slot = m_values[toUnderlying(weapon)];
    if (!slot.has_value()) {
        slot =
            hasBallisticAim(weapon) ? std::optional{levelMaxRangeElevation(weapon)} : std::nullopt;
    }
    return *slot;
}

std::optional<double> crosshairMaxRangeElevation(FrameScene const& scene,
                                                 MaxRangeElevationCache& cache) {
    if (scene.follow_active) {
        if (!scene.follow_first_person) return std::nullopt;
        return cache.elevation(render::crosshairWeapon(scene.follow_state));
    }
    if (!scene.ego_has_body) return std::nullopt;
    return cache.elevation(render::crosshairWeapon(scene.ego));
}

}  // namespace unbound::app
