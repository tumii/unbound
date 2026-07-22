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

// A structure contact whose outward normal is this close to horizontal
// (|normal.z| below this) is treated as a vertical wall -- resolved with
// resolveWallImpact, which never bleeds horizontal impact energy into fall
// speed. Steeper faces (a ramp, a box top/underside) resolve like ground via
// resolveImpactVelocity. Support classification (standing/skiing on a face) is
// a later phase; this only splits the push-out response.
inline constexpr double k_structure_wall_max_normal_z = 0.5;

// Skiable-support classification (structures only -- terrain support is
// unchanged). A structure face becomes SUPPORT (stand/ski surface: cancels
// gravity's into-face component, feeds the walk/ski accel normal) rather than a
// mere push-out obstacle per these thresholds. Loose seeds, hand-tuned by
// playtest.
//
// Walking (not actively skiing): a face supports only if its outward normal is
// within this cosine of +z (a walkable-slope cutoff; 1.0 = flat only, 0.0 =
// up to vertical). A steeper face is a wall you slide off.
inline constexpr double k_walk_support_cos = 0.5;  // ~60 deg off flat still walkable
// Actively skiing drops the angle cap entirely (any face is ridable) once
// tangential speed reaches k_ski_min_speed; a ride stays attached until speed
// falls below the lower k_ski_detach_speed (the hysteresis gap, detach < min),
// then gravity peels the body off the face.
inline constexpr Speed k_ski_min_speed = 8000.0 * mm / s;     // 8 m/s: attach at speed
inline constexpr Speed k_ski_detach_speed = 5000.0 * mm / s;  // 5 m/s: fall off below this
// Contact-distance hysteresis band: a fresh attach needs the capsule within
// k_support_attach_mm of the face; once attached it stays until past the wider
// k_support_detach_mm, so a face doesn't flicker support<->obstacle at the edge.
inline constexpr double k_support_attach_mm = 30.0;
inline constexpr double k_support_detach_mm = 100.0;

// Attachment angle gating. A FRESH ski attach (agent not already attached) only
// grips a face whose outward normal is within 90 deg of vertical plus this slack
// (normal.z >= -k_attach_overhang_slack): flat ground through a plumb wall grip,
// an overhang/ceiling does not. A body already attached MAY ride past vertical
// (a pipe's inside curve) only if the new normal stays within
// k_attach_continue_cos of the previous attachment normal (a smooth curve, not a
// wall->ceiling right-angle snap) AND the face's curvature supplies enough
// centripetal accel to cover gravity pulling it off (v_perp^2 / r >=
// -normal.z * g). Flat faces have no curvature, so they never hold past vertical.
inline constexpr double k_attach_overhang_slack = 0.035;  // ~2 deg past vertical
inline constexpr double k_attach_continue_cos = 0.8;      // max normal jump to keep riding
// The stored attachment normal is quantized to this many fixed-point units per
// unit length before it enters authoritative state / the wire (int16 per axis),
// so a locally-simulated agent and one reconstructed from a snapshot agree.
inline constexpr double k_attach_normal_scale = 10000.0;

// Surface-relative wall-ride steering. While attached to a structure face, a
// left/right key rotates the ride line this far off the view-forward tangent
// toward up-the-face (left) / down-the-face (right): an up-angled line
// decelerates under the along-face gravity, a down-angled one accelerates, and
// no left/right key rides straight forward with that gravity fully cancelled.
// Loose seed, hand-tuned by playtest. Stored as a cos/sin pair so the in-plane
// rotation needs no runtime trig.
inline constexpr double k_wall_steer_cos = 0.70710678118654752;  // cos 45 deg
inline constexpr double k_wall_steer_sin = 0.70710678118654752;  // sin 45 deg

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
