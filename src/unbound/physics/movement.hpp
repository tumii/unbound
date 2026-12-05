/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

// Each function here is a small, pure, independently-unit-tested piece
// of "what acceleration/impulse does this movement mode contribute this
// tick", so step() (physics_world.cpp) can stay a thin, central
// dispatcher: pick the mode, call its function, add the universal
// forces (gravity, air drag) and impulses (jump, dash, jet) on top, then
// hand the result to the contact/collision constraints
// (resolveContactVelocity, the slice projection). This
// "forces are computed per-mode, constraints are resolved afterward and
// uniformly" split is also what makes these functions reusable later for
// non-player actors (projectiles, vehicles) that need the same
// ground/ski/impact behavior without the player-specific input layer.
//
// Each takes the moving body's `suit::SuitType` and reads that suit's row
// of the suit table (`suit::describe`) plus the shared movement constants
// and free functions of suit.hpp, so the same code runs for any suit with
// no virtual dispatch. Every `suit` parameter must be a valid suit (not
// `k_count`, see suit::describe).

// --- Leg drive: independent of ground/ski friction mode, so engaging
// "real" skiing doesn't yank it away as a hard cliff. ---

/// \brief The drive contribution while a movement direction is held, along the slope (so it has
///   the right z-tilt to climb/descend, not just push horizontally).
/// \detail Full strength (`k_run_accel`) up to `k_ski_min_speed`, fading linearly to zero by
///   `k_run_top_speed` -- the same speed at which GroundModeAccel's own friction alone would cap a
///   flat-ground run, so this still caps out there too, just smoothly. Zero if `walk_direction` is
///   the zero vector (no direction held) -- this is what keeps omnidirectional skiing (no direction
///   held) from getting a phantom push.
/// \pre `suit` valid (see suit::describe).
Vec3<Acceleration> walkDriveAccel(suit::SuitType suit, Vec3<Speed> const& velocity,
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
///   drive of its own. `suppress_stiction`: ski + direction below `k_ski_min_speed` (where the ski
///   field does not engage, see physics_world.hpp's step()) still routes through this function
///   (full friction, to avoid a free uphill-propulsion exploit), but must never stiction-stand --
///   skiing never stops on its own, only flattens out once the slope does. The caller passes true
///   whenever the ski key is held, even with no movement key (the omnidirectional case), regardless
///   of current speed.
/// \pre `suit` valid (see suit::describe).
Vec3<Acceleration> groundModeAccel(suit::SuitType suit, Vec3<Speed> const& velocity,
                                   Vec3<double> const& ground_normal,
                                   Vec3<double> const& walk_direction,
                                   bool suppress_stiction = false);

// --- Ski mode: minimal friction, no stiction -- whatever tangential
// motion exists (typically from gravity sliding the player down a
// slope) is preserved almost fully rather than fought. ---

/// \brief Omnidirectional skiing: `-k_ski_friction_coeff` times the velocity's part tangent to
///   `ground_normal`, so the body slides wherever the slope's tangent carries it.
/// \detail step() adds it while the ski field acts with no command (no direction key, no lock).
/// \pre `suit` valid (see suit::describe).
/// \todo ISSUE 26-09-02-01 Check the 60 degree walk-support boundary on ramps and spheres
Vec3<Acceleration> skiOmnidirectionalAccel(suit::SuitType suit, Vec3<Speed> const& velocity,
                                           Vec3<double> const& ground_normal);

// --- Jump: an instantaneous impulse, added on top of whichever mode
// produced the velocity it's added to. The perpendicular part is always
// added; the directional part is a top-up against the velocity the jump
// is about to land on, not a further addition, so repeated jumps cannot
// mint speed (this closes the
// ski+direction+jump-spam exploit). ---

/// \brief Jump impulse: perpendicular to the ground, plus a directional top-up along
///   `horizontal_direction` when it is nonzero.
/// \detail The perpendicular part is unchanged. `horizontal_direction` is normalized internally, so
///   ANY nonzero vector (any magnitude, any z) gives the same result as its own unit form; only the
///   zero vector is special-cased (no directional part, perpendicular only) -- callers today always
///   pass a world-space horizontal (z = 0) direction, but nothing here requires that. Given the
///   resulting unit `direction`, the directional part is
///   clamp(cap - dot(velocity, direction), 0, boost) along `direction`, where `boost` is
///   `k_jump_directional_boost` and `cap` is `k_run_top_speed`: a jump from rest or a walk gains
///   the full boost, a body already moving faster than `cap` along that direction gains none, and
///   the result never exceeds what a purely additive rule gives -- it can therefore not be used to
///   accumulate speed by repetition. A body moving backward along `direction` (dot < 0) gains the
///   full boost. `velocity` is read only through this dot product; nothing else
///   about it matters.
/// \pre `suit` valid (see suit::describe); `ground_normal` is unit length.
Vec3<Speed> jumpImpulse(suit::SuitType suit, Vec3<Speed> const& velocity,
                        Vec3<double> const& ground_normal,
                        Vec3<double> const& horizontal_direction);

}  // namespace unbound
