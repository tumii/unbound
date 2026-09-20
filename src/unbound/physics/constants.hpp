#pragma once

#include <cstdint>

#include "src/unbound/core/units.hpp"
// The fundamental, interface-facing quantities (tick, gravity, shield pool) live
// in this leaf and are re-exported here, so a .cpp that includes only this
// movement-tuning header still sees them. Data/interface headers include
// sim_constants.hpp directly instead, so retuning the knobs below never rebuilds
// them.
#include "src/unbound/physics/sim_constants.hpp"

namespace unbound {

/// \brief Hitpoints per joule of a direct hit's kinetic energy (projectileImpactDamage).
/// \detail Calibrated on the chaingun round's former 0.25kg mass to deal ~5 kinetic hitpoints at
///   its ~833 m/s muzzle speed: KE = 0.5*0.25kg*(833.33 m/s)^2 ~= 86,806 J, and 86,806 * k ~= 5.
///   PLAN-chaingun-mass-mortar-unique dropped the round to 0.15kg without retuning this constant:
///   KE = 0.5*0.15kg*(833.33 m/s)^2 ~= 52,083 J, and 52,083 * k ~= 3 kinetic hitpoints today -- the
///   ~2 hp difference is returned to every row firing this kind as `flat_hit_damage`
///   (weapon_table.hpp), so `nominalShotDamage`/`nominalDps` are unchanged. A hand-tunable balance
///   number; moved here (from projectile.cpp) so physics/weapon_rating.hpp's nominalShotDamage can
///   share it without pulling in the simulation kernel.
inline constexpr double k_damage_per_joule = 5.76e-5;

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

/// \brief Attachment angle gating for a FRESH ski attach (agent not already attached): only grips a
///   face whose outward normal is within 90 deg of vertical plus this slack (normal.z >=
///   -k_attach_overhang_slack) -- flat ground through a plumb wall grip, an overhang/ceiling does
///   not.
/// \detail An already-attached body has no angle gate at all -- whether it keeps riding is a
///   question of dynamics, answered by the adhesion budget below.
inline constexpr double k_attach_overhang_slack = 0.035;  // ~2 deg past vertical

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
///   already-firing burn (see `PlayerState::jetting`) is exempt: it keeps running down to exactly
///   0 once started, never cut off mid-burn by this rule.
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

/// \brief Time the suit's arm (weapon.hpp's ArmThrow) needs to spin up before a throw can
///   launch -- see physics_world.hpp's stepArm. Backlog: "needs spinup of .5s".
inline constexpr NanosecondI64 k_arm_spinup_ns = 500'000'000 * ns;  // 0.5s

/// \brief Time to refill one missing grenade in the pouch, sequential -- see step()'s own
///   per-tick refill rule (physics_world.cpp): n missing grenades take n * this. Draft
///   (PLAN-weapons-balance).
inline constexpr NanosecondI64 k_grenade_reload_ns = 10'000'000'000 * ns;  // 10s

/// \brief Minimum grenade slots the protector turret needs to be selectable -- CSV "needs at
///   least 5 gren slots" -- so only a heavy suit (5 slots) may equip it (see `validateLoadout`).
inline constexpr std::uint8_t k_protector_min_grenade_slots = 5;

/// \brief The protector's own refill time, one round trip of the whole pouch: 5x the ordinary
///   grenade reload -- CSV "alternative to grenades ... takes up all grenade slots", read as one
///   refill per slot it occupies.
inline constexpr NanosecondI64 k_protector_reload_ns = 5 * k_grenade_reload_ns;  // 50s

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

/// \brief Refill time of one railgun pouch shot (`ArmItem::k_weapon`) -- draft "a shot takes 30s
///   to regenerate".
inline constexpr NanosecondI64 k_railgun_reload_ns = 30'000'000'000 * ns;  // 30s

/// \brief Refill time of one grapple pouch shot (`ArmItem::k_grapple`) -- draft: "reload
///   characteristics are as railgun".
inline constexpr NanosecondI64 k_grapple_reload_ns = 30'000'000'000 * ns;  // 30s

/// \brief The grapple's own reload after a cast, mirroring the railgun's slot cooldown -- draft
///   "reload characteristics are as railgun" (the railgun's 1.5s `fire_cooldown`).
inline constexpr NanosecondI64 k_grapple_fire_cooldown_ns = 1'500'000'000 * ns;  // 1.5s

/// \brief Maximum reach of a grapple cast (engineering choice, decision 2: "a miss still draws
///   the line to its full 40m range").
inline constexpr MilliMeterF64 k_grapple_range_mm = 40'000.0 * mm;  // 40m

/// \brief Radius of the sphere `grappleCast` sweeps along the aim ray (engineering choice).
inline constexpr MilliMeterF64 k_grapple_hook_radius_mm = 50.0 * mm;

/// \brief How long the grapple line stays drawn after a cast -- draft "despawns after 1s".
///   PLAN-grapple-rope reuses this value/symbol as the `k_flying_off` cord's own flight duration
///   (Numbers table: "today's k_grapple_line_ns (reused)").
inline constexpr NanosecondI64 k_grapple_line_ns = 1'000'000'000 * ns;  // 1s

/// \brief How long a `k_ground` cast's hook takes to run back to the hand (PLAN-grapple-rope,
///   engineering choice: readable, shorter than the 1.5s fire cooldown).
inline constexpr NanosecondI64 k_grapple_retract_ns = 400'000'000 * ns;  // 400ms

/// \brief Speed the whole cord flies off at on a `k_miss` cast (PLAN-grapple-rope, engineering
///   choice: leaves a 40m range in ~1.3s).
inline constexpr double k_grapple_flyoff_speed_mm_s = 30'000.0;

/// \brief Marching step of `grappleCast`'s own ground-clearance check (`clearanceAlong`),
///   PLAN-grapple-rope -- engineering choice, matches the jet ground-effect cast's own step
///   (`k_jet_clearance_step_mm`).
inline constexpr double k_grapple_ground_step_mm = 250.0;

/// \brief The grapple band's stretch allowance as a fraction of its rest length -- developer
///   decision 2026-09-13 ("+20 %, at least +1 m"); see `grappleMaxLength`
///   (physics/grapple_step.hpp).
inline constexpr double k_grapple_stretch_ratio = 0.2;

/// \brief The grapple band's minimum stretch allowance in absolute terms -- see
///   `k_grapple_stretch_ratio`.
inline constexpr MilliMeterF64 k_grapple_min_stretch_mm = 1000.0 * mm;  // 1m

/// \brief The grapple band's pull at full stretch (developer decision 2026-09-13: 3g on a light
///   suit, 1g on a medium, 0.43g on a heavy -- masses from the armors CSV).
inline constexpr NewtonF64 k_grapple_full_stretch_force = 3000.0 * N;

/// \brief Baumgarte stabilization fraction for the grapple's hard stop: the fraction of the
///   over-length removed per tick (engineering choice -- 10 cm over corrects at 2 m/s).
inline constexpr double k_grapple_constraint_bias = 0.2;

/// \brief Radius of the sphere `grappleCast` sweeps against a flag's pole capsule (engineering
///   choice: half the 1 m patch, so the pole+patch are hookable without the 1.5 m grab cylinder's
///   generosity).
inline constexpr MilliMeterF64 k_grapple_flag_hit_radius_mm = 500.0 * mm;

}  // namespace unbound
