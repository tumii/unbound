#pragma once

#include <cstdint>
#include <numbers>

#include "src/unbound/core/units.hpp"
// The fundamental, interface-facing quantities (tick, gravity) live
// in this leaf and are re-exported here, so a .cpp that includes only this
// movement-tuning header still sees them. Data/interface headers include
// sim_constants.hpp directly instead, so retuning the knobs below never rebuilds
// them.
#include "src/unbound/physics/sim_constants.hpp"

namespace unbound {

/// \brief Speed floor below which velocity is hard-zeroed rather than left to decay
///   asymptotically, so integer-rounding residue can't linger forever.
/// \detail Must stay well below any real single-tick velocity contribution (gravity alone adds
///   ~98.1 mm/s per tick), or it fights legitimate accumulation: a threshold above that zeroes
///   every tick of free-fall from rest, freezing the object in place instead of accelerating.
inline constexpr Speed k_zero_velocity_threshold = 5.0 * mm / s;  // 0.005 m/s

/// \brief Impact energy transfer: of the velocity component pointing into a surface, this fraction
///   reflects back as a bounce (a restitution coefficient).
/// \detail The remaining *energy* budget redirects into existing tangential motion or dissipates,
///   weighted by impact angle (head-on: all dissipates; grazing: keeps sliding). See
///   ResolveImpactVelocity() and physics_world_test.cc for why this must be done in energy (v^2)
///   terms: summing speed deltas directly can produce a resultant speed *larger* than the incoming
///   speed.
inline constexpr double k_impact_bounce_fraction = 0.05;

/// \brief Grounded-contact tolerance in millimetres.
inline constexpr double k_ground_epsilon_mm = 2.0;

/// \brief A structure contact whose outward normal is this close to horizontal (|normal.z| below
///   this) is treated as a vertical wall.
/// \detail Resolved with resolveLandingWallVelocity for an agent (resolveWallImpact for a
///   projectile), which never bleeds horizontal impact energy into fall speed. Steeper faces (a
///   ramp, a box top/underside) resolve like ground via resolveLandingVelocity
///   (resolveImpactVelocity). Support classification (standing/skiing on a face) is a later phase;
///   this only splits the push-out response.
inline constexpr double k_structure_wall_max_normal_z = 0.5;

/// \brief Walking support cutoff: a face supports only if its outward normal
///   is within this cosine of +z (a walkable-slope cutoff; 1.0 = flat only, 0.0 = up to vertical).
/// \detail A steeper face is a wall you slide off.
inline constexpr double k_walk_support_cos = 0.5;  // ~60 deg off flat still walkable

/// \brief How far past vertical a face may overhang and still bear the ski field: a face counts
///   while `dot(normal, up) >= -k_ski_overhang_slack` (the lower hemisphere of `up` plus ~2 deg).
/// \detail An overhang or a ceiling beyond it never bears the field (ski_field.hpp).
inline constexpr double k_ski_overhang_slack = 0.035;

/// \brief Quantization step for the stored ski normal and ski heading: fixed-point units per unit
/// length
///   before it enters authoritative state / the wire (int16 per axis), so a locally-simulated agent
///   and one reconstructed from a snapshot agree.
inline constexpr double k_attach_normal_scale = 10000.0;

// The ski field (ski_field.hpp, PLAN-ski-and-attach-remodel): one mechanic for floors, slopes and
// walls. Seeds, hand-tuned by playtest.

/// \brief How far from the capsule a surface can be and still bear the ski field (backlog "let's
///   start with 0.5 m").
inline constexpr Length k_ski_range = 500.0 * mm;

/// \brief The distance (capsule surface to surface, as `skiSurfaceWithin`) within which a falling
///   skier takes its ski pose ahead of landing (`AgentBody::ski_preparing`); developer 2026-10-01:
///   "prepare to ski 1m before it actually lands".
inline constexpr Length k_ski_prepare_range = 1000.0 * mm;

/// \brief The gap the ski field holds the capsule at above the surface it rides (backlog "10cm
///   above the surface").
inline constexpr Length k_ski_layer = 100.0 * mm;

/// \brief The largest normal acceleration the ski layer's spring-damper exerts, either way (backlog
///   "attraction of g/2").
inline constexpr Acceleration k_ski_layer_max_accel = k_gravity / 2.0;

/// \brief The linear zone of the layer spring: its stiffness is `k_ski_layer_max_accel /
///   k_ski_layer_ramp` (~98 /s^2), so it saturates this far from the layer (engineering choice:
///   a capped spring, so the layer does not chatter).
inline constexpr Length k_ski_layer_ramp = 50.0 * mm;

/// \brief The layer spring's damping rate (~2 sqrt(stiffness), critical; engineering choice).
inline constexpr PerSecondF64 k_ski_layer_damping = 20.0 / s;

/// \brief A face can take a lock (the wall-run) only while `dot(normal, up)` is below this: steeper
///   than 60 deg (backlog "the wall is >60 deg steep").
inline constexpr double k_ski_lock_max_up_cos = 0.5;

/// \brief How far the drawn board of a ski lock is rolled from world up, radians, its sole facing
///   the face and its up tipped away from it (45 degrees; developer 2026-10-01,
///   PLAN-ski-board-visuals P1; mirrored 2026-10-03, PLAN-ski-lock-lean-and-laser-range). The sim
///   uses it for the lock's minimum height (ski_field.hpp `skiLockMinHeight`);
///   animation/body_motion_drive.hpp's `k_ski_lock_foot_lean` is this value.
inline constexpr double k_ski_lock_board_lean = std::numbers::pi / 4.0;

/// \brief How fast the ski heading chases its command, per radian of offset (seed).
inline constexpr PerSecondF64 k_ski_heading_gain = 3.0 / s;

/// \brief The absolute limit on the ski heading's turn rate, rad/s (seed).
inline constexpr PerSecondF64 k_ski_heading_max_rate = 2.0 / s;

/// \brief The across-heading ski friction cap at rest: `skiEdgeCap(0)` (seed, g/2).
inline constexpr Acceleration k_ski_edge_base = k_gravity / 2.0;

/// \brief The speed at which the across-heading cap reaches three times `k_ski_edge_base`; it is
///   twice the base at half of it (seed).
inline constexpr Speed k_ski_edge_speed_ref = 20000.0 * mm / s;

/// \brief How long (ms) a fresh jet press must be able to sustain full thrust for, at the suit's
///   OWN `energyDrainPerSecond()`, before it may fire at all -- physics_world.hpp's `step()`
///   derives the actual energy threshold from this and the suit passed in, so every armor class
///   gets the same time-based spin-up rather than a shared absolute energy number. An
///   already-firing burn (see `PlayerState::body.jetting`) is exempt: it keeps running down to
///   exactly 0 once started, never cut off mid-burn by this rule.
/// \detail Developer decision 2026-09-05 (PLAN-tutorial-map fix round 2): replaces an earlier
///   "wait for a full recharge to restart" latch, which fixed the same bug (a held jet at
///   "empty" energy re-firing the instant one regen tick nudged the pool back above 0) but was
///   not proportional to the suit's own numbers. Loose seed, hand-tuned by playtest.
inline constexpr double k_jet_initiate_ms = 200.0;

/// \brief Stiction speed threshold: below this speed, with no run/ski input, an *extra*
///   deceleration is added on top of normal ground friction -- 0 extra at this speed, growing
///   linearly as speed drops, maxing out at v=0 (see k_stiction_max_decel).
/// \detail Must be additive, not a replacement, or the jump in total deceleration at the threshold
///   makes speed stutter around the boundary instead of settling. A property of contact/friction
///   itself, not of any suit, so it's global rather than a PhysicsEntity accessor.
inline constexpr Speed k_stiction_speed = 3000.0 * mm / s;  // 3 m/s

/// \brief The extra deceleration magnitude at v=0 for the stiction described at k_stiction_speed.
inline constexpr Acceleration k_stiction_max_decel = 20000.0 * mm / (s * s);  // extra decel at v=0

/// \brief The arm's maximum placement reach (draft): a placed deployable's centre is never
///   farther than this from the placer's capsule centre.
inline constexpr MilliMeterF64 k_deploy_reach_max_mm = 2000.0 * mm;  // 2m

/// \brief Clearance the arm keeps between a placed deployable's edge and the placer's own body
///   (engineering choice, `deployPlacement`'s reach-floor term).
inline constexpr MilliMeterF64 k_deploy_clearance_mm = 100.0 * mm;

/// \brief Height above the placer's own feet the ground-clearance cast for `deployPlacement`
///   starts from (engineering choice).
inline constexpr MilliMeterF64 k_deploy_probe_up_mm = 1000.0 * mm;  // 1m

/// \brief Maximum downward range the ground-clearance cast for `deployPlacement` searches
///   (engineering choice).
inline constexpr MilliMeterF64 k_deploy_probe_range_mm = 4000.0 * mm;  // 4m

/// \brief Marching step of the ground-clearance cast for `deployPlacement` (engineering choice).
inline constexpr MilliMeterF64 k_deploy_probe_step_mm = 50.0 * mm;

}  // namespace unbound
