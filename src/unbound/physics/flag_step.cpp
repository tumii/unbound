#include "src/unbound/physics/flag_step.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

namespace {

Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3Point<ExactLength> toExactLengthPoint(Vec3<Length> const& v) {
    return {static_cast<std::int64_t>(std::llround(v.x.numerical_value_in(mm))) * mm,
            static_cast<std::int64_t>(std::llround(v.y.numerical_value_in(mm))) * mm,
            static_cast<std::int64_t>(std::llround(v.z.numerical_value_in(mm))) * mm};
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
Vec3<ExactLength> flagCentreOffset() {
    double const radius_mm =
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm);
    return Vec3<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0),
                             exactLengthFromMm(std::llround(radius_mm))};
}

/// \brief The pole base of a flag projectile centred at `centre`: `centre` minus
///   `flagCentreOffset()`.
Vec3Point<ExactLength> poleBaseOf(Vec3Point<ExactLength> centre) {
    centre.z = centre.z - flagCentreOffset().z;
    return centre;
}

PlayerState* findAgentMutable(std::vector<PlayerState>& agents, std::uint64_t agent_id) {
    for (PlayerState& agent : agents) {
        if (agent.agent_id == agent_id) return &agent;
    }
    return nullptr;
}

/// \brief Arm release (grab's inverse): restores the arm item of the agent's own arm weapon and
///   clears the borrowed single-item pouch -- shared by a capture, a throw, and every drop.
void releaseFlagArm(PlayerState& agent) {
    agent.arm.item = armItemForWeapon(agent.arm.weapon);
    agent.arm.items_ready = 0;
    agent.arm.refill_remaining_ns = 0 * ns;
}

/// \brief Decays the unheld-return timer of a `k_flying`/`k_dropped` flag and, at 0, returns it
///   home, erasing its flag projectile `projectile_id` from `*projectiles` when it has one.
void decayReturnTimer(FlagState* flag, std::optional<std::uint64_t> projectile_id,
                      std::vector<ProjectileState>* projectiles, NanosecondI64 dt,
                      WorldStepEvents* events_out) {
    flag->return_remaining_ns = std::max<NanosecondI64>(0 * ns, flag->return_remaining_ns - dt);
    if (flag->return_remaining_ns > 0 * ns) return;
    if (projectile_id.has_value()) {
        std::erase_if(*projectiles,
                      [id = *projectile_id](ProjectileState const& p) { return p.id == id; });
    }
    flag->phase = FlagPhase::k_home;
    flag->position = flag->stand;
    flag->velocity = Vec3<ExactSpeed>{};
    flag->return_remaining_ns = 0 * ns;
    if (events_out != nullptr) {
        events_out->flags.push_back(FlagEvent{FlagEventKind::k_returned, 0, flag->team_id, 0});
    }
}

/// \brief Mirrors `k_flying` flag `flag_index` from its projectile, or plants it where that
///   projectile has come to rest, erasing it (see `advanceFlags`); holds the flag when the
///   projectile is missing.
void mirrorFlyingFlag(WorldState* next, std::size_t flag_index, GameMap const& map) {
    FlagState& flag = next->flags[flag_index];
    std::uint64_t const id = flagProjectileId(flag_index, flag.launches);
    auto const it = std::ranges::find_if(next->projectiles,
                                         [id](ProjectileState const& p) { return p.id == id; });
    if (it == next->projectiles.end()) return;
    if (it->motion != ProjectileMotion::k_free) {
        flag.phase = FlagPhase::k_dropped;
        flag.position = poleBaseOf(it->position);
        flag.velocity = Vec3<ExactSpeed>{};
        next->projectiles.erase(it);
        return;
    }
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    double const x_mm = static_cast<double>(toMillimeters(it->position.x));
    double const y_mm = static_cast<double>(toMillimeters(it->position.y));
    double const clamped_x_mm = std::clamp(x_mm, bounds.min_x_mm, bounds.max_x_mm);
    double const clamped_y_mm = std::clamp(y_mm, bounds.min_y_mm, bounds.max_y_mm);
    if (clamped_x_mm != x_mm) {
        it->position.x = exactLengthFromMm(std::llround(clamped_x_mm));
        it->velocity.x = 0 * (mm / s);
    }
    if (clamped_y_mm != y_mm) {
        it->position.y = exactLengthFromMm(std::llround(clamped_y_mm));
        it->velocity.y = 0 * (mm / s);
    }
    flag.position = poleBaseOf(it->position);
    flag.velocity = it->velocity;
}

}  // namespace

void launchFlagProjectile(WorldState* next, std::size_t flag_index,
                          Vec3Point<ExactLength> pole_base, Vec3<ExactSpeed> velocity,
                          std::uint64_t owner, bool keep_return_timer) {
    FlagState& flag = next->flags[flag_index];
    flag.phase = FlagPhase::k_flying;
    flag.holder = 0;
    flag.launches += 1;
    flag.position = pole_base;
    flag.velocity = velocity;
    if (!keep_return_timer) flag.return_remaining_ns = next->flag_return_ns;

    ProjectileState projectile;
    projectile.id = flagProjectileId(flag_index, flag.launches);
    projectile.owner = owner;
    projectile.owner_team = 0;
    projectile.spawn_timestamp = next->tick;
    projectile.position = pole_base + flagCentreOffset();
    projectile.prev_position = projectile.position;
    projectile.velocity = velocity;
    projectile.damage_percent = 0;
    projectile.weapon = weapon::WeaponType::k_flag_throw;
    next->projectiles.push_back(projectile);
}

void advanceFlags(WorldState* next, GameMap const& map, NanosecondI64 dt,
                  WorldStepEvents* events_out) {
    for (std::size_t i = 0; i < next->flags.size(); ++i) {
        FlagState& flag = next->flags[i];
        switch (flag.phase) {
            case FlagPhase::k_home:
                break;
            case FlagPhase::k_carried: {
                PlayerState* holder = findAgentMutable(next->agents, flag.holder);
                if (holder != nullptr && holder->vitals.armor > 0) {
                    flag.position = holder->body.position;
                    break;
                }
                std::uint64_t const old_holder = flag.holder;
                std::uint8_t const flag_team = flag.team_id;
                Vec3Point<ExactLength> const pole_base =
                    holder != nullptr ? holder->body.position : flag.position;
                if (holder != nullptr) releaseFlagArm(*holder);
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
                    mirrored.phase == FlagPhase::k_flying
                        ? std::optional<std::uint64_t>{flagProjectileId(i, mirrored.launches)}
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
        if (p.weapon != weapon::WeaponType::k_flag_throw) return false;
        for (std::size_t i = 0; i < flags.size(); ++i) {
            if (flags[i].phase == FlagPhase::k_flying &&
                p.id == flagProjectileId(i, flags[i].launches)) {
                return false;
            }
        }
        return true;
    });
}

void resolveFlagTouches(WorldState* next, WorldStepEvents* events_out) {
    for (PlayerState& agent : next->agents) {
        if (agent.vitals.armor <= 0 || agent.vitals.spawn_hold_remaining_ns > 0 * ns) continue;
        if (isOvercharged(agent)) continue;
        bool acted = false;

        if (agent.arm.item == ArmItem::k_flag) {
            std::optional<std::size_t> own_index;
            for (std::size_t i = 0; i < next->flags.size(); ++i) {
                if (next->flags[i].team_id == agent.team_id) {
                    own_index = i;
                    break;
                }
            }
            if (own_index.has_value()) {
                FlagState& own = next->flags[*own_index];
                if (own.phase == FlagPhase::k_home && flagTouches(own, agent.body.position)) {
                    std::optional<std::size_t> const carried_index =
                        flagIndexHeldBy(next->flags, agent.agent_id);
                    if (carried_index.has_value()) {
                        FlagState& carried = next->flags[*carried_index];
                        std::uint8_t const carried_team = carried.team_id;
                        carried.phase = FlagPhase::k_home;
                        carried.position = carried.stand;
                        carried.velocity = Vec3<ExactSpeed>{};
                        carried.holder = 0;
                        carried.return_remaining_ns = 0 * ns;
                        releaseFlagArm(agent);
                        if (events_out != nullptr) {
                            events_out->flags.push_back(FlagEvent{FlagEventKind::k_captured,
                                                                  agent.agent_id, carried_team,
                                                                  agent.team_id});
                        }
                        acted = true;
                    }
                }
            }
        }

        if (!acted && armCanHandleFlag(agent.arm.item)) {
            for (FlagState& flag : next->flags) {
                if (flag.team_id == agent.team_id) continue;
                if (flag.phase != FlagPhase::k_home && flag.phase != FlagPhase::k_dropped) {
                    continue;
                }
                if (!flagTouches(flag, agent.body.position)) continue;
                agent.arm.item = ArmItem::k_flag;
                agent.arm.items_ready = 1;
                agent.arm.refill_remaining_ns = 0 * ns;
                agent.arm.charge_ns = 0 * ns;
                agent.arm.cooldown_remaining = 0 * ns;
                flag.phase = FlagPhase::k_carried;
                flag.holder = agent.agent_id;
                flag.position = agent.body.position;
                flag.velocity = Vec3<ExactSpeed>{};
                flag.return_remaining_ns = 0 * ns;
                if (events_out != nullptr) {
                    events_out->flags.push_back(FlagEvent{FlagEventKind::k_grabbed, agent.agent_id,
                                                          flag.team_id, agent.team_id});
                }
                acted = true;
                break;
            }
        }

        if (!acted && armCanHandleFlag(agent.arm.item)) {
            for (FlagState& flag : next->flags) {
                if (flag.team_id != agent.team_id) continue;
                if (flag.phase != FlagPhase::k_dropped) continue;
                if (!flagTouches(flag, agent.body.position)) continue;
                flag.phase = FlagPhase::k_home;
                flag.position = flag.stand;
                flag.velocity = Vec3<ExactSpeed>{};
                flag.return_remaining_ns = 0 * ns;
                if (events_out != nullptr) {
                    events_out->flags.push_back(FlagEvent{FlagEventKind::k_returned, agent.agent_id,
                                                          flag.team_id, agent.team_id});
                }
                acted = true;
                break;
            }
        }
    }
}

void launchFlag(WorldState* next, PlayerState& agent, PlayerInputState const& input,
                WorldStepEvents* events_out) {
    std::optional<std::size_t> const index = flagIndexHeldBy(next->flags, agent.agent_id);
    if (!index.has_value()) {
        releaseFlagArm(agent);
        return;
    }
    Vec3<double> const view_dir = aimDirFromViewAngles(agent);
    Vec3<Length> const origin = throwOrigin(agent, view_dir);
    Vec3<Length> const to_aim = toLengthVec(input.intents.aim_target) - origin;
    Vec3<double> const dir = magnitude(to_aim) < 1.0 * mm ? view_dir : normalized(to_aim);
    Vec3<Speed> const launch_velocity = Vec3<Speed>{agent.body.velocity} + dir * flagThrowSpeed();

    std::uint8_t const flag_team = next->flags[*index].team_id;
    launchFlagProjectile(next, *index, toExactLengthPoint(origin), toExactSpeedVec(launch_velocity),
                         agent.agent_id);
    releaseFlagArm(agent);
    if (events_out != nullptr) {
        events_out->flags.push_back(
            FlagEvent{FlagEventKind::k_thrown, agent.agent_id, flag_team, agent.team_id});
    }
}

void unearthPlantedFlags(WorldState* next, std::vector<ExplosionEvent> const& explosions) {
    if (explosions.empty()) return;
    double const flag_mass_kg =
        weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg);
    double const unearth_threshold_mm_s = k_flag_unearth_min_delta_mm_s.numerical_value_in(mm / s);
    double const unearth_lift_mm_s = k_flag_unearth_min_lift_mm_s.numerical_value_in(mm / s);
    for (std::size_t i = 0; i < next->flags.size(); ++i) {
        FlagState const& flag = next->flags[i];
        if (flag.phase != FlagPhase::k_dropped) continue;
        double const cx = static_cast<double>(toMillimeters(flag.position.x));
        double const cy = static_cast<double>(toMillimeters(flag.position.y));
        double const cz = static_cast<double>(toMillimeters(flag.position.z)) +
                          toMillimetersF64(k_flag_com_height_mm);
        double vx = 0.0;
        double vy = 0.0;
        double vz = 0.0;
        std::optional<std::uint64_t> owner;
        for (ExplosionEvent const& event : explosions) {
            weapon::Explosion const* const blast = extension<weapon::Explosion>(event.weapon);
            if (blast == nullptr) continue;
            double const radius_mm = toMillimetersF64(blast->radius);
            if (radius_mm <= 0.0) continue;
            double const dx = cx - static_cast<double>(toMillimeters(event.position.x));
            double const dy = cy - static_cast<double>(toMillimeters(event.position.y));
            double const dz = cz - static_cast<double>(toMillimeters(event.position.z));
            double const distance_mm = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (distance_mm >= radius_mm) continue;
            double dir_x = 0.0;
            double dir_y = 0.0;
            double dir_z = 1.0;
            if (distance_mm > 1e-6) {
                dir_x = dx / distance_mm;
                dir_y = dy / distance_mm;
                dir_z = dz / distance_mm;
            }
            double const push_speed_mm_s =
                blast->peak_impulse.numerical_value_in(kg * mm / s) *
                (static_cast<double>(blast->push.numerical_value_in(percent)) / 100.0) *
                (1.0 - distance_mm / radius_mm) / flag_mass_kg;
            vx += dir_x * push_speed_mm_s;
            vy += dir_y * push_speed_mm_s;
            vz += dir_z * push_speed_mm_s;
            if (!owner.has_value()) owner = event.owner;
        }
        if (!owner.has_value()) continue;
        double const magnitude_mm_s = std::sqrt(vx * vx + vy * vy + vz * vz);
        if (magnitude_mm_s < unearth_threshold_mm_s || vz < unearth_lift_mm_s) continue;
        launchFlagProjectile(next, i, flag.position, toExactSpeedVecMm(vx, vy, vz), *owner,
                             /*keep_return_timer=*/true);
    }
}

void applyForcedFlagDrops(WorldState* next, std::vector<DamageEvent> const& damage_events,
                          WorldStepEvents* events_out) {
    for (DamageEvent const& event : damage_events) {
        if (event.flag_drop == FlagDropKind::k_none) continue;
        PlayerState* carrier = findAgentMutable(next->agents, event.target_agent);
        if (carrier == nullptr) continue;
        if (carrier->arm.item != ArmItem::k_flag) continue;
        std::optional<std::size_t> const index = flagIndexHeldBy(next->flags, carrier->agent_id);
        if (!index.has_value()) continue;

        double vx = 0.0;
        double vy = 0.0;
        double vz = 0.0;
        if (event.flag_drop == FlagDropKind::k_conc) {
            double const ex = event.velocity.x.numerical_value_in(mm / s);
            double const ey = event.velocity.y.numerical_value_in(mm / s);
            double const ez = event.velocity.z.numerical_value_in(mm / s);
            double const event_speed = std::sqrt(ex * ex + ey * ey + ez * ez);
            double dir_x = 0.0;
            double dir_y = 0.0;
            double dir_z = 1.0;
            if (event_speed > 1e-6) {
                dir_x = ex / event_speed;
                dir_y = ey / event_speed;
                dir_z = ez / event_speed;
            }
            double const conc_speed = static_cast<double>(k_flag_conc_speed_mm_s);
            vx = dir_x * conc_speed + carrier->body.velocity.x.numerical_value_in(mm / s);
            vy = dir_y * conc_speed + carrier->body.velocity.y.numerical_value_in(mm / s);
            vz = dir_z * conc_speed + carrier->body.velocity.z.numerical_value_in(mm / s);
        }

        std::uint64_t const carrier_id = carrier->agent_id;
        std::uint8_t const flag_team = next->flags[*index].team_id;
        launchFlagProjectile(next, *index, carrier->body.position, toExactSpeedVecMm(vx, vy, vz),
                             carrier_id);
        releaseFlagArm(*carrier);
        if (events_out != nullptr) {
            events_out->flags.push_back(
                FlagEvent{FlagEventKind::k_dropped, carrier_id, flag_team, 0});
        }
    }
}

void dropFlagsOfOverchargedCarriers(WorldState* next, WorldStepEvents* events_out) {
    for (PlayerState& agent : next->agents) {
        if (agent.vitals.armor <= 0 || agent.vitals.spawn_hold_remaining_ns > 0 * ns) continue;
        if (agent.arm.item != ArmItem::k_flag) continue;
        if (!isOvercharged(agent)) continue;

        std::optional<std::size_t> const index = flagIndexHeldBy(next->flags, agent.agent_id);
        if (!index.has_value()) {
            releaseFlagArm(agent);
            continue;
        }
        std::uint64_t const carrier_id = agent.agent_id;
        std::uint8_t const flag_team = next->flags[*index].team_id;
        launchFlagProjectile(next, *index, agent.body.position, agent.body.velocity, carrier_id);
        releaseFlagArm(agent);
        if (events_out != nullptr) {
            events_out->flags.push_back(
                FlagEvent{FlagEventKind::k_dropped, carrier_id, flag_team, 0});
        }
    }
}

}  // namespace unbound
