#pragma once

#include <cstdint>
#include <numbers>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

/// \brief Speed floor below which velocity is hard-zeroed rather than left to decay
///   asymptotically, so integer-rounding residue can't linger forever.
/// \detail Must stay well below any real single-tick velocity contribution (gravity alone adds
///   ~98.1 mm/s per tick), or it fights legitimate accumulation: a threshold above that zeroes
///   every tick of free-fall from rest, freezing the object in place instead of accelerating.
inline constexpr Speed k_zero_velocity_threshold = 5.0 * mm / s;  // 0.005 m/s

/// \brief The agents' restitution: of the normal speed an agent closes on a surface or on another
///   agent with, this fraction comes back outward.
/// \detail Every agent surface contact resolves with resolveContactVelocity at this restitution
///   (the tangential part is kept, the normal part becomes this fraction of the closing speed),
///   and agent-agent crashes use it in resolveBodyCollision; their armor demand is the contact
///   rule's `contactHitpoints` at this restitution.
inline constexpr double k_impact_bounce_fraction = 0.05;

/// \brief Grounded-contact tolerance in millimetres.
inline constexpr double k_ground_epsilon_mm = 2.0;

/// \brief A structure contact whose outward normal is this close to horizontal (|normal.z| below
///   this) counts as a vertical wall.
/// \detail No contact response reads it: agents and rounds resolve every face, wall or slope,
///   with resolveContactVelocity, which leaves the vertical speed untouched on a horizontal
///   normal by itself.
inline constexpr double k_structure_wall_max_normal_z = 0.5;

/// \brief How far past vertical a face may overhang and still bear the ski field: a face counts
///   while `dot(normal, up) >= -k_ski_overhang_slack` (the lower hemisphere of `up` plus ~2 deg).
/// \detail An overhang or a ceiling beyond it never bears the field (ski_field.hpp).
inline constexpr double k_ski_overhang_slack = 0.035;

// The ski field: one mechanic for floors, slopes and
// walls. Seeds, hand-tuned by playtest.

/// \brief How far from the capsule a surface can be and still bear the ski field.
inline constexpr Length k_ski_range = 500.0 * mm;

/// \brief Outer edge of the ski approach field (ski_approach.hpp), measured from the capsule to
///   the surface: the field turns a hard approach between this distance and `k_ski_range`.
/// \detail Engineering choice fixed by the developer, to be tuned by playtest.
inline constexpr Length k_ski_field_depth = 2000.0 * mm;

/// \brief Turn rate of the ski approach field toward a surface that fully faces the feet, in
///   rad/s (400 deg/s): 30 deg for a 20 m/s closing across the 1.5 m band between
///   `k_ski_field_depth` and `k_ski_range`.
/// \detail Engineering choice fixed by the developer, to be tuned by playtest.
inline constexpr double k_ski_approach_turn_rate = 400.0 * std::numbers::pi / 180.0;

/// \brief The least cosine between the approached face and the face at the predicted contact
///   point for the ski approach field to act (cos 30 deg): the body must really hit the face it
///   is turned toward.
/// \detail Engineering choice fixed by the developer.
inline constexpr double k_ski_hit_normal_cos = 0.86602540378443864676;

/// \brief The largest normal acceleration the ski layer's spring-damper exerts, either way.
inline constexpr Acceleration k_ski_layer_max_accel = k_gravity / 2.0;

/// \brief The linear zone of the layer spring: its stiffness is `k_ski_layer_max_accel /
///   k_ski_layer_ramp` (~98 /s^2), so it saturates this far from the layer (engineering choice:
///   a capped spring, so the layer does not chatter).
inline constexpr Length k_ski_layer_ramp = 50.0 * mm;

/// \brief The layer spring's damping rate (~2 sqrt(stiffness), critical; engineering choice).
inline constexpr PerSecondF64 k_ski_layer_damping = 20.0 / s;

/// \brief A face can take a lock (the wall-run) only while `dot(normal, up)` is below this: steeper
///   than 60 deg.
inline constexpr double k_ski_lock_max_up_cos = 0.5;

/// \brief How fast the ski heading chases its command, per radian of offset (seed).
inline constexpr PerSecondF64 k_ski_heading_gain = 3.0 / s;

/// \brief The absolute limit on the ski heading's turn rate, rad/s (seed).
inline constexpr PerSecondF64 k_ski_heading_max_rate = 2.0 / s;

/// \brief How fast a lock's heading chases a side key's tilted line, per radian of offset: half
///   the ski heading's gain (engineering choice, tuned by playtest).
inline constexpr PerSecondF64 k_ski_lock_tilt_gain = k_ski_heading_gain / 2.0;

/// \brief The limit on a lock heading's turn rate while a side key tilts it, rad/s: half the ski
///   heading's (engineering choice, tuned by playtest).
inline constexpr PerSecondF64 k_ski_lock_tilt_max_rate = k_ski_heading_max_rate / 2.0;

/// \brief The across-heading ski friction cap at rest: `skiEdgeCap(0)` (seed, g/2).
inline constexpr Acceleration k_ski_edge_base = k_gravity / 2.0;

/// \brief The speed at which the across-heading cap reaches three times `k_ski_edge_base`; it is
///   twice the base at half of it (seed).
inline constexpr Speed k_ski_edge_speed_ref = 20000.0 * mm / s;

/// \brief Stiction speed threshold: below this speed, with no run/ski input, an *extra*
///   deceleration is added on top of normal ground friction -- 0 extra at this speed, growing
///   linearly as speed drops, maxing out at v=0 (see k_stiction_max_decel).
/// \detail Must be additive, not a replacement, or the jump in total deceleration at the threshold
///   makes speed stutter around the boundary instead of settling. A property of contact/friction
///   itself, not of any suit, so it's global rather than a PhysicsEntity accessor.
inline constexpr Speed k_stiction_speed = 3000.0 * mm / s;  // 3 m/s

/// \brief The extra deceleration magnitude at v=0 for the stiction described at k_stiction_speed.
inline constexpr Acceleration k_stiction_max_decel = 20000.0 * mm / (s * s);  // extra decel at v=0

/// \brief Height above the placer's own feet the ground-clearance cast for `deployPlacement`
///   starts from (engineering choice).
inline constexpr MilliMeterF64 k_deploy_probe_up_mm = 1000.0 * mm;  // 1m

/// \brief Maximum downward range the ground-clearance cast for `deployPlacement` searches
///   (engineering choice).
inline constexpr MilliMeterF64 k_deploy_probe_range_mm = 4000.0 * mm;  // 4m

/// \brief Marching step of the ground-clearance cast for `deployPlacement` (engineering choice).
inline constexpr MilliMeterF64 k_deploy_probe_step_mm = 50.0 * mm;

}  // namespace unbound
