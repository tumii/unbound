#pragma once

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/suit.hpp"

namespace unbound {

// Each function here is a small, pure, independently-unit-tested piece
// of "what acceleration/impulse does this movement mode contribute this
// tick", so step() (physics_world.cpp) can stay a thin, central
// dispatcher: pick the mode, call its function, add the universal
// forces (gravity, air drag) and impulses (jump, dash, jet) on top, then
// hand the result to the contact/collision constraints
// (ResolveImpactVelocity, ResolveWallImpact, the slice projection). This
// "forces are computed per-mode, constraints are resolved afterward and
// uniformly" split is also what makes these functions reusable later for
// non-player actors (projectiles, vehicles) that need the same
// ground/ski/impact behavior without the player-specific input layer.
//
// Each is a template over the concrete suit type (LightSuit/MediumSuit/
// HeavySuit, see suit.hpp) rather than reading global tunables, so the
// same code runs for any suit -- no virtual dispatch, per this
// project's CRTP PhysicsEntity convention (entity.hpp). Defined in
// movement.cpp (not here) with explicit instantiation for the closed
// set of known suits, so the bodies aren't re-parsed at every call
// site.

// --- Leg drive: independent of ground/ski friction mode, so engaging
// "real" skiing doesn't yank it away as a hard cliff. ---

/// \brief The drive contribution while a movement direction is held, along the slope (so it has
///   the right z-tilt to climb/descend, not just push horizontally).
/// \detail Full strength (suit.runAccel()) up to suit.skiMinSpeed(), fading linearly to zero by
///   suit.runTopSpeed() -- the same speed at which GroundModeAccel's own friction alone would cap a
///   flat-ground run, so this still caps out there too, just smoothly. Zero if `walk_direction` is
///   the zero vector (no direction held) -- this is what keeps omnidirectional skiing (no direction
///   held) from getting a phantom push.
template <SuitEntityType Suit>
Vec3<Acceleration> walkDriveAccel(Suit const& suit, Vec3<Speed> const& velocity,
                                  Vec3<double> const& ground_normal,
                                  Vec3<double> const& walk_direction);

// --- Ground mode: standing and stiction. Walking's actual propulsion is
// WalkDriveAccel above -- this only covers the friction (and, at low
// speed with no input, stiction) opposing whatever velocity already
// exists, the same shape regardless of whether that velocity came from
// driving, skiing, or falling down a slope. ---

/// \brief Friction (or, at low speed with no input, stiction) acceleration for an actor resting on
///   a surface with the given unit normal.
/// \detail Excludes gravity, air drag, and drive, which apply unconditionally elsewhere.
///   `walk_direction` is a world-space unit vector (the held movement direction) or the zero vector
///   for "no movement key held" -- used only to decide stiction eligibility here, not to add any
///   drive of its own. `suppress_stiction`: skiing below the speed at which it "really" engages
///   (see SkiDirectionalAccel) still routes through this function (full friction, to avoid a free
///   uphill-propulsion exploit), but must never stiction-stand -- skiing never stops on its own,
///   only flattens out once the slope does. The caller passes true whenever the ski key is held,
///   even with no movement key (the omnidirectional case), regardless of current speed.
template <SuitEntityType Suit>
Vec3<Acceleration> groundModeAccel(Suit const& suit, Vec3<Speed> const& velocity,
                                   Vec3<double> const& ground_normal,
                                   Vec3<double> const& walk_direction,
                                   bool suppress_stiction = false);

// --- Ski mode: minimal friction, no stiction -- whatever tangential
// motion exists (typically from gravity sliding the player down a
// slope, via the ground-contact resolution, or from WalkDriveAccel
// above if a direction is also held) is preserved almost fully rather
// than fought. ---

/// \brief Omnidirectional skiing: slides wherever the slope's tangent carries the player,
///   unconstrained.
/// \detail This is what full (non-2D-sliced) 3D gameplay will use.
template <SuitEntityType Suit>
Vec3<Acceleration> skiOmnidirectionalAccel(Suit const& suit, Vec3<Speed> const& velocity,
                                           Vec3<double> const& ground_normal);

/// \brief Directional skiing: like skiOmnidirectionalAccel, but constrained to act only along
///   `ski_direction` (a world-space unit vector).
/// \detail The 2D test view always uses this (passing the slice direction), even when the player
///   isn't actively steering -- without it, the real 3D slope (generally not symmetric about an
///   arbitrarily chosen slice) would push the player out of the 2D test frame. (The hard guarantee
///   that the player stays exactly on the slice still comes from step()'s position/velocity
///   projection -- this just keeps the ski friction force itself from fighting a component that's
///   about to be projected away anyway.)
template <SuitEntityType Suit>
Vec3<Acceleration> skiDirectionalAccel(Suit const& suit, Vec3<Speed> const& velocity,
                                       Vec3<double> const& ground_normal,
                                       Vec3<double> const& ski_direction);

/// \brief Carve steering: a lateral acceleration that rotates the tangential velocity toward
///   `steer_axis` (a world-space unit vector, the held heading axis) WITHOUT itself adding speed.
/// \detail Perpendicular to the current tangential velocity, in the ground plane, pointing toward
///   the axis; its magnitude is suit.skiSteerAccel() * sin(angle-to-axis) * scale, where scale
///   grows with speed above k_ski_carve_speed_ref (and is 1 below it) so the turn rate omega =
///   accel/speed does not collapse when fast. It eases out to zero as the velocity aligns with the
///   axis AND at the exactly-opposed (180 deg) pose -- there's no preferred side to carve when
///   head-on, so no force; every non-degenerate angle turns the shorter way on its own. This
///   composes on top of skiDirectionalAccel (which only filters the slope force onto the axis); the
///   caller rate-limits the per-tick rotation and scrubs speed with turn hardness (never gains
///   speed) -- see physics_world.cpp.
template <SuitEntityType Suit>
Vec3<Acceleration> skiSteerAccel(Suit const& suit, Vec3<Speed> const& velocity,
                                 Vec3<double> const& ground_normal, Vec3<double> const& steer_axis);

// --- Jump: an instantaneous impulse, added on top of whichever mode
// produced the velocity it's added to. The perpendicular part is always
// added; the directional part is a top-up against the velocity the jump
// is about to land on, not a further addition, so repeated jumps cannot
// mint speed (PLAN-night10-ski-jump-exploit: this is what closes the
// ski+direction+jump-spam exploit). ---

/// \brief Jump impulse: perpendicular to the ground, plus a directional top-up along
///   `horizontal_direction` when it is nonzero.
/// \detail The perpendicular part is unchanged. `horizontal_direction` is normalized internally, so
///   ANY nonzero vector (any magnitude, any z) gives the same result as its own unit form; only the
///   zero vector is special-cased (no directional part, perpendicular only) -- callers today always
///   pass a world-space horizontal (z = 0) direction, but nothing here requires that. Given the
///   resulting unit `direction`, the directional part is
///   clamp(cap - dot(velocity, direction), 0, boost) along `direction`, where `boost` is
///   suit.jumpDirectionalBoost() and `cap` is suit.runTopSpeed(): a jump from rest or a walk gains
///   the full boost, a body already moving faster than `cap` along that direction gains none, and
///   the result never exceeds what the old additive rule gave -- it can therefore not be used to
///   accumulate speed by repetition. A body moving backward along `direction` (dot < 0) gains the
///   full boost, same as today. `velocity` is read only through this dot product; nothing else
///   about it matters.
/// \pre `ground_normal` is unit length.
template <SuitEntityType Suit>
Vec3<Speed> jumpImpulse(Suit const& suit, Vec3<Speed> const& velocity,
                        Vec3<double> const& ground_normal,
                        Vec3<double> const& horizontal_direction);

}  // namespace unbound
