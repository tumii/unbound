#include "src/fpsz/physics/physics_world.hpp"

#include <algorithm>
#include <cmath>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {

namespace {

Millimeters RoundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

Vec3d Normalized(const Vec3d& a) {
    const double len = std::sqrt(Dot(a, a));
    return len > 1e-9 ? a * (1.0 / len) : Vec3d{};
}

// Projects position and horizontal velocity onto the slice line, in
// place. Real 3D slope/normal effects (and the wall/ground impact
// resolution, whose "tangential" redistribution isn't generally aligned
// with the slice either) can inject a small sideways component every
// tick; left uncorrected, that accumulates into visible drift off the
// chosen line, desyncing the 2D renderer's ground curve (drawn purely
// along the ideal line) from the player's actual position.
void ProjectOntoSlice(const Slice& slice, Vec3d* pos, Vec3d* vel) {
    const double along =
        Dot(Vec3d{pos->x - slice.origin.x, pos->y - slice.origin.y, 0.0}, slice.direction);
    pos->x = slice.origin.x + slice.direction.x * along;
    pos->y = slice.origin.y + slice.direction.y * along;

    const double v_along = Dot(Vec3d{vel->x, vel->y, 0.0}, slice.direction);
    vel->x = slice.direction.x * v_along;
    vel->y = slice.direction.y * v_along;
}

}  // namespace

Vec3d ResolveImpactVelocity(const Vec3d& velocity, const Vec3d& normal) {
    const double v_normal = Dot(velocity, normal);
    if (v_normal >= 0.0) return velocity;

    const double speed = std::sqrt(Dot(velocity, velocity));
    const double inward_speed = -v_normal;
    // sin(impact angle), clamped to [0,1]: floating-point rounding in the
    // division can otherwise push this a hair past 1.0 for a near-exact
    // head-on hit, which would make (1-s) go slightly negative below.
    const double s = speed > 1e-9 ? std::min(1.0, inward_speed / speed) : 1.0;

    const Vec3d tangential_velocity = velocity - normal * v_normal;
    const double tangential_speed = std::sqrt(Dot(tangential_velocity, tangential_velocity));
    const Vec3d tangential_dir = Normalized(tangential_velocity);

    // Redistribute *energy* (v^2), not raw speed: bounce_speed is a
    // direct velocity (a literal restitution-coefficient-style "5% of
    // impact speed bounces back"), but the leftover budget for transfer
    // vs. dissipation must be tracked in energy terms. Summing speed
    // deltas directly across what were orthogonal components -- as an
    // earlier version of this function did -- can produce a resultant
    // speed *larger* than the incoming speed, which is the bug that
    // motivated the unit tests in physics_world_test.cc.
    const double bounce_speed = kImpactBounceFraction * s * inward_speed;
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

Vec3d ResolveWallImpact(const Vec3d& velocity, const Vec3d& wall_normal) {
    const Vec3d horizontal_velocity{velocity.x, velocity.y, 0.0};
    const Vec3d resolved = ResolveImpactVelocity(horizontal_velocity, wall_normal);
    return Vec3d{resolved.x, resolved.y, velocity.z};
}

PlayerState step(const PlayerState& prev, const PlayerInputState& input, const GameMap& map,
                  const Slice& slice) {
    const GroundSample ground0 = SampleGround(map, static_cast<double>(prev.position.x),
                                               static_cast<double>(prev.position.y));
    const Vec3d normal0{ground0.normal_x, ground0.normal_y, ground0.normal_z};

    const bool jetting = input.jet_modifier_held && prev.energy > 0;
    const bool grounded =
        static_cast<double>(prev.position.z) <= ground0.height_mm + kGroundEpsilonMm;

    const Vec3d prev_v{static_cast<double>(prev.velocity.x), static_cast<double>(prev.velocity.y),
                        static_cast<double>(prev.velocity.z)};
    const double prev_speed = std::sqrt(Dot(prev_v, prev_v));

    // Shared direction-key resolution: left/right + up/down (jump/ski
    // keys, while jetting or dashing) -- used for thrust vectoring below
    // and for picking the dash direction.
    double dir_x = 0.0;
    if (input.move_left && !input.move_right) dir_x = -1.0;
    if (input.move_right && !input.move_left) dir_x = 1.0;
    double dir_z = 0.0;
    if (input.jump_key_held && !input.ski_key_held) dir_z = 1.0;
    if (input.ski_key_held && !input.jump_key_held) dir_z = -1.0;

    // Dash: hold a direction and double-tap jet within the window for an
    // instant impulse in that direction -- dashing with the jets, since
    // it spends jet energy anyway. Rising-edge + last-press-timestamp
    // tracking lives in PlayerState so step() stays a pure function of
    // (prev, input, map).
    const bool jet_rising = input.jet_modifier_held && !prev.prev_jet_held;
    std::int64_t new_last_jet_press_ns = prev.last_jet_press_ns;
    bool dash_double_tap = false;
    if (jet_rising) {
        if (prev.last_jet_press_ns >= 0 &&
            prev.timestamp_ns - prev.last_jet_press_ns <= kDashDoubleTapWindowNs) {
            dash_double_tap = true;
        }
        new_last_jet_press_ns = prev.timestamp_ns;
    }
    const bool dash_triggered = dash_double_tap && (dir_x != 0.0 || dir_z != 0.0) &&
                                 prev.energy >= kDashEnergyCost;

    const Vec3d gravity_accel{0.0, 0.0, -kGravityMmPerSecond2};
    Vec3d thrust_accel{};
    Vec3d ground_friction_accel{};
    bool jump_rising_edge = false;

    Vec3d accel = gravity_accel;

    if (jetting) {
        if (dir_x == 0.0 && dir_z == 0.0) {
            // Only-jet, no direction held: cancel gravity exactly (hover).
            thrust_accel = Vec3d{0.0, 0.0, kGravityMmPerSecond2};
        } else {
            // Thrust vectoring: direction keys (left/right + up/down,
            // while jetting) set the thrust direction directly. "Left/
            // right" is along slice.direction, not always world x, so the
            // playable slice can be reoriented without changing this.
            const Vec3d horizontal = slice.direction * dir_x;
            const Vec3d dir = Normalized(Vec3d{horizontal.x, horizontal.y, dir_z});
            thrust_accel = dir * kThrustAccelMmPerSecond2;
        }
        accel = accel + thrust_accel;
    } else if (grounded) {
        jump_rising_edge = input.jump_key_held && !prev.prev_jump_held;

        // Friction opposes velocity within the ground plane (velocity
        // minus its component along the normal), so it does the right
        // thing on sloped ground, not just flat.
        const Vec3d v_tangential = prev_v - normal0 * Dot(prev_v, normal0);
        const double tangential_speed = std::sqrt(Dot(v_tangential, v_tangential));

        // Skiing only "really" engages once already fast enough to have
        // meaningful momentum to preserve. Below that, holding ski
        // behaves just like running (full friction + leg drive) --
        // otherwise leg drive would go almost entirely unopposed by the
        // near-zero ski friction, making ski+direction a free uphill
        // propulsion exploit.
        const bool effective_skiing =
            input.ski_key_held && tangential_speed >= kSkiMinSpeedMmPerSecond;

        // Running: constant drive acceleration along the slope
        // (slice.direction, projected into the ground plane) while a movement
        // key is held and not effectively skiing, opposed by friction
        // until top speed -- but it never pushes *past* top speed, so it
        // doesn't add to speed already gained from skiing/jetting/
        // falling down a slope.
        double run_sign = 0.0;
        if (input.move_left && !input.move_right) run_sign = -1.0;
        if (input.move_right && !input.move_left) run_sign = 1.0;
        if (!effective_skiing && run_sign != 0.0 && prev_speed < kRunTopSpeedMmPerSecond) {
            const Vec3d world_dir = slice.direction * run_sign;
            const Vec3d run_dir = Normalized(world_dir - normal0 * Dot(world_dir, normal0));
            accel = accel + run_dir * kRunAccelMmPerSecond2;
        }

        // Stiction: not trying to run or ski, and already slow -- *adds*
        // an extra deceleration on top of normal friction (0 extra at
        // the threshold, increasing linearly down to v=0), snapping
        // residual creep to a stop quickly instead of barely decaying
        // right when it matters most. It must be additive, not a
        // replacement: normal friction's own decel at the threshold
        // speed is not 0 (it's kGroundFrictionCoeff * kStictionSpeedMmPerSecond),
        // so replacing it with a curve that *starts* at 0 would leave a
        // sharp jump in deceleration right at the boundary, which is
        // exactly what caused this speed to stutter instead of settle.
        const bool stiction = run_sign == 0.0 && !input.ski_key_held &&
                               tangential_speed < kStictionSpeedMmPerSecond;
        const double friction_coeff = effective_skiing ? kSkiFrictionCoeff : kGroundFrictionCoeff;
        double friction_decel_magnitude = friction_coeff * tangential_speed;
        if (stiction) {
            friction_decel_magnitude +=
                kStictionMaxDecelMmPerSecond2 * (1.0 - tangential_speed / kStictionSpeedMmPerSecond);
        }
        // Deadzone: stiction's extra term doesn't vanish as v->0 (that's
        // the point -- it's strongest right when stopping matters most),
        // so naively integrating it for a full tick can decelerate *past*
        // zero and into the opposite direction. Next tick, the same thing
        // happens in reverse, forever -- a sustained high-frequency
        // oscillation around zero instead of settling. Clamping the
        // magnitude so a tick can reduce speed to (but never past) zero
        // fixes it without affecting normal friction at real speeds
        // (coeff*dt is always << 1 there, nowhere near this clamp).
        const double max_decel_this_tick = tangential_speed / kPhysicsTickSeconds;
        friction_decel_magnitude = std::min(friction_decel_magnitude, max_decel_this_tick);
        ground_friction_accel = Normalized(v_tangential) * -friction_decel_magnitude;
        accel = accel + ground_friction_accel;
    }

    // Aerodynamic drag always applies (even grounded), independent of
    // ground friction: quadratic in speed, armor-dependent coefficient.
    const Vec3d air_drag_accel = prev_v * (-kArmorDragCoeff * prev_speed);
    accel = accel + air_drag_accel;

    Vec3d new_v = prev_v + accel * kPhysicsTickSeconds;

    if (jump_rising_edge) {
        // Impulse perpendicular to the ground at the point of takeoff.
        new_v = new_v + normal0 * kJumpImpulseMmPerSecond;
    }
    if (dash_triggered) {
        const Vec3d horizontal = slice.direction * dir_x;
        const Vec3d world_dir = Normalized(Vec3d{horizontal.x, horizontal.y, dir_z});
        const Vec3d dash_dir = grounded
                                    ? Normalized(world_dir - normal0 * Dot(world_dir, normal0))
                                    : world_dir;
        new_v = new_v + dash_dir * kDashImpulseMmPerSecond;
    }

    Vec3d new_pos{static_cast<double>(prev.position.x) + new_v.x * kPhysicsTickSeconds,
                   static_cast<double>(prev.position.y) + new_v.y * kPhysicsTickSeconds,
                   static_cast<double>(prev.position.z) + new_v.z * kPhysicsTickSeconds};

    // Map edges are solid walls: clamp position and resolve the impact,
    // but never let it touch vertical (falling) motion -- see
    // ResolveWallImpact.
    const double half_width_mm = map.width_m * 1000.0 / 2.0;
    const double half_depth_mm = map.depth_m * 1000.0 / 2.0;
    if (new_pos.x < -half_width_mm) {
        new_pos.x = -half_width_mm;
        new_v = ResolveWallImpact(new_v, Vec3d{1.0, 0.0, 0.0});
    } else if (new_pos.x > half_width_mm) {
        new_pos.x = half_width_mm;
        new_v = ResolveWallImpact(new_v, Vec3d{-1.0, 0.0, 0.0});
    }
    if (new_pos.y < -half_depth_mm) {
        new_pos.y = -half_depth_mm;
        new_v = ResolveWallImpact(new_v, Vec3d{0.0, 1.0, 0.0});
    } else if (new_pos.y > half_depth_mm) {
        new_pos.y = half_depth_mm;
        new_v = ResolveWallImpact(new_v, Vec3d{0.0, -1.0, 0.0});
    }

    const GroundSample ground1 = SampleGround(map, new_pos.x, new_pos.y);
    if (new_pos.z < ground1.height_mm) {
        new_pos.z = ground1.height_mm;
        const Vec3d normal1{ground1.normal_x, ground1.normal_y, ground1.normal_z};
        new_v = ResolveImpactVelocity(new_v, normal1);
    }

    // The wall/ground impact resolution above operates on the real 3D
    // normal, which generally isn't aligned with the slice -- so it (and
    // the slope/gravity interaction further up) can nudge the player
    // slightly off the line. Project back onto it once, here, rather
    // than after every individual step: the drift from a single tick is
    // far too small (sub-mm) to matter for sampling a terrain that only
    // varies over meters, so it's not worth re-sampling ground1 against
    // a "corrected" position just for this tick.
    ProjectOntoSlice(slice, &new_pos, &new_v);

    // Hard-zero near-stationary velocity so floating-point residue can't
    // linger indefinitely.
    if (Dot(new_v, new_v) < kZeroVelocityThresholdMmPerSecond * kZeroVelocityThresholdMmPerSecond) {
        new_v = Vec3d{};
    }

    std::int32_t new_energy = prev.energy;
    if (dash_triggered) new_energy -= kDashEnergyCost;
    if (jetting) {
        new_energy -= static_cast<std::int32_t>(kEnergyDrainPerSecond * kPhysicsTickSeconds);
    } else {
        new_energy += static_cast<std::int32_t>(kEnergyRegenPerSecond * kPhysicsTickSeconds);
    }
    if (new_energy < 0) new_energy = 0;
    if (new_energy > kEnergyMax) new_energy = kEnergyMax;

    PlayerState out;
    out.timestamp_ns = prev.timestamp_ns + static_cast<std::int64_t>(kPhysicsTickSeconds * 1e9);
    out.position = Vec3i{RoundToMm(new_pos.x), RoundToMm(new_pos.y), RoundToMm(new_pos.z)};
    out.velocity = Vec3iVel{RoundToMm(new_v.x), RoundToMm(new_v.y), RoundToMm(new_v.z)};
    out.energy = new_energy;
    out.grounded = new_pos.z <= ground1.height_mm + kGroundEpsilonMm;
    out.jetting = jetting;
    out.prev_jump_held = input.jump_key_held;
    out.prev_jet_held = input.jet_modifier_held;
    out.last_jet_press_ns = new_last_jet_press_ns;
    out.debug_gravity_accel = gravity_accel;
    out.debug_ground_friction_accel = ground_friction_accel;
    out.debug_air_drag_accel = air_drag_accel;
    out.debug_thrust_accel = thrust_accel;
    out.debug_net_accel = accel;
    out.debug_ground_normal = normal0;
    return out;
}

}  // namespace fpsz
