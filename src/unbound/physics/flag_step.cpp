#include "src/unbound/physics/flag_step.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"

namespace unbound {

namespace {

// State<->math boundary conversions -- same local per-TU copy convention as projectile.cpp/
// world_step.cpp/deployable_step.cpp's own.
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

Vec3Point<ExactLength> toExactPointMm(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

Vec3<ExactSpeed> toExactSpeedVecMm(double x_mm_s, double y_mm_s, double z_mm_s) {
    return Vec3<ExactSpeed>{static_cast<std::int64_t>(std::llround(x_mm_s)) * (mm / s),
                            static_cast<std::int64_t>(std::llround(y_mm_s)) * (mm / s),
                            static_cast<std::int64_t>(std::llround(z_mm_s)) * (mm / s)};
}

PlayerState* findAgentMutable(std::vector<PlayerState>& agents, std::uint64_t agent_id) {
    for (PlayerState& agent : agents) {
        if (agent.agent_id == agent_id) return &agent;
    }
    return nullptr;
}

// Arm release (grab's inverse): restores the arm item of the agent's own arm weapon and clears the
// borrowed single-item pouch -- shared by a capture, a throw, and a holder's death/disappearance.
void releaseFlagArm(PlayerState& agent) {
    agent.arm_item = armItemForWeapon(agent.arm_weapon);
    agent.grenades_ready = 0;
    agent.grenade_reload_remaining_ns = 0 * ns;
}

// Falls the flag under gravity plus quadratic air drag (a = -g*z_hat - c *
// |v| * v, semi-implicit Euler: velocity first, then position) for one tick, clamps x/y into the
// play bounds (zeroing a clamped axis's velocity), and settles it to k_dropped the first tick its
// pole base is at or below the ground found by a downward clearanceAlong probe from above it --
// sticking the landing (PLAN-flag-physics-2): all velocity is zeroed, not just vz.
void stepFlyingFlag(FlagState* flag, GameMap const& map, double dt_seconds) {
    double const vx0 = flag->velocity.x.numerical_value_in(mm / s);
    double const vy0 = flag->velocity.y.numerical_value_in(mm / s);
    double const vz0 = flag->velocity.z.numerical_value_in(mm / s);
    double const speed0 = std::sqrt(vx0 * vx0 + vy0 * vy0 + vz0 * vz0);
    double const drag_coeff =
        (weapon::describe(weapon::ProjectileType::k_flag).air_drag * (1.0 * mm))
            .numerical_value_in(mp_units::one);
    double const gravity_mm_s2 = k_gravity.numerical_value_in(mm / (s * s));

    double vx = vx0 - drag_coeff * speed0 * vx0 * dt_seconds;
    double vy = vy0 - drag_coeff * speed0 * vy0 * dt_seconds;
    double vz = vz0 - (gravity_mm_s2 + drag_coeff * speed0 * vz0) * dt_seconds;

    double const x_mm = static_cast<double>(toMillimeters(flag->position.x)) + vx * dt_seconds;
    double const y_mm = static_cast<double>(toMillimeters(flag->position.y)) + vy * dt_seconds;
    double z_mm = static_cast<double>(toMillimeters(flag->position.z)) + vz * dt_seconds;

    PlayBoundsMm const bounds = effectivePlayBounds(map);
    double clamped_x = x_mm;
    double clamped_y = y_mm;
    if (clamped_x < bounds.min_x_mm) {
        clamped_x = bounds.min_x_mm;
        vx = 0.0;
    } else if (clamped_x > bounds.max_x_mm) {
        clamped_x = bounds.max_x_mm;
        vx = 0.0;
    }
    if (clamped_y < bounds.min_y_mm) {
        clamped_y = bounds.min_y_mm;
        vy = 0.0;
    } else if (clamped_y > bounds.max_y_mm) {
        clamped_y = bounds.max_y_mm;
        vy = 0.0;
    }

    Vec3<double> const probe_start{clamped_x, clamped_y,
                                   z_mm + toMillimetersF64(k_flag_ground_probe_up_mm)};
    ClearanceHit const hit = clearanceAlong(map, probe_start, Vec3<double>{0.0, 0.0, -1.0},
                                            toMillimetersF64(k_flag_ground_probe_range_mm),
                                            toMillimetersF64(k_flag_ground_probe_step_mm), 0.0);
    FlagPhase phase = FlagPhase::k_flying;
    if (hit.hit) {
        double const ground_z = probe_start.z - hit.distance_mm;
        if (z_mm <= ground_z) {
            z_mm = ground_z;
            vx = 0.0;
            vy = 0.0;
            vz = 0.0;
            phase = FlagPhase::k_dropped;
        }
    }

    flag->position = toExactPointMm(clamped_x, clamped_y, z_mm);
    flag->velocity = toExactSpeedVecMm(vx, vy, vz);
    flag->phase = phase;
}

// Whether the swept segment from -> to (a projectile's own prev_position -> position this tick)
// ever enters flag's grab cylinder (flagTouches's own thresholds), sampled at
// chooseSweepSubstepCount linear substeps -- the same tunneling-avoidance technique
// sweptSphereCapsuleOverlap uses for a fast-moving sphere against an agent capsule, reused here
// treating the projectile as a moving point (flagTouches's own contract: it never inflates by the
// TOUCHING side's own radius either). Writes the earliest such substep's fraction (in [0, 1]) to
// *hit_t on a hit; from == to degenerates to substep 0, i.e. a single flagTouches(flag, from)
// check.
bool flagSweptTouches(FlagState const& flag, Vec3Point<ExactLength> const& from,
                      Vec3Point<ExactLength> const& to, double* hit_t) {
    Vec3<Length> const start = toLengthVec(from);
    Vec3<Length> const end = toLengthVec(to);
    int const substeps = chooseSweepSubstepCount(magnitude(end - start), k_flag_grab_radius_mm);
    for (int i = 0; i <= substeps; ++i) {
        double const t = substeps > 0 ? static_cast<double>(i) / substeps : 0.0;
        Vec3<Length> const sample = start + (end - start) * t;
        if (flagTouches(flag, toExactLengthPoint(sample))) {
            *hit_t = t;
            return true;
        }
    }
    return false;
}

// Shared by the k_flying/k_dropped cases: decays the unheld-return timer and, at 0, returns the
// flag home.
void decayReturnTimer(FlagState* flag, NanosecondI64 dt, WorldStepEvents* events_out) {
    flag->return_remaining_ns = std::max<NanosecondI64>(0 * ns, flag->return_remaining_ns - dt);
    if (flag->return_remaining_ns > 0 * ns) return;
    flag->phase = FlagPhase::k_home;
    flag->position = flag->stand;
    flag->velocity = Vec3<ExactSpeed>{};
    flag->return_remaining_ns = 0 * ns;
    if (events_out != nullptr) {
        events_out->flags.push_back(FlagEvent{FlagEventKind::k_returned, 0, flag->team_id, 0});
    }
}

}  // namespace

void advanceFlags(WorldState* next, GameMap const& map, NanosecondI64 dt,
                  WorldStepEvents* events_out) {
    double const dt_seconds = static_cast<double>(toNanos(dt)) * 1e-9;
    for (FlagState& flag : next->flags) {
        switch (flag.phase) {
            case FlagPhase::k_home:
                break;
            case FlagPhase::k_carried: {
                PlayerState* holder = findAgentMutable(next->agents, flag.holder);
                if (holder != nullptr && holder->armor > 0) {
                    flag.position = holder->position;
                    break;
                }
                std::uint64_t const old_holder = flag.holder;
                if (holder != nullptr) releaseFlagArm(*holder);
                flag.phase = FlagPhase::k_flying;
                flag.velocity = Vec3<ExactSpeed>{};
                flag.holder = 0;
                flag.return_remaining_ns = next->flag_return_ns;
                if (events_out != nullptr) {
                    events_out->flags.push_back(
                        FlagEvent{FlagEventKind::k_dropped, old_holder, flag.team_id, 0});
                }
                break;
            }
            case FlagPhase::k_flying:
                stepFlyingFlag(&flag, map, dt_seconds);
                decayReturnTimer(&flag, dt, events_out);
                break;
            case FlagPhase::k_dropped:
                // Planted: no slide, no ground re-probe -- only the return timer moves.
                decayReturnTimer(&flag, dt, events_out);
                break;
        }
    }
}

void resolveFlagTouches(WorldState* next, WorldStepEvents* events_out) {
    for (PlayerState& agent : next->agents) {
        if (agent.armor <= 0 || agent.spawn_hold_remaining_ns > 0 * ns) continue;
        if (isOvercharged(agent)) continue;
        bool acted = false;

        if (agent.arm_item == ArmItem::k_flag) {
            std::optional<std::size_t> own_index;
            for (std::size_t i = 0; i < next->flags.size(); ++i) {
                if (next->flags[i].team_id == agent.team_id) {
                    own_index = i;
                    break;
                }
            }
            if (own_index.has_value()) {
                FlagState& own = next->flags[*own_index];
                if (own.phase == FlagPhase::k_home && flagTouches(own, agent.position)) {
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

        if (!acted && armCanHandleFlag(agent.arm_item)) {
            for (FlagState& flag : next->flags) {
                if (flag.team_id == agent.team_id) continue;
                if (flag.phase != FlagPhase::k_home && flag.phase != FlagPhase::k_dropped) {
                    continue;
                }
                if (!flagTouches(flag, agent.position)) continue;
                agent.arm_item = ArmItem::k_flag;
                agent.grenades_ready = 1;
                agent.grenade_reload_remaining_ns = 0 * ns;
                agent.arm_charge_ns = 0 * ns;
                agent.arm_cooldown_remaining = 0 * ns;
                flag.phase = FlagPhase::k_carried;
                flag.holder = agent.agent_id;
                flag.position = agent.position;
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

        if (!acted && armCanHandleFlag(agent.arm_item)) {
            for (FlagState& flag : next->flags) {
                if (flag.team_id != agent.team_id) continue;
                if (flag.phase != FlagPhase::k_dropped) continue;
                if (!flagTouches(flag, agent.position)) continue;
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
    FlagState& flag = next->flags[*index];
    Vec3<double> const view_dir = aimDirFromViewAngles(agent);
    Vec3<Length> const origin = throwOrigin(agent, view_dir);
    Vec3<Length> const to_aim = toLengthVec(input.aim_target) - origin;
    Vec3<double> const dir = magnitude(to_aim) < 1.0 * mm ? view_dir : normalized(to_aim);
    Vec3<Speed> const launch_velocity = Vec3<Speed>{agent.velocity} + dir * flagThrowSpeed();

    flag.position = toExactLengthPoint(origin);
    flag.velocity = toExactSpeedVec(launch_velocity);
    flag.phase = FlagPhase::k_flying;
    flag.holder = 0;
    flag.return_remaining_ns = next->flag_return_ns;
    releaseFlagArm(agent);
    if (events_out != nullptr) {
        events_out->flags.push_back(
            FlagEvent{FlagEventKind::k_thrown, agent.agent_id, flag.team_id, agent.team_id});
    }
}

void resolveProjectileFlagHits(std::vector<ProjectileState>* projectiles,
                               std::vector<FlagState> const& flags,
                               std::vector<DamageEvent>* damage_out) {
    for (ProjectileState& projectile : *projectiles) {
        if (projectile.should_despawn) continue;
        if (projectile.motion != ProjectileMotion::k_free) continue;

        bool hit = false;
        double best_hit_t = 0.0;
        for (FlagState const& flag : flags) {
            if (flag.phase != FlagPhase::k_flying && flag.phase != FlagPhase::k_dropped) continue;
            double hit_t = 0.0;
            if (!flagSweptTouches(flag, projectile.prev_position, projectile.position, &hit_t)) {
                continue;
            }
            if (!hit || hit_t < best_hit_t) {
                hit = true;
                best_hit_t = hit_t;
            }
        }
        if (!hit) continue;

        Vec3<Length> const start = toLengthVec(projectile.prev_position);
        Vec3<Length> const end = toLengthVec(projectile.position);
        Vec3<Length> const hit_point = start + (end - start) * best_hit_t;
        projectile.position = toExactLengthPoint(hit_point);
        projectile.should_despawn = true;
        if (damage_out != nullptr) {
            damage_out->push_back(DamageEvent{projectile.owner, projectile.owner, 0,
                                              projectile.position, projectile.velocity,
                                              weapon::describe(projectileBody(projectile)).mass,
                                              DamageSource::k_projectile, projectile.weapon});
        }
    }
}

void applyForcedFlagDrops(WorldState* next, std::vector<DamageEvent> const& damage_events,
                          WorldStepEvents* events_out) {
    for (DamageEvent const& event : damage_events) {
        if (event.flag_drop == FlagDropKind::k_none) continue;
        PlayerState* carrier = findAgentMutable(next->agents, event.target_agent);
        if (carrier == nullptr || carrier->armor <= 0) continue;
        if (carrier->arm_item != ArmItem::k_flag) continue;
        std::optional<std::size_t> const index = flagIndexHeldBy(next->flags, carrier->agent_id);
        if (!index.has_value()) continue;
        FlagState& flag = next->flags[*index];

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
            vx = dir_x * conc_speed + carrier->velocity.x.numerical_value_in(mm / s);
            vy = dir_y * conc_speed + carrier->velocity.y.numerical_value_in(mm / s);
            vz = dir_z * conc_speed + carrier->velocity.z.numerical_value_in(mm / s);
        }

        std::uint64_t const carrier_id = carrier->agent_id;
        std::uint8_t const flag_team = flag.team_id;
        flag.position = carrier->position;
        flag.phase = FlagPhase::k_flying;
        flag.holder = 0;
        flag.velocity = toExactSpeedVecMm(vx, vy, vz);
        flag.return_remaining_ns = next->flag_return_ns;
        releaseFlagArm(*carrier);
        if (events_out != nullptr) {
            events_out->flags.push_back(
                FlagEvent{FlagEventKind::k_dropped, carrier_id, flag_team, 0});
        }
    }
}

namespace {

// Scales (dvx, dvy, dvz) down (uniformly, preserving direction) so its magnitude never exceeds
// k_flag_hit_max_delta_mm_s -- applyFlagHits' own per-contribution cap.
void clampFlagVelocityDelta(double* dvx, double* dvy, double* dvz) {
    double const max_delta = k_flag_hit_max_delta_mm_s.numerical_value_in(mm / s);
    double const magnitude = std::sqrt(*dvx * *dvx + *dvy * *dvy + *dvz * *dvz);
    if (magnitude <= max_delta || magnitude <= 0.0) return;
    double const scale = max_delta / magnitude;
    *dvx *= scale;
    *dvy *= scale;
    *dvz *= scale;
}

// Whether `explosion` is the exact detonation that made `applyForcedFlagDrops` drop `flag` IN
// PLACE this same tick (PLAN-shock-payload-flag-drop fix round 1): true iff `damage_events`
// contains a landing direct hit with `flag_drop == k_in_place` whose (source_owner, position)
// exactly match `explosion`'s own (owner, position) -- guaranteed bit-identical for the SAME
// grenade's contact-then-detonation (world_step.cpp copies the projectile's own final position,
// set by the direct hit, into both the DamageEvent and the Explosion/ExplosionEvent it spawns
// this same tick) -- AND that touches `flag` (flagTouches), so a second, unrelated flag sitting
// within the same blast radius is never exempted, only the one THIS exact hit actually dropped.
bool explosionForcedThisFlagDropInPlace(FlagState const& flag, ExplosionEvent const& explosion,
                                        std::vector<DamageEvent> const& damage_events) {
    for (DamageEvent const& event : damage_events) {
        if (event.flag_drop != FlagDropKind::k_in_place) continue;
        if (event.source_owner != explosion.owner) continue;
        if (event.position.x != explosion.position.x || event.position.y != explosion.position.y ||
            event.position.z != explosion.position.z) {
            continue;
        }
        if (flagTouches(flag, event.position)) return true;
    }
    return false;
}

}  // namespace

void applyFlagHits(WorldState* next, std::vector<DamageEvent> const& damage_events,
                   std::vector<ExplosionEvent> const& explosion_events) {
    double const flag_mass_kg =
        weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg);
    double const unearth_threshold_mm_s = k_flag_unearth_min_delta_mm_s.numerical_value_in(mm / s);
    double const unearth_lift_mm_s = k_flag_unearth_min_lift_mm_s.numerical_value_in(mm / s);
    for (FlagState& flag : next->flags) {
        bool const was_dropped = flag.phase == FlagPhase::k_dropped;
        if (!was_dropped && flag.phase != FlagPhase::k_flying) continue;

        double vx = flag.velocity.x.numerical_value_in(mm / s);
        double vy = flag.velocity.y.numerical_value_in(mm / s);
        double vz = flag.velocity.z.numerical_value_in(mm / s);
        bool changed = false;
        bool unearthed = false;

        // A planted (k_dropped) flag ignores direct hits entirely -- only a strong enough
        // explosion (below) can move it.
        if (!was_dropped) {
            for (DamageEvent const& event : damage_events) {
                double const impactor_mass_kg = event.impactor_mass.numerical_value_in(kg);
                if (impactor_mass_kg <= 0.0) continue;
                if (!flagTouches(flag, event.position)) continue;
                double const share = impactor_mass_kg / (impactor_mass_kg + flag_mass_kg);
                double dvx =
                    event.velocity.x.numerical_value_in(mm / s) * share * k_flag_direct_hit_scale;
                double dvy =
                    event.velocity.y.numerical_value_in(mm / s) * share * k_flag_direct_hit_scale;
                double dvz =
                    event.velocity.z.numerical_value_in(mm / s) * share * k_flag_direct_hit_scale;
                clampFlagVelocityDelta(&dvx, &dvy, &dvz);
                vx += dvx;
                vy += dvy;
                vz += dvz;
                changed = true;
            }
        }

        double const com_x = static_cast<double>(toMillimeters(flag.position.x));
        double const com_y = static_cast<double>(toMillimeters(flag.position.y));
        double const com_z = static_cast<double>(toMillimeters(flag.position.z)) +
                             toMillimetersF64(k_flag_com_height_mm);
        for (ExplosionEvent const& event : explosion_events) {
            if (explosionForcedThisFlagDropInPlace(flag, event, damage_events)) continue;
            weapon::Explosion const* const blast = extension<weapon::Explosion>(event.weapon);
            if (blast == nullptr) continue;
            double const radius_mm = toMillimetersF64(blast->radius);
            if (radius_mm <= 0.0) continue;
            double const dx = com_x - static_cast<double>(toMillimeters(event.position.x));
            double const dy = com_y - static_cast<double>(toMillimeters(event.position.y));
            double const dz = com_z - static_cast<double>(toMillimeters(event.position.z));
            double const distance_mm = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (distance_mm > radius_mm) continue;
            double const falloff = 1.0 - distance_mm / radius_mm;
            if (falloff <= 0.0) continue;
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
                k_flag_explosion_impulse_scale * falloff / flag_mass_kg *
                (static_cast<double>(blast->push.numerical_value_in(percent)) / 100.0);
            // A sub-threshold blast leaves a planted flag exactly as it was; each blast is
            // evaluated alone against was_dropped, never against an accumulated total.
            if (was_dropped && push_speed_mm_s < unearth_threshold_mm_s) continue;
            double dvx = dir_x * push_speed_mm_s;
            double dvy = dir_y * push_speed_mm_s;
            double dvz = dir_z * push_speed_mm_s;
            clampFlagVelocityDelta(&dvx, &dvy, &dvz);
            vx += dvx;
            vy += dvy;
            vz += dvz;
            changed = true;
            if (was_dropped) unearthed = true;
        }

        if (!changed) continue;
        if (unearthed) vz = std::max(vz, unearth_lift_mm_s);
        flag.velocity = toExactSpeedVecMm(vx, vy, vz);
        if (unearthed) flag.phase = FlagPhase::k_flying;
    }
}

void dropFlagsOfOverchargedCarriers(WorldState* next, WorldStepEvents* events_out) {
    for (PlayerState& agent : next->agents) {
        if (agent.armor <= 0 || agent.spawn_hold_remaining_ns > 0 * ns) continue;
        if (agent.arm_item != ArmItem::k_flag) continue;
        if (!isOvercharged(agent)) continue;

        std::optional<std::size_t> const index = flagIndexHeldBy(next->flags, agent.agent_id);
        if (!index.has_value()) {
            releaseFlagArm(agent);
            continue;
        }
        FlagState& flag = next->flags[*index];
        std::uint64_t const carrier_id = agent.agent_id;
        std::uint8_t const flag_team = flag.team_id;
        flag.position = agent.position;
        flag.phase = FlagPhase::k_flying;
        flag.holder = 0;
        flag.velocity = agent.velocity;
        flag.return_remaining_ns = next->flag_return_ns;
        releaseFlagArm(agent);
        if (events_out != nullptr) {
            events_out->flags.push_back(
                FlagEvent{FlagEventKind::k_dropped, carrier_id, flag_team, 0});
        }
    }
}

}  // namespace unbound
