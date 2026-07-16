#pragma once

#include <cstdint>

#include "src/fpsz/core/units.hpp"

namespace fpsz {

// Genuinely universal, entity-independent constants only. Per-suit/
// projectile data ("how big/fast/tough is THIS suit") lives on the
// entity classes themselves (suit.hpp, projectile.hpp), per this
// project's CRTP PhysicsEntity convention (see entity.hpp).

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
// Must stay well below any real single-tick velocity contribution
// (gravity alone adds ~98.1 mm/s per tick), or it fights legitimate
// accumulation: a threshold above that zeroes every tick of free-fall
// from rest, freezing the object in place instead of accelerating.
inline constexpr Speed k_zero_velocity_threshold = 5.0 * mm / s;  // 0.005 m/s

// Impact energy transfer: of the velocity component pointing into a
// surface, this fraction reflects back as a bounce (a restitution
// coefficient); the remaining *energy* budget redirects into existing
// tangential motion or dissipates, weighted by impact angle (head-on:
// all dissipates; grazing: keeps sliding). See ResolveImpactVelocity()
// and physics_world_test.cc for why this must be done in energy (v^2)
// terms: summing speed deltas directly can produce a resultant speed
// *larger* than the incoming speed.
inline constexpr double k_impact_bounce_fraction = 0.05;

inline constexpr double k_ground_epsilon_mm = 2.0;  // grounded-contact tolerance

// Stiction: below this speed, with no run/ski input, an *extra*
// deceleration is added on top of normal ground friction -- 0 extra at
// k_stiction_speed, growing linearly as speed drops, maxing out at v=0.
// Must be additive, not a replacement, or the jump in total deceleration
// at the threshold makes speed stutter around the boundary instead of
// settling. A property of contact/friction itself, not of any suit, so
// it's global rather than a PhysicsEntity accessor.
inline constexpr Speed k_stiction_speed = 3000.0 * mm / s;                    // 3 m/s
inline constexpr Acceleration k_stiction_max_decel = 20000.0 * mm / (s * s);  // extra decel at v=0

// Shield: per "csvs/unbound - numbers - armors.csv", 500 hitpoints and
// the same regen rule for all three suits (unlike armor/energy, which
// differ per suit) -- a true global, not a SuitEntity accessor. Regen is
// a hard no-damage gate (this delay), then an exponential hp/s rate --
// tuned slower than the CSV's literal formula; see physics_world.hpp's
// shieldRegenRateHpPerSecond.
inline constexpr std::int32_t k_shield_max_hitpoints = 500;
inline constexpr NanosecondI64 k_shield_regen_delay = 3'000'000'000 * ns;  // 3s

}  // namespace fpsz
