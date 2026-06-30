#include "src/fpsz/physics/physics_world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/entity.hpp"
#include "src/fpsz/physics/movement.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/weapon.hpp"

namespace fpsz {

namespace {

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

// Round a raw mm/s-doubles Vec3d back into the typed authoritative
// velocity (mm/s int64). The integrator math is still untyped Vec3d, so
// this is the write-boundary unwrap, mirroring projectile.cpp's helper.
Vec3<ExactSpeed> toExactSpeedVec(Vec3d const& v) {
    return {roundToMm(v.x) * (mm / s), roundToMm(v.y) * (mm / s), roundToMm(v.z) * (mm / s)};
}

// Likewise for position: round a raw mm-doubles Vec3d into the typed
// authoritative affine point (mm int64).
Vec3Point<ExactLength> toExactLengthPoint(Vec3d const& v) {
    return {roundToMm(v.x) * mm, roundToMm(v.y) * mm, roundToMm(v.z) * mm};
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

void projectOntoSlice(Slice const& slice, Vec3d* pos, Vec3d* vel) {
    double const along =
        dot(Vec3d{pos->x - slice.origin.x, pos->y - slice.origin.y, 0.0}, slice.direction);
    pos->x = slice.origin.x + slice.direction.x * along;
    pos->y = slice.origin.y + slice.direction.y * along;

    double const v_along = dot(Vec3d{vel->x, vel->y, 0.0}, slice.direction);
    vel->x = slice.direction.x * v_along;
    vel->y = slice.direction.y * v_along;
}

Vec3d resolveImpactVelocity(Vec3d const& velocity, Vec3d const& normal, double bounce_fraction) {
    double const v_normal = dot(velocity, normal);
    if (v_normal >= 0.0) return velocity;

    double const speed = std::sqrt(dot(velocity, velocity));
    double const inward_speed = -v_normal;
    // sin(impact angle), clamped to [0,1]: floating-point rounding in the
    // division can otherwise push this a hair past 1.0 for a near-exact
    // head-on hit, which would make (1-s) go slightly negative below.
    double const s = speed > 1e-9 ? std::min(1.0, inward_speed / speed) : 1.0;

    Vec3d const tangential_velocity = velocity - normal * v_normal;
    double const tangential_speed = std::sqrt(dot(tangential_velocity, tangential_velocity));
    Vec3d const tangential_dir = normalized(tangential_velocity);

    // Redistribute *energy* (v^2), not raw speed: bounce_speed is a
    // direct velocity (a literal restitution-coefficient-style "5% of
    // impact speed bounces back"), but the leftover budget for transfer
    // vs. dissipation must be tracked in energy terms. Summing speed
    // deltas directly across what were orthogonal components -- as an
    // earlier version of this function did -- can produce a resultant
    // speed *larger* than the incoming speed, which is the bug that
    // motivated the unit tests in physics_world_test.cc.
    double const bounce_speed = bounce_fraction * s * inward_speed;
    double const inward_energy = inward_speed * inward_speed;
    double const remaining_energy = std::max(0.0, inward_energy - bounce_speed * bounce_speed);
    double const transfer_energy = remaining_energy * (1.0 - s);

    // Guard against sqrt of a tiny negative due to floating-point noise
    // (most visible right at a head-on hit, where tangential_speed is
    // itself ~0).
    double const new_tangential_speed =
        std::sqrt(std::max(0.0, tangential_speed * tangential_speed + transfer_energy));

    return tangential_dir * new_tangential_speed + normal * bounce_speed;
}

Vec3d resolveWallImpact(Vec3d const& velocity, Vec3d const& wall_normal, double bounce_fraction) {
    Vec3d const horizontal_velocity{velocity.x, velocity.y, 0.0};
    Vec3d const resolved = resolveImpactVelocity(horizontal_velocity, wall_normal, bounce_fraction);
    return Vec3d{resolved.x, resolved.y, velocity.z};
}

double shieldRegenRateHpPerSecond(double seconds_since_gate_opened) {
    return std::exp(1.0 + 1.5 * seconds_since_gate_opened);
}

void applyDamage(PlayerState& state, std::int32_t damage, TickPoint now_ns) {
    if (damage <= 0) return;
    std::int32_t const shield_absorbed = std::min(state.shield, damage);
    state.shield -= shield_absorbed;
    std::int32_t const overflow = damage - shield_absorbed;
    state.armor = std::max(0, state.armor - overflow);
    state.last_damage_ns = now_ns;
}

template <SuitEntityType Suit>
PlayerState step(PlayerState const& prev, PlayerInputState const& input, GameMap const& map,
                 Suit const& suit, Slice const& slice) {
    // Unwrapped once here, used throughout: velocity/position/energy
    // aren't quantity-typed yet themselves (mass was Stage 1's first
    // conversion; this is its second), so the rest of this function
    // stays in plain double space.
    double const dt_seconds = k_physics_tick_seconds.numerical_value_in(s);
    GroundSample const ground0 =
        sampleGround(map, static_cast<double>(prev.position.x.numerical_value_in(mm)),
                     static_cast<double>(prev.position.y.numerical_value_in(mm)));
    Vec3<double> const normal0{ground0.normal_x, ground0.normal_y, ground0.normal_z};

    bool const jetting = input.jet_modifier_held && prev.energy > 0;
    bool const grounded = static_cast<double>(prev.position.z.numerical_value_in(mm)) <=
                          ground0.height_mm + k_ground_epsilon_mm;

    Vec3<Speed> const prev_v{prev.velocity};

    // Shared direction-key resolution: left/right + up/down (jump/ski
    // keys, while jetting or dashing) -- used for thrust vectoring,
    // walking/skiing, jump's directional boost, and picking the dash
    // direction.
    double dir_x = 0.0;
    if (input.move_left && !input.move_right) dir_x = -1.0;
    if (input.move_right && !input.move_left) dir_x = 1.0;
    double dir_z = 0.0;
    if (input.jump_key_held && !input.ski_key_held) dir_z = 1.0;
    if (input.ski_key_held && !input.jump_key_held) dir_z = -1.0;
    // "Left/right" is along slice.direction, not always world x, so the
    // playable slice can be reoriented without changing any of the below.
    // slice.direction is the render-layer's legacy Vec3d direction; lift it
    // into a typed dimensionless Vec3<double> for the typed accel math.
    Vec3<double> const slice_dir{slice.direction.x, slice.direction.y, slice.direction.z};
    Vec3<double> const walk_direction = slice_dir * dir_x;

    // Dash: hold a direction and double-tap jet within the window for an
    // instant impulse in that direction -- dashing with the jets, since
    // it spends jet energy anyway. Rising-edge + last-press-timestamp
    // tracking lives in PlayerState so step() stays a pure function of
    // (prev, input, map).
    bool const jet_rising = input.jet_modifier_held && !prev.prev_jet_held;
    std::optional<TickPoint> new_last_jet_press_ns = prev.last_jet_press_ns;
    bool dash_double_tap = false;
    if (jet_rising) {
        if (prev.last_jet_press_ns &&
            prev.timestamp_ns - *prev.last_jet_press_ns <= input.dash_double_tap_window_ns) {
            dash_double_tap = true;
        }
        new_last_jet_press_ns = prev.timestamp_ns;
    }
    bool const dash_triggered =
        dash_double_tap && (dir_x != 0.0 || dir_z != 0.0) && prev.energy >= suit.dashEnergyCost();

    Vec3<Acceleration> const gravity_accel{0.0 * (mm / (s * s)), 0.0 * (mm / (s * s)),
                                           -k_gravity_mm_per_second2};
    // While actually resting on the ground (not jetting -- thrust is
    // doing its own thing there, even if technically within ground
    // epsilon), the ground's reaction force exactly cancels gravity's
    // into-the-surface component, the same way a ball resting on a slope
    // doesn't accelerate down through it -- only the tangential
    // component continues to accelerate the player. This is what makes
    // uphill harder and downhill easier than flat ground (where it's
    // exactly zero: gravity is entirely normal there), without relying
    // on the ground-impact resolution further down (which still exists,
    // but now only matters for *actual* impacts, e.g. landing a jump
    // with real inward velocity to dissipate, not every resting tick).
    bool const resting_on_ground = grounded && !jetting;
    Vec3<Acceleration> const gravity_accel_for_mode =
        resting_on_ground ? gravity_accel - normal0 * dot(gravity_accel, normal0) : gravity_accel;
    Vec3<Acceleration> thrust_accel{};
    Vec3<Acceleration> movement_accel{};
    bool jump_rising_edge = false;

    Vec3<Acceleration> accel = gravity_accel_for_mode;

    // Central mode dispatch: pick exactly one of jetting/ski/ground/
    // airborne, then delegate that mode's acceleration to its own
    // contained, independently-tested function (movement.hpp). Jump and
    // dash are layered on afterward, as impulses additive to whichever
    // mode produced the base velocity -- see step()'s own doc comment.
    if (jetting) {
        if (dir_x == 0.0 && dir_z == 0.0) {
            // Only-jet, no direction held: cancel gravity exactly (hover).
            thrust_accel = Vec3<Acceleration>{0.0 * (mm / (s * s)), 0.0 * (mm / (s * s)),
                                              k_gravity_mm_per_second2};
        } else {
            // Thrust vectoring: direction keys (left/right + up/down,
            // while jetting) set the thrust direction directly.
            Vec3<double> const dir =
                normalized(Vec3<double>{walk_direction.x, walk_direction.y, dir_z});
            thrust_accel = dir * suit.thrustAccelMmPerSecond2();
        }
        accel = accel + thrust_accel;
    } else if (grounded) {
        jump_rising_edge = input.jump_key_held && !prev.prev_jump_held;

        // The skiMinSpeed() gate exists only to stop a
        // leg-drive exploit: holding ski+direction from a dead stop
        // would otherwise get near-zero friction *and* full drive at
        // once, trivializing the "build up momentum first" point of
        // skiing. With no direction held, there's no drive to exploit,
        // so omnidirectional skiing (sliding down/up a slope on gravity
        // alone, e.g. through a half-pipe) always gets near-zero
        // friction, at any speed -- otherwise it'd fight full ground
        // friction the entire time below the threshold, which is way
        // more dissipative than skiing is supposed to be and starves it
        // of the speed gravity should be giving it.
        Vec3<Speed> const v_tangential = prev_v - normal0 * dot(prev_v, normal0);
        Speed const tangential_speed = magnitude(v_tangential);
        bool const walking = dot(walk_direction, walk_direction) > 1e-9;
        bool const effective_skiing =
            input.ski_key_held && (!walking || tangential_speed >= suit.skiMinSpeed());

        if (effective_skiing) {
            // Directional: the 2D test view always constrains skiing to
            // the slice (otherwise the real 3D slope, generally not
            // symmetric about an arbitrarily chosen line, would slide
            // the player out of frame); full 3D gameplay would pass no
            // direction and call SkiOmnidirectionalAccel instead.
            movement_accel = skiDirectionalAccel(suit, prev_v, normal0, slice_dir);
        } else {
            movement_accel =
                groundModeAccel(suit, prev_v, normal0, walk_direction, input.ski_key_held);
        }
        // Leg drive is independent of which friction mode is active
        // above, so crossing the ski-engage threshold doesn't yank it
        // away as a hard cliff -- see walkDriveAccel's doc comment.
        movement_accel = movement_accel + walkDriveAccel(suit, prev_v, normal0, walk_direction);
        accel = accel + movement_accel;
    }

    // Aerodynamic drag always applies (even grounded), independent of
    // ground friction: quadratic in speed, suit-dependent coefficient.
    Vec3<Acceleration> const air_drag_accel = airDragAccel(suit, prev_v);
    accel = accel + air_drag_accel;

    // Euler integration, now dimensionally checked: Speed + Acceleration *
    // Duration is a Speed (the compiler rejects any unit slip here).
    Vec3<Speed> new_v_typed = prev_v + accel * k_physics_tick_seconds;

    if (jump_rising_edge) {
        new_v_typed = new_v_typed + jumpImpulse(suit, normal0, walk_direction);
    }
    if (dash_triggered) {
        Vec3<double> const world_dir =
            normalized(Vec3<double>{walk_direction.x, walk_direction.y, dir_z});
        Vec3<double> const dash_dir =
            grounded ? normalized(world_dir - normal0 * dot(world_dir, normal0)) : world_dir;
        new_v_typed = new_v_typed + dash_dir * suit.dashImpulseMmPerSecond();
    }

    // Boundary back down to the still-untyped position/collision section
    // below (wall/ground impact, slice projection): raw mm/s doubles.
    Vec3d new_v{new_v_typed.x.numerical_value_in(mm / s), new_v_typed.y.numerical_value_in(mm / s),
                new_v_typed.z.numerical_value_in(mm / s)};

    Vec3d new_pos{
        static_cast<double>(prev.position.x.numerical_value_in(mm)) + new_v.x * dt_seconds,
        static_cast<double>(prev.position.y.numerical_value_in(mm)) + new_v.y * dt_seconds,
        static_cast<double>(prev.position.z.numerical_value_in(mm)) + new_v.z * dt_seconds};

    // Map edges are solid walls: clamp position and resolve the impact,
    // but never let it touch vertical (falling) motion -- see
    // resolveWallImpact.
    double const half_width_mm = map.width_m * 1000.0 / 2.0;
    double const half_depth_mm = map.depth_m * 1000.0 / 2.0;
    if (new_pos.x < -half_width_mm) {
        new_pos.x = -half_width_mm;
        new_v = resolveWallImpact(new_v, Vec3d{1.0, 0.0, 0.0});
    } else if (new_pos.x > half_width_mm) {
        new_pos.x = half_width_mm;
        new_v = resolveWallImpact(new_v, Vec3d{-1.0, 0.0, 0.0});
    }
    if (new_pos.y < -half_depth_mm) {
        new_pos.y = -half_depth_mm;
        new_v = resolveWallImpact(new_v, Vec3d{0.0, 1.0, 0.0});
    } else if (new_pos.y > half_depth_mm) {
        new_pos.y = half_depth_mm;
        new_v = resolveWallImpact(new_v, Vec3d{0.0, -1.0, 0.0});
    }

    GroundSample const ground1 = sampleGround(map, new_pos.x, new_pos.y);
    if (new_pos.z < ground1.height_mm) {
        new_pos.z = ground1.height_mm;
        Vec3d const normal1{ground1.normal_x, ground1.normal_y, ground1.normal_z};
        new_v = resolveImpactVelocity(new_v, normal1);
    }

    // The wall/ground impact resolution above operates on the real 3D
    // normal, which generally isn't aligned with the slice -- so it (and
    // the slope/gravity interaction further up) can nudge the player
    // slightly off the line. Project back onto it once, here, rather
    // than after every individual step: the drift from a single tick is
    // far too small (sub-mm) to matter for sampling a terrain that only
    // varies over meters, so it's not worth re-sampling ground1 against
    // a "corrected" position just for this tick.
    projectOntoSlice(slice, &new_pos, &new_v);

    // Hard-zero near-stationary velocity so floating-point residue can't
    // linger indefinitely.
    if (dot(new_v, new_v) <
        k_zero_velocity_threshold_mm_per_second * k_zero_velocity_threshold_mm_per_second) {
        new_v = Vec3d{};
    }

    std::int32_t new_energy = prev.energy;
    if (dash_triggered) new_energy -= suit.dashEnergyCost();
    if (jetting) {
        new_energy -= static_cast<std::int32_t>(suit.energyDrainPerSecond() * dt_seconds);
    } else {
        new_energy += static_cast<std::int32_t>(suit.energyRegenPerSecond() * dt_seconds);
    }
    if (new_energy < 0) new_energy = 0;
    if (new_energy > suit.energyMax()) new_energy = suit.energyMax();

    // Shield regen: gated by a hard no-damage window, then an exponential
    // hp/s rate -- see shieldRegenRateHpPerSecond's comment. Clamp in
    // `double` before narrowing to int32_t: the rate genuinely reaches
    // astronomically large values a few seconds into the curve, which
    // would be UB to truncate directly.
    // No recorded damage yet means "infinitely long ago", i.e. the gate
    // is open; otherwise gate on the elapsed time since the last hit.
    double new_shield_hp = static_cast<double>(prev.shield);
    NanosecondI64 const time_since_damage_ns =
        prev.last_damage_ns ? prev.timestamp_ns - *prev.last_damage_ns : k_shield_regen_delay_ns;
    if (time_since_damage_ns >= k_shield_regen_delay_ns) {
        // value_cast to a double rep before asking for seconds: a direct
        // ns->s read on the int64 rep would be a lossy (truncating) unit
        // conversion mp-units rejects at compile time.
        double const seconds_since_gate_opened =
            mp_units::value_cast<double>(time_since_damage_ns - k_shield_regen_delay_ns)
                .numerical_value_in(s);
        new_shield_hp += shieldRegenRateHpPerSecond(seconds_since_gate_opened) * dt_seconds;
    }
    new_shield_hp = std::clamp(new_shield_hp, 0.0, static_cast<double>(k_shield_max_hitpoints));
    std::int32_t const new_shield = static_cast<std::int32_t>(new_shield_hp);

    // Weapon switching: instant, validated against the equipped suit's
    // slots (see weapon.hpp's weaponAvailableForSuit) -- there's no
    // "next respawn" commit point the way suit changes have, since
    // swapping weapons mid-air is fine.
    WeaponType new_current_weapon = prev.current_weapon;
    if (input.desired_weapon != prev.current_weapon &&
        weaponAvailableForSuit<Suit>(input.desired_weapon)) {
        new_current_weapon = input.desired_weapon;
    }

    // Passive reload: every weapon's cooldown decays this tick -- the
    // equipped one at full speed, every other at half speed -- regardless
    // of whether anything fires. Tick-driven (dt_seconds, not
    // wall-clock), so recovery is identical at any render frame rate;
    // harmless to keep decaying a slot the current suit can't even reach.
    std::array<NanosecondI64, k_weapon_type_count> new_cooldowns =
        prev.weapon_cooldown_remaining_ns;
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        double const reload_rate = static_cast<WeaponType>(i) == new_current_weapon ? 1.0 : 0.5;
        NanosecondI64 const recovered_ns =
            static_cast<std::int64_t>(dt_seconds * 1e9 * reload_rate) * ns;
        new_cooldowns[i] = std::max<NanosecondI64>(0 * ns, new_cooldowns[i] - recovered_ns);
    }

    // Fire decision: the chaingun is full-auto (fires every tick
    // fire_held is true, cooldown permitting); every other weapon is
    // semi-auto and only fires on fire_held's rising edge (mirroring the
    // jump/jet rising-edge pattern above) -- holding the mouse down on a
    // single-shot weapon doesn't auto-repeat. Resets that weapon's own
    // cooldown entry immediately so the next tick's decay starts from a
    // full cooldown, not zero.
    bool const fire_rising_edge = input.fire_held && !prev.prev_fire_held;
    bool const is_automatic_weapon = new_current_weapon == WeaponType::k_chaingun;
    std::size_t const firing_weapon_index = static_cast<std::size_t>(new_current_weapon);
    bool const fire_requested = (is_automatic_weapon ? input.fire_held : fire_rising_edge) &&
                                new_cooldowns[firing_weapon_index] <= 0 * ns;
    if (fire_requested) {
        new_cooldowns[firing_weapon_index] =
            firingPropertiesForWeapon(new_current_weapon).fire_cooldown_ns;
    }

    PlayerState out;
    out.timestamp_ns = prev.timestamp_ns + static_cast<std::int64_t>(dt_seconds * 1e9) * ns;
    out.position = toExactLengthPoint(new_pos);
    out.velocity = toExactSpeedVec(new_v);
    out.energy = new_energy;
    out.armor = prev.armor;  // step() never deals damage itself -- see applyDamage
                             // (resolveProjectileCollisions/applyExplosionForce own that)
    out.shield = new_shield;
    out.last_damage_ns = prev.last_damage_ns;  // only applyDamage() ever moves this forward
    out.suit_type = Suit::suitType();
    out.grounded = new_pos.z <= ground1.height_mm + k_ground_epsilon_mm;
    out.jetting = jetting;
    out.prev_jump_held = input.jump_key_held;
    out.prev_jet_held = input.jet_modifier_held;
    out.last_jet_press_ns = new_last_jet_press_ns;
    out.current_weapon = new_current_weapon;
    out.weapon_cooldown_remaining_ns = new_cooldowns;
    out.prev_fire_held = input.fire_held;
    out.fire_requested_this_tick = fire_requested;
    out.fired_weapon = new_current_weapon;
    out.debug.gravity_accel = toVec3d(gravity_accel_for_mode);
    out.debug.movement_accel = toVec3d(movement_accel);
    out.debug.air_drag_accel = toVec3d(air_drag_accel);
    out.debug.thrust_accel = toVec3d(thrust_accel);
    out.debug.net_accel = toVec3d(accel);
    out.debug.ground_normal = toVec3d(normal0);
    out.debug.ground_height_mm = ground1.height_mm;
    return out;
}

template PlayerState step<LightSuit>(PlayerState const&, PlayerInputState const&, GameMap const&,
                                     LightSuit const&, Slice const&);
template PlayerState step<MediumSuit>(PlayerState const&, PlayerInputState const&, GameMap const&,
                                      MediumSuit const&, Slice const&);
template PlayerState step<HeavySuit>(PlayerState const&, PlayerInputState const&, GameMap const&,
                                     HeavySuit const&, Slice const&);

}  // namespace fpsz
