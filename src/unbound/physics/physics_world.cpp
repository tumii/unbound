#include "src/unbound/physics/physics_world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <variant>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/agent_drive.hpp"
#include "src/unbound/physics/arm_step.hpp"
#include "src/unbound/physics/authored_actions.hpp"
#include "src/unbound/physics/body_contacts.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/entity.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/hand_weapons.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/melee_step.hpp"
#include "src/unbound/physics/movement.hpp"
#include "src/unbound/physics/rubber_patch.hpp"
#include "src/unbound/physics/ski_approach.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/ski_step.hpp"
#include "src/unbound/physics/vitals_step.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/armor_hit.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/game/weapon_ttk.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"

namespace unbound {

static_assert(toNanos(k_slot_switch_granularity) == k_physics_tick_ns,
              "slotSwitchDuration rounds to 10 ms, which must be one physics tick");
static_assert(k_weapon_tick_ns == k_physics_tick_ns,
              "the weapon schedules sit on the physics tick");

namespace {

/// \brief How far outside a circular play area (mm) a body's unrounded end-of-tick position may
///   lie and still count as a whole-mm rounding artefact of the play-area clamp, settled inward
///   with clampToBoundsWholeMm; farther out (a structure push-out, a clamped line that misses the
///   play area) is left alone (engineering choice: the free-heading clamp and the chord clamp
///   both leave the body on or inside the circle up to floating-point error, so only the final
///   whole-mm rounding can carry it out, by at most half a millimetre per axis).
constexpr double k_play_area_rounding_band_mm = 1.0;

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

// Read the stored affine position (mm int64) as a typed length vector for
// the integrator math, and round typed length/speed results back into the
// authoritative mm-int64 stored forms.
Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3<ExactSpeed> toExactSpeedVec(Vec3<Speed> const& v) {
    return {roundToMm(v.x.numerical_value_in(mm / s)) * (mm / s),
            roundToMm(v.y.numerical_value_in(mm / s)) * (mm / s),
            roundToMm(v.z.numerical_value_in(mm / s)) * (mm / s)};
}

Vec3Point<ExactLength> toExactLengthPoint(Vec3<Length> const& v) {
    return {roundToMm(v.x.numerical_value_in(mm)) * mm, roundToMm(v.y.numerical_value_in(mm)) * mm,
            roundToMm(v.z.numerical_value_in(mm)) * mm};
}

/// \brief `n` with each component rounded to the k_attach_normal_scale grid the ski normal and
///   heading are stored and wired on, so a locally-simulated agent and one rebuilt from a snapshot
///   agree (the same discipline as position/velocity rounding).
Vec3<double> toStoredNormal(Vec3<double> const& n) {
    auto q = [](double v) { return std::round(v * k_attach_normal_scale) / k_attach_normal_scale; };
    return {q(n.x), q(n.y), q(n.z)};
}

// Unwrap typed accel/direction vectors down to raw Vec3d for the
// debug-overlay layer (PlayerDebugInfo), which is render-side display, not
// physics -- kept untyped (mm/s^2 doubles) like the trail layer.
Vec3d toVec3d(Vec3<Acceleration> const& a) {
    return {a.x.numerical_value_in(mm / (s * s)), a.y.numerical_value_in(mm / (s * s)),
            a.z.numerical_value_in(mm / (s * s))};
}
Vec3d toVec3d(Vec3<double> const& v) { return {v.x, v.y, v.z}; }

}  // namespace

void projectOntoSlice(Slice const& slice, Vec3<Length>* pos, Vec3<Speed>* vel) {
    // slice.origin/direction are the render layer's raw Vec3d (mm / unit
    // vector); origin gets lifted to typed length, direction is a
    // dimensionless Vec3<double>.
    Vec3<double> const slice_dir{slice.direction.x, slice.direction.y, slice.direction.z};
    Length const origin_x = slice.origin.x * mm;
    Length const origin_y = slice.origin.y * mm;
    Length const along =
        dot(Vec3<Length>{pos->x - origin_x, pos->y - origin_y, 0.0 * mm}, slice_dir);
    pos->x = origin_x + slice_dir.x * along;
    pos->y = origin_y + slice_dir.y * along;

    Speed const v_along = dot(Vec3<Speed>{vel->x, vel->y, 0.0 * mm / s}, slice_dir);
    vel->x = slice_dir.x * v_along;
    vel->y = slice_dir.y * v_along;
}

Vec3<Speed> resolveContactVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                   double restitution) {
    Speed const w = -dot(velocity, normal);
    if (w <= 0.0 * (m / s)) return velocity;
    return velocity + normal * (w * (1.0 + restitution));
}

Vec3<Speed> resolveImpactVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal) {
    return resolveImpactVelocity(velocity, normal, k_impact_bounce_fraction);
}

Vec3<Speed> resolveImpactVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                  double bounce_fraction) {
    Speed const v_normal = dot(velocity, normal);
    if (v_normal >= 0.0 * (m / s)) return velocity;

    Speed const speed = magnitude(velocity);
    Speed const inward_speed = -v_normal;
    // sin(impact angle), clamped to [0,1]: floating-point rounding in the
    // division can otherwise push this a hair past 1.0 for a near-exact
    // head-on hit, which would make (1-s) go slightly negative below.
    // Named impact_sin, not `s`, to avoid shadowing the `s` second-unit
    // symbol used in the `m / s` unit expressions below.
    double const impact_sin =
        speed > 1e-9 * (m / s)
            ? std::min(1.0, (inward_speed / speed).numerical_value_in(mp_units::one))
            : 1.0;

    Vec3<Speed> const tangential_velocity = velocity - normal * v_normal;
    Speed const tangential_speed = magnitude(tangential_velocity);
    Vec3<double> const tangential_dir = normalized(tangential_velocity);

    // Redistribute *energy* (v^2), not raw speed: bounce_speed is a
    // direct velocity (a restitution-coefficient-style "5% of impact
    // speed bounces back"), but the leftover budget for transfer vs.
    // dissipation must be tracked in energy terms. Summing speed deltas
    // directly across what were orthogonal components can produce a
    // resultant speed *larger* than the incoming speed -- see the unit
    // tests in physics_world_test.cc.
    Speed const bounce_speed = bounce_fraction * impact_sin * inward_speed;
    auto const inward_energy = inward_speed * inward_speed;
    auto const remaining_energy =
        std::max(0.0 * (m / s) * (m / s), inward_energy - bounce_speed * bounce_speed);
    auto const transfer_energy = remaining_energy * (1.0 - impact_sin);

    // Guard against sqrt of a tiny negative due to floating-point noise
    // (most visible right at a head-on hit, where tangential_speed is
    // itself ~0).
    Speed const new_tangential_speed = mp_units::sqrt(
        std::max(0.0 * (m / s) * (m / s), tangential_speed * tangential_speed + transfer_energy));

    return tangential_dir * new_tangential_speed + normal * bounce_speed;
}

Vec3<Speed> resolveWallImpact(Vec3<Speed> const& velocity, Vec3<double> const& wall_normal) {
    return resolveWallImpact(velocity, wall_normal, k_impact_bounce_fraction);
}

Vec3<Speed> resolveWallImpact(Vec3<Speed> const& velocity, Vec3<double> const& wall_normal,
                              double bounce_fraction) {
    Vec3<Speed> const horizontal_velocity{velocity.x, velocity.y, 0.0 * mm / s};
    Vec3<Speed> const resolved =
        resolveImpactVelocity(horizontal_velocity, wall_normal, bounce_fraction);
    return Vec3<Speed>{resolved.x, resolved.y, velocity.z};
}

Vec3<Speed> resolveLandingVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal) {
    Speed const v_normal = dot(velocity, normal);
    if (v_normal >= 0.0 * (m / s)) return velocity;

    Speed const speed = magnitude(velocity);
    Speed const inward_speed = -v_normal;
    double const impact_sin =
        speed > 1e-9 * (m / s)
            ? std::clamp((inward_speed / speed).numerical_value_in(mp_units::one), 0.0, 1.0)
            : 1.0;

    Vec3<Speed> const tangential_velocity = velocity - normal * v_normal;
    Vec3<double> const tangential_dir = magnitude(tangential_velocity) > 1e-9 * (m / s)
                                            ? normalized(tangential_velocity)
                                            : Vec3<double>{};

    Speed const bounce_speed = k_impact_bounce_fraction * impact_sin * inward_speed;
    SpeedSquaredF64 const kept_energy = speed * speed * landingKeptEnergyFraction(impact_sin);
    Speed const kept_tangential_speed = mp_units::sqrt(
        std::max(0.0 * (m / s) * (m / s), kept_energy - bounce_speed * bounce_speed));

    return tangential_dir * kept_tangential_speed + normal * bounce_speed;
}

Vec3<Speed> resolveLandingWallVelocity(Vec3<Speed> const& velocity,
                                       Vec3<double> const& wall_normal) {
    Vec3<Speed> const horizontal_velocity{velocity.x, velocity.y, 0.0 * mm / s};
    Vec3<Speed> const resolved = resolveLandingVelocity(horizontal_velocity, wall_normal);
    return Vec3<Speed>{resolved.x, resolved.y, velocity.z};
}

double shieldRegenRateHpPerSecond(double seconds_since_gate_opened) {
    return std::exp(1.0 + 1.5 * seconds_since_gate_opened);
}

// ISSUE 26-11-03-01 A fully reduced hit flashes the hurt ring with a stale direction
std::int32_t applyDamage(PlayerState& state, std::int32_t damage, TickPoint now) {
    if (damage <= 0) return 0;
    if (state.live.vitals.spawn_hold_remaining_ns > 0 * ns) return 0;
    std::int32_t const reduction = suit::describe(state.spawn.suit_type).armor_damage_reduction;
    ArmorHit const hit = splitArmorHit(state.live.vitals.shield, damage, reduction);
    state.live.vitals.shield -= hit.shield_absorbed;
    std::int32_t const armor_before = state.live.vitals.armor;
    state.live.vitals.armor = std::max(0, state.live.vitals.armor - hit.armor_demand);
    state.live.vitals.last_damage = now;
    return hit.shield_absorbed + (armor_before - state.live.vitals.armor);
}

std::int32_t applyArmorDamage(PlayerState& state, std::int32_t damage, TickPoint now) {
    if (damage <= 0) return 0;
    if (state.live.vitals.spawn_hold_remaining_ns > 0 * ns) return 0;
    std::int32_t const armor_before = state.live.vitals.armor;
    state.live.vitals.armor = std::max(0, state.live.vitals.armor - damage);
    state.live.vitals.last_damage = now;
    return armor_before - state.live.vitals.armor;
}

std::optional<std::uint16_t> damageYawToward(Vec3<double> const& toward_origin_mm) {
    double const horizontal_mm = std::sqrt(toward_origin_mm.x * toward_origin_mm.x +
                                           toward_origin_mm.y * toward_origin_mm.y);
    if (horizontal_mm < 1.0) return std::nullopt;
    return yawToQuantum(std::atan2(toward_origin_mm.y, toward_origin_mm.x));
}

namespace {

/// \brief Whether `agent` has a tick-start pose in `tick_start`; when it does, `*feet` is the
///   `position` of the first element with the same `agent_id`.
/// \detail `*feet` is left untouched when no element matches.
bool tickStartFeet(PlayerState const& agent, std::vector<PlayerState> const& tick_start,
                   Vec3<Length>* feet) {
    for (PlayerState const& before : tick_start) {
        if (before.spawn.agent_id == agent.spawn.agent_id) {
            *feet = toLengthVec(before.live.body.position);
            return true;
        }
    }
    return false;
}

/// \brief Applies the crash damage `target` takes from `other`, the armor hitpoints `hitpoints`:
///   nothing unless `damageLands(other, target)`; otherwise `applyArmorDamage(target, hitpoints,
///   now)`, and when that removed hitpoints, the hurt direction toward `other`'s capsule centre
///   and a `k_collision` DamageEvent credited to `other`.
void applyCrashDamage(PlayerState& target, PlayerState const& other, std::int32_t hitpoints,
                      TickPoint now, std::vector<DamageEvent>* damage_out, bool friendly_fire) {
    if (!damageLands(other.spawn.agent_id, other.spawn.team_id, target, friendly_fire)) return;
    std::int32_t const removed = applyArmorDamage(target, hitpoints, now);
    if (removed <= 0) return;
    Length const half_target = suitCapsule(target.spawn.suit_type).heightMm() * 0.5;
    Length const half_other = suitCapsule(other.spawn.suit_type).heightMm() * 0.5;
    Vec3<Length> const toward_other =
        (toLengthVec(other.live.body.position) + Vec3<Length>{0.0 * mm, 0.0 * mm, half_other}) -
        (toLengthVec(target.live.body.position) + Vec3<Length>{0.0 * mm, 0.0 * mm, half_target});
    Vec3<double> const toward_other_mm{toward_other.x.numerical_value_in(mm),
                                       toward_other.y.numerical_value_in(mm),
                                       toward_other.z.numerical_value_in(mm)};
    DamageEvent event{
        other.spawn.agent_id,      target.spawn.agent_id,     removed,
        target.live.body.position, target.live.body.velocity, DamageSource::k_collision};
    event.source_yaw = damageYawToward(toward_other_mm);
    damage_out->push_back(event);
}

}  // namespace

void resolveAgentCollisions(std::vector<PlayerState>* agents,
                            std::vector<PlayerState> const& tick_start, TickPoint now,
                            std::vector<DamageEvent>* damage_out, bool friendly_fire) {
    std::size_t const n = agents->size();
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            PlayerState& a = (*agents)[i];
            PlayerState& b = (*agents)[j];
            Capsule const volume_a = suitCapsule(a.spawn.suit_type);
            Capsule const volume_b = suitCapsule(b.spawn.suit_type);
            Vec3<Length> const lift_a{0.0 * mm, 0.0 * mm, volume_a.heightMm() * 0.5};
            Vec3<Length> const lift_b{0.0 * mm, 0.0 * mm, volume_b.heightMm() * 0.5};
            Vec3<Length> const feet_a_end = toLengthVec(a.live.body.position);
            Vec3<Length> const feet_b_end = toLengthVec(b.live.body.position);
            Vec3<Length> bottom_a{};
            Vec3<Length> top_a{};
            Vec3<Length> bottom_b{};
            Vec3<Length> top_b{};
            capsuleAxisEndpoints(feet_a_end + lift_a, volume_a, bottom_a, top_a);
            capsuleAxisEndpoints(feet_b_end + lift_b, volume_b, bottom_b, top_b);

            Vec3<double> normal{};
            Length penetration{};
            bool contact = false;
            Vec3<Length> feet_a_start{};
            Vec3<Length> feet_b_start{};
            if (tickStartFeet(a, tick_start, &feet_a_start) &&
                tickStartFeet(b, tick_start, &feet_b_start)) {
                Vec3<Length> bottom_a_start{};
                Vec3<Length> top_a_start{};
                Vec3<Length> bottom_b_start{};
                Vec3<Length> top_b_start{};
                capsuleAxisEndpoints(feet_a_start + lift_a, volume_a, bottom_a_start, top_a_start);
                capsuleAxisEndpoints(feet_b_start + lift_b, volume_b, bottom_b_start, top_b_start);
                double hit_t = 0.0;
                Vec3<double> swept_normal{};
                Length swept_penetration{};
                if (sweptCapsuleCapsuleOverlap(bottom_a_start, bottom_a, top_a_start, top_a,
                                               volume_a.radiusMm(), bottom_b_start, bottom_b,
                                               top_b_start, top_b, volume_b.radiusMm(), &hit_t,
                                               &swept_normal, &swept_penetration) &&
                    hit_t > 0.0 &&
                    dot(Vec3<Speed>{a.live.body.velocity} - Vec3<Speed>{b.live.body.velocity},
                        swept_normal) < 0.0 * (m / s)) {
                    normal = swept_normal;
                    penetration = swept_penetration;
                    a.live.body.position =
                        toExactLengthPoint(feet_a_start + (feet_a_end - feet_a_start) * hit_t);
                    b.live.body.position =
                        toExactLengthPoint(feet_b_start + (feet_b_end - feet_b_start) * hit_t);
                    contact = true;
                }
            }
            if (!contact &&
                !capsuleCapsuleOverlap(bottom_a, top_a, volume_a.radiusMm(), bottom_b, top_b,
                                       volume_b.radiusMm(), &normal, &penetration)) {
                continue;
            }

            KilogramF64 const mass_a = suit::describe(a.spawn.suit_type).mass;
            KilogramF64 const mass_b = suit::describe(b.spawn.suit_type).mass;
            double const inv_a = 1.0 / mass_a.numerical_value_in(kg);
            double const inv_b = 1.0 / mass_b.numerical_value_in(kg);
            double const frac_a = inv_a / (inv_a + inv_b);
            a.live.body.position = toExactLengthPoint(toLengthVec(a.live.body.position) +
                                                      normal * penetration * frac_a);
            b.live.body.position = toExactLengthPoint(toLengthVec(b.live.body.position) -
                                                      normal * penetration * (1.0 - frac_a));

            Vec3<Speed> velocity_a{a.live.body.velocity};
            Vec3<Speed> velocity_b{b.live.body.velocity};
            Speed const closing = -dot(velocity_a - velocity_b, normal);
            std::int32_t const crash = contactArmorHitpoints(game::contactHitpoints(
                game::reducedMass(mass_a, mass_b), k_impact_bounce_fraction, closing));
            resolveBodyCollision(&velocity_a, mass_a, &velocity_b, mass_b, normal,
                                 k_impact_bounce_fraction);
            a.live.body.velocity = toExactSpeedVec(velocity_a);
            b.live.body.velocity = toExactSpeedVec(velocity_b);
            applyCrashDamage(a, b, crash, now, damage_out, friendly_fire);
            applyCrashDamage(b, a, crash, now, damage_out, friendly_fire);
        }
    }
}

void resolveMeleeHits(std::vector<PlayerState>* agents, std::span<AgentStepOutput const> outputs,
                      TickPoint now, std::vector<DamageEvent>* damage_out, bool friendly_fire) {
    std::size_t const count = agents->size();
    std::vector<Capsule> volumes(count);
    std::vector<Vec3<Length>> centers(count);
    for (std::size_t i = 0; i < count; ++i) {
        PlayerState const& agent = (*agents)[i];
        Capsule const volume = suitCapsule(agent.spawn.suit_type);
        volumes[i] = volume;
        centers[i] = toLengthVec(agent.live.body.position) +
                     Vec3<Length>{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
    }

    for (std::size_t a = 0; a < count; ++a) {
        PlayerState const& attacker = (*agents)[a];
        if (!outputs[a].melee_committed) continue;
        weapon::WeaponType const melee_weapon =
            attacker.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
        if (holdsToDeploy(melee_weapon)) continue;
        weapon::Melee const& spec = meleeOf(melee_weapon);
        bool const shock = meleeIsShock(melee_weapon);
        double const swing_yaw = yawFromQuantum(attacker.live.melee.swing_yaw);
        double const swing_pitch = pitchFromQuantum(attacker.live.melee.swing_pitch);
        Vec3<double> const swing_forward = aimDirFromYawPitch(swing_yaw, swing_pitch);
        Vec3<double> const swing_normal = meleeSwingNormal(swing_yaw, swing_pitch);
        std::uint64_t const attacker_id = attacker.spawn.agent_id;
        std::uint8_t const attacker_team = attacker.spawn.team_id;

        for (std::size_t t = 0; t < count; ++t) {
            if (t == a) continue;
            Vec3<Length> const delta = centers[t] - centers[a];
            if (magnitude(delta) > spec.range + volumes[t].radiusMm()) continue;

            Length const normal_offset = dot(swing_normal, delta);
            Vec3<Length> const in_plane = delta - swing_normal * normal_offset;
            Length const in_plane_mag = magnitude(in_plane);
            if (in_plane_mag >= 1.0 * mm &&
                dot(swing_forward, in_plane) < spec.half_angle_cos * in_plane_mag) {
                continue;
            }

            Length const abs_normal_offset =
                normal_offset < 0.0 * mm ? -normal_offset : normal_offset;
            if (abs_normal_offset > volumes[t].heightMm() * 0.5 + volumes[a].radiusMm()) continue;

            PlayerState& target = (*agents)[t];
            if (!damageLands(attacker_id, attacker_team, target, friendly_fire)) continue;
            // Already dead this tick (an earlier attacker in this same call zeroed its armor):
            // no knockback, no last_damage touch, no event -- matches resolveProjectileCollisions'
            // removed > 0 gate below, and keeps the death sweep's "last DamageEvent wins"
            // attribution pointed at whichever attacker actually finished the target off.
            if (target.live.vitals.armor <= 0) continue;
            std::int32_t const push_damage = meleeHitArmorDamage(melee_weapon);
            std::int32_t const damage =
                shock ? shockHitpoints(target.live.vitals.energy, 1.0) + push_damage : push_damage;
            if (shock) {
                target.live.vitals.overcharge_remaining_ns =
                    std::max(target.live.vitals.overcharge_remaining_ns, k_overcharge_ns);
            }
            std::int32_t const armor_demand = reducedArmorDamage(
                damage, suit::describe(target.spawn.suit_type).armor_damage_reduction);
            std::int32_t const removed = applyArmorDamage(target, armor_demand, now);
            Vec3<double> const toward_attacker_mm{-delta.x.numerical_value_in(mm),
                                                  -delta.y.numerical_value_in(mm), 0.0};
            Speed const knockback{spec.hit_impulse / suit::describe(target.spawn.suit_type).mass};
            Vec3<Speed> const target_velocity{target.live.body.velocity};
            target.live.body.velocity =
                toExactSpeedVec(target_velocity + swing_forward * knockback);
            if (damage_out != nullptr && removed > 0) {
                DamageEvent event{attacker_id,
                                  target.spawn.agent_id,
                                  removed,
                                  target.live.body.position,
                                  toExactSpeedVec(swing_forward * knockback),
                                  DamageSource::k_melee,
                                  meleeWeapon(melee_weapon)};
                event.source_yaw = damageYawToward(toward_attacker_mm);
                damage_out->push_back(event);
            }
        }
    }
}

ArmTick stepArm(NanosecondI64 charge, NanosecondI64 cooldown, bool held, bool release_locked,
                std::uint8_t items_ready, NanosecondI64 spinup, NanosecondI64 reload,
                NanosecondI64 dt) {
    NanosecondI64 next_cooldown = std::max<NanosecondI64>(0 * ns, cooldown - dt);
    NanosecondI64 next_charge = charge;
    if (next_charge == 0 * ns) {
        if (held && !release_locked && next_cooldown == 0 * ns && items_ready > 0) {
            next_charge = dt;
        }
    } else {
        next_charge = next_charge + dt;
    }
    // `next_charge > 0` is required in addition to `>= spinup`
    // -- for a positive spinup (grenade/protector) this changes nothing (charge is always > 0
    // once it reaches a positive spinup), but for a ZERO spinup (`armSpinupNs(k_weapon)`) `0 >= 0`
    // is trivially true on every tick charge is still 0, which would launch
    // every tick `!held` holds regardless of whether the arm was ever committed at all (k_weapon's
    // `held` is permanently false, so this would fire every single tick the moment the arm slot
    // exists -- the whole grenade pouch launching itself with no input). Charge only ever becomes
    // positive via a genuine held tick (the commit branch above), so this requires the same
    // held-then-released edge the positive-spinup case already needed.
    bool const launch = next_charge > 0 * ns && next_charge >= spinup && !held && !release_locked;
    if (launch) {
        next_charge = 0 * ns;
        next_cooldown = reload;
    }
    return {next_charge, next_cooldown, launch};
}

MagazineTick stepMagazine(weapon::WeaponDescription const& spec, std::uint8_t rounds,
                          NanosecondI64 reload_remaining, bool equipped, bool swapped_in,
                          bool reload_pressed, NanosecondI64 dt) {
    if (magazineRounds(spec.type) == 0) return {0, 0 * ns, true};

    double const rate = equipped ? 1.0 : 0.5;
    NanosecondI64 const decay =
        static_cast<std::int64_t>(static_cast<double>(toNanos(dt)) * rate) * ns;
    NanosecondI64 const decayed_reload = std::max<NanosecondI64>(0 * ns, reload_remaining - decay);

    std::uint8_t next_rounds = rounds;
    if (decayed_reload == 0 * ns && reload_remaining > 0 * ns)
        next_rounds = magazineRounds(spec.type);

    NanosecondI64 next_reload = decayed_reload;
    if (swapped_in && next_rounds > 0 && decayed_reload > 0 * ns) next_reload = 0 * ns;
    if (next_reload == 0 * ns) {
        bool const empty = next_rounds == 0;
        bool const offhand_partial = !equipped && next_rounds < magazineRounds(spec.type);
        bool const manual_partial =
            equipped && reload_pressed && next_rounds < magazineRounds(spec.type);
        if (empty || offhand_partial || manual_partial) next_reload = magazineReload(spec.type);
    }

    bool const can_fire = next_rounds > 0 && next_reload == 0 * ns;
    return {next_rounds, next_reload, can_fire};
}

PlayerInputState heldInput(PlayerInputState const& input) {
    PlayerInputState held;
    held.controls.tick = input.controls.tick;
    held.controls.aim_target = input.controls.aim_target;
    held.intents.select_slot = input.intents.select_slot;
    held.controls.view_yaw = input.controls.view_yaw;
    held.controls.view_pitch = input.controls.view_pitch;
    held.controls.laser_held = input.controls.laser_held;
    return held;
}

bool nextLargeLaserOff(PlayerState const& prev, std::uint8_t current_slot, bool laser_held) {
    bool const pressed = laser_held && !prev.live.look.laser_on;
    bool const large = carrierClass(prev.spawn.suit_type, prev.spawn.loadout.weapons,
                                    static_cast<InventorySlot>(current_slot)) ==
                       weapon::WeaponCategoryType::k_large;
    return pressed && large ? !prev.live.look.large_laser_off : prev.live.look.large_laser_off;
}

AgentStep step(PlayerState const& prev, AgentInput const& input, TickPoint now, GameMap const& map,
               MovementConstraint const& constraint) {
    return step(prev, input, now, map, constraint, map.structures);
}

// ISSUE 26-09-20-15 Comment hygiene: physics inline comments
AgentStep step(PlayerState const& prev, AgentInput const& agent_input, TickPoint now,
               GameMap const& map, MovementConstraint const& constraint,
               std::span<StructurePrimitive const> solids, std::uint8_t live_owned_placed_count,
               std::span<RubberPatch const> rubber_patches) {
    suit::SuitDescription const& suit_row = suit::describe(prev.spawn.suit_type);
    // A held (materialising) body ignores every command but the slot select --
    // physics_world.hpp's step() doc, heldInput() above. The rest of this function reads `input`
    // unchanged either way, so the freeze is one substitution here rather than a condition on
    // every movement/jet/fire/melee/throw branch.
    bool const held = prev.live.vitals.spawn_hold_remaining_ns > 0 * ns;
    PlayerIntents const* const deciding = std::get_if<PlayerIntents>(&agent_input.decisions);
    PlayerInputState const raw_input{agent_input.controls,
                                     deciding != nullptr ? *deciding : PlayerIntents{}};
    PlayerInputState const input = held ? heldInput(raw_input) : raw_input;
    AuthoredActions authored(std::get_if<std::vector<AgentAction>>(&agent_input.decisions), now,
                             prev.spawn.agent_id);

    // Capsule geometry, reused by the column classification, the face-support
    // classification and the push-out sweeps below. position is at the feet; the
    // axis centre is half a body up.
    Capsule const volume = suitCapsule(prev.spawn.suit_type);

    Vec3<Length> const start_feet = toLengthVec(prev.live.body.position);

    MoveKeys const keys = moveKeys(input.controls, constraint);
    StartSupport const support = startSupport(prev, map, solids, volume);
    Vec3<double> normal0 = support.normal;
    bool const walk_grounded = support.walk_grounded;
    bool const jetting = jetEngaged(prev, input.controls.jet_held);

    Vec3<Speed> const prev_v{prev.live.body.velocity};

    Vec3<double> const walk_direction = keys.walk;

    bool const ski_held = input.controls.ski_held;
    SkiStart const ski = skiTickStart(
        prev, input,
        SkiDirections{keys.view_forward, keys.walk,
                      walkDirectionFor(constraint, keys.view_forward, keys.x, 0.0), keys.x},
        constraint, map, solids);
    bool const effective_skiing = ski.engaged;
    bool const grounded = walk_grounded || ski.bears;
    if (effective_skiing) normal0 = ski.surface.normal;
    Vec3<double> const ski_heading = ski.heading;
    bool const ski_steered = ski.steered;

    std::int32_t late_energy_spent = 0;
    std::vector<AgentAction> const dashes =
        takeDashes(prev, input, now, held, keys.thrust, authored, &late_energy_spent);
    bool const dash_triggered = !dashes.empty();

    // Overcharge gate: read once, from `prev`, so this whole tick is
    // wholly overcharged or not (see isOvercharged in kinematics/agent_queries.hpp). Used below to
    // freeze regen, deaden the arm, and refuse arm-slot weapon fire.
    bool const overcharged = isOvercharged(prev);

    double const gravity_bearing = gravityBearing(jetting, ski, walk_grounded);
    Vec3<Acceleration> const gravity_accel_for_mode = bearingGravity(normal0, gravity_bearing);
    Vec3<Acceleration> movement_accel{};
    Vec3<Acceleration> accel = gravity_accel_for_mode;
    JetThrust const jet = jetting ? jetThrust(prev, keys, map, volume) : JetThrust{};
    if (jetting) {
        accel = accel + jet.accel;
    } else if (grounded) {
        if (!effective_skiing) {
            movement_accel =
                groundModeAccel(prev.spawn.suit_type, prev_v, normal0, walk_direction, ski_held) +
                walkDriveAccel(prev.spawn.suit_type, prev_v, normal0, walk_direction);
        }
    }
    if (effective_skiing) {
        movement_accel = skiMovementAccel(ski, prev.spawn.suit_type, prev_v);
    }
    accel = accel + movement_accel;

    // Aerodynamic drag always applies (even grounded), independent of
    // ground friction: quadratic in speed, suit-dependent coefficient.
    Vec3<Acceleration> const air_drag_accel = airDragAccel(suit::airDrag(suit_row), prev_v);
    accel = accel + air_drag_accel;

    // Euler integration, now dimensionally checked: Speed + Acceleration *
    // Duration is a Speed (the compiler rejects any unit slip here).
    Vec3<Speed> new_v = prev_v + accel * k_physics_tick;

    /// \brief The magnitude of `v` in mm/s.
    auto const magnitude_mm_s = [](Vec3<Speed> const& v) {
        double const x = v.x.numerical_value_in(mm / s);
        double const y = v.y.numerical_value_in(mm / s);
        double const z = v.z.numerical_value_in(mm / s);
        return std::sqrt(x * x + y * y + z * z);
    };
    double const layer_dv_mm_s =
        effective_skiing ? magnitude_mm_s(movement_accel * k_physics_tick) : 0.0;

    SkiHold const ski_hold =
        skiHold(ski, new_v, prev.spawn.suit_type, jetting, prev.live.vitals.energy);
    new_v = ski_hold.velocity;
    if (ski_held && !jetting) {
        Vec3<double> const feet_up = ski.lock ? ski.surface.normal : skiUp(prev);
        new_v = skiApproachVelocity(map, solids, start_feet, volume, new_v, feet_up, ski.heading,
                                    keys.view_forward);
    }
    double const edge_dv_mm_s = ski_hold.edge_change_mm_s;
    Speed const lock_assist_applied = ski_hold.assist_applied;
    Speed const lock_assist_wanted = ski_hold.assist_wanted;

    JumpTake const jump_take = takeJumps(prev, input, now, held, grounded, keys.thrust, authored);
    bool const jump_rising_edge = jump_take.rising_edge;
    new_v = applyJumps(jump_take.jumps, ski, normal0, constraint, keys.view_forward,
                       prev.spawn.suit_type, new_v);
    new_v = applyDashes(dashes, grounded, normal0, constraint, keys.view_forward,
                        prev.spawn.suit_type, new_v);
    double const gravity_carried = jetting && jet.hovers ? 0.0 : 1.0 - gravity_bearing;
    new_v = flagCarryLoad(prev, prev_v, new_v, gravity_carried);

    BodyContacts const contacts =
        resolveBodyContacts(start_feet, new_v, volume, suit_row.mass, support.contact.face, now,
                            map, constraint, solids, rubber_patches);
    Vec3<Length> new_pos = contacts.feet;
    new_v = contacts.velocity;

    SkiMotion const lifted =
        skiLiftToLockLine(ski, map, volume.radiusMm(), SkiMotion{new_pos, new_v});
    new_pos = lifted.feet;
    new_v = lifted.velocity;

    // Hard-zero near-stationary velocity so floating-point residue can't
    // linger indefinitely.
    if (dot(new_v, new_v) < k_zero_velocity_threshold * k_zero_velocity_threshold) {
        new_v = Vec3<Speed>{};
    }

    bool const on_ground_out =
        contacts.end_contact.ground.has_value() &&
        new_pos.z.numerical_value_in(mm) <=
            contacts.end_contact.ground->height_mm.numerical_value_in(mm) + k_ground_epsilon_mm;
    bool const structure_supported_out = classifyFaceSupport(new_pos, volume, solids).supported;
    SkiEnd const ski_end =
        skiTickEnd(ski, input, jump_rising_edge, prev.spawn.suit_type, map, solids, new_pos, new_v);
    bool const skiing_out = ski_end.skiing;
    bool const ski_locked_out = ski_end.locked;
    bool const ski_preparing_out = ski_end.preparing;

    EnergyTick const energy =
        stepEnergy(prev, dashes.size(), jetting, lock_assist_applied, lock_assist_wanted);
    std::int32_t new_energy = energy.energy;
    std::int32_t const new_shield = stepShield(prev, now);

    SlotsTick slots = takeSlotSwitch(prev, input, now, authored);

    NanosecondI64 const tick_dt = k_physics_tick_ns * ns;

    MeleeTick const melee =
        takeMelee(prev, input, held, slots.current, authored, &late_energy_spent, &new_energy);
    decaySlotCooldowns(prev, now, &slots);
    takeMagazines(prev, input, held, authored, &slots);
    FireTick const fire = takeFire(prev, input, held, overcharged, melee.locks_weapons, &slots,
                                   authored, &late_energy_spent, &new_energy);

    PouchTick const pouch = refillPouch(prev, live_owned_placed_count, fire.railgun_rounds_spent);
    ArmStep const arm =
        takeArm(prev, input, held, overcharged, melee.locks_weapons, pouch, authored);

    PlayerState out;
    // Identity/bookkeeping the physics never touches but that must survive
    // every tick -- step() rebuilds `out` from scratch, so anything not copied
    // here silently resets (see PlayerState).
    out.spawn.agent_id = prev.spawn.agent_id;
    out.live.projectiles_spawned = prev.live.projectiles_spawned;
    out.live.body.position = toExactLengthPoint(new_pos);
    if (contacts.bounds.shape == PlayBoundsShape::k_circle &&
        !boundsContain(contacts.bounds,
                       static_cast<double>(toMillimeters(out.live.body.position.x)),
                       static_cast<double>(toMillimeters(out.live.body.position.y)))) {
        double const x_mm = new_pos.x.numerical_value_in(mm);
        double const y_mm = new_pos.y.numerical_value_in(mm);
        double const offset_x = x_mm - contacts.bounds.center_x_mm;
        double const offset_y = y_mm - contacts.bounds.center_y_mm;
        double const reach_mm = contacts.bounds.radius_mm + k_play_area_rounding_band_mm;
        if (offset_x * offset_x + offset_y * offset_y <= reach_mm * reach_mm) {
            BoundsPointMm const inside = clampToBoundsWholeMm(contacts.bounds, x_mm, y_mm);
            out.live.body.position.x = roundToMm(inside.x_mm) * mm;
            out.live.body.position.y = roundToMm(inside.y_mm) * mm;
        }
    }
    // The other end of this tick's swept capsule path (where the agent was
    // before this step), so resolveProjectileCollisions can sweep it.
    out.live.body.prev_position = prev.live.body.position;
    out.live.body.velocity = toExactSpeedVec(new_v);
    out.live.vitals.energy = new_energy;
    out.live.vitals.armor =
        prev.live.vitals
            .armor;  // step() never deals damage itself -- see applyDamage/
                     // applyArmorDamage (resolveProjectileCollisions/applyExplosionForce/
                     // resolveMeleeHits own that)
    out.live.vitals.shield = new_shield;
    out.live.vitals.last_damage =
        prev.live.vitals.last_damage;  // only applyDamage()/applyArmorDamage() ever
                                       // move this forward
    out.spawn.suit_type = prev.spawn.suit_type;
    out.spawn.team_id = prev.spawn.team_id;  // server-owned; the physics never changes it
    out.live.body.grounded = on_ground_out || structure_supported_out || ski_end.bears;
    out.live.body.ski_normal = skiing_out ? toStoredNormal(ski_end.surface.normal) : Vec3<double>{};
    out.live.body.ski_lock_drain_millis = energy.ski_lock_drain_millis;
    out.live.body.jet_drain_millis = energy.jet_drain_millis;
    out.live.body.jetting = jetting;
    out.live.body.jet_thrust_dir =
        jetting
            ? toStoredNormal(normalized(Vec3<double>{jet.accel.x.numerical_value_in(mm / (s * s)),
                                                     jet.accel.y.numerical_value_in(mm / (s * s)),
                                                     jet.accel.z.numerical_value_in(mm / (s * s))}))
            : Vec3<double>{};
    out.live.body.skiing = skiing_out;
    out.live.body.ski_heading = toStoredNormal(ski_heading);
    out.live.body.ski_locked = ski_locked_out;
    double const impact_dv_mm_s = contacts.removed_normal_speed.numerical_value_in(mm / s);
    out.live.body.attach_work_mm_s =
        ski_locked_out ? static_cast<std::uint16_t>(std::min<long long>(
                             65'535, std::llround(edge_dv_mm_s + layer_dv_mm_s + impact_dv_mm_s)))
                       : std::uint16_t{0};
    out.live.body.jump_cooldown_remaining = jump_take.cooldown;
    out.spawn.loadout.weapons = prev.spawn.loadout.weapons;
    out.live.slots.current = slots.current;
    out.live.slots.switched_at = slots.switched_at;
    out.live.slots.cooldown_remaining = slots.cooldowns;
    out.live.slots.magazine_rounds = fire.magazine_rounds;
    out.live.slots.magazine_reload_remaining = fire.magazine_reload_remaining;
    out.live.slots.spin_ns = fire.spin;
    out.live.arm.charge_ns = arm.charge;
    out.live.arm.cooldown_remaining = arm.cooldown;
    out.live.arm.item = prev.live.arm.item;
    out.spawn.arm_weapon = prev.spawn.arm_weapon;
    out.live.vitals.overcharge_remaining_ns = overchargeAfter(prev, dashes, authored);
    out.live.arm.items_ready = arm.items_ready;
    out.live.arm.refill_remaining_ns = pouch.refill_remaining;
    out.live.grapple = carriedGrapple(prev, arm.grapple_cut);
    out.live.melee.swing_remaining_ns = melee.swing;
    out.live.melee.cooldown_remaining = melee.cooldown;
    out.live.melee.swing_yaw = melee.swing_yaw;
    out.live.melee.swing_pitch = melee.swing_pitch;
    out.live.melee.deployed = melee.deployed;
    out.live.look.view_yaw = input.controls.view_yaw;
    out.live.look.view_pitch = input.controls.view_pitch;
    out.live.look.aim_target = input.controls.aim_target;
    out.live.look.laser_on = input.controls.laser_held;
    out.live.look.held = heldOf(input.controls);
    out.live.look.large_laser_off =
        nextLargeLaserOff(prev, out.live.slots.current, input.controls.laser_held);
    out.live.look.laser_warmup_ns = prev.live.look.laser_warmup_ns;
    out.live.look.laser_warmup_ns = nextLaserWarmup(out, now, tick_dt);
    PlayerDebugInfo debug;
    debug.gravity_accel = toVec3d(gravity_accel_for_mode);
    debug.movement_accel = toVec3d(movement_accel);
    debug.air_drag_accel = toVec3d(air_drag_accel);
    debug.thrust_accel = toVec3d(jet.accel);
    debug.net_accel = toVec3d(accel);
    debug.ground_normal = toVec3d(normal0);
    debug.ground_height_mm = contacts.end_contact.ground
                                 ? contacts.end_contact.ground->height_mm.numerical_value_in(mm)
                                 : 0.0;
    debug.jet_clearance_mm = jet.clearance_mm;

    if (held) {
        // The materialising shell never actually moves: undo whatever this tick's (input-starved)
        // movement pipeline computed for position/velocity/support and pin them to prev instead --
        // this is what makes an explosion's impulse (applyExplosionForce writes
        // prev.live.body.velocity between ticks) never displace a held body, since the very next
        // step() zeroes it again before integrating.
        out.live.body.position = prev.live.body.position;
        out.live.body.prev_position = prev.live.body.position;
        out.live.body.velocity = toExactSpeedVec(Vec3<Speed>{});
        out.live.body.grounded = prev.live.body.grounded;
        out.live.body.ski_normal = prev.live.body.ski_normal;
        out.live.body.ski_heading = prev.live.body.ski_heading;
        out.live.body.ski_locked = false;
        out.live.body.attach_work_mm_s = 0;
        out.live.body.jetting = false;
        out.live.body.jet_thrust_dir = Vec3<double>{};
        out.live.body.skiing = false;
    }
    NanosecondI64 const hold_floor = held && prev.spawn.hold_until_release
                                         ? NanosecondI64{k_physics_tick_ns * ns}
                                         : NanosecondI64{0 * ns};
    out.live.vitals.spawn_hold_remaining_ns = std::max<NanosecondI64>(
        hold_floor, prev.live.vitals.spawn_hold_remaining_ns - k_physics_tick_ns * ns);
    out.spawn.hold_until_release = prev.spawn.hold_until_release;

    PresentationSample presentation;
    presentation.agent_id = prev.spawn.agent_id;
    if (held) {
        presentation.structure_supported = support.face.supported;
    } else {
        presentation.ski_axis =
            skiing_out && ski_steered ? toStoredNormal(ski_heading) : Vec3<double>{};
        presentation.ski_preparing = ski_preparing_out;
        presentation.ski_lock_assisting = lock_assist_applied > 0.0 * mm / s;
        presentation.structure_supported = structure_supported_out;
    }
    presentation.dashed = dash_triggered;

    AgentStepOutput output;
    if (authored.applying()) {
        output.actions = authored.performed();
        output.rejected = authored.refuseRest();
    } else {
        auto const record = [&](ActionKind kind) -> AgentAction& {
            AgentAction action;
            action.kind = kind;
            action.tick = now;
            output.actions.push_back(action);
            return output.actions.back();
        };
        if (dash_triggered) record(ActionKind::k_dash).thrust = keys.thrust;
        if (jump_rising_edge) record(ActionKind::k_jump).thrust = keys.thrust;
        if (slots.switch_triggered) record(ActionKind::k_slot_switch).slot = slots.current;
        if (melee.commits) {
            AgentAction& swing = record(ActionKind::k_melee_swing);
            swing.basis.origin = out.live.body.position;
            swing.basis.yaw = melee.swing_yaw;
            swing.basis.pitch = melee.swing_pitch;
        }
        if (slots.manual_reload_started) record(ActionKind::k_reload).slot = slots.current;
        if (fire.requested) record(ActionKind::k_fire).slot = slots.current;
        if (arm.grapple_out && input.intents.throw_held) record(ActionKind::k_grapple_cut);
        if (arm.committed) record(ActionKind::k_arm_commit);
        if (arm.tick.launch) {
            record(arm.launches_grapple ? ActionKind::k_grapple_cast : ActionKind::k_arm_release);
        }
        if (arm.releases) record(ActionKind::k_arm_throw);
    }
    output.fire_requested = fire.fired_weapon != weapon::WeaponType::k_none;
    output.fired_weapon = fire.fired_weapon;
    output.throw_released = arm.releases;
    output.grapple_launched = arm.launches_grapple;
    output.melee_committed = melee.commits;
    output.impact_hitpoints = held ? 0 : contactArmorHitpoints(contacts.impact_demand);
    return AgentStep{std::move(out), output, debug, presentation};
}

}  // namespace unbound
