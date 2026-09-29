#pragma once

#include <cstdint>
#include <numbers>

#include "src/unbound/core/units.hpp"

namespace unbound {

// Fundamental, entity-independent simulation quantities that DATA and interface
// headers name across module boundaries: the fixed tick and gravity. These are
// stable world facts, not feel knobs. The movement-tuning thresholds (impact
// restitution, attach/ski/edge/support/stiction) are a physics-private
// implementation detail in constants.hpp, included only from .cpp -- kept out of
// this leaf so retuning them never rebuilds every state.hpp consumer. The shield
// pool is a game rule and lives in unbound/game/shield.hpp.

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

/// \brief The aim-frame elevations (radians) `weaponAim` (physics/weapon_pose.hpp) switches on:
///   at or below `k_aim_frame_blend_start` (75 deg) of elevation from the eye the aim frame is the
///   target direction; from there to `k_aim_frame_blend_end` (85 deg) its heading blends to the
///   view yaw; its elevation never exceeds `k_aim_frame_max_elevation` (89 deg, the first-person
///   pitch limit `render::k_first_pitch_limit`).
inline constexpr double k_aim_frame_blend_start = 75.0 * std::numbers::pi / 180.0;

/// \brief See `k_aim_frame_blend_start`: from this elevation (85 deg) on, the aim frame's heading
///   is the view yaw.
inline constexpr double k_aim_frame_blend_end = 85.0 * std::numbers::pi / 180.0;

/// \brief See `k_aim_frame_blend_start`: the largest aim-frame elevation magnitude (89 deg).
inline constexpr double k_aim_frame_max_elevation = 89.0 * std::numbers::pi / 180.0;

}  // namespace unbound
