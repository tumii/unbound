#include "src/unbound/physics/physics_world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <variant>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/entity.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/movement.hpp"
#include "src/unbound/physics/rubber_patch.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/armor_hit.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/game/weapon_ttk.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/jet_ground_effect.hpp"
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

/// \brief Applies the crash damage `target` takes from `other` for the crash impulse `impulse`:
///   nothing unless `damageLands(other, target)`; otherwise `applyArmorDamage(target,
///   impactHitpoints(suit::describe(target).mass, impulse), now)`, and when that removed
///   hitpoints, the hurt direction toward `other`'s capsule centre and a `k_collision` DamageEvent
///   credited to `other`.
void applyCrashDamage(PlayerState& target, PlayerState const& other, MomentumF64 impulse,
                      TickPoint now, std::vector<DamageEvent>* damage_out, bool friendly_fire) {
    if (!damageLands(other.spawn.agent_id, other.spawn.team_id, target, friendly_fire)) return;
    std::int32_t const removed = applyArmorDamage(
        target, impactHitpoints(suit::describe(target.spawn.suit_type).mass, impulse), now);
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
            MomentumF64 const crash = crashImpulse(velocity_a, mass_a, velocity_b, mass_b, normal,
                                                   k_impact_bounce_fraction);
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

namespace {

/// \brief `state` with its vitals' energy replaced by `energy` -- the running state an in-time
///   gate reads after this tick's late actions have spent energy.
PlayerState withEnergy(PlayerState state, std::int32_t energy) {
    state.live.vitals.energy = energy;
    return state;
}

/// \brief One apply-mode step's authored action list: hands step() each kind's late actions (in
///   tick order) and its first in-time action, in step()'s own evaluation order, records the ones
///   step() performs, in that order, and the ones it refuses. Inert (`applying()` false) for a
///   deciding step.
class AuthoredActions {
   public:
    AuthoredActions(std::vector<AgentAction> const* actions, TickPoint now, std::uint64_t agent_id)
        : m_actions(actions),
          m_now(now),
          m_agent_id(agent_id),
          m_taken(actions != nullptr ? actions->size() : 0, false) {}

    /// \brief Whether this step applies an authored list.
    [[nodiscard]] bool applying() const { return m_actions != nullptr; }

    /// \brief Every untaken late action whose kind is `kind` or `other_kind`, now taken, ordered
    ///   by tick (list order among equal ticks); empty for a deciding step.
    std::vector<AgentAction const*> takeLate(ActionKind kind, ActionKind other_kind) {
        std::vector<AgentAction const*> late_actions;
        if (m_actions == nullptr) return late_actions;
        for (std::size_t i = 0; i < m_actions->size(); ++i) {
            AgentAction const& action = (*m_actions)[i];
            if (m_taken[i] || !late(action)) continue;
            if (action.kind != kind && action.kind != other_kind) continue;
            m_taken[i] = true;
            late_actions.push_back(&action);
        }
        std::ranges::stable_sort(late_actions, [](AgentAction const* a, AgentAction const* b) {
            return a->tick < b->tick;
        });
        return late_actions;
    }

    /// \brief `takeLate(kind, kind)`.
    std::vector<AgentAction const*> takeLate(ActionKind kind) { return takeLate(kind, kind); }

    /// \brief The first untaken in-time action of `kind`, now taken; nullptr when there is none
    ///   (always, for a deciding step).
    AgentAction const* takeInTime(ActionKind kind) {
        if (m_actions == nullptr) return nullptr;
        for (std::size_t i = 0; i < m_actions->size(); ++i) {
            AgentAction const& action = (*m_actions)[i];
            if (m_taken[i] || action.kind != kind || late(action)) continue;
            m_taken[i] = true;
            return &action;
        }
        return nullptr;
    }

    /// \brief Whether `action` is late: authored for a tick before the one being produced.
    [[nodiscard]] bool late(AgentAction const& action) const { return action.tick < m_now; }

    /// \brief How long ago `action`'s tick lies (0 for nullptr or an in-time action).
    [[nodiscard]] NanosecondI64 lagOf(AgentAction const* action) const {
        return action != nullptr ? NanosecondI64{m_now - action->tick} : fromNanos(0);
    }

    /// \brief Records `action` as performed when `passes`, else refuses it `k_gate_closed`;
    ///   returns `passes` (false for nullptr, which records nothing).
    bool admit(AgentAction const* action, bool passes) {
        if (action == nullptr) return false;
        if (passes) {
            m_performed.push_back(*action);
        } else {
            m_rejected.push_back(
                RejectedAction{m_agent_id, action->seq, ActionRejectReason::k_gate_closed});
        }
        return passes;
    }

    /// \brief The performed actions, in the order they were admitted.
    [[nodiscard]] std::vector<AgentAction> const& performed() const { return m_performed; }

    /// \brief Refuses every action never taken (a second in-time action of a kind, a release of
    ///   the wrong arm item) `k_gate_closed`, then returns every refusal.
    std::vector<RejectedAction> refuseRest() {
        if (m_actions != nullptr) {
            for (std::size_t i = 0; i < m_actions->size(); ++i) {
                if (m_taken[i]) continue;
                m_rejected.push_back(RejectedAction{m_agent_id, (*m_actions)[i].seq,
                                                    ActionRejectReason::k_gate_closed});
            }
        }
        return m_rejected;
    }

   private:
    std::vector<AgentAction> const* m_actions;
    TickPoint m_now;
    std::uint64_t m_agent_id;
    std::vector<bool> m_taken;
    std::vector<AgentAction> m_performed;
    std::vector<RejectedAction> m_rejected;
};

}  // namespace

// ISSUE 26-10-28-07 Held fire with a level view ignores the aim point's height after the first shot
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

    // Unwrapped once here, used throughout: velocity/position/energy
    // aren't quantity-typed yet, so the rest of this function stays in
    // plain double space.
    double const dt_seconds = k_physics_tick.numerical_value_in(s);

    // Capsule geometry, reused by the column classification, the face-support
    // classification and the push-out sweeps below. position is at the feet; the
    // axis centre is half a body up.
    Capsule const volume = suitCapsule(prev.spawn.suit_type);
    Length const cap_radius = volume.radiusMm();
    Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};

    Vec3<Length> const start_feet = toLengthVec(prev.live.body.position);
    Vec3<double> const up = skiUp(prev);

    // The stand surface is the top of the solid interval bearing the body --
    // on a region-free one-layer map that is the terrain, unchanged.
    VolumeContact const contact0 = classifyVolumeContact(
        map, FootprintDisc{prev.live.body.position.x, prev.live.body.position.y, cap_radius},
        prev.live.body.position.z);
    Vec3<double> normal0 = contact0.ground ? contact0.ground->normal : Vec3<double>{0.0, 0.0, 1.0};
    double const ground0_height_mm =
        contact0.ground ? contact0.ground->height_mm.numerical_value_in(mm) : 0.0;

    // Initiate/continue split (physics_world.hpp's step() doc, state.hpp's `jetting` field): a
    // burn already running (prev.live.body.jetting) only needs a nonempty pool to continue, but a
    // FRESH press needs enough banked for k_jet_initiate_ms of full-rate drain -- derived from this
    // k_energy_drain_per_second, never a separate literal, so the spin-up feels the same length
    // across armors.
    double const jet_initiate_threshold = k_energy_drain_per_second * (k_jet_initiate_ms / 1000.0);
    bool const jetting = input.controls.jet_held &&
                         (prev.live.body.jetting ? prev.live.vitals.energy > 0
                                                 : static_cast<double>(prev.live.vitals.energy) >=
                                                       jet_initiate_threshold);
    bool walk_grounded = contact0.ground.has_value() &&
                         static_cast<double>(prev.live.body.position.z.numerical_value_in(mm)) <=
                             ground0_height_mm + k_ground_epsilon_mm;

    Vec3<Speed> const prev_v{prev.live.body.velocity};

    FaceSupport const face0 = classifyFaceSupport(start_feet, volume, solids);
    if (face0.supported && (!walk_grounded || face0.height_mm >= ground0_height_mm)) {
        normal0 = face0.normal;
        walk_grounded = true;
    }

    double dir_x = 0.0;
    if (input.controls.move_left && !input.controls.move_right) dir_x = -1.0;
    if (input.controls.move_right && !input.controls.move_left) dir_x = 1.0;
    double const dir_z = static_cast<double>(input.controls.thrust_z);
    double dir_f = 0.0;
    if (input.controls.move_forward && !input.controls.move_back) dir_f = 1.0;
    if (input.controls.move_back && !input.controls.move_forward) dir_f = -1.0;

    // The horizontal accel direction ("walk direction") depends on the session
    // movement constraint (see MovementConstraint).
    //
    //  * CLAMPED: "left/right" runs along slice.direction (not always world x),
    //    so the playable slice can be reoriented; move_forward/move_back and
    //    view_yaw are ignored -- the heading IS the slice direction.
    //
    //  * UNCLAMPED (free heading): the horizontal heading comes from the input's
    //    quantized view_yaw. Forward/back (W/S) accelerate along (cos h, sin h);
    //    strafe (A/D) is that heading rotated to ego's left/right. view_pitch is
    //    NOT consumed -- pitch is aim/camera only, it never tilts thrust (jets
    //    are the vertical channel). Momentum is left world-space: only this
    //    accel direction follows the heading, the velocity is never rotated.
    // The same rule turns a dash's or a jump's own authored (move_x, move_f) into its direction
    // (walkDirectionFor below), so an applied impulse points exactly where a decided one would.
    Vec3<double> slice_dir{};
    if (constraint.clamped()) {
        Slice const& slice = constraint.slice();
        slice_dir = Vec3<double>{slice.direction.x, slice.direction.y, slice.direction.z};
    }
    double const view_heading = yawFromQuantum(input.controls.view_yaw);
    Vec3<double> const view_forward{std::cos(view_heading), std::sin(view_heading), 0.0};
    auto const walk_direction_for = [&](double move_x, double move_f) -> Vec3<double> {
        if (constraint.clamped()) return slice_dir * move_x;
        Vec3<double> const right_dir{view_forward.y, -view_forward.x, 0.0};
        return view_forward * move_f + right_dir * move_x;
    };
    Vec3<double> const walk_direction = walk_direction_for(dir_x, dir_f);
    bool const walk_direction_engaged = dot(walk_direction, walk_direction) > 1e-9;

    bool const ski_held = input.controls.ski_held;
    SkiSurface const ski0 =
        ski_held ? skiSurface(map, solids, start_feet, volume, up) : SkiSurface{};
    Vec3<Speed> const ski_tangential0 = prev_v - ski0.normal * dot(prev_v, ski0.normal);
    Speed const ski_tangential_speed0 = magnitude(ski_tangential0);
    bool const attach_held =
        input.controls.attach_held || (prev.live.body.ski_locked && input.intents.jump_pressed);
    bool const lock_wanted =
        !constraint.clamped() && attach_held && ski0.found && isSkiLockFace(ski0.normal, up) &&
        (prev.live.body.ski_locked || ski0.kind == SkiSurfaceKind::k_terrain ||
         skiLockBoardClearance(map, start_feet, ski0.normal, volume.radiusMm()) >= Length{});
    bool const effective_skiing =
        ski0.found &&
        !(walk_direction_engaged && ski_tangential_speed0 < k_ski_min_speed && !lock_wanted);
    bool const grounded =
        walk_grounded || (effective_skiing && ski0.distance <= k_ski_layer + k_ski_layer_ramp);
    bool const lock = lock_wanted && effective_skiing;
    if (effective_skiing) normal0 = ski0.normal;

    Vec3<double> ski_heading = prev.live.body.ski_heading;
    bool ski_steered = false;
    double lock_steer = 0.0;
    if (effective_skiing) {
        bool const moving = ski_tangential_speed0 > k_zero_velocity_threshold;
        Vec3<double> const velocity_heading = normalized(ski_tangential0);
        Vec3<double> const kept_heading = normalized(
            prev.live.body.ski_heading - normal0 * dot(prev.live.body.ski_heading, normal0));
        if (constraint.clamped()) {
            double along_sign = dot(prev.live.body.ski_heading, slice_dir) < 0.0 ? -1.0 : 1.0;
            Speed const slice_speed = dot(ski_tangential0, slice_dir);
            if (moving && slice_speed != 0.0 * mm / s) {
                along_sign = slice_speed < 0.0 * mm / s ? -1.0 : 1.0;
            }
            if (dir_x != 0.0) along_sign = dir_x;
            Vec3<double> const along = slice_dir * along_sign;
            ski_heading = normalized(along - normal0 * dot(along, normal0));
            ski_steered = walk_direction_engaged;
        } else {
            Vec3<double> const walk_on_surface =
                walk_direction - normal0 * dot(walk_direction, normal0);
            bool const walk_commands = dot(walk_on_surface, walk_on_surface) > 1e-9;
            bool const commanded = lock || walk_commands;
            Vec3<double> const base_heading =
                (!prev.live.body.skiing || !commanded) && moving ? velocity_heading : kept_heading;
            std::optional<Vec3<double>> command;
            bool lock_flip = false;
            if (lock) {
                Vec3<double> const level =
                    skiLockLine(normal0, up, view_forward, base_heading, input.controls.move_back);
                lock_steer = skiLockSteer(normal0, walk_direction_for(dir_x, 0.0));
                command = skiLockSteeredLine(level, normal0, up, lock_steer, prev_v);
                lock_flip = prev.live.body.ski_locked && dot(base_heading, level) < 0.0;
            } else if (walk_commands) {
                command = normalized(walk_on_surface);
            }
            if (command.has_value()) {
                ski_heading = !lock_flip && dot(base_heading, base_heading) > 0.5
                                  ? stepSkiHeading(base_heading, *command, normal0)
                                  : *command;
            } else {
                ski_heading = base_heading;
            }
            ski_steered = command.has_value();
        }
        ski_steered = ski_steered && dot(ski_heading, ski_heading) > 0.5;
    }

    // Dash: a direction held plus a jet double-tap within the window is an instant impulse in
    // that direction -- the mapper (input/keymap.hpp) already turned the double-tap into this
    // tick's dash_pressed edge, so step() only checks a direction is held and energy covers it.
    std::array<std::int8_t, 3> const thrust{static_cast<std::int8_t>(dir_x),
                                            static_cast<std::int8_t>(dir_f),
                                            static_cast<std::int8_t>(dir_z)};
    std::vector<AgentAction> dashes;
    std::int32_t late_energy_spent = 0;
    if (authored.applying()) {
        for (AgentAction const* late_dash : authored.takeLate(ActionKind::k_dash)) {
            bool const direction =
                late_dash->thrust[0] != 0 || late_dash->thrust[1] != 0 || late_dash->thrust[2] != 0;
            if (authored.admit(late_dash, !held && direction &&
                                              prev.live.vitals.energy - late_energy_spent >=
                                                  suit_row.dash_energy_cost)) {
                late_energy_spent += suit_row.dash_energy_cost;
                dashes.push_back(*late_dash);
            }
        }
        AgentAction const* const in_time_dash = authored.takeInTime(ActionKind::k_dash);
        if (authored.admit(in_time_dash, in_time_dash != nullptr && !held &&
                                             dashGate(withEnergy(prev, prev.live.vitals.energy -
                                                                           late_energy_spent),
                                                      in_time_dash->thrust))) {
            dashes.push_back(*in_time_dash);
        }
    } else if (input.intents.dash_pressed && dashGate(prev, thrust)) {
        AgentAction decided_dash;
        decided_dash.kind = ActionKind::k_dash;
        decided_dash.tick = now;
        decided_dash.thrust = thrust;
        dashes.push_back(decided_dash);
    }
    bool const dash_triggered = !dashes.empty();

    // Overcharge gate: read once, from `prev`, so this whole tick is
    // wholly overcharged or not (see isOvercharged in kinematics/agent_queries.hpp). Used below to
    // freeze regen, deaden the arm, and refuse arm-slot weapon fire.
    bool const overcharged = isOvercharged(prev);

    Vec3<Acceleration> const gravity_accel{0.0 * (mm / (s * s)), 0.0 * (mm / (s * s)), -k_gravity};
    double const ski_bearing =
        std::clamp(((k_ski_layer + k_ski_layer_ramp - ski0.distance) / k_ski_layer_ramp)
                       .numerical_value_in(mp_units::one),
                   0.0, 1.0);
    double const gravity_bearing =
        jetting ? 0.0 : (effective_skiing ? ski_bearing : (walk_grounded ? 1.0 : 0.0));
    Vec3<Acceleration> const gravity_accel_for_mode =
        gravity_accel - normal0 * (dot(gravity_accel, normal0) * gravity_bearing);
    Vec3<Acceleration> thrust_accel{};
    Vec3<Acceleration> movement_accel{};
    bool jump_rising_edge = false;
    // Decayed once, up front, so both the gate below and the new stored value (near the end of
    // this function) read the identical decayed figure rather than re-deriving it twice.
    NanosecondI64 const decayed_jump_cooldown = std::max<NanosecondI64>(
        0 * ns, prev.live.body.jump_cooldown_remaining - k_physics_tick_ns * ns);
    // -1 unless the thrust-vectoring branch below runs a clearance cast (the ground effect's
    // debug readout, see kinematics/jet_ground_effect.hpp).
    double jet_clearance_mm = -1.0;

    jump_rising_edge =
        grounded && input.intents.jump_pressed && jumpGate(grounded, decayed_jump_cooldown);
    Vec3<Acceleration> accel = gravity_accel_for_mode;
    bool const jet_hovers = !walk_direction_engaged && dir_z == 0.0;
    // ISSUE 26-09-03-03 Jet blast knockback
    if (jetting) {
        if (jet_hovers) {
            thrust_accel =
                Vec3<Acceleration>{0.0 * (mm / (s * s)), 0.0 * (mm / (s * s)), k_gravity};
            accel = accel + thrust_accel;
        } else {
            // Thrust vectoring: direction keys (left/right + up/down,
            // while jetting) set the thrust direction directly. The ground effect
            // (kinematics/jet_ground_effect.hpp) casts from the capsule's surface, opposite the
            // thrust direction, for how close the exhaust is to a solid surface, and scales the
            // thrust accordingly -- lift-off's weakest moment gets a kick that fades by
            // k_jet_ground_effect_range_mm. Energy drain is untouched (below, driven by
            // `jetting` alone).
            Vec3<double> const dir =
                normalized(Vec3<double>{walk_direction.x, walk_direction.y, dir_z});
            Vec3<double> const cast_dir = -dir;
            Vec3<Length> const capsule_center =
                toLengthVec(prev.live.body.position) + center_offset;
            double const capsule_radius_mm = cap_radius.numerical_value_in(mm);
            double const segment_length_mm = volume.segmentLengthMm().numerical_value_in(mm);
            double const cast_surface_offset_mm =
                capsule_radius_mm + segment_length_mm * 0.5 * std::abs(cast_dir.z);
            Vec3<double> const capsule_center_mm{capsule_center.x.numerical_value_in(mm),
                                                 capsule_center.y.numerical_value_in(mm),
                                                 capsule_center.z.numerical_value_in(mm)};
            Vec3<double> const cast_start_mm =
                capsule_center_mm + cast_dir * cast_surface_offset_mm;
            ClearanceHit const clearance =
                clearanceAlong(map, cast_start_mm, cast_dir, k_jet_ground_effect_range_mm,
                               k_jet_clearance_step_mm, k_jet_clearance_probe_mm);
            double const ground_effect_gain =
                clearance.hit ? jetGroundEffectGain(clearance.distance_mm) : 1.0;
            jet_clearance_mm = clearance.hit ? clearance.distance_mm : -1.0;
            thrust_accel = dir * thrustAccel(prev.spawn.suit_type) * ground_effect_gain;
            accel = accel + thrust_accel;
        }
    } else if (grounded) {
        // A press while the cooldown is still running is
        // ignored outright (not queued/buffered), the same shape as the melee/arm cooldown gates
        // elsewhere in this function.
        if (!effective_skiing) {
            movement_accel =
                groundModeAccel(prev.spawn.suit_type, prev_v, normal0, walk_direction, ski_held) +
                walkDriveAccel(prev.spawn.suit_type, prev_v, normal0, walk_direction);
        }
    }
    if (effective_skiing) {
        movement_accel = normal0 * skiLayerAccel(ski0.distance, dot(prev_v, normal0));
        if (!ski_steered) {
            movement_accel =
                movement_accel + skiOmnidirectionalAccel(prev.spawn.suit_type, prev_v, normal0);
        }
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
    double edge_dv_mm_s = 0.0;
    if (ski_steered) {
        Vec3<Speed> const before_edge = new_v;
        new_v = applySkiEdge(new_v, normal0, ski_heading, up, lock && lock_steer >= 0.0);
        edge_dv_mm_s = magnitude_mm_s(new_v - before_edge);
    }
    double const layer_dv_mm_s =
        effective_skiing ? magnitude_mm_s(movement_accel * k_physics_tick) : 0.0;

    Speed lock_assist_applied = 0.0 * mm / s;
    Speed lock_assist_wanted = 0.0 * mm / s;
    Acceleration const lock_thrust = thrustAccel(prev.spawn.suit_type);
    if (lock && ski_steered && !jetting) {
        double const full_tick_cost = k_energy_drain_per_second * dt_seconds;
        double const funded =
            std::min(1.0, static_cast<double>(prev.live.vitals.energy) / full_tick_cost);
        lock_assist_wanted =
            skiLockAssist(new_v, normal0, ski_heading, up, lock_thrust, 1.0).applied;
        SkiLockAssist const assist =
            skiLockAssist(new_v, normal0, ski_heading, up, lock_thrust, funded);
        new_v = assist.velocity;
        lock_assist_applied = assist.applied;
    }

    // jumpImpulse reads `new_v` (the velocity the impulse is about to land on) so its directional
    // component tops the body up to k_run_top_speed along walk_direction rather than adding on
    // top of it every time -- an unconditional add on every rising edge would let ski + direction +
    // jump-spam mint unbounded forward speed. That
    // alone leaves a second, independent source open: the ground-landing impact resolution
    // (resolveLandingVelocity, below) redirects some of a fall's own energy into extra horizontal
    // speed on every landing, and while skiing at speed that gain isn't taken back by ski friction
    // (deliberately near-zero) or leg drive (zero once already past k_run_top_speed) -- only air
    // drag does, over however long the body is exposed to it. A body that re-jumps the instant it
    // regrounds is airborne again before drag can catch up, so the gain
    // compounds across repeated hops -- so jump_rising_edge above additionally requires the
    // cooldown at/below 0, and a trigger restarts it at k_jump_min_interval, so consecutive hops
    // take longer and spend more of that longer cycle under drag (see suit.hpp's own doc).
    std::vector<AgentAction> jumps;
    NanosecondI64 new_jump_cooldown =
        jump_rising_edge ? k_jump_min_interval : decayed_jump_cooldown;
    if (authored.applying()) {
        for (AgentAction const* late_jump : authored.takeLate(ActionKind::k_jump)) {
            if (authored.admit(late_jump, !held)) {
                new_jump_cooldown = std::max<NanosecondI64>(
                    new_jump_cooldown, k_jump_min_interval - authored.lagOf(late_jump));
                jumps.push_back(*late_jump);
            }
        }
        AgentAction const* const in_time_jump = authored.takeInTime(ActionKind::k_jump);
        if (authored.admit(in_time_jump, in_time_jump != nullptr && !held &&
                                             jumpGate(grounded, new_jump_cooldown))) {
            new_jump_cooldown = k_jump_min_interval;
            jumps.push_back(*in_time_jump);
        }
        jump_rising_edge = !jumps.empty();
    } else if (jump_rising_edge) {
        AgentAction decided_jump;
        decided_jump.kind = ActionKind::k_jump;
        decided_jump.tick = now;
        decided_jump.thrust = thrust;
        jumps.push_back(decided_jump);
    }
    for (AgentAction const& jump : jumps) {
        Vec3<double> jump_direction = walk_direction_for(jump.thrust[0], jump.thrust[1]);
        Vec3<double> const face_h = normalized(Vec3<double>{normal0.x, normal0.y, 0.0});
        double const into_face = dot(jump_direction, face_h);
        if (lock && into_face < 0.0) jump_direction = jump_direction - face_h * into_face;
        Speed const toward_face = dot(new_v, normal0);
        if (lock && toward_face < 0.0 * mm / s) new_v = new_v - normal0 * toward_face;
        new_v = new_v + jumpImpulse(prev.spawn.suit_type, new_v, normal0, jump_direction);
    }
    for (AgentAction const& dash : dashes) {
        Vec3<double> const dash_walk = walk_direction_for(dash.thrust[0], dash.thrust[1]);
        Vec3<double> const world_dir =
            normalized(Vec3<double>{dash_walk.x, dash_walk.y, static_cast<double>(dash.thrust[2])});
        Vec3<double> const dash_dir =
            grounded ? normalized(world_dir - normal0 * dot(world_dir, normal0)) : world_dir;
        new_v = new_v + dash_dir * dashImpulse(prev.spawn.suit_type, dash_dir.z);
    }

    // Carried-flag load: the flag's own inertia and air drag act on its
    // carrier as one external correction, after every other velocity contribution this tick
    // (thrust/run/ski/jump/dash) and before position integration. Gravity's own contribution to
    // `new_v - prev_v` must never be shared (it accelerates both masses alike), so it is excluded
    // from `dv_non_gravity` by the share `accel` carried: none under a hover, `1 -
    // gravity_bearing` otherwise.
    if (prev.live.arm.item == ArmItem::k_flag) {
        Vec3<Speed> const dv = new_v - prev_v;
        Vec3<Speed> const gravity_dv = gravity_accel * k_physics_tick;
        // ISSUE 26-09-02-02 Jet gravity gating: record it once, document it, test it
        double const gravity_carried = jetting && jet_hovers ? 0.0 : 1.0 - gravity_bearing;
        Vec3<Speed> const dv_non_gravity = dv - gravity_dv * gravity_carried;
        NanosecondI64 const tick_dt = k_physics_tick_ns * ns;
        new_v = new_v + flagCarryVelocityCorrection(suit_row.mass, prev_v, dv_non_gravity, tick_dt);
    }

    Vec3<Length> new_pos = toLengthVec(prev.live.body.position) + new_v * k_physics_tick;
    SpeedSquaredF64 removed_speed_squared{};
    /// \brief Reflects `new_v` off `n` and returns true when the contact at the current `new_pos`
    ///   lies on an active rubber patch and is fast enough to bounce; false otherwise.
    auto const rubber_contact = [&](Vec3<double> const& n) {
        if (rubber_patches.empty()) return false;
        Length const body_radius{volume.radiusMm()};
        Vec3<Length> const axis_a{new_pos.x, new_pos.y, new_pos.z + body_radius};
        Vec3<Length> const axis_b{new_pos.x, new_pos.y,
                                  new_pos.z + Length{volume.heightMm()} - body_radius};
        if (!touchesRubberPatch(rubber_patches, now, axis_a, axis_b, body_radius, n)) return false;
        std::optional<Vec3<Speed>> const bounce = rubberBounce(new_v, n);
        if (!bounce) return false;
        new_v = *bounce;
        return true;
    };
    /// \brief resolveLandingWallVelocity on `new_v` against `n`, adding the squared horizontal
    ///   speed it removed to `removed_speed_squared`; a rubber contact reflects instead.
    auto const resolve_wall = [&](Vec3<double> const& n) {
        if (rubber_contact(n)) return;
        Vec3<Speed> const before{new_v.x, new_v.y, 0.0 * mm / s};
        new_v = resolveLandingWallVelocity(new_v, n);
        Vec3<Speed> const after{new_v.x, new_v.y, 0.0 * mm / s};
        removed_speed_squared += dot(before, before) - dot(after, after);
    };
    /// \brief resolveLandingVelocity on `new_v` against `n`, adding the squared speed it removed
    ///   to `removed_speed_squared`; a rubber contact reflects instead.
    auto const resolve_impact = [&](Vec3<double> const& n) {
        if (rubber_contact(n)) return;
        Vec3<Speed> const before = new_v;
        new_v = resolveLandingVelocity(new_v, n);
        removed_speed_squared += dot(before, before) - dot(new_v, new_v);
    };

    // Map edges are solid walls: clamp position and resolve the impact,
    // but never let it touch vertical (falling) motion -- see
    // resolveLandingWallVelocity. The confining area is the map's authored
    // play_bounds when set, else its own extent (effectivePlayBounds).
    // A clamped session's body lives on the slice line, so the wall it meets is where that line
    // leaves the play area (the chord end), met head-on along the line; clamping in the plane and
    // projecting back onto the line afterwards would leave the body outside whenever the line is
    // not perpendicular to the crossed wall.
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    std::array<std::optional<double>, 2> const chord =
        constraint.clamped() ? boundsLineCrossings(bounds, constraint.slice())
                             : std::array<std::optional<double>, 2>{};
    if (chord[0].has_value() && chord[1].has_value()) {
        Slice const& slice = constraint.slice();
        double const dir_x = slice.direction.x;
        double const dir_y = slice.direction.y;
        double const dir_sq = dir_x * dir_x + dir_y * dir_y;
        double const along = ((new_pos.x.numerical_value_in(mm) - slice.origin.x) * dir_x +
                              (new_pos.y.numerical_value_in(mm) - slice.origin.y) * dir_y) /
                             dir_sq;
        double const clamped_along = std::clamp(along, *chord[0], *chord[1]);
        if (clamped_along != along) {
            new_pos.x = (slice.origin.x + dir_x * clamped_along) * mm;
            new_pos.y = (slice.origin.y + dir_y * clamped_along) * mm;
            double const inward_sign = clamped_along > along ? 1.0 : -1.0;
            double const dir_len = std::sqrt(dir_sq);
            resolve_wall(
                Vec3<double>{inward_sign * dir_x / dir_len, inward_sign * dir_y / dir_len, 0.0});
        }
    } else if (bounds.shape == PlayBoundsShape::k_circle) {
        double const x_mm = new_pos.x.numerical_value_in(mm);
        double const y_mm = new_pos.y.numerical_value_in(mm);
        BoundsPointMm const clamped = clampToBounds(bounds, x_mm, y_mm);
        if (clamped.x_mm != x_mm || clamped.y_mm != y_mm) {
            new_pos.x = clamped.x_mm * mm;
            new_pos.y = clamped.y_mm * mm;
            resolve_wall(Vec3<double>{(bounds.center_x_mm - clamped.x_mm) / bounds.radius_mm,
                                      (bounds.center_y_mm - clamped.y_mm) / bounds.radius_mm, 0.0});
        }
    } else {
        Length const min_x = bounds.min_x_mm * mm;
        Length const max_x = bounds.max_x_mm * mm;
        Length const min_y = bounds.min_y_mm * mm;
        Length const max_y = bounds.max_y_mm * mm;
        if (new_pos.x < min_x) {
            new_pos.x = min_x;
            resolve_wall(Vec3<double>{1.0, 0.0, 0.0});
        } else if (new_pos.x > max_x) {
            new_pos.x = max_x;
            resolve_wall(Vec3<double>{-1.0, 0.0, 0.0});
        }
        if (new_pos.y < min_y) {
            new_pos.y = min_y;
            resolve_wall(Vec3<double>{0.0, 1.0, 0.0});
        } else if (new_pos.y > max_y) {
            new_pos.y = max_y;
            resolve_wall(Vec3<double>{0.0, -1.0, 0.0});
        }
    }

    // A contacted face only decelerates motion heading INTO it (every helper no-ops when the
    // velocity is along or away from the normal), so a resting body keeps whatever
    // jet/slide/blast velocity carries it off.
    auto const resolve_against_face = [&](Vec3<double> const& n) {
        if (std::abs(n.z) < k_structure_wall_max_normal_z) {
            resolve_wall(n);
        } else {
            resolve_impact(n);
        }
    };

    // Region boundaries are the map's own analytic vertical faces: sweep the
    // footprint from its pre-step feet to new_pos and stop where it first
    // reaches one, so lateral motion into a slab's interior is blocked where it
    // crosses rather than resolved vertically by the ground/ceiling clamps
    // below. Closed form rather than substepped, so ski speed cannot tunnel it.
    if (mapHasRegionBoundaries(map)) {
        // The boundary probe must cover every z the footprint occupies during
        // the sweep, not just its start pose.
        Length const climb = new_pos.z - start_feet.z;
        Length const drop = std::min(climb, Length{});
        Length const rise = std::max(climb, Length{});
        FootprintCylinder const swept =
            bodyCylinder(Vec3<Length>{start_feet.x, start_feet.y, start_feet.z + drop}, cap_radius,
                         volume.heightMm() + rise - drop);
        BoundarySweep const sweep = sweepBoundaries(map, swept, new_pos.x, new_pos.y);
        // A vertical face constrains horizontal motion only, so the crossing
        // clips x/y and leaves z to the clamps below -- clipping the fall too
        // would stall a body sliding down the boundary.
        if (sweep.hit && sweep.travel > 0.0) {
            new_pos.x = start_feet.x + (new_pos.x - start_feet.x) * sweep.travel;
            new_pos.y = start_feet.y + (new_pos.y - start_feet.y) * sweep.travel;
        } else if (sweep.hit) {
            Length const lateral_x = new_pos.x - start_feet.x;
            Length const lateral_y = new_pos.y - start_feet.y;
            double const lateral_mm =
                std::hypot(lateral_x.numerical_value_in(mm), lateral_y.numerical_value_in(mm));
            int const pieces =
                static_cast<int>(std::ceil(lateral_mm / (0.5 * cap_radius.numerical_value_in(mm))));
            if (pieces > 1) {
                Vec3<Length> slide{start_feet.x, start_feet.y, new_pos.z};
                for (int piece = 0; piece < pieces; ++piece) {
                    slide.x = slide.x + lateral_x / static_cast<double>(pieces);
                    slide.y = slide.y + lateral_y / static_cast<double>(pieces);
                    for (BoundaryPush const& push : boundaryPushOuts(
                             map, bodyCylinder(slide, cap_radius, volume.heightMm()))) {
                        slide = slide + push.normal * push.penetration;
                    }
                }
                new_pos.x = slide.x;
                new_pos.y = slide.y;
            }
        }
        for (BoundaryPush const& push :
             boundaryPushOuts(map, bodyCylinder(new_pos, cap_radius, volume.heightMm()))) {
            new_pos = new_pos + push.normal * push.penetration;
            resolve_against_face(push.normal);
        }
    }

    // Solid structures/deployables (boxes/wedges/pipes the heightfield can't express, plus any
    // placed deployable box) are push-out obstacles: sweep the capsule from its pre-step feet to
    // new_pos, stop at the first one it touches, and resolve out of each contacted face (solids
    // order, deterministic). Swept, not a single end-of-tick overlap, so a ski-speed body can't
    // tunnel a thin wall. No solids => the sweep never runs and terrain behavior is unchanged.
    if (!solids.empty()) {
        Vec3<Length> bottom_start{};
        Vec3<Length> top_start{};
        Vec3<Length> bottom_end{};
        Vec3<Length> top_end{};
        capsuleAxisEndpoints(start_feet + center_offset, volume, bottom_start, top_start);
        capsuleAxisEndpoints(new_pos + center_offset, volume, bottom_end, top_end);

        double hit_t = 0.0;
        std::vector<SurfaceContact> const contacts = sweptStructureContacts(
            solids, bottom_start, top_start, bottom_end, top_end, cap_radius, &hit_t);
        if (!contacts.empty() && hit_t > 0.0) {
            // Genuine mid-sweep hit: the body was clear at tick start and ran
            // into a face. Stop at first contact (no tunnelling), push out of
            // each contacted face, and cancel the into-face velocity.
            new_pos = start_feet + (new_pos - start_feet) * hit_t;
            for (SurfaceContact const& c : contacts) {
                new_pos = new_pos + c.normal * c.penetration;
                resolve_against_face(c.normal);
            }
        } else if (!contacts.empty()) {
            // Already overlapping at tick start (resting on a top, wedged on an
            // edge): snapping back to the start pose would trap the body every
            // tick. Let the tick's motion proceed, then de-penetrate at the END
            // pose and cancel only into-face velocity -- jets, explosions, and
            // tangential motion all carry it off. One-tick approximation: a face
            // first entered later this same tick is caught on the next.
            Vec3<Length> bottom_now{};
            Vec3<Length> top_now{};
            capsuleAxisEndpoints(new_pos + center_offset, volume, bottom_now, top_now);
            for (SurfaceContact const& c :
                 queryStructureContacts(solids, bottom_now, top_now, cap_radius)) {
                new_pos = new_pos + c.normal * c.penetration;
                resolve_against_face(c.normal);
            }
        }
    }

    // A cavern that closes by its own layers converging is a wedge, and a wedge
    // has no push-out: resolving it along a face normal still leaves the
    // tangential slide that carried the body in. So where the void between the
    // bearing layer and the one above it closes to less than the body, the
    // tick's lateral motion is clipped at that crossing and the motion the body
    // cannot spend is cancelled -- ahead of the vertical clamps below, which
    // therefore only ever run on a column the body fits in as well as it did at
    // tick start. A void bounded by a REGION needs none of this: a region's
    // boundary is a vertical face the sweep above already blocks. A single-layer
    // map has no layer above the bearing one, so both depths are zero and this
    // never engages.
    if (contact0.face.has_value() && contact0.face->origin == FaceOrigin::k_layer) {
        // ISSUE 26-10-27-02 pinchDepth treats a zero gap to the next layer as a wall at any height
        MilliMeterF64 const depth_start =
            pinchDepth(map, contact0.face->index, start_feet.x, start_feet.y, volume.heightMm());
        MilliMeterF64 const depth_end =
            pinchDepth(map, contact0.face->index, new_pos.x, new_pos.y, volume.heightMm());
        PinchClip const clip = clipPinch(depth_start, depth_end);
        if (clip.blocked) {
            Length const lateral_x = new_pos.x - start_feet.x;
            Length const lateral_y = new_pos.y - start_feet.y;
            new_pos.x = start_feet.x + lateral_x * clip.travel;
            new_pos.y = start_feet.y + lateral_y * clip.travel;
            // The blocked direction is the lateral motion itself: the pinch grew
            // along it and along nothing else this tick, so that is exactly the
            // component the body may no longer spend.
            double const lateral_mm =
                std::hypot(lateral_x.numerical_value_in(mm), lateral_y.numerical_value_in(mm));
            if (lateral_mm > 0.0) {
                resolve_wall(Vec3<double>{-lateral_x.numerical_value_in(mm) / lateral_mm,
                                          -lateral_y.numerical_value_in(mm) / lateral_mm, 0.0});
            }
        }
    }

    // Classified at the START-of-tick z, so the faces are the ones bounding the
    // gap the body was travelling in: a fast fall then lands on the slab top it
    // crossed instead of resolving against whatever it ended up inside. A column
    // holding a single interval (all terrain) classifies the same either way.
    // The face that bore the body at the start column keeps bearing it here, so
    // that same start-of-tick z cannot read a body carried onto HIGHER ground as
    // being under the slab it is walking on -- which would make the interval
    // beneath the slab its support and push it a body height into the rock.
    VolumeContact const contact1 =
        classifyVolumeContact(map, FootprintDisc{new_pos.x, new_pos.y, cap_radius},
                              prev.live.body.position.z, contact0.face);
    // A ceiling is the underside of the interval above: it stops the head from
    // below and is never stood on. Resolved before the ground snap, so a gap
    // shorter than the body leaves it standing on the floor rather than pushed
    // under it.
    if (contact1.ceiling) {
        MilliMeterF64 const head_room = contact1.ceiling->height_mm - volume.heightMm();
        if (new_pos.z > head_room) {
            new_pos.z = head_room;
            resolve_impact(contact1.ceiling->normal);
        }
    }
    if (contact1.ground && new_pos.z < contact1.ground->height_mm) {
        new_pos.z = contact1.ground->height_mm;
        resolve_impact(contact1.ground->normal);
    }

    // The wall/ground impact resolution above operates on the real 3D
    // normal, which generally isn't aligned with the slice -- so it (and
    // the slope/gravity interaction further up) can nudge the player
    // slightly off the line. Project back onto it once, here, rather
    // than after every individual step: the drift from a single tick is
    // far too small (sub-mm) to matter for sampling a terrain that only
    // varies over meters, so it's not worth re-sampling ground1 against
    // a "corrected" position just for this tick. Skipped entirely when
    // unclamped -- free heading has no line to hold the player to.
    if (constraint.clamped()) projectOntoSlice(constraint.slice(), &new_pos, &new_v);

    if (lock && ski0.kind != SkiSurfaceKind::k_terrain) {
        Length const board_clearance =
            skiLockBoardClearance(map, new_pos, normal0, volume.radiusMm());
        if (board_clearance < Length{}) {
            new_pos.z = new_pos.z - board_clearance;
            if (new_v.z < Speed{}) new_v.z = Speed{};
        }
    }

    // Hard-zero near-stationary velocity so floating-point residue can't
    // linger indefinitely.
    if (dot(new_v, new_v) < k_zero_velocity_threshold * k_zero_velocity_threshold) {
        new_v = Vec3<Speed>{};
    }

    bool const on_ground_out =
        contact1.ground.has_value() &&
        new_pos.z.numerical_value_in(mm) <=
            contact1.ground->height_mm.numerical_value_in(mm) + k_ground_epsilon_mm;
    bool const structure_supported_out = classifyFaceSupport(new_pos, volume, solids).supported;
    SkiSurface const ski1 = ski_held ? skiSurface(map, solids, new_pos, volume, up) : SkiSurface{};
    bool const skiing_out = effective_skiing && ski1.found;
    bool const ski_locked_out = lock && !jump_rising_edge && ski1.found &&
                                isSkiLockFace(ski1.normal, up) && input.controls.attach_held;
    bool ski_preparing_out = false;
    if (ski_held && !skiing_out) {
        SkiSurface const ahead =
            skiSurfaceWithin(map, solids, new_pos, volume, up, k_ski_prepare_range);
        ski_preparing_out = ahead.found && dot(new_v, ahead.normal) < 0.0 * mm / s;
    }

    std::int32_t new_energy = prev.live.vitals.energy;
    std::int32_t new_ski_lock_millis = prev.live.body.ski_lock_drain_millis;
    std::int32_t new_jet_drain_millis = prev.live.body.jet_drain_millis;
    new_energy -= suit_row.dash_energy_cost * static_cast<std::int32_t>(dashes.size());
    if (jetting) {
        // Milli-energy remainder, same reasoning as ski_lock_drain_millis: a naive
        // static_cast<int32_t>(energyDrainPerSecond() * dt_seconds) truncates toward zero every
        // tick, so whenever that product is not exactly whole the pool can stall short of exactly
        // 0 -- and the initiate/continue split above needs a real, reachable zero to end a burn on.
        new_jet_drain_millis += static_cast<std::int32_t>(
            std::llround(k_energy_drain_per_second * dt_seconds * 1000.0));
        std::int32_t const flat_drained = new_jet_drain_millis / 1000;
        new_jet_drain_millis -= flat_drained * 1000;
        new_energy -= flat_drained;
    } else {
        auto const lock_millis_for = [&](Speed added) {
            double const share =
                lock_thrust > 0.0 * (mm / (s * s))
                    ? (added / (lock_thrust * k_physics_tick)).numerical_value_in(mp_units::one)
                    : 0.0;
            return static_cast<std::int32_t>(
                std::llround(k_energy_drain_per_second * dt_seconds * share * 1000.0));
        };
        std::int32_t const lock_tick_millis = lock_millis_for(lock_assist_applied);
        bool const lock_assist_engaged = lock_millis_for(lock_assist_wanted) > 0;
        if (!isOvercharged(prev) && !lock_assist_engaged) {
            new_energy += static_cast<std::int32_t>(suit_row.energy_regen_per_second * dt_seconds);
        }
        new_ski_lock_millis += lock_tick_millis;
        std::int32_t const drained = new_ski_lock_millis / 1000;
        new_ski_lock_millis -= drained * 1000;
        new_energy -= drained;
    }
    new_energy = std::clamp(new_energy, 0, suit_row.energy);

    // Shield regen: gated by a hard no-damage window, then an exponential
    // hp/s rate -- see shieldRegenRateHpPerSecond's comment. Clamp in
    // `double` before narrowing to int32_t: the rate genuinely reaches
    // astronomically large values a few seconds into the curve, which
    // would be UB to truncate directly.
    double new_shield_hp = static_cast<double>(prev.live.vitals.shield);
    {
        // No recorded damage yet means the gate has been open since tick 0, so the ramp grows
        // with the previous tick itself -- same reasoning as stepDeployableShield's own
        // never-damaged branch (deployable_step.cpp). Pinning this at a constant (i.e. treating
        // "never damaged" as "damaged exactly k_shield_regen_delay ago, forever") would freeze
        // seconds_since_gate_opened at 0 on every call: shieldRegenRateHpPerSecond(0) is a small
        // but nonzero rate whose one-tick delta truncates to 0 under the int32 narrowing below, so
        // the shield would never leave 0.
        TickPoint const prev_tick = now - k_physics_tick_ns * ns;
        bool regen_open = true;
        double seconds_since_gate_opened = 0.0;
        if (prev.live.vitals.last_damage.has_value()) {
            NanosecondI64 const time_since_damage = prev_tick - *prev.live.vitals.last_damage;
            regen_open = time_since_damage >= k_shield_regen_delay;
            if (regen_open) {
                // value_cast to a double rep before asking for seconds: a direct
                // ns->s read on the int64 rep would be a lossy (truncating) unit
                // conversion mp-units rejects at compile time.
                seconds_since_gate_opened =
                    mp_units::value_cast<double>(time_since_damage - k_shield_regen_delay)
                        .numerical_value_in(s);
            }
        } else {
            seconds_since_gate_opened =
                mp_units::value_cast<double>(prev_tick - tickFromNanos(0)).numerical_value_in(s);
        }
        if (regen_open) {
            new_shield_hp += shieldRegenRateHpPerSecond(seconds_since_gate_opened) * dt_seconds;
        }
    }
    new_shield_hp = std::clamp(new_shield_hp, 0.0, static_cast<double>(k_shield_max_hitpoints));
    std::int32_t const new_shield = static_cast<std::int32_t>(new_shield_hp);

    // Weapon switching: applied on the tick it is requested -- there's no "next respawn" commit
    // point the way suit changes have, since swapping weapons mid-air is fine -- but the new slot
    // may not fire until the switch gate below has elapsed. Validated only against the inventory
    // itself (a slot holding k_none can't be switched to); the inventory's contents were already
    // validated against the equipped suit at spawn time (see loadout.hpp's validateLoadout), so
    // step() need not re-check suit fit every tick.
    // Swap bookkeeping: a genuine slot change stamps its tick as the start of the swap animation
    // and of the switch gate; otherwise the stamp carries. Applied switches chain: each is gated
    // against the slot the previous one left.
    std::uint8_t new_current_slot = prev.live.slots.current;
    std::optional<TickPoint> new_switched_at = prev.live.slots.switched_at;
    bool slot_switch_performed = false;
    if (authored.applying()) {
        PlayerState switching = prev;
        auto const perform_switch = [&](AgentAction const& action) {
            slot_switch_performed = true;
            switching.live.slots.current = action.slot;
            new_switched_at = action.tick;
        };
        for (AgentAction const* late_switch : authored.takeLate(ActionKind::k_slot_switch)) {
            if (authored.admit(late_switch, slotSwitchGate(switching, late_switch->slot))) {
                perform_switch(*late_switch);
            }
        }
        AgentAction const* const in_time_switch = authored.takeInTime(ActionKind::k_slot_switch);
        if (authored.admit(in_time_switch, in_time_switch != nullptr &&
                                               slotSwitchGate(switching, in_time_switch->slot))) {
            perform_switch(*in_time_switch);
        }
        new_current_slot = switching.live.slots.current;
    } else if (input.intents.select_slot.has_value() &&
               slotSwitchGate(prev, *input.intents.select_slot)) {
        new_current_slot = *input.intents.select_slot;
        new_switched_at = now;
        slot_switch_performed = true;
    }
    bool const slot_switch_triggered = new_current_slot != prev.live.slots.current;

    NanosecondI64 const tick_dt = k_physics_tick_ns * ns;

    // Melee: E ("always ready"), or fire_pressed with the melee slot equipped, commits a fixed
    // swing independent of current_slot/slot_cooldown_remaining -- resolveMeleeHits
    // (world_step.cpp) resolves its arc against the other agents on the tick it commits. The blade
    // has no energy cost (`melee_spec.energy_cost == 0`, so `prev.live.vitals.energy >=
    // melee_spec.energy_cost` is trivially true); the shock lance does --
    // a press with less energy currently banked than `energy_cost` is ignored outright (no swing,
    // no cooldown), same as an arm press during cooldown. While the swing is out (including the
    // commit tick) it locks the hand weapon's fire rule and the arm's launch below. A
    // hold-to-deploy weapon starts no swing; it stays out while the deploy level holds and locks
    // the same way.
    weapon::WeaponType const melee_weapon =
        prev.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& melee_spec = meleeOf(melee_weapon);
    bool const melee_holds_to_deploy = holdsToDeploy(melee_weapon);
    NanosecondI64 const melee_swing_length =
        melee_holds_to_deploy ? NanosecondI64{} : melee_spec.swing;
    NanosecondI64 const decayed_melee_cooldown =
        std::max<NanosecondI64>(0 * ns, prev.live.melee.cooldown_remaining - tick_dt);
    NanosecondI64 const decayed_melee_swing =
        std::max<NanosecondI64>(0 * ns, prev.live.melee.swing_remaining_ns - tick_dt);
    bool const melee_wants_to_swing =
        input.intents.melee_pressed ||
        (input.intents.fire_pressed &&
         new_current_slot == static_cast<std::uint8_t>(InventorySlot::k_melee));
    NanosecondI64 new_melee_swing = decayed_melee_swing;
    NanosecondI64 new_melee_cooldown = decayed_melee_cooldown;
    std::uint16_t new_melee_swing_yaw = prev.live.melee.swing_yaw;
    std::int16_t new_melee_swing_pitch = prev.live.melee.swing_pitch;
    int swings = 0;
    if (authored.applying()) {
        for (AgentAction const* late_swing : authored.takeLate(ActionKind::k_melee_swing)) {
            if (authored.admit(late_swing, !held && prev.live.vitals.energy - late_energy_spent >=
                                                        melee_spec.energy_cost)) {
                late_energy_spent += melee_spec.energy_cost;
                NanosecondI64 const lag = authored.lagOf(late_swing);
                new_melee_swing =
                    std::max<NanosecondI64>(new_melee_swing, melee_swing_length - lag);
                new_melee_cooldown =
                    std::max<NanosecondI64>(new_melee_cooldown, meleeCooldown(melee_weapon) - lag);
                new_melee_swing_yaw = late_swing->basis.yaw;
                new_melee_swing_pitch = late_swing->basis.pitch;
                ++swings;
            }
        }
        AgentAction const* const in_time_swing = authored.takeInTime(ActionKind::k_melee_swing);
        if (authored.admit(in_time_swing, in_time_swing != nullptr && !held &&
                                              meleeGate(withEnergy(prev, prev.live.vitals.energy -
                                                                             late_energy_spent),
                                                        new_melee_cooldown))) {
            new_melee_swing = melee_swing_length;
            new_melee_cooldown = meleeCooldown(melee_weapon);
            new_melee_swing_yaw = in_time_swing->basis.yaw;
            new_melee_swing_pitch = in_time_swing->basis.pitch;
            ++swings;
        }
    } else if (melee_wants_to_swing && meleeGate(prev, decayed_melee_cooldown)) {
        new_melee_swing = melee_swing_length;
        new_melee_cooldown = meleeCooldown(melee_weapon);
        new_melee_swing_yaw = input.controls.view_yaw;
        new_melee_swing_pitch = input.controls.view_pitch;
        swings = 1;
    }
    bool const melee_commits = swings > 0;
    bool const melee_deploy_level =
        input.controls.melee_held ||
        (input.controls.fire_held &&
         new_current_slot == static_cast<std::uint8_t>(InventorySlot::k_melee));
    bool const new_melee_deployed =
        melee_holds_to_deploy &&
        (melee_commits || (prev.live.melee.deployed && melee_deploy_level));
    bool const melee_locks_other_weapons = new_melee_swing > 0 * ns || new_melee_deployed;
    // The wielder pays `energy_cost` once per committed swing, hit or
    // miss (0 for the blade, a no-op) -- applied on top of this same tick's regen/drain, clamped
    // back into range the same way every other energy change on this tick already is.
    for (int swing = 0; swing < swings && melee_spec.energy_cost > 0; ++swing) {
        new_energy = std::clamp(new_energy - melee_spec.energy_cost, 0, suit_row.energy);
    }

    // Passive reload: every slot's cooldown decays this tick -- the equipped one at full speed,
    // every other at half speed -- regardless of whether anything fires. Tick-driven (dt_seconds,
    // not wall-clock), so recovery is identical at any render frame rate; harmless to keep
    // decaying an empty slot's entry, simpler than special-casing.
    std::array<NanosecondI64, k_inventory_slot_count> new_cooldowns =
        prev.live.slots.cooldown_remaining;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        double const reload_rate = i == new_current_slot ? 1.0 : 0.5;
        NanosecondI64 const recovered =
            static_cast<std::int64_t>(dt_seconds * 1e9 * reload_rate) * ns;
        new_cooldowns[i] = std::max<NanosecondI64>(0 * ns, new_cooldowns[i] - recovered);
    }
    if (slot_switch_performed) {
        NanosecondI64 const switch_elapsed = now - *new_switched_at;
        NanosecondI64 const switch_remaining = std::max<NanosecondI64>(
            0 * ns, slotSwitchDuration(prev.spawn.suit_type, prev.spawn.loadout.weapons,
                                       static_cast<InventorySlot>(new_current_slot)) -
                        switch_elapsed);
        new_cooldowns[new_current_slot] =
            std::max<NanosecondI64>(new_cooldowns[new_current_slot], switch_remaining);
    }

    // Magazine rule: every slot's magazine timer decays and, where the start rule
    // fires, a fresh reload begins -- computed from `prev`'s own rounds/timer BEFORE this tick's
    // fire decision, so a reload that starts this tick already blocks a fire this tick (rule 2's
    // `can_fire` folds straight into the fire gate below) and a fire that empties the magazine
    // starts its reload on the NEXT tick (rule 2a sees `rounds == 0` then, not this one). A row
    // whose weapon isn't a magazine weapon (`magazineRounds(spec.type) == 0`) always ticks to `{0,
    // 0, true}`, so it never touches the fire gate.
    bool const reload_pressed = !authored.applying() && input.intents.reload_pressed;
    std::array<MagazineTick, k_inventory_slot_count> magazine_ticks{};
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        magazine_ticks[i] = stepMagazine(
            weapon::describe(prev.spawn.loadout.weapons[i]), prev.live.slots.magazine_rounds[i],
            prev.live.slots.magazine_reload_remaining[i], i == new_current_slot,
            i == new_current_slot && i != prev.live.slots.current, reload_pressed, tick_dt);
    }
    bool const manual_reload_started =
        reload_pressed &&
        magazine_ticks[new_current_slot].reload_remaining !=
            stepMagazine(weapon::describe(prev.spawn.loadout.weapons[new_current_slot]),
                         prev.live.slots.magazine_rounds[new_current_slot],
                         prev.live.slots.magazine_reload_remaining[new_current_slot], true,
                         new_current_slot != prev.live.slots.current, false, tick_dt)
                .reload_remaining;
    if (authored.applying()) {
        auto const reload_startable = [&](std::uint8_t slot) {
            weapon::WeaponType const weapon = prev.spawn.loadout.weapons[slot];
            MagazineTick const& magazine = magazine_ticks[slot];
            return magazineRounds(weapon) > 0 && magazine.reload_remaining == 0 * ns &&
                   magazine.rounds < magazineRounds(weapon);
        };
        for (AgentAction const* late_reload : authored.takeLate(ActionKind::k_reload)) {
            std::uint8_t const slot = late_reload->slot;
            if (!authored.admit(late_reload, !held && reload_startable(slot))) continue;
            weapon::WeaponType const weapon = prev.spawn.loadout.weapons[slot];
            MagazineTick& reloading = magazine_ticks[slot];
            NanosecondI64 const remaining = magazineReload(weapon) - authored.lagOf(late_reload);
            if (remaining <= 0 * ns) {
                reloading.rounds = magazineRounds(weapon);
                reloading.reload_remaining = 0 * ns;
            } else {
                reloading.reload_remaining = remaining;
            }
            reloading.can_fire = reloading.rounds > 0 && reloading.reload_remaining == 0 * ns;
        }
        AgentAction const* const in_time_reload = authored.takeInTime(ActionKind::k_reload);
        if (authored.admit(in_time_reload, in_time_reload != nullptr && !held &&
                                               in_time_reload->slot == new_current_slot &&
                                               reload_startable(new_current_slot))) {
            MagazineTick& reloading = magazine_ticks[new_current_slot];
            reloading.reload_remaining =
                magazineReload(prev.spawn.loadout.weapons[new_current_slot]);
            reloading.can_fire = false;
        }
    }

    // Fire decision: the equipped slot's own catalogue row says whether it's full-auto (fires
    // every tick fire_held is true, cooldown permitting) or semi-auto (only fires on fire_held's
    // rising edge, mirroring the jump/jet rising-edge pattern above -- holding the mouse down on a
    // single-shot weapon doesn't auto-repeat). Resets that slot's own cooldown entry immediately
    // so the next tick's decay starts from a full cooldown, not zero. Locked out entirely while a
    // melee swing is out -- a fire_pressed spent committing (or arriving during) that swing is
    // lost, not queued, same as firing on cooldown. The railgun
    // (`InventorySlot::k_arm` equipped with `weapon::WeaponType::k_railgun`, only reachable when
    // `arm_item == ArmItem::k_weapon`, validateLoadout's own invariant) additionally needs
    // `prev.live.arm.items_ready > 0` -- the pouch below is its ammo -- and a fire decrements it
    // (`new_items_ready` isn't computed until the refill block below runs). A
    // magazine weapon additionally needs `magazine_ticks[new_current_slot].can_fire` (rounds > 0
    // and no reload running, computed above from `prev`'s own values) -- `{0, 0, true}` for every
    // non-magazine row leaves this a no-op for them. While overcharged the
    // arm-slot weapon (the railgun, InventorySlot::k_arm) never fires -- refused like an
    // empty-cooldown press, so `new_cooldowns[k_arm]` is left untouched below, exactly as any
    // other refused press already leaves it.
    weapon::WeaponType const new_current_weapon = prev.spawn.loadout.weapons[new_current_slot];
    int railgun_rounds_spent = 0;
    weapon::WeaponType fired_weapon = weapon::WeaponType::k_none;
    for (AgentAction const* late_fire : authored.takeLate(ActionKind::k_fire)) {
        std::uint8_t const slot = late_fire->slot;
        weapon::WeaponType const weapon = prev.spawn.loadout.weapons[slot];
        bool const has_round = magazineRounds(weapon) == 0 || magazine_ticks[slot].rounds > 0;
        bool const has_ammo = weapon != weapon::WeaponType::k_railgun ||
                              prev.live.arm.items_ready > railgun_rounds_spent;
        bool const fires_rounds = weapon::projectile(weapon) != weapon::ProjectileType::k_none;
        std::int32_t const energy_cost = weapon::fireEnergyCost(weapon);
        bool const has_energy = prev.live.vitals.energy - late_energy_spent >= energy_cost;
        if (!authored.admit(late_fire,
                            !held && fires_rounds && has_round && has_ammo && has_energy))
            continue;
        late_energy_spent += energy_cost;
        new_energy = std::clamp(new_energy - energy_cost, 0, suit_row.energy);
        new_cooldowns[slot] = std::max<NanosecondI64>(
            new_cooldowns[slot],
            firingPropertiesForWeapon(weapon).fire_cooldown - authored.lagOf(late_fire));
        if (magazineRounds(weapon) > 0) {
            MagazineTick& magazine = magazine_ticks[slot];
            --magazine.rounds;
            magazine.can_fire = magazine.rounds > 0 && magazine.reload_remaining == 0 * ns;
        }
        if (weapon == weapon::WeaponType::k_railgun) ++railgun_rounds_spent;
        fired_weapon = weapon;
    }
    bool const fire_rising_edge = input.intents.fire_pressed;
    bool const is_automatic_weapon = weapon::describe(new_current_weapon).firing.automatic;
    bool const railgun_has_ammo = new_current_weapon != weapon::WeaponType::k_railgun ||
                                  prev.live.arm.items_ready > railgun_rounds_spent;
    bool const arm_slot_overcharge_blocked =
        overcharged && new_current_slot == static_cast<std::uint8_t>(InventorySlot::k_arm);
    FireGateInputs fire_gate;
    fire_gate.melee_locks_weapons = melee_locks_other_weapons;
    fire_gate.arm_slot_overcharge_blocked = arm_slot_overcharge_blocked;
    fire_gate.slot_cooldown = new_cooldowns[new_current_slot];
    fire_gate.railgun_has_ammo = railgun_has_ammo;
    fire_gate.magazine_can_fire = magazine_ticks[new_current_slot].can_fire;
    NanosecondI64 const spinup = weaponSpinup(new_current_weapon);
    NanosecondI64 new_spin = 0 * ns;
    bool new_spin_rising = false;
    if (spinup > 0 * ns) {
        NanosecondI64 const spin_base =
            slot_switch_triggered ? NanosecondI64{0 * ns} : prev.live.slots.spin_ns;
        new_spin_rising = input.controls.fire_held && !held;
        new_spin = new_spin_rising ? std::min<NanosecondI64>(spin_base + tick_dt, spinup)
                                   : std::max<NanosecondI64>(spin_base - tick_dt, 0 * ns);
    }
    fire_gate.spun_up = new_spin >= spinup;
    fire_gate.energy_covers =
        prev.live.vitals.energy - late_energy_spent >= weapon::fireEnergyCost(new_current_weapon);
    AgentAction const* const in_time_fire = authored.takeInTime(ActionKind::k_fire);
    bool const fire_requested =
        authored.applying()
            ? authored.admit(in_time_fire, in_time_fire != nullptr && !held &&
                                               in_time_fire->slot == new_current_slot &&
                                               fireGate(fire_gate))
            : (is_automatic_weapon ? input.controls.fire_held : fire_rising_edge) &&
                  fireGate(fire_gate);
    if (fire_requested) {
        new_cooldowns[new_current_slot] =
            firingPropertiesForWeapon(new_current_weapon).fire_cooldown;
        fired_weapon = new_current_weapon;
        if (new_current_weapon == weapon::WeaponType::k_railgun) ++railgun_rounds_spent;
        new_energy =
            std::clamp(new_energy - weapon::fireEnergyCost(new_current_weapon), 0, suit_row.energy);
    }
    std::array<std::uint8_t, k_inventory_slot_count> new_magazine_rounds{};
    std::array<NanosecondI64, k_inventory_slot_count> new_magazine_reload_remaining{};
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        new_magazine_rounds[i] = magazine_ticks[i].rounds;
        new_magazine_reload_remaining[i] = magazine_ticks[i].reload_remaining;
    }
    if (fire_requested && magazineRounds(new_current_weapon) > 0) {
        --new_magazine_rounds[new_current_slot];
    }

    // Grenade pouch refill: sequential, one slot at a time -- a tick where the pouch is short and
    // no refill is currently running (timer == 0) starts a fresh armReloadNs(prev.live.arm.item)
    // countdown; otherwise the running countdown just decays, granting one item back and
    // resetting to 0 when it reaches 0 (the FOLLOWING tick starts the next countdown if still
    // short). Computed from `prev`'s own count/timer, ahead of the arm's own commit/launch
    // decision below, so a launch this same tick decrements the freshly-refilled count, not last
    // tick's. `armCapacity`/`armReloadNs` (weapon.hpp) read `prev.live.arm.item`, so a protector
    // pouch (capacity 1, 50s reload) refills exactly like a grenade pouch of size 1 would. The
    // pouch of a mine loadout (`armCarriesMines`) or a marker loadout instead refills toward
    // `armCapacity` minus `live_owned_placed_count` -- a placed item still live on
    // the field counts against the carry capacity exactly like an unspent pouch slot, so the pouch
    // stops regenerating once carried + placed reaches the loadout's own cap.
    std::uint8_t new_items_ready = prev.live.arm.items_ready;
    NanosecondI64 new_refill_remaining = prev.live.arm.refill_remaining_ns;
    std::uint8_t const full_capacity = armCapacity(prev.spawn.suit_type, prev.live.arm.item);
    bool const pouch_tied_to_placed = armCarriesMines(prev.live.arm.item, prev.spawn.arm_weapon) ||
                                      prev.live.arm.item == ArmItem::k_marker_turret;
    std::uint8_t const refill_capacity =
        pouch_tied_to_placed
            ? static_cast<std::uint8_t>(full_capacity > live_owned_placed_count
                                            ? full_capacity - live_owned_placed_count
                                            : 0)
            : full_capacity;
    if (new_items_ready < refill_capacity) {
        if (new_refill_remaining <= 0 * ns) {
            new_refill_remaining = armReloadNs(prev.live.arm.item);
        } else {
            new_refill_remaining = std::max<NanosecondI64>(0 * ns, new_refill_remaining - tick_dt);
            if (new_refill_remaining <= 0 * ns) {
                new_refill_remaining = 0 * ns;
                ++new_items_ready;
            }
        }
    } else {
        new_refill_remaining = 0 * ns;
    }
    for (int round = 0; round < railgun_rounds_spent && new_items_ready > 0; ++round) {
        --new_items_ready;
    }

    // The arm: an independent second launcher -- spins up on a throw_held press and launches on
    // release once fully charged, per stepArm, so a hand weapon fired via the block above never
    // pauses while the arm charges/throws. `release_locked` is melee_locks_other_weapons: while a
    // melee swing is out, the charge keeps counting but cannot release, so a release mid-swing
    // launches on the first tick after instead (E never
    // sets `held`, only `release_locked`, so a melee-only swing with no throw_held press never
    // commits a charge at all). `arm.items_ready` gates the COMMIT (an empty pouch never even
    // starts charging); the launch itself decrements it just below.
    // `armUsesThrowKey(prev.live.arm.item)` is false for `k_weapon` (F only selects the arm slot;
    // the arm weapon fires through the ordinary fire path above, never stepArm), so `arm_held` is
    // always false and this never charges/launches for it. `armSpinupNs`/`armFireCooldownNs`
    // (weapon.hpp) read `prev.live.arm.item` the same way `armCapacity`/`armReloadNs` do above --
    // 0.5s/300ms for a grenade or the protector, 0.5s/1.5s for the grapple (a tap casts once the
    // charge reaches the spin-up). While a grapple
    // is flying or attached (`grappleCutGate`), a `throw_held` tick CUTS the rope instead
    // of charging a new cast -- consumed here (`arm_held` forced false) so the same held press can
    // never also commit a fresh cast; the tether fields/arm charge/cooldown are reset in `out`
    // below, and `arm.items_ready` is left untouched (no launch happens on a cut tick, so the
    // ordinary decrement below never fires).
    // While overcharged the arm is inert -- a flying or attached rope is cut exactly
    // like an explicit throw_held cut (`grapple_out` alone is enough, no press needed), and
    // `arm_held` is forced false so no fresh commit ever starts. Any charge already in progress is
    // cancelled outright (not merely paused): `arm_charge_input` feeds stepArm a charge of 0 while
    // overcharged, so with `held` also false it can neither keep counting nor spuriously launch on
    // release -- the tick overcharge ends, the arm starts a genuinely fresh charge, never resumes
    // the cancelled one.
    bool const grapple_out = grappleCutGate(prev);
    bool cut_requested = input.intents.throw_held;
    NanosecondI64 cut_lag = 0 * ns;
    if (authored.applying()) {
        cut_requested = false;
        for (AgentAction const* late_cut : authored.takeLate(ActionKind::k_grapple_cut)) {
            if (authored.admit(late_cut, !held && grapple_out && !cut_requested)) {
                cut_requested = true;
                cut_lag = authored.lagOf(late_cut);
            }
        }
        AgentAction const* const in_time_cut = authored.takeInTime(ActionKind::k_grapple_cut);
        if (authored.admit(in_time_cut,
                           in_time_cut != nullptr && !held && grapple_out && !cut_requested)) {
            cut_requested = true;
            cut_lag = 0 * ns;
        }
    }
    bool const grapple_cut = grapple_out && (cut_requested || overcharged);
    ActionKind const release_kind = prev.live.arm.item == ArmItem::k_grapple
                                        ? ActionKind::k_grapple_cast
                                        : ActionKind::k_arm_release;
    std::vector<AgentAction const*> const late_arm =
        authored.takeLate(ActionKind::k_arm_commit, release_kind);
    AgentAction const* const commit_action = authored.takeInTime(ActionKind::k_arm_commit);
    AgentAction const* const release_action = authored.takeInTime(release_kind);
    NanosecondI64 const arm_reload_ns = armFireCooldownNs(prev.live.arm.item);
    NanosecondI64 const arm_spinup_ns = armSpinupNs(prev.live.arm.item);
    NanosecondI64 arm_charge_input = overcharged ? fromNanos(0) : prev.live.arm.charge_ns;
    NanosecondI64 arm_cooldown_input = prev.live.arm.cooldown_remaining;
    std::uint8_t arm_items_input = prev.live.arm.items_ready;
    bool arm_launched = false;
    for (AgentAction const* late_arm_action : late_arm) {
        NanosecondI64 const lag = authored.lagOf(late_arm_action);
        if (late_arm_action->kind == ActionKind::k_arm_commit) {
            bool const pouch_ready = !held && !grapple_cut && !overcharged &&
                                     armUsesThrowKey(prev.live.arm.item) &&
                                     arm_charge_input == 0 * ns && new_items_ready > 0;
            if (authored.admit(late_arm_action, pouch_ready)) arm_charge_input = lag;
            continue;
        }
        bool const charged =
            !held && arm_charge_input > 0 * ns && arm_charge_input + tick_dt >= arm_spinup_ns;
        if (!authored.admit(late_arm_action, charged)) continue;
        arm_charge_input = 0 * ns;
        arm_cooldown_input =
            std::max<NanosecondI64>(arm_cooldown_input, arm_reload_ns - lag + tick_dt);
        if (new_items_ready > 0) --new_items_ready;
        if (arm_items_input > 0) --arm_items_input;
        arm_launched = true;
    }
    bool const throw_key_held =
        authored.applying() ? !held && (arm_charge_input == 0 * ns ? commit_action != nullptr
                                                                   : release_action == nullptr)
                            : input.intents.throw_held;
    bool const arm_held =
        !grapple_cut && !overcharged && throw_key_held && armUsesThrowKey(prev.live.arm.item);
    ArmTick const arm_tick =
        stepArm(arm_charge_input, arm_cooldown_input, arm_held, melee_locks_other_weapons,
                arm_items_input, arm_spinup_ns, arm_reload_ns, tick_dt);
    bool const arm_committed = arm_charge_input == 0 * ns && arm_tick.charge > 0 * ns;
    bool const in_time_launch = arm_tick.launch;
    NanosecondI64 const stepped_arm_cooldown = arm_tick.cooldown;
    if (in_time_launch && new_items_ready > 0) --new_items_ready;
    arm_launched = arm_launched || in_time_launch;
    authored.admit(commit_action, arm_committed);
    authored.admit(release_action, in_time_launch);
    bool const arm_launches_grapple = arm_launched && prev.live.arm.item == ArmItem::k_grapple;
    // The thrown object itself spawns not on the COMMIT tick (arm_tick.launch, which still gates
    // the arm.items_ready decrement above and the grapple cast below) but on the tick the arm's own
    // visible throw swing finishes (arm_pose.hpp's ArmPhase::k_throw reaching progress 1, hand at
    // throwOrigin/release_hand), so the release coincides with the arm reaching the top of
    // the over-the-shoulder swing. `armMotion`'s own `k_throw` window is
    // `[reload - k_arm_throw_swing_ns, reload)` of `arm.cooldown_remaining` counting down from
    // `reload`, so `arm_release_threshold` is `arm.cooldown_remaining`'s value at that window's own
    // close; catching the tick `cooldown` crosses it (strictly above before, at-or-below after)
    // finds that instant exactly once per throw, the same "did we cross this tick" idiom
    // `stepArm`'s own `launch` edge uses. Never true for the grapple (no throw-swing curve or
    // thrown projectile of its own -- see `arm_launches_grapple` above).
    // A release this tick is ITSELF suppressed while overcharged, even
    // though the charge that earned it committed (and paid its pouch slot) on some earlier,
    // not-yet-overcharged tick -- isOvercharged's own doc lists "no grenade/mine/deployable
    // throw" without exempting a throw already mid-swing, and for a flag specifically this is
    // the only thing that stops launchFlag's throw-speed launch from beating
    // dropFlagsOfOverchargedCarriers to it (both this tick, the throw loop before the drop pass
    // in stepWorld's own order). On that tick (armThrowRefunded) the cancelled throw is refunded:
    // the pouch/mine-slot decrement paid at COMMIT time is given back (+1, capped at
    // `full_capacity`) and `arm.cooldown_remaining` is cleared, so no projectile, deployable or
    // flag throw spawns, the item is back in the pouch and the arm can commit a fresh charge as
    // soon as overcharge ends. A cancelled grapple cast or flag throw is never refunded.
    bool const throw_refunded = armThrowRefunded(prev, stepped_arm_cooldown);
    bool arm_releases_this_tick = !authored.applying() && armThrowGate(prev, stepped_arm_cooldown);
    // ISSUE 26-11-03-22 overcharge refund leftovers (late throw after a refund).
    for (AgentAction const* late_throw : authored.takeLate(ActionKind::k_arm_throw)) {
        if (authored.admit(late_throw, prev.live.arm.item != ArmItem::k_grapple && !overcharged)) {
            arm_releases_this_tick = true;
        }
    }
    AgentAction const* const in_time_throw = authored.takeInTime(ActionKind::k_arm_throw);
    if (authored.admit(in_time_throw,
                       in_time_throw != nullptr && armThrowGate(prev, stepped_arm_cooldown))) {
        arm_releases_this_tick = true;
    }

    PlayerState out;
    // Identity/bookkeeping the physics never touches but that must survive
    // every tick -- step() rebuilds `out` from scratch, so anything not copied
    // here silently resets (see PlayerState).
    out.spawn.agent_id = prev.spawn.agent_id;
    out.live.projectiles_spawned = prev.live.projectiles_spawned;
    out.live.body.position = toExactLengthPoint(new_pos);
    if (bounds.shape == PlayBoundsShape::k_circle &&
        !boundsContain(bounds, static_cast<double>(toMillimeters(out.live.body.position.x)),
                       static_cast<double>(toMillimeters(out.live.body.position.y)))) {
        double const x_mm = new_pos.x.numerical_value_in(mm);
        double const y_mm = new_pos.y.numerical_value_in(mm);
        double const offset_x = x_mm - bounds.center_x_mm;
        double const offset_y = y_mm - bounds.center_y_mm;
        double const reach_mm = bounds.radius_mm + k_play_area_rounding_band_mm;
        if (offset_x * offset_x + offset_y * offset_y <= reach_mm * reach_mm) {
            BoundsPointMm const inside = clampToBoundsWholeMm(bounds, x_mm, y_mm);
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
    out.live.body.grounded = on_ground_out || structure_supported_out ||
                             (skiing_out && ski1.distance <= k_ski_layer + k_ski_layer_ramp);
    out.live.body.ski_normal = skiing_out ? toStoredNormal(ski1.normal) : Vec3<double>{};
    out.live.body.ski_lock_drain_millis = new_ski_lock_millis;
    out.live.body.jet_drain_millis = new_jet_drain_millis;
    out.live.body.jetting = jetting;
    out.live.body.jet_thrust_dir = jetting ? toStoredNormal(normalized(Vec3<double>{
                                                 thrust_accel.x.numerical_value_in(mm / (s * s)),
                                                 thrust_accel.y.numerical_value_in(mm / (s * s)),
                                                 thrust_accel.z.numerical_value_in(mm / (s * s))}))
                                           : Vec3<double>{};
    out.live.body.skiing = skiing_out;
    out.live.body.ski_heading = toStoredNormal(ski_heading);
    out.live.body.ski_locked = ski_locked_out;
    double const impact_dv_mm_s =
        std::sqrt(std::max(0.0, removed_speed_squared.numerical_value_in(mm * mm / (s * s))));
    out.live.body.attach_work_mm_s =
        ski_locked_out ? static_cast<std::uint16_t>(std::min<long long>(
                             65'535, std::llround(edge_dv_mm_s + layer_dv_mm_s + impact_dv_mm_s)))
                       : std::uint16_t{0};
    out.live.body.jump_cooldown_remaining = new_jump_cooldown;
    out.spawn.loadout.weapons = prev.spawn.loadout.weapons;
    out.live.slots.current = new_current_slot;
    out.live.slots.switched_at = new_switched_at;
    out.live.slots.cooldown_remaining = new_cooldowns;
    out.live.slots.magazine_rounds = new_magazine_rounds;
    out.live.slots.magazine_reload_remaining = new_magazine_reload_remaining;
    out.live.slots.spin_ns = new_spin;
    out.live.arm.charge_ns = grapple_cut ? fromNanos(0) : arm_tick.charge;
    out.live.arm.cooldown_remaining =
        throw_refunded ? fromNanos(0)
        : grapple_cut  ? std::max<NanosecondI64>(
                             arm_tick.cooldown,
                             weapon::describe(weapon::WeaponType::k_grapple).cooldown - cut_lag)
                       : arm_tick.cooldown;
    out.live.arm.item = prev.live.arm.item;
    out.spawn.arm_weapon = prev.spawn.arm_weapon;
    NanosecondI64 const decayed_overcharge =
        std::max<NanosecondI64>(0 * ns, prev.live.vitals.overcharge_remaining_ns - tick_dt);
    NanosecondI64 new_overcharge = decayed_overcharge;
    for (AgentAction const& dash : dashes) {
        new_overcharge = std::max(new_overcharge,
                                  dashOverchargeNs(prev.spawn.suit_type) - authored.lagOf(&dash));
    }
    out.live.vitals.overcharge_remaining_ns = new_overcharge;
    out.live.arm.items_ready = throw_refunded
                                   ? std::min<std::uint8_t>(new_items_ready + 1, full_capacity)
                                   : new_items_ready;
    out.live.arm.refill_remaining_ns = new_refill_remaining;
    out.live.grapple = prev.live.grapple;
    GrapplePhase const grapple_phase = prev.live.grapple.phase;
    if (grapple_phase == GrapplePhase::k_flying || grapple_phase == GrapplePhase::k_retracting) {
        out.live.grapple.remaining_ns =
            std::max<NanosecondI64>(0 * ns, prev.live.grapple.remaining_ns - tick_dt);
    }
    bool const retract_done =
        grapple_phase == GrapplePhase::k_retracting && out.live.grapple.remaining_ns == 0 * ns;
    if (grapple_cut || retract_done) {
        out.live.grapple = AgentGrapple{};
        out.live.grapple.anchor = prev.live.grapple.anchor;
    }
    out.live.melee.swing_remaining_ns = new_melee_swing;
    out.live.melee.cooldown_remaining = new_melee_cooldown;
    out.live.melee.swing_yaw = new_melee_swing_yaw;
    out.live.melee.swing_pitch = new_melee_swing_pitch;
    out.live.melee.deployed = new_melee_deployed;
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
    debug.thrust_accel = toVec3d(thrust_accel);
    debug.net_accel = toVec3d(accel);
    debug.ground_normal = toVec3d(normal0);
    debug.ground_height_mm =
        contact1.ground ? contact1.ground->height_mm.numerical_value_in(mm) : 0.0;
    debug.jet_clearance_mm = jet_clearance_mm;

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
        presentation.structure_supported = face0.supported;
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
        if (dash_triggered) record(ActionKind::k_dash).thrust = thrust;
        if (jump_rising_edge) record(ActionKind::k_jump).thrust = thrust;
        if (slot_switch_triggered) record(ActionKind::k_slot_switch).slot = new_current_slot;
        if (melee_commits) {
            AgentAction& swing = record(ActionKind::k_melee_swing);
            swing.basis.origin = out.live.body.position;
            swing.basis.yaw = new_melee_swing_yaw;
            swing.basis.pitch = new_melee_swing_pitch;
        }
        if (manual_reload_started) record(ActionKind::k_reload).slot = new_current_slot;
        if (fire_requested) record(ActionKind::k_fire).slot = new_current_slot;
        if (grapple_out && input.intents.throw_held) record(ActionKind::k_grapple_cut);
        if (arm_committed) record(ActionKind::k_arm_commit);
        if (arm_tick.launch) {
            record(arm_launches_grapple ? ActionKind::k_grapple_cast : ActionKind::k_arm_release);
        }
        if (arm_releases_this_tick) record(ActionKind::k_arm_throw);
    }
    output.fire_requested = fired_weapon != weapon::WeaponType::k_none;
    output.fired_weapon = fired_weapon;
    output.throw_released = arm_releases_this_tick;
    output.grapple_launched = arm_launches_grapple;
    output.melee_committed = melee_commits;
    output.impact_hitpoints = held ? 0 : landingHitpoints(suit_row.armor, removed_speed_squared);
    return AgentStep{std::move(out), output, debug, presentation};
}

}  // namespace unbound
