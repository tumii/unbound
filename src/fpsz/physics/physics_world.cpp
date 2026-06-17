#include "src/fpsz/physics/physics_world.hpp"

#include <cmath>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/terrain.hpp"

namespace fpsz {

namespace {

Millimeters RoundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

}  // namespace

PlayerState step(const PlayerState& prev, const PlayerInputState& input) {
    const GroundSample ground0 = SampleGround(static_cast<double>(prev.position.x));
    const bool jetting = input.jet_modifier_held && prev.energy_milli > 0;
    const bool grounded =
        static_cast<double>(prev.position.z) <= ground0.height_mm + kGroundEpsilonMm;

    const double prev_vx = static_cast<double>(prev.velocity.x);
    const double prev_vz = static_cast<double>(prev.velocity.z);

    double accel_x = 0.0;
    double accel_z = -kGravityMmPerSecond2;
    bool jump_rising_edge = false;

    if (jetting) {
        double dir_x = 0.0;
        if (input.move_left && !input.move_right) dir_x = -1.0;
        if (input.move_right && !input.move_left) dir_x = 1.0;

        double dir_z = 0.0;
        if (input.jump_key_held && !input.ski_key_held) dir_z = 1.0;
        if (input.ski_key_held && !input.jump_key_held) dir_z = -1.0;

        if (dir_x == 0.0 && dir_z == 0.0) {
            // Only-jet, no direction held: cancel gravity exactly (hover).
            accel_z += kGravityMmPerSecond2;
        } else {
            const double len = std::sqrt(dir_x * dir_x + dir_z * dir_z);
            accel_x += kJetForceMmPerSecond2 * (dir_x / len);
            accel_z += kJetForceMmPerSecond2 * (dir_z / len);
        }
    } else if (grounded) {
        jump_rising_edge = input.jump_key_held && !prev.prev_jump_held;

        // Friction opposes velocity along the surface tangent, not just
        // horizontal motion, so it does the right thing on sloped ground.
        const double v_tangent = prev_vx * ground0.tangent_x + prev_vz * ground0.tangent_z;
        const double friction_coeff = input.ski_key_held ? kSkiFrictionCoeff : kGroundFrictionCoeff;
        accel_x -= friction_coeff * v_tangent * ground0.tangent_x;
        accel_z -= friction_coeff * v_tangent * ground0.tangent_z;
    }

    // Air drag always applies, layered independently of ground friction.
    accel_x -= kAirDragCoeff * prev_vx;
    accel_z -= kAirDragCoeff * prev_vz;

    double new_vx = prev_vx + accel_x * kPhysicsTickSeconds;
    double new_vz = prev_vz + accel_z * kPhysicsTickSeconds;

    if (jump_rising_edge) {
        // Impulse perpendicular to the ground at the point of takeoff.
        new_vx += ground0.normal_x * kJumpImpulseMmPerSecond;
        new_vz += ground0.normal_z * kJumpImpulseMmPerSecond;
    }

    double new_x = static_cast<double>(prev.position.x) + new_vx * kPhysicsTickSeconds;
    double new_z = static_cast<double>(prev.position.z) + new_vz * kPhysicsTickSeconds;

    const GroundSample ground1 = SampleGround(new_x);
    if (new_z < ground1.height_mm) {
        new_z = ground1.height_mm;

        // Remove the velocity component pointing into the ground, keep the
        // tangential component so the player slides along the curve.
        const double v_normal = new_vx * ground1.normal_x + new_vz * ground1.normal_z;
        if (v_normal < 0.0) {
            new_vx -= v_normal * ground1.normal_x;
            new_vz -= v_normal * ground1.normal_z;
        }
    }

    std::int32_t new_energy = prev.energy_milli;
    if (jetting) {
        new_energy -= static_cast<std::int32_t>(kEnergyDrainPerSecondMilli * kPhysicsTickSeconds);
        if (new_energy < 0) new_energy = 0;
    } else {
        new_energy += static_cast<std::int32_t>(kEnergyRegenPerSecondMilli * kPhysicsTickSeconds);
        if (new_energy > kEnergyMaxMilli) new_energy = kEnergyMaxMilli;
    }

    PlayerState out;
    out.timestamp_ns = prev.timestamp_ns + static_cast<std::int64_t>(kPhysicsTickSeconds * 1e9);
    out.position = Vec2i{RoundToMm(new_x), RoundToMm(new_z)};
    out.velocity = Vec2iVel{RoundToMm(new_vx), RoundToMm(new_vz)};
    out.energy_milli = new_energy;
    out.grounded = new_z <= ground1.height_mm + kGroundEpsilonMm;
    out.jetting = jetting;
    out.prev_jump_held = input.jump_key_held;
    return out;
}

}  // namespace fpsz
