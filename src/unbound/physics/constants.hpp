#pragma once

#include <cstdint>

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
/// \detail Resolved with resolveWallImpact, which never bleeds horizontal impact energy into fall
///   speed. Steeper faces (a ramp, a box top/underside) resolve like ground via
///   resolveImpactVelocity. Support classification (standing/skiing on a face) is a later phase;
///   this only splits the push-out response.
inline constexpr double k_structure_wall_max_normal_z = 0.5;

// Skiable-support classification (structures only -- terrain support is
// unchanged). A structure face becomes SUPPORT (stand/ski surface: cancels
// gravity's into-face component, feeds the walk/ski accel normal) rather than a
// mere push-out obstacle per these thresholds. Loose seeds, hand-tuned by
// playtest.

/// \brief Walking (not actively skiing) support cutoff: a face supports only if its outward normal
///   is within this cosine of +z (a walkable-slope cutoff; 1.0 = flat only, 0.0 = up to vertical).
/// \detail A steeper face is a wall you slide off.
inline constexpr double k_walk_support_cos = 0.5;  // ~60 deg off flat still walkable

/// \brief Contact-distance hysteresis band, fresh-attach side: a fresh attach needs the capsule
///   within this many mm of the face.
/// \detail Once attached it stays until past the wider k_support_detach_mm, so a face doesn't
///   flicker support<->obstacle at the edge.
inline constexpr double k_support_attach_mm = 100.0;

/// \brief Contact-distance hysteresis band, detach side: see k_support_attach_mm.
inline constexpr double k_support_detach_mm = 200.0;

/// \brief How far past vertical a face may overhang and still bear the ski field: a face counts
///   while `dot(normal, up) >= -k_ski_overhang_slack` (the lower hemisphere of `up` plus ~2 deg).
/// \detail An overhang or a ceiling beyond it never bears the field (ski_field.hpp).
inline constexpr double k_ski_overhang_slack = 0.035;

/// \brief Adhesion budget: the largest normal acceleration the attachment can PULL the body toward
///   a face with.
/// \detail Pushing is free (that is the surface's own reaction), so only the tension side is
///   charged: following a face that curves away, plus gravity's outward component past vertical.
///   Exceed it and the attachment lets go and the body continues ballistically -- this is the one
///   shape-agnostic continuation rule, covering convex seams and past-vertical pipe rides alike.
///   Larger = stickier (holds tighter convex crests, hangs further past vertical); 0 means the
///   surface can only ever push, i.e. pure centripetal support.
inline constexpr Acceleration k_attach_adhesion_max = 3. * 4905.0 * mm / (s * s);  // ~0.5 g

/// \brief Gap-tracking spring: acceleration toward an attached face per mm of capsule-to-face gap,
///   so a body follows a face that curves AWAY from it (a convex ride; a concave one under-shoots
///   INTO the surface instead, where the push-out owns it) rather than drifting out of the detach
///   band.
/// \detail It never fights the push-out -- it only ever acts on a real gap, and the push-out damps
///   whatever inward speed it built once the gap shuts. Larger = snappier tracking and a harder
///   arrival; a ride settles at roughly (needed centripetal accel) / this of gap, which must stay
///   well inside k_support_detach_mm.
inline constexpr PerSecondSquaredF64 k_attach_track_spring = 1000.0 / (s * s);

/// \brief Quantization step for the stored attachment normal: fixed-point units per unit length
///   before it enters authoritative state / the wire (int16 per axis), so a locally-simulated agent
///   and one reconstructed from a snapshot agree.
inline constexpr double k_attach_normal_scale = 10000.0;

// The ski field (ski_field.hpp, PLAN-ski-and-attach-remodel): one mechanic for floors, slopes and
// walls. Seeds, hand-tuned by playtest.

/// \brief How far from the capsule a surface can be and still bear the ski field (backlog "let's
///   start with 0.5 m").
inline constexpr Length k_ski_range = 500.0 * mm;

/// \brief The gap the ski field holds the capsule at above the surface it rides (backlog "10cm
///   above the surface").
inline constexpr Length k_ski_layer = 100.0 * mm;

/// \brief The largest normal acceleration the ski layer's spring-damper exerts, either way (backlog
///   "attraction of g/2").
inline constexpr Acceleration k_ski_layer_max_accel = 4905.0 * mm / (s * s);

/// \brief The linear zone of the layer spring: its stiffness is `k_ski_layer_max_accel /
///   k_ski_layer_ramp` (~98 /s^2), so it saturates this far from the layer (engineering choice:
///   a capped spring, so the layer does not chatter).
inline constexpr Length k_ski_layer_ramp = 50.0 * mm;

/// \brief The layer spring's damping rate (~2 sqrt(stiffness), critical; engineering choice).
inline constexpr PerSecondF64 k_ski_layer_damping = 20.0 / s;

/// \brief A face can take a lock (the wall-run) only while `dot(normal, up)` is below this: steeper
///   than 60 deg (backlog "the wall is >60 deg steep").
inline constexpr double k_ski_lock_max_up_cos = 0.5;

/// \brief How fast the ski heading chases its command, per radian of offset (seed).
inline constexpr PerSecondF64 k_ski_heading_gain = 3.0 / s;

/// \brief The absolute limit on the ski heading's turn rate, rad/s (seed).
inline constexpr PerSecondF64 k_ski_heading_max_rate = 2.0 / s;

/// \brief The across-heading ski friction cap at rest: `skiEdgeCap(0)` (seed, g/2).
inline constexpr Acceleration k_ski_edge_base = 4905.0 * mm / (s * s);

/// \brief The speed at which the across-heading cap reaches three times `k_ski_edge_base`; it is
///   twice the base at half of it (seed).
inline constexpr Speed k_ski_edge_speed_ref = 20000.0 * mm / s;

// Surface-relative wall-ride steering. While attached to a structure face, a
// left/right key rotates the ride line this far off the view-forward tangent
// toward up-the-face (left) / down-the-face (right), and the carve turns the
// velocity onto it; with no left/right key the ride is a plain omnidirectional
// slide under the full along-face gravity. Loose seed, hand-tuned by playtest.
// Stored as a cos/sin pair so the in-plane rotation needs no runtime trig.

/// \brief Cosine of the surface-relative wall-ride steer angle (45 deg); see the section comment
///   above.
inline constexpr double k_wall_steer_cos = 0.70710678118654752;  // cos 45 deg

/// \brief Sine of the surface-relative wall-ride steer angle; pairs with k_wall_steer_cos.
inline constexpr double k_wall_steer_sin = 0.70710678118654752;  // sin 45 deg

/// \brief Speed-scaled carve reference speed.
/// \detail skiSteerAccel is a fixed lateral force, so its turn rate omega = accel / speed collapses
///   at high speed -- a fast wall-rider cannot flatten a dive on a flat face (unlike a pipe, a
///   plumb face redirects no velocity for free). At or below this reference speed the carve
///   authority is unchanged; above it, it grows with (speed / ref)^2 -- a carving edge bites harder
///   the faster you go -- so omega stays adequate. Loose seed, hand-tuned by playtest.
inline constexpr Speed k_ski_carve_speed_ref = 10000.0 * mm / s;  // 10 m/s

/// \brief Per-tick angular cap on the carve: no single tick may rotate the velocity past this times
///   dt, so the speed-scaled force gives a quick but bounded turn instead of an instant snap.
/// \detail Larger = snappier flatten-out. Loose seed.
inline constexpr PerSecondF64 k_ski_carve_max_omega = 3.0 / s;  // rad/s

/// \brief Kinetic-energy scrub on the carve: the fraction of speed bled per radian of heading
///   turned this tick, so a hard/fast carve costs speed (edging into a turn).
/// \detail This is what keeps the shared carve from being free ground mobility. Larger = harder
///   turns scrub more speed. Loose seed, hand-tuned by playtest.
inline constexpr double k_ski_carve_turn_bleed = 0.25;  // speed fraction per radian

/// \brief Anisotropic ski edge fraction: while riding an attached face, the tangential
///   acceleration (gravity's along-face pull, ski friction, air drag -- every force, not just
///   friction) is decomposed against the current ride line; the component perpendicular to it is
///   scaled by this fraction.
/// \detail Larger = more off-line drift (a duller edge); 0 = a perfect rail. Loose seed, hand-tuned
///   by playtest.
inline constexpr double k_ski_offline_accel_fraction = 0.0005;

/// \brief Energy-fed ski-edge hold cap: on an attached, non-jetting ride with a movement key held,
///   the edge exerts an off-line counter-acceleration bounded by this grip cap.
/// \detail Demand beyond it passes through unfiltered, so a load past grip sinks before the carve
///   levels it (and at zero energy the edge exerts nothing, mirroring the jetting gate). Seed ~1 g.
///   Loose seed, hand-tuned by playtest.
inline constexpr Acceleration k_edge_hold_max_accel = 5. * 9810.0 * mm / (s * s);  // 1 g

/// \brief Cost scale for the edge hold: drain/s = energyDrainPerSecond() * (exerted / g) * this, so
///   a full-1 g hold across a plumb wall costs like jet-hover and a down-line ride costs ~nothing.
/// \detail Loose seed, hand-tuned by playtest.
inline constexpr double k_edge_hold_cost_factor = 0.8;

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

// Jet-gated active hold. While ski + jet are held (and NOT jump) on an attached
// face, the jets spend energy to null the component of velocity OFF the ride
// line each tick, so the ride actively tracks its line instead of drifting down
// it -- the velocity-space complement to the edge-hold, which only cancels the
// off-line ACCELERATION and leaves the residual downward velocity untouched.

/// \brief Jet-gated active hold leveling rate: the fraction of off-line velocity nulled per second
///   (applied as rate * dt each tick, capped at a full null).
/// \detail Larger = a stiffer, snappier hold. Loose seed, hand-tuned by playtest.
inline constexpr PerSecondF64 k_jet_hold_level_rate = 8.0 / s;

/// \brief Cost of the jet-gated active hold: energy units drained per mm/s of off-line velocity
///   nulled, on top of the flat jet drain.
/// \detail An already-level ride nulls nothing and so costs only the flat jet drain. Larger = a
///   costlier hold. Loose seed, hand-tuned by playtest.
inline constexpr double k_jet_hold_cost_factor = 0.02;

/// \brief The grip clamp's preload: the normal load an attachment bears on a plumb wall
///   (requiredAttachPull == 0), before any curvature adds tension.
/// \detail Chosen so a plumb wall's grip bears the same load a floor does, and k_attach_grip_mu
///   reads like an ordinary floor friction coefficient. Engineering choice.
inline constexpr Acceleration k_attach_grip_preload = 9810.0 * mm / (s * s);  // 1 g

/// \brief The grip clamp's Coulomb friction coefficient.
/// \detail The developer's reference curve wants a net downslide deceleration on a plumb wall of
///   a_f ~= 7.3 m/s^2, so friction = 7.3 + 9.81 = 17.1 m/s^2 = k_attach_grip_mu *
///   k_attach_grip_preload.
inline constexpr double k_attach_grip_mu = 1.75;

/// \brief The grip clamp's ploughing (quadratic) drag coefficient -- the same shape as
///   airDragAccel's, a force term rather than a limit.
/// \detail Reference curve c ~= 2.18/m gives a settle distance of ~0.30 m from 3 m/s and ~1.0 m
///   from 16 m/s, with settle time saturating at ~0.39 s. Loose seed, hand-tuned by playtest.
inline constexpr PerMilliMeterF64 k_attach_grip_drag_coeff = 0.00218 / mm;

/// \brief The compression at which the grip's hold tapers to zero: at rest that is a face at
///   acos(0.17) ~= 80 deg off flat; below it the ride is a plain ski slide, never a grip.
/// \detail Loose seed, hand-tuned by playtest.
inline constexpr Acceleration k_attach_grip_taper = 1700.0 * mm / (s * s);

/// \brief Cost scale for the grip brake: drain/s = energyDrainPerSecond() * (effective load / g) *
///   this, mirroring k_edge_hold_cost_factor -- a full 1 g hold drains at about jet-hover rate.
/// \detail Chosen so a regen-only pool funds less than 1/mu of the hold (funded * k_attach_grip_mu
///   < 1): an empty bar on a plumb wall drifts down instead of parking, rather than settling into a
///   permanent partial hold.
inline constexpr double k_attach_grip_cost_factor = 1.0;

/// \brief Head-on speed cap for a FRESH ski grab: heading into a face faster than this refuses the
///   grab (the ordinary obstacle bounce stands instead of latching).
/// \detail Developer's plan: "refusing above v_n ~= 12 m/s". Loose seed, hand-tuned by playtest.
inline constexpr Speed k_attach_grab_max_normal_speed = 12000.0 * mm / s;  // 12 m/s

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
