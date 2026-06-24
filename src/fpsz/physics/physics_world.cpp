#include "src/fpsz/physics/physics_world.hpp"

#include <algorithm>
#include <cmath>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/movement.hpp"

namespace fpsz {

namespace {

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

}  // namespace

void projectOntoSlice(const Slice& slice, Vec3d* pos, Vec3d* vel) {
    const double along =
        dot(Vec3d{pos->m_x - slice.m_origin.m_x, pos->m_y - slice.m_origin.m_y, 0.0},
            slice.m_direction);
    pos->m_x = slice.m_origin.m_x + slice.m_direction.m_x * along;
    pos->m_y = slice.m_origin.m_y + slice.m_direction.m_y * along;

    const double v_along = dot(Vec3d{vel->m_x, vel->m_y, 0.0}, slice.m_direction);
    vel->m_x = slice.m_direction.m_x * v_along;
    vel->m_y = slice.m_direction.m_y * v_along;
}

Vec3d resolveImpactVelocity(const Vec3d& velocity, const Vec3d& normal, double bounce_fraction) {
    const double v_normal = dot(velocity, normal);
    if (v_normal >= 0.0) return velocity;

    const double speed = std::sqrt(dot(velocity, velocity));
    const double inward_speed = -v_normal;
    // sin(impact angle), clamped to [0,1]: floating-point rounding in the
    // division can otherwise push this a hair past 1.0 for a near-exact
    // head-on hit, which would make (1-s) go slightly negative below.
    const double s = speed > 1e-9 ? std::min(1.0, inward_speed / speed) : 1.0;

    const Vec3d tangential_velocity = velocity - normal * v_normal;
    const double tangential_speed = std::sqrt(dot(tangential_velocity, tangential_velocity));
    const Vec3d tangential_dir = normalized(tangential_velocity);

    // Redistribute *energy* (v^2), not raw speed: bounce_speed is a
    // direct velocity (a literal restitution-coefficient-style "5% of
    // impact speed bounces back"), but the leftover budget for transfer
    // vs. dissipation must be tracked in energy terms. Summing speed
    // deltas directly across what were orthogonal components -- as an
    // earlier version of this function did -- can produce a resultant
    // speed *larger* than the incoming speed, which is the bug that
    // motivated the unit tests in physics_world_test.cc.
    const double bounce_speed = bounce_fraction * s * inward_speed;
    const double inward_energy = inward_speed * inward_speed;
    const double remaining_energy = std::max(0.0, inward_energy - bounce_speed * bounce_speed);
    const double transfer_energy = remaining_energy * (1.0 - s);

    // Guard against sqrt of a tiny negative due to floating-point noise
    // (most visible right at a head-on hit, where tangential_speed is
    // itself ~0).
    const double new_tangential_speed =
        std::sqrt(std::max(0.0, tangential_speed * tangential_speed + transfer_energy));

    return tangential_dir * new_tangential_speed + normal * bounce_speed;
}

Vec3d resolveWallImpact(const Vec3d& velocity, const Vec3d& wall_normal, double bounce_fraction) {
    const Vec3d horizontal_velocity{velocity.m_x, velocity.m_y, 0.0};
    const Vec3d resolved = resolveImpactVelocity(horizontal_velocity, wall_normal, bounce_fraction);
    return Vec3d{resolved.m_x, resolved.m_y, velocity.m_z};
}

PlayerState step(const PlayerState& prev, const PlayerInputState& input, const GameMap& map,
                 const Slice& slice) {
    const GroundSample ground0 = sampleGround(map, static_cast<double>(prev.m_position.m_x),
                                              static_cast<double>(prev.m_position.m_y));
    const Vec3d normal0{ground0.m_normal_x, ground0.m_normal_y, ground0.m_normal_z};

    const bool jetting = input.m_jet_modifier_held && prev.m_energy > 0;
    const bool grounded =
        static_cast<double>(prev.m_position.m_z) <= ground0.m_height_mm + k_ground_epsilon_mm;

    const Vec3d prev_v{static_cast<double>(prev.m_velocity.m_x),
                       static_cast<double>(prev.m_velocity.m_y),
                       static_cast<double>(prev.m_velocity.m_z)};
    const double prev_speed = std::sqrt(dot(prev_v, prev_v));

    // Shared direction-key resolution: left/right + up/down (jump/ski
    // keys, while jetting or dashing) -- used for thrust vectoring,
    // walking/skiing, jump's directional boost, and picking the dash
    // direction.
    double dir_x = 0.0;
    if (input.m_move_left && !input.m_move_right) dir_x = -1.0;
    if (input.m_move_right && !input.m_move_left) dir_x = 1.0;
    double dir_z = 0.0;
    if (input.m_jump_key_held && !input.m_ski_key_held) dir_z = 1.0;
    if (input.m_ski_key_held && !input.m_jump_key_held) dir_z = -1.0;
    // "Left/right" is along slice.m_direction, not always world x, so the
    // playable slice can be reoriented without changing any of the below.
    const Vec3d walk_direction = slice.m_direction * dir_x;

    // Dash: hold a direction and double-tap jet within the window for an
    // instant impulse in that direction -- dashing with the jets, since
    // it spends jet energy anyway. Rising-edge + last-press-timestamp
    // tracking lives in PlayerState so step() stays a pure function of
    // (prev, input, map).
    const bool jet_rising = input.m_jet_modifier_held && !prev.m_prev_jet_held;
    std::int64_t new_last_jet_press_ns = prev.m_last_jet_press_ns;
    bool dash_double_tap = false;
    if (jet_rising) {
        if (prev.m_last_jet_press_ns >= 0 &&
            prev.m_timestamp_ns - prev.m_last_jet_press_ns <= k_dash_double_tap_window_ns) {
            dash_double_tap = true;
        }
        new_last_jet_press_ns = prev.m_timestamp_ns;
    }
    const bool dash_triggered =
        dash_double_tap && (dir_x != 0.0 || dir_z != 0.0) && prev.m_energy >= k_dash_energy_cost;

    const Vec3d gravity_accel{0.0, 0.0, -k_gravity_mm_per_second2};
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
    const bool resting_on_ground = grounded && !jetting;
    const Vec3d gravity_accel_for_mode =
        resting_on_ground ? gravity_accel - normal0 * dot(gravity_accel, normal0) : gravity_accel;
    Vec3d thrust_accel{};
    Vec3d movement_accel{};
    bool jump_rising_edge = false;

    Vec3d accel = gravity_accel_for_mode;

    // Central mode dispatch: pick exactly one of jetting/ski/ground/
    // airborne, then delegate that mode's acceleration to its own
    // contained, independently-tested function (movement.hpp). Jump and
    // dash are layered on afterward, as impulses additive to whichever
    // mode produced the base velocity -- see step()'s own doc comment.
    if (jetting) {
        if (dir_x == 0.0 && dir_z == 0.0) {
            // Only-jet, no direction held: cancel gravity exactly (hover).
            thrust_accel = Vec3d{0.0, 0.0, k_gravity_mm_per_second2};
        } else {
            // Thrust vectoring: direction keys (left/right + up/down,
            // while jetting) set the thrust direction directly.
            const Vec3d dir = normalized(Vec3d{walk_direction.m_x, walk_direction.m_y, dir_z});
            thrust_accel = dir * k_thrust_accel_mm_per_second2;
        }
        accel = accel + thrust_accel;
    } else if (grounded) {
        jump_rising_edge = input.m_jump_key_held && !prev.m_prev_jump_held;

        // The k_ski_min_speed_mm_per_second gate exists only to stop a leg-drive
        // exploit: holding ski+direction from a dead stop would otherwise
        // get near-zero friction *and* full drive at once, trivializing
        // the "build up momentum first" point of skiing. With no
        // direction held, there's no drive to exploit, so omnidirectional
        // skiing (sliding down/up a slope on gravity alone, e.g. through
        // a half-pipe) always gets near-zero friction, at any speed --
        // otherwise it'd fight full ground friction the entire time below
        // the threshold, which is way more dissipative than skiing is
        // supposed to be and starves it of the speed gravity should be
        // giving it.
        const Vec3d v_tangential = prev_v - normal0 * dot(prev_v, normal0);
        const double tangential_speed = std::sqrt(dot(v_tangential, v_tangential));
        const bool walking = dot(walk_direction, walk_direction) > 1e-9;
        const bool effective_skiing =
            input.m_ski_key_held && (!walking || tangential_speed >= k_ski_min_speed_mm_per_second);

        if (effective_skiing) {
            // Directional: the 2D test view always constrains skiing to
            // the slice (otherwise the real 3D slope, generally not
            // symmetric about an arbitrarily chosen line, would slide
            // the player out of frame); full 3D gameplay would pass no
            // direction and call SkiOmnidirectionalAccel instead.
            movement_accel = skiDirectionalAccel(prev_v, normal0, slice.m_direction);
        } else {
            movement_accel = groundModeAccel(prev_v, normal0, walk_direction, input.m_ski_key_held);
        }
        // Leg drive is independent of which friction mode is active
        // above, so crossing the ski-engage threshold doesn't yank it
        // away as a hard cliff -- see walkDriveAccel's doc comment.
        movement_accel = movement_accel + walkDriveAccel(prev_v, normal0, walk_direction);
        accel = accel + movement_accel;
    }

    // Aerodynamic drag always applies (even grounded), independent of
    // ground friction: quadratic in speed, armor-dependent coefficient.
    const Vec3d air_drag_accel = prev_v * (-k_armor_drag_coeff * prev_speed);
    accel = accel + air_drag_accel;

    Vec3d new_v = prev_v + accel * k_physics_tick_seconds;

    if (jump_rising_edge) {
        new_v = new_v + jumpImpulse(normal0, walk_direction);
    }
    if (dash_triggered) {
        const Vec3d world_dir = normalized(Vec3d{walk_direction.m_x, walk_direction.m_y, dir_z});
        const Vec3d dash_dir =
            grounded ? normalized(world_dir - normal0 * dot(world_dir, normal0)) : world_dir;
        new_v = new_v + dash_dir * k_dash_impulse_mm_per_second;
    }

    Vec3d new_pos{static_cast<double>(prev.m_position.m_x) + new_v.m_x * k_physics_tick_seconds,
                  static_cast<double>(prev.m_position.m_y) + new_v.m_y * k_physics_tick_seconds,
                  static_cast<double>(prev.m_position.m_z) + new_v.m_z * k_physics_tick_seconds};

    // Map edges are solid walls: clamp position and resolve the impact,
    // but never let it touch vertical (falling) motion -- see
    // resolveWallImpact.
    const double half_width_mm = map.m_width_m * 1000.0 / 2.0;
    const double half_depth_mm = map.m_depth_m * 1000.0 / 2.0;
    if (new_pos.m_x < -half_width_mm) {
        new_pos.m_x = -half_width_mm;
        new_v = resolveWallImpact(new_v, Vec3d{1.0, 0.0, 0.0});
    } else if (new_pos.m_x > half_width_mm) {
        new_pos.m_x = half_width_mm;
        new_v = resolveWallImpact(new_v, Vec3d{-1.0, 0.0, 0.0});
    }
    if (new_pos.m_y < -half_depth_mm) {
        new_pos.m_y = -half_depth_mm;
        new_v = resolveWallImpact(new_v, Vec3d{0.0, 1.0, 0.0});
    } else if (new_pos.m_y > half_depth_mm) {
        new_pos.m_y = half_depth_mm;
        new_v = resolveWallImpact(new_v, Vec3d{0.0, -1.0, 0.0});
    }

    const GroundSample ground1 = sampleGround(map, new_pos.m_x, new_pos.m_y);
    if (new_pos.m_z < ground1.m_height_mm) {
        new_pos.m_z = ground1.m_height_mm;
        const Vec3d normal1{ground1.m_normal_x, ground1.m_normal_y, ground1.m_normal_z};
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

    std::int32_t new_energy = prev.m_energy;
    if (dash_triggered) new_energy -= k_dash_energy_cost;
    if (jetting) {
        new_energy -= static_cast<std::int32_t>(k_energy_drain_per_second * k_physics_tick_seconds);
    } else {
        new_energy += static_cast<std::int32_t>(k_energy_regen_per_second * k_physics_tick_seconds);
    }
    if (new_energy < 0) new_energy = 0;
    if (new_energy > k_energy_max) new_energy = k_energy_max;

    PlayerState out;
    out.m_timestamp_ns =
        prev.m_timestamp_ns + static_cast<std::int64_t>(k_physics_tick_seconds * 1e9);
    out.m_position = Vec3i{roundToMm(new_pos.m_x), roundToMm(new_pos.m_y), roundToMm(new_pos.m_z)};
    out.m_velocity = Vec3iVel{roundToMm(new_v.m_x), roundToMm(new_v.m_y), roundToMm(new_v.m_z)};
    out.m_energy = new_energy;
    out.m_grounded = new_pos.m_z <= ground1.m_height_mm + k_ground_epsilon_mm;
    out.m_jetting = jetting;
    out.m_prev_jump_held = input.m_jump_key_held;
    out.m_prev_jet_held = input.m_jet_modifier_held;
    out.m_last_jet_press_ns = new_last_jet_press_ns;
    out.m_debug_gravity_accel = gravity_accel_for_mode;
    out.m_debug_movement_accel = movement_accel;
    out.m_debug_air_drag_accel = air_drag_accel;
    out.m_debug_thrust_accel = thrust_accel;
    out.m_debug_net_accel = accel;
    out.m_debug_ground_normal = normal0;
    out.m_debug_ground_height_mm = ground1.m_height_mm;
    return out;
}

}  // namespace fpsz
