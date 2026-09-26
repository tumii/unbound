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

/// \brief The world's fixed simulation tick: 100 Hz, 10 ms per step.
inline constexpr SecondF64 k_physics_tick = 0.01 * s;

/// \brief The same fixed tick as a raw nanosecond count.
/// \detail The world-clock increment (WorldState::tick advances by exactly this per stepWorld) and
///   the granularity of the netcode's input tick-tags (PlayerInputState::timestamp names the tick
///   an input produces -- see GameServer::queueControls).
inline constexpr std::int64_t k_physics_tick_ns =
    static_cast<std::int64_t>(k_physics_tick.numerical_value_in(s) * 1e9);

/// \brief Downward gravitational acceleration applied to every falling body.
inline constexpr Acceleration k_gravity = 9810.0 * mm / (s * s);

/// \brief Shield pool size, per "csvs/unbound - numbers - armors.csv": 500 hitpoints, the same for
///   all three suits (unlike armor/energy, which differ per suit) -- a true global, not a
///   suit-table field.
inline constexpr std::int32_t k_shield_max_hitpoints = 500;

/// \brief No-damage delay before shield regen starts (3 s).
/// \detail Regen is a hard no-damage gate (this delay), then an exponential hp/s rate -- tuned
///   slower than the CSV's literal formula; see physics_world.hpp's shieldRegenRateHpPerSecond.
inline constexpr NanosecondI64 k_shield_regen_delay = 3'000'000'000 * ns;

}  // namespace unbound
