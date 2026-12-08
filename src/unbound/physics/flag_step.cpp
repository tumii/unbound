/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/flag_step.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/explosion_cover.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/flag_line.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {

namespace {

/// \brief Whether the `k_flying` flag `flag_index` of `next` is catchable by agent `agent_id`:
///   true unless `agent_id` owns the flag's projectile and less than
///   `k_flag_owner_catch_grace_ns` passed since its launch; true when no projectile exists.
bool flyingFlagCatchable(WorldState const& next, std::size_t flag_index, std::uint64_t agent_id) {
    std::uint64_t const id = flagProjectileId(flag_index, next.flags[flag_index].live.launches);
    for (ProjectileState const& p : next.projectiles) {
        if (p.spawn.id != id) continue;
        return p.spawn.owner != agent_id ||
               next.tick - p.spawn.spawn_timestamp >= k_flag_owner_catch_grace_ns;
    }
    return true;
}

/// \brief Whether agent `agent_id` of team `team` may take flag `flag_index` of `next` by touch:
///   `flagHandleable` (`k_home`/`k_dropped`), or `k_flying` and `flyingFlagCatchable`.
bool flagTakeable(WorldState const& next, std::size_t flag_index, std::uint8_t team,
                  std::uint64_t agent_id) {
    FlagState const& flag = next.flags[flag_index];
    if (flagHandleable(flag, team)) return true;
    return flag.live.phase == FlagPhase::k_flying &&
           flyingFlagCatchable(next, flag_index, agent_id);
}

/// \brief Erases the projectile of flag `flag_index` from `next->projectiles` if that flag is
///   `k_flying`; otherwise does nothing.
void eraseFlyingFlagProjectile(WorldState* next, std::size_t flag_index) {
    FlagState const& flag = next->flags[flag_index];
    if (flag.live.phase != FlagPhase::k_flying) return;
    std::uint64_t const id = flagProjectileId(flag_index, flag.live.launches);
    std::erase_if(next->projectiles, [id](ProjectileState const& p) { return p.spawn.id == id; });
}

Vec3<ExactSpeed> toExactSpeedVec(Vec3<Speed> const& v) {
    return {static_cast<std::int64_t>(std::llround(v.x.numerical_value_in(mm / s))) * (mm / s),
            static_cast<std::int64_t>(std::llround(v.y.numerical_value_in(mm / s))) * (mm / s),
            static_cast<std::int64_t>(std::llround(v.z.numerical_value_in(mm / s))) * (mm / s)};
}

Vec3<ExactSpeed> toExactSpeedVecMm(double x_mm_s, double y_mm_s, double z_mm_s) {
    return Vec3<ExactSpeed>{static_cast<std::int64_t>(std::llround(x_mm_s)) * (mm / s),
                            static_cast<std::int64_t>(std::llround(y_mm_s)) * (mm / s),
                            static_cast<std::int64_t>(std::llround(z_mm_s)) * (mm / s)};
}

/// \brief The flag body's radius as the exact offset from the pole base to the projectile centre,
///   rounded to mm.
// ISSUE 26-09-15-08 Flag step/blast tests and duplicated pole offset
Vec3<ExactLength> flagCentreOffset() {
    double const radius_mm =
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm);
    return Vec3<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0),
                             exactLengthFromMm(std::llround(radius_mm))};
}

PlayerState* findAgentMutable(std::vector<PlayerState>& agents, std::uint64_t agent_id) {
    for (PlayerState& agent : agents) {
        if (agent.spawn.agent_id == agent_id) return &agent;
    }
    return nullptr;
}

/// \brief Arm release (grab's inverse): restores the arm item of the agent's own arm weapon and
///   clears the borrowed single-item pouch -- shared by a capture, a throw, and every drop.
void releaseFlagArm(PlayerState& agent) {
    agent.live.arm.item = armItemForWeapon(agent.spawn.arm_weapon);
    agent.live.arm.items_ready = 0;
    agent.live.arm.refill_remaining_ns = 0 * ns;
}

/// \brief Decays the unheld-return timer of a `k_flying`/`k_dropped` flag and, at 0, returns it
///   home, erasing its flag projectile `projectile_id` from `*projectiles` when it has one.
void decayReturnTimer(FlagState* flag, std::optional<std::uint64_t> projectile_id,
                      std::vector<ProjectileState>* projectiles, NanosecondI64 dt,
                      WorldStepEvents* events_out) {
    flag->live.return_remaining_ns =
        std::max<NanosecondI64>(0 * ns, flag->live.return_remaining_ns - dt);
    if (flag->live.return_remaining_ns > 0 * ns) return;
    if (projectile_id.has_value()) {
        std::erase_if(*projectiles,
                      [id = *projectile_id](ProjectileState const& p) { return p.spawn.id == id; });
    }
    flag->live.phase = FlagPhase::k_home;
    flag->live.position = flag->spawn.stand;
    flag->live.velocity = Vec3<ExactSpeed>{};
    flag->live.return_remaining_ns = 0 * ns;
    if (events_out != nullptr) {
        events_out->flags.push_back(FlagEvent{FlagEventKind::k_returned, 0, flag->spawn.team_id, 0,
                                              FlagEventOrigin::k_timer});
    }
}

/// \brief A rest normal on the `k_attach_normal_scale` grid: each component rounded to the
///   nearest multiple of `1 / k_attach_normal_scale`; the zero vector gives `(0, 0, 1)`.
Vec3<double> storedPlantNormal(Vec3<double> const& rest_normal) {
    if (rest_normal.x == 0.0 && rest_normal.y == 0.0 && rest_normal.z == 0.0)
        return Vec3<double>{0.0, 0.0, 1.0};
    auto const snap = [](double c) {
        return std::round(c * k_attach_normal_scale) / k_attach_normal_scale;
    };
    return Vec3<double>{snap(rest_normal.x), snap(rest_normal.y), snap(rest_normal.z)};
}

/// \brief Mirrors `k_flying` flag `flag_index` from its projectile, or plants it where that
///   projectile has come to rest, erasing it (see `advanceFlags`); holds the flag when the
///   projectile is missing.
void mirrorFlyingFlag(WorldState* next, std::size_t flag_index, GameMap const& map) {
    FlagState& flag = next->flags[flag_index];
    std::uint64_t const id = flagProjectileId(flag_index, flag.live.launches);
    auto const it = std::ranges::find_if(
        next->projectiles, [id](ProjectileState const& p) { return p.spawn.id == id; });
    if (it == next->projectiles.end()) return;
    if (it->live.motion != ProjectileMotion::k_free) {
        flag.live.phase = FlagPhase::k_dropped;
        flag.live.position = flagPoleBaseOf(it->live.position);
        flag.live.velocity = Vec3<ExactSpeed>{};
        flag.live.plant_normal = storedPlantNormal(it->scratch.rest_normal);
        next->projectiles.erase(it);
        return;
    }
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    double const x_mm = static_cast<double>(toMillimeters(it->live.position.x));
    double const y_mm = static_cast<double>(toMillimeters(it->live.position.y));
    if (bounds.shape == PlayBoundsShape::k_circle) {
        BoundsPointMm const clamped = clampToBounds(bounds, x_mm, y_mm);
        if (clamped.x_mm != x_mm || clamped.y_mm != y_mm) {
            BoundsPointMm const inside = clampToBoundsWholeMm(bounds, x_mm, y_mm);
            it->live.position.x = exactLengthFromMm(std::llround(inside.x_mm));
            it->live.position.y = exactLengthFromMm(std::llround(inside.y_mm));
            double const outward_x = (clamped.x_mm - bounds.center_x_mm) / bounds.radius_mm;
            double const outward_y = (clamped.y_mm - bounds.center_y_mm) / bounds.radius_mm;
            double const vx = static_cast<double>(it->live.velocity.x.numerical_value_in(mm / s));
            double const vy = static_cast<double>(it->live.velocity.y.numerical_value_in(mm / s));
            double const outward_speed = std::max(0.0, vx * outward_x + vy * outward_y);
            it->live.velocity.x =
                static_cast<std::int64_t>(std::llround(vx - outward_speed * outward_x)) * (mm / s);
            it->live.velocity.y =
                static_cast<std::int64_t>(std::llround(vy - outward_speed * outward_y)) * (mm / s);
        }
    } else {
        double const clamped_x_mm = std::clamp(x_mm, bounds.min_x_mm, bounds.max_x_mm);
        double const clamped_y_mm = std::clamp(y_mm, bounds.min_y_mm, bounds.max_y_mm);
        if (clamped_x_mm != x_mm) {
            it->live.position.x = exactLengthFromMm(std::llround(clamped_x_mm));
            it->live.velocity.x = 0 * (mm / s);
        }
        if (clamped_y_mm != y_mm) {
            it->live.position.y = exactLengthFromMm(std::llround(clamped_y_mm));
            it->live.velocity.y = 0 * (mm / s);
        }
    }
    flag.live.position = flagPoleBaseOf(it->live.position);
    flag.live.velocity = it->live.velocity;
}

}  // namespace

void launchFlagProjectile(WorldState* next, std::size_t flag_index,
                          Vec3Point<ExactLength> pole_base, Vec3<ExactSpeed> velocity,
                          std::uint64_t owner, bool keep_return_timer) {
    FlagState& flag = next->flags[flag_index];
    flag.live.phase = FlagPhase::k_flying;
    flag.live.holder = 0;
    flag.live.launches += 1;
    flag.live.position = pole_base;
    flag.live.velocity = velocity;
    if (!keep_return_timer) flag.live.return_remaining_ns = next->rules.flag_return_ns;

    next->projectiles.push_back(flagProjectileFromState(*next, flag_index, owner));
}

ProjectileState flagProjectileFromState(WorldState const& world, std::size_t flag_index,
                                        std::uint64_t owner) {
    FlagLive const& flag = world.flags[flag_index].live;
    ProjectileState projectile;
    projectile.spawn.id = flagProjectileId(flag_index, flag.launches);
    projectile.spawn.owner = owner;
    projectile.spawn.owner_team = 0;
    projectile.spawn.spawn_timestamp = world.tick;
    projectile.live.position = flag.position + flagCentreOffset();
    projectile.live.prev_position = projectile.live.position;
    projectile.spawn.origin = projectile.live.position;
    projectile.live.velocity = flag.velocity;
    projectile.spawn.weapon = weapon::WeaponType::k_flag_throw;
    return projectile;
}

void advanceFlags(WorldState* next, GameMap const& map, NanosecondI64 dt,
                  WorldStepEvents* events_out) {
    for (std::size_t i = 0; i < next->flags.size(); ++i) {
        FlagState& flag = next->flags[i];
        switch (flag.live.phase) {
            case FlagPhase::k_home:
                break;
            case FlagPhase::k_carried: {
                PlayerState* holder = findAgentMutable(next->agents, flag.live.holder);
                bool const holds_flag =
                    holder != nullptr && holder->live.arm.item == ArmItem::k_flag;
                if (holds_flag && holder->live.vitals.armor > 0) {
                    flag.live.position = holder->live.body.position;
                    break;
                }
                std::uint64_t const old_holder = flag.live.holder;
                std::uint8_t const flag_team = flag.spawn.team_id;
                Vec3Point<ExactLength> const pole_base =
                    holder != nullptr && holder->live.vitals.armor <= 0 ? holder->live.body.position
                                                                        : flag.live.position;
                if (holds_flag) releaseFlagArm(*holder);
                launchFlagProjectile(next, i, pole_base, Vec3<ExactSpeed>{}, old_holder);
                if (events_out != nullptr) {
                    events_out->flags.push_back(
                        FlagEvent{FlagEventKind::k_dropped, old_holder, flag_team, 0});
                }
                break;
            }
            case FlagPhase::k_flying: {
                mirrorFlyingFlag(next, i, map);
                FlagState& mirrored = next->flags[i];
                std::optional<std::uint64_t> const projectile_id =
                    mirrored.live.phase == FlagPhase::k_flying
                        ? std::optional<std::uint64_t>{flagProjectileId(i, mirrored.live.launches)}
                        : std::nullopt;
                decayReturnTimer(&mirrored, projectile_id, &next->projectiles, dt, events_out);
                break;
            }
            case FlagPhase::k_dropped:
                decayReturnTimer(&flag, std::nullopt, &next->projectiles, dt, events_out);
                break;
        }
    }
    std::vector<FlagState> const& flags = next->flags;
    std::erase_if(next->projectiles, [&flags](ProjectileState const& p) {
        if (p.spawn.weapon != weapon::WeaponType::k_flag_throw) return false;
        for (std::size_t i = 0; i < flags.size(); ++i) {
            if (flags[i].live.phase == FlagPhase::k_flying &&
                p.spawn.id == flagProjectileId(i, flags[i].live.launches)) {
                return false;
            }
        }
        return true;
    });
}

void resolveFlagTouches(GameMap const& map, WorldState* next, WorldStepEvents* events_out) {
    for (PlayerState& agent : next->agents) {
        if (agent.live.vitals.armor <= 0 || agent.live.vitals.spawn_hold_remaining_ns > 0 * ns)
            continue;
        if (isOvercharged(agent)) continue;
        bool acted = false;

        if (agent.live.arm.item == ArmItem::k_flag) {
            std::optional<std::size_t> own_index;
            for (std::size_t i = 0; i < next->flags.size(); ++i) {
                if (flagIsOwn(next->flags[i], agent.spawn.team_id)) {
                    own_index = i;
                    break;
                }
            }
            if (own_index.has_value()) {
                FlagState& own = next->flags[*own_index];
                if (own.live.phase == FlagPhase::k_home &&
                    flagTouches(own, agent.live.body.position) &&
                    flagLineClear(map, agent, own.live.position)) {
                    std::optional<std::size_t> const carried_index =
                        flagIndexHeldBy(next->flags, agent.spawn.agent_id);
                    if (carried_index.has_value()) {
                        FlagState& carried = next->flags[*carried_index];
                        std::uint8_t const carried_team = carried.spawn.team_id;
                        carried.live.phase = FlagPhase::k_home;
                        carried.live.position = carried.spawn.stand;
                        carried.live.velocity = Vec3<ExactSpeed>{};
                        carried.live.holder = 0;
                        carried.live.return_remaining_ns = 0 * ns;
                        releaseFlagArm(agent);
                        if (events_out != nullptr) {
                            events_out->flags.push_back(
                                FlagEvent{FlagEventKind::k_captured, agent.spawn.agent_id,
                                          carried_team, agent.spawn.team_id});
                        }
                        acted = true;
                    }
                }
            }
        }

        if (!acted && armCanHandleFlag(agent.live.arm.item)) {
            for (std::size_t flag_index = 0; flag_index < next->flags.size(); ++flag_index) {
                FlagState& flag = next->flags[flag_index];
                if (flagIsOwn(flag, agent.spawn.team_id)) continue;
                if (!flagTakeable(*next, flag_index, agent.spawn.team_id, agent.spawn.agent_id))
                    continue;
                if (!flagTouches(flag, agent.live.body.position) ||
                    !flagLineClear(map, agent, flag.live.position))
                    continue;
                FlagEventOrigin const origin =
                    flag.live.phase == FlagPhase::k_home     ? FlagEventOrigin::k_stand
                    : flag.live.phase == FlagPhase::k_flying ? FlagEventOrigin::k_air
                                                             : FlagEventOrigin::k_ground;
                eraseFlyingFlagProjectile(next, flag_index);
                if (events_out != nullptr) {
                    events_out->flag_presentation.push_back(FlagPresentationSample{
                        static_cast<std::uint32_t>(flag_index), flag.live.position});
                }
                agent.live.arm.item = ArmItem::k_flag;
                agent.live.arm.items_ready = 1;
                agent.live.arm.refill_remaining_ns = 0 * ns;
                agent.live.arm.charge_ns = 0 * ns;
                agent.live.arm.cooldown_remaining = 0 * ns;
                flag.live.phase = FlagPhase::k_carried;
                flag.live.holder = agent.spawn.agent_id;
                flag.live.position = agent.live.body.position;
                flag.live.velocity = Vec3<ExactSpeed>{};
                flag.live.return_remaining_ns = 0 * ns;
                if (events_out != nullptr) {
                    events_out->flags.push_back(FlagEvent{FlagEventKind::k_grabbed,
                                                          agent.spawn.agent_id, flag.spawn.team_id,
                                                          agent.spawn.team_id, origin});
                }
                acted = true;
                break;
            }
        }

        if (!acted && armCanHandleFlag(agent.live.arm.item)) {
            for (std::size_t flag_index = 0; flag_index < next->flags.size(); ++flag_index) {
                FlagState& flag = next->flags[flag_index];
                if (!flagIsOwn(flag, agent.spawn.team_id)) continue;
                if (!flagTakeable(*next, flag_index, agent.spawn.team_id, agent.spawn.agent_id))
                    continue;
                if (!flagTouches(flag, agent.live.body.position) ||
                    !flagLineClear(map, agent, flag.live.position))
                    continue;
                FlagEventOrigin const origin = flag.live.phase == FlagPhase::k_flying
                                                   ? FlagEventOrigin::k_air
                                                   : FlagEventOrigin::k_ground;
                eraseFlyingFlagProjectile(next, flag_index);
                flag.live.phase = FlagPhase::k_home;
                flag.live.position = flag.spawn.stand;
                flag.live.velocity = Vec3<ExactSpeed>{};
                flag.live.return_remaining_ns = 0 * ns;
                if (events_out != nullptr) {
                    events_out->flags.push_back(FlagEvent{FlagEventKind::k_returned,
                                                          agent.spawn.agent_id, flag.spawn.team_id,
                                                          agent.spawn.team_id, origin});
                }
                acted = true;
                break;
            }
        }
    }
}

void launchFlag(WorldState* next, PlayerState& agent, LaunchBasis const& basis,
                WorldStepEvents* events_out) {
    std::optional<std::size_t> const index = flagIndexHeldBy(next->flags, agent.spawn.agent_id);
    if (!index.has_value()) {
        releaseFlagArm(agent);
        return;
    }
    Vec3<double> const dir = basisViewAimDirection(basis);
    Vec3<Speed> const launch_velocity =
        Vec3<Speed>{basis.shooter_velocity} + dir * flagThrowSpeed();

    std::uint8_t const flag_team = next->flags[*index].spawn.team_id;
    launchFlagProjectile(next, *index, basis.origin, toExactSpeedVec(launch_velocity),
                         agent.spawn.agent_id);
    releaseFlagArm(agent);
    if (events_out != nullptr) {
        events_out->flags.push_back(FlagEvent{FlagEventKind::k_thrown, agent.spawn.agent_id,
                                              flag_team, agent.spawn.team_id});
    }
}

std::optional<Vec3<ExactSpeed>> plantedFlagLaunchVelocity(Vec3d const& push_mm_s,
                                                          Vec3<double> const& plant_normal) {
    Vec3<ExactSpeed> const v = toExactSpeedVecMm(push_mm_s.x, push_mm_s.y, push_mm_s.z);
    double const vx = static_cast<double>(v.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(v.y.numerical_value_in(mm / s));
    double const vz = static_cast<double>(v.z.numerical_value_in(mm / s));
    double const v_length = std::sqrt(vx * vx + vy * vy + vz * vz);
    if (v_length <= 0.0) return std::nullopt;
    double const n_length = magnitude(plant_normal);
    double const along_normal =
        (vx * plant_normal.x + vy * plant_normal.y + vz * plant_normal.z) / n_length;
    double const min_elevation_rad =
        static_cast<double>(k_flag_unearth_min_elevation.numerical_value_in(deg)) *
        std::numbers::pi / 180.0;
    if (along_normal <= v_length * std::sin(min_elevation_rad)) return std::nullopt;
    return v;
}

void unearthPlantedFlags(WorldState* next, std::vector<ExplosionEvent> const& explosions,
                         std::span<PlantedFlagPush const> shockwave_pushes,
                         GameMap const* cover_map) {
    if (explosions.empty() && shockwave_pushes.empty()) return;
    for (std::size_t i = 0; i < next->flags.size(); ++i) {
        FlagState const& flag = next->flags[i];
        if (flag.live.phase != FlagPhase::k_dropped) continue;
        Vec3<Length> const base{flag.live.position.x, flag.live.position.y, flag.live.position.z};
        Vec3d sum{};
        std::optional<std::uint64_t> owner;
        for (ExplosionEvent const& event : explosions) {
            weapon::Explosion const* const blast = extension<weapon::Explosion>(event.weapon);
            if (blast == nullptr || blast->radius <= 0.0 * mm) continue;
            Vec3<Length> const centre{event.position.x, event.position.y, event.position.z};
            if (magnitude(nearestFlagPoint(base, centre) - centre) >= blast->radius) continue;
            Explosion explosion;
            explosion.position = event.position;
            explosion.source_weapon = event.weapon;
            double const coverage = cover_map != nullptr
                                        ? blastCoverage(*cover_map,
                                                        Vec3<double>{toMillimetersF64(centre.x),
                                                                     toMillimetersF64(centre.y),
                                                                     toMillimetersF64(centre.z)},
                                                        flagCoverColumn(base))
                                        : 1.0;
            if (coverage <= 0.0) continue;
            sum = sum +
                  plantedFlagBlastVelocityDelta(explosion, blast->peak_impulse, base) * coverage;
            if (!owner.has_value()) owner = event.owner;
        }
        for (PlantedFlagPush const& push : shockwave_pushes) {
            if (push.flag_index != i) continue;
            sum = sum + push.velocity_delta;
            if (!owner.has_value()) owner = push.owner;
        }
        if (!owner.has_value()) continue;
        std::optional<Vec3<ExactSpeed>> const launch =
            plantedFlagLaunchVelocity(sum, flag.live.plant_normal);
        if (!launch.has_value()) continue;
        launchFlagProjectile(next, i, flag.live.position, *launch, *owner,
                             /*keep_return_timer=*/true);
    }
}

void applyForcedFlagDrops(WorldState* next, std::span<PlayerState const> prev_agents,
                          std::vector<DamageEvent> const& damage_events,
                          WorldStepEvents* events_out) {
    for (DamageEvent const& event : damage_events) {
        if (event.flag_drop == FlagDropKind::k_none) continue;
        PlayerState* carrier = findAgentMutable(next->agents, event.target_agent);
        if (carrier == nullptr) continue;
        if (carrier->live.arm.item != ArmItem::k_flag) continue;
        std::optional<std::size_t> const index =
            flagIndexHeldBy(next->flags, carrier->spawn.agent_id);
        if (!index.has_value()) continue;

        double vx = 0.0;
        double vy = 0.0;
        double vz = 0.0;
        if (event.flag_drop == FlagDropKind::k_conc) {
            double hx = event.velocity.x.numerical_value_in(mm / s);
            double hy = event.velocity.y.numerical_value_in(mm / s);
            double const horizontal = std::sqrt(hx * hx + hy * hy);
            if (horizontal >= 1.0) {
                hx /= horizontal;
                hy /= horizontal;
            } else {
                double const yaw = yawFromQuantum(carrier->live.look.view_yaw);
                hx = std::cos(yaw);
                hy = std::sin(yaw);
            }
            Vec3<ExactSpeed> v0 = carrier->live.body.velocity;
            for (PlayerState const& prev : prev_agents) {
                if (prev.spawn.agent_id == carrier->spawn.agent_id) {
                    v0 = prev.live.body.velocity;
                    break;
                }
            }
            double const elevation = k_flag_conc_elevation_deg * std::numbers::pi_v<double> / 180.0;
            double const conc_speed = static_cast<double>(k_flag_conc_speed_mm_s);
            vx = v0.x.numerical_value_in(mm / s) + conc_speed * std::cos(elevation) * hx;
            vy = v0.y.numerical_value_in(mm / s) + conc_speed * std::cos(elevation) * hy;
            vz = v0.z.numerical_value_in(mm / s) + conc_speed * std::sin(elevation);
        }

        std::uint64_t const carrier_id = carrier->spawn.agent_id;
        std::uint8_t const flag_team = next->flags[*index].spawn.team_id;
        launchFlagProjectile(next, *index, carrier->live.body.position,
                             toExactSpeedVecMm(vx, vy, vz), carrier_id);
        releaseFlagArm(*carrier);
        if (events_out != nullptr) {
            events_out->flags.push_back(
                FlagEvent{FlagEventKind::k_dropped, carrier_id, flag_team, 0});
        }
    }
}

void dropFlagsOfOverchargedCarriers(WorldState* next, WorldStepEvents* events_out) {
    for (PlayerState& agent : next->agents) {
        if (agent.live.vitals.armor <= 0 || agent.live.vitals.spawn_hold_remaining_ns > 0 * ns)
            continue;
        if (agent.live.arm.item != ArmItem::k_flag) continue;
        if (!isOvercharged(agent)) continue;

        std::optional<std::size_t> const index = flagIndexHeldBy(next->flags, agent.spawn.agent_id);
        if (!index.has_value()) {
            releaseFlagArm(agent);
            continue;
        }
        std::uint64_t const carrier_id = agent.spawn.agent_id;
        std::uint8_t const flag_team = next->flags[*index].spawn.team_id;
        launchFlagProjectile(next, *index, agent.live.body.position, agent.live.body.velocity,
                             carrier_id);
        releaseFlagArm(agent);
        if (events_out != nullptr) {
            events_out->flags.push_back(
                FlagEvent{FlagEventKind::k_dropped, carrier_id, flag_team, 0});
        }
    }
}

}  // namespace unbound
