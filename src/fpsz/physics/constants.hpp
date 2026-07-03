#pragma once

#include <cstdint>

#include "src/fpsz/core/units.hpp"

namespace fpsz {

// Genuinely universal, entity-independent constants only -- everything
// that used to live here but actually describes "how big/fast/tough is
// THIS suit/projectile" has moved into the entity classes themselves
// (suit.hpp's LightSuit/MediumSuit/HeavySuit, projectile.hpp's
// TestBall), each owning its own data per this project's CRTP
// PhysicsEntity convention (see entity.hpp) -- no data members in
// PhysicsEntity itself.

inline constexpr SecondF64 k_physics_tick = 0.01 * s;  // 100 Hz, n = 10ms

// The same fixed tick as a raw nanosecond count: the world-clock increment
// (WorldState::tick advances by exactly this per stepWorld) and the granularity
// of the netcode's input tick-tags (PlayerInputState::timestamp names the tick
// an input produces -- see GameServer::queueInput).
inline constexpr std::int64_t k_physics_tick_ns =
    static_cast<std::int64_t>(k_physics_tick.numerical_value_in(s) * 1e9);

inline constexpr Acceleration k_gravity = 9810.0 * mm / (s * s);

// Below this speed, velocity is hard-zeroed rather than left to decay
// asymptotically, so integer-rounding residue can't linger forever.
// Must stay well below any real single-tick velocity contribution, or
// it fights legitimate accumulation instead of just cleaning up noise --
// gravity alone adds kGravity * kPhysicsTickSeconds = 98.1
// mm/s per tick, so a 100 mm/s threshold (the original value here)
// silently zeroed every tick of free-fall starting from rest, making an
// object fall in 0.98mm/tick sawtooth steps forever instead of
// accelerating (the bug behind "stuck at the wall, sinking only
// slowly"). 5 mm/s comfortably catches rounding noise while staying an
// order of magnitude below that.
inline constexpr Speed k_zero_velocity_threshold = 5.0 * mm / s;  // 0.005 m/s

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

inline constexpr double k_ground_epsilon_mm = 2.0;  // grounded-contact tolerance

// Stiction: below this speed, with no run/ski input, an *extra*
// deceleration is added on top of normal ground friction: 0 extra at
// k_stiction_speed (continuous hand-off -- normal
// friction's own decel at that speed is unchanged, only growing below
// it) and increasing linearly as speed drops, maxing out at v=0. Must be
// additive, not a replacement, or there'd be a jump in total
// deceleration right at the threshold (the original bug here caused
// speed to stutter around the boundary instead of settling). This is a
// property of how contact/friction itself behaves, not of any
// particular suit, so unlike the movement constants in suit.hpp it's
// global rather than a PhysicsEntity accessor.
inline constexpr Speed k_stiction_speed = 3000.0 * mm / s;                    // 3 m/s
inline constexpr Acceleration k_stiction_max_decel = 20000.0 * mm / (s * s);  // extra decel at v=0

// Shield: per "csvs/unbound - numbers - armors.csv", 500 hitpoints and the
// same regen rule for all three suits (unlike armor/energy, which differ
// per suit) -- so, like stiction above, this is a true global rather than
// a PhysicsEntity/SuitEntity accessor. The CSV's regen rule is a hard
// no-damage gate (this delay) then an exponential hp/s rate once it
// opens -- the rate itself was retuned slower than the CSV's literal
// formula in a later manual tuning pass; see physics_world.hpp's
// shieldRegenRateHpPerSecond.
inline constexpr std::int32_t k_shield_max_hitpoints = 500;
inline constexpr NanosecondI64 k_shield_regen_delay = 3'000'000'000 * ns;  // 3s

}  // namespace fpsz
