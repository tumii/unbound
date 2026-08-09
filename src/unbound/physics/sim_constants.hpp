#pragma once

#include <cstdint>

#include "src/unbound/core/units.hpp"

namespace unbound {

// Fundamental, entity-independent simulation quantities that DATA and interface
// headers name across module boundaries: the fixed tick, gravity, and the global
// shield pool. These are stable world facts, not feel knobs. The movement-tuning
// thresholds (impact restitution, attach/ski/edge/support/stiction) are a
// physics-private implementation detail in constants.hpp, included only from
// .cpp -- kept out of this leaf so retuning them never rebuilds every state.hpp
// consumer.

inline constexpr SecondF64 k_physics_tick = 0.01 * s;  // 100 Hz, n = 10ms

// The same fixed tick as a raw nanosecond count: the world-clock increment
// (WorldState::tick advances by exactly this per stepWorld) and the granularity
// of the netcode's input tick-tags (PlayerInputState::timestamp names the tick
// an input produces -- see GameServer::queueInput).
inline constexpr std::int64_t k_physics_tick_ns =
    static_cast<std::int64_t>(k_physics_tick.numerical_value_in(s) * 1e9);

inline constexpr Acceleration k_gravity = 9810.0 * mm / (s * s);

// Shield: per "csvs/unbound - numbers - armors.csv", 500 hitpoints and
// the same regen rule for all three suits (unlike armor/energy, which
// differ per suit) -- a true global, not a SuitEntity accessor. Regen is
// a hard no-damage gate (this delay), then an exponential hp/s rate --
// tuned slower than the CSV's literal formula; see physics_world.hpp's
// shieldRegenRateHpPerSecond.
inline constexpr std::int32_t k_shield_max_hitpoints = 500;
inline constexpr NanosecondI64 k_shield_regen_delay = 3'000'000'000 * ns;  // 3s

}  // namespace unbound
