#pragma once

#include <cstdint>
#include <numbers>

#include "src/unbound/core/units.hpp"

namespace unbound {

// The game tuning the simulation and presentation both read: the fixed tick and gravity, the
// aim-frame elevations, and the game constants of movement, the arm's reach and the authored
// action window. The physics-private engineering knobs (impact restitution, the ski layer's
// spring, edge friction, stiction, the placement probe) live in physics/constants.hpp, which
// includes this header. The shield pool is a game rule and lives in unbound/game/shield.hpp.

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

/// \brief The aim-frame elevations (radians) `weaponAim` (kinematics/weapon_pose.hpp) switches on:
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

/// \brief Walking support cutoff: a face supports only if its outward normal
///   is within this cosine of +z (a walkable-slope cutoff; 1.0 = flat only, 0.0 = up to vertical).
/// \detail A steeper face is a wall you slide off.
/// \todo ISSUE 26-09-02-01 Check the 60 degree walk-support boundary on ramps and spheres
inline constexpr double k_walk_support_cos = 0.5;  // ~60 deg off flat still walkable

/// \brief Quantization step for the stored ski normal and ski heading: fixed-point units per unit
///   length before it enters authoritative state / the wire (int16 per axis), so a
///   locally-simulated agent and one reconstructed from a snapshot agree.
inline constexpr double k_attach_normal_scale = 10000.0;

/// \brief The distance (capsule surface to surface, as `skiSurfaceWithin`) within which a falling
///   skier takes its ski pose ahead of landing (`AgentBody::ski_preparing`).
inline constexpr Length k_ski_prepare_range = 1000.0 * mm;

/// \brief The gap the ski field holds the capsule at above the surface it rides.
inline constexpr Length k_ski_layer = 100.0 * mm;

/// \brief How far the drawn board of a ski lock is rolled from world up, radians, its sole facing
///   the face and its up tipped away from it (45 degrees). The sim
///   uses it for the lock's minimum height (physics/ski_field.hpp `skiLockMinHeight`);
///   animation/body_motion_drive.hpp's `k_ski_lock_foot_lean` is this value.
inline constexpr double k_ski_lock_board_lean = std::numbers::pi / 4.0;

/// \brief How long (ms) a fresh jet press must be able to sustain full thrust for, at the suit's
///   OWN `energyDrainPerSecond()`, before it may fire at all -- physics/physics_world.hpp's
///   `step()` derives the actual energy threshold from this and the suit passed in, so every armor
///   class gets the same time-based spin-up rather than a shared absolute energy number. An
///   already-firing burn (see `AgentLive::body.jetting`) is exempt: it keeps running down to
///   exactly 0 once started, never cut off mid-burn by this rule.
/// \detail Prevents a held jet at "empty" energy from re-firing the instant one regen tick
///   nudges the pool back above 0, proportionally to the suit's own numbers. Loose seed,
///   hand-tuned by playtest.
inline constexpr double k_jet_initiate_ms = 200.0;

/// \brief The arm's maximum placement reach (draft): a placed deployable's centre is never
///   farther than this from the placer's capsule centre.
inline constexpr MilliMeterF64 k_deploy_reach_max_mm = 2000.0 * mm;  // 2m

/// \brief Clearance the arm keeps between a placed deployable's edge and the placer's own body
///   (engineering choice, `deployPlacement`'s reach-floor term).
inline constexpr MilliMeterF64 k_deploy_clearance_mm = 100.0 * mm;

/// \brief How many ticks late an authored action may still be applied: the lateness (produced
///   tick minus the action's tick, when it arrives) must stay below this. Equals the client's
///   prediction lead cap.
inline constexpr int k_action_late_window_ticks = 20;

}  // namespace unbound
