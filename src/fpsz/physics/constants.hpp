#pragma once

#include <cstdint>

#include "src/fpsz/core/types.hpp"

namespace fpsz {

inline constexpr double k_physics_tick_seconds = 0.01;  // 100 Hz, n = 10ms

inline constexpr double k_gravity_mm_per_second2 = 9810.0;

// Ego dimensions: 1.8m tall, 0.6m diameter "pill" (cylinder + rounded
// caps) -- shared between rendering (the visual capsule) and physics
// (sphere-vs-capsule collision against the ego), so they always agree.
inline constexpr double k_ego_height_mm = 1800.0;
inline constexpr double k_ego_radius_mm = 300.0;

// Ego mass + thruster force: acceleration is always derived as
// force/mass rather than hardcoded, so heavier loadouts can be tuned
// later by changing mass/force constants without touching the physics.
inline constexpr double k_ego_mass_kg = 100.0;
inline constexpr double k_thruster_force_newtons = 1500.0 * 1.3;  // +30% thrust per energy
inline constexpr double k_thrust_accel_mm_per_second2 =
    (k_thruster_force_newtons / k_ego_mass_kg) * 1000.0;

// Aerodynamic drag: a quadratic-in-speed force (F = k * v^2, folding in
// 0.5*rho*Cd*A/mass into one armor-dependent constant, expressed
// directly as an acceleration coefficient in this engine's mm/s units).
// This is the single starting "armor type"; later loadouts get their
// own value. Deliberately small at normal running speed so ground
// friction -- not drag -- is what caps running at kRunTopSpeed.
inline constexpr double k_armor_drag_coeff = 2e-6;  // 1/mm

// Stiction: below this speed, with no run/ski input, an *extra*
// deceleration is added on top of normal ground friction: 0 extra at
// kStictionSpeedMmPerSecond (continuous hand-off -- normal friction's
// own decel at that speed is unchanged, only growing below it) and
// increasing linearly as speed drops, maxing out at v=0. Must be
// additive, not a replacement, or there'd be a jump in total
// deceleration right at the threshold (the original bug here caused
// speed to stutter around the boundary instead of settling).
inline constexpr double k_stiction_speed_mm_per_second = 3000.0;        // 3 m/s
inline constexpr double k_stiction_max_decel_mm_per_second2 = 20000.0;  // extra decel at v=0

// Skiing only "really" engages (near-zero friction) once already moving
// at least this fast -- below it, holding ski behaves just like running
// (full friction + leg drive). Without this, holding ski + a movement
// key is a free, frictionless uphill-propulsion exploit, since leg
// drive would otherwise go almost entirely unopposed.
inline constexpr double k_ski_min_speed_mm_per_second = 8000.0;  // 8 m/s

// Running: drive acceleration while grounded and a movement key is
// held -- a fixed "how hard the legs push" feel constant. Ground
// friction is then *derived* so the equilibrium (drive == friction +
// drag) lands exactly at kRunTopSpeed, now that drag's contribution at
// that speed is small.
inline constexpr double k_run_top_speed_mm_per_second = 10000.0;  // 10 m/s
inline constexpr double k_run_accel_mm_per_second2 = 64000.0;
inline constexpr double k_ground_friction_coeff =
    (k_run_accel_mm_per_second2 -
     k_armor_drag_coeff * k_run_top_speed_mm_per_second * k_run_top_speed_mm_per_second) /
    k_run_top_speed_mm_per_second;                    // 1/s, viscous (proportional to speed)
inline constexpr double k_ski_friction_coeff = 0.01;  // 1/s, near-zero while (really) skiing

inline constexpr double k_jump_impulse_mm_per_second = 4500.0;
// Extra impulse along the held horizontal direction (on top of, not
// blended with, the perpendicular component above) -- so jumping while
// holding a direction goes further that way, and on a slope, how much
// further (or whether a "backward" jump is still net-forward) depends on
// how the slope's own normal leans relative to that direction.
inline constexpr double k_jump_directional_boost_mm_per_second = 3000.0;

// Dash: hold a direction (any of the 4 direction keys) and double-tap
// jet within this window for an instant impulse in that direction --
// dashing with the jets, since it spends jet energy anyway.
inline constexpr std::int64_t k_dash_double_tap_window_ns = 300'000'000;  // 0.3s
inline constexpr double k_dash_impulse_mm_per_second = 4500.0;
inline constexpr std::int32_t k_dash_energy_cost = 300;

// Below this speed, velocity is hard-zeroed rather than left to decay
// asymptotically, so integer-rounding residue can't linger forever.
// Must stay well below any real single-tick velocity contribution, or
// it fights legitimate accumulation instead of just cleaning up noise --
// gravity alone adds kGravityMmPerSecond2 * kPhysicsTickSeconds = 98.1
// mm/s per tick, so a 100 mm/s threshold (the original value here)
// silently zeroed every tick of free-fall starting from rest, making an
// object fall in 0.98mm/tick sawtooth steps forever instead of
// accelerating (the bug behind "stuck at the wall, sinking only
// slowly"). 5 mm/s comfortably catches rounding noise while staying an
// order of magnitude below that.
inline constexpr double k_zero_velocity_threshold_mm_per_second = 5.0;  // 0.005 m/s

// Impact energy transfer: of the velocity component pointing into a
// surface, kImpactBounceFraction of it reflects back as a direct
// velocity (a restitution coefficient, e.g. "5% of impact speed bounces
// back" at a head-on hit), and the *energy* budget left over after that
// either redirects into existing tangential motion or is dissipated --
// weighted by impact angle. s = (inward speed / total speed) is exactly
// sin(impact angle from the surface): s=1 is a head-on hit (no
// tangential motion to begin with, so the only outcome is the bounce;
// everything else dissipates); s=0 is a grazing hit (inward energy is
// ~0 to begin with, so there's essentially nothing to redistribute --
// it just keeps sliding). See ResolveImpactVelocity() and
// physics_world_test.cc for why this must be done in energy (v^2) terms
// rather than by summing speed deltas directly: doing the latter can
// produce a resultant speed *larger* than the incoming speed.
inline constexpr double k_impact_bounce_fraction = 0.05;

// Energy pool: an abstract resource (not tied to a real-world unit), not
// percent-based, per the "1000 pool / 500 per second" design.
inline constexpr std::int32_t k_energy_max = 1000;
inline constexpr std::int32_t k_energy_drain_per_second = 1000;  // tunable starting value
inline constexpr std::int32_t k_energy_regen_per_second = 500;

inline constexpr double k_ground_epsilon_mm = 2.0;  // grounded-contact tolerance

// Projectile (thrown/fired ball): "for now" testing values, all on one
// shared object since there's only the one kind so far -- if/when
// different projectile types exist, these become per-instance fields
// instead of global constants.
inline constexpr double k_projectile_mass_kg = 5.0;
inline constexpr double k_projectile_radius_mm = 150.0;  // 30cm diameter
// Coefficient of restitution (not an energy fraction): the *speed*
// separating after a bounce is this fraction of the speed approaching
// before it, so energy retention is the square of this (90% bounciness
// here is ~81% of kinetic energy kept per bounce, ~19% lost -- the
// "10% dissipation" in the design note is a velocity-domain shorthand,
// not a separate energy budget).
inline constexpr double k_projectile_restitution = 0.9;
// Extra clearance beyond the exact tangent point when spawning a
// projectile just outside the ego's capsule (see
// capsuleSurfacePointFromCenter in collision.hpp). Without this, the
// spawn position is mathematically exact (zero gap) but gets rounded to
// the nearest integer millimeter for storage, which can tip it into a
// sub-millimeter overlap depending on the firing angle -- and that
// overlap gets caught as a hit_t~=0 collision on the projectile's very
// first tick, snapping its position back near the spawn point instead
// of letting it travel (and if the bounce sends it right back in, this
// repeats every tick, looking "stuck" at the capsule surface forever).
inline constexpr double k_projectile_spawn_clearance_mm = 20.0;
inline constexpr std::int64_t k_projectile_lifetime_ns = 3'000'000'000;       // 3s
inline constexpr double k_projectile_launch_speed_mm_per_second = 130'000.0;  // 130 m/s
// Smaller, denser, and far less aerodynamically draggy per kg than the
// armored ego -- a placeholder until projectiles need their own tuning
// pass.
inline constexpr double k_projectile_drag_coeff = 2e-7;  // 1/mm

}  // namespace fpsz
