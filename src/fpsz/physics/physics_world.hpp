#pragma once

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// Pure function: the same (prev, input, map, suit, slice) quintuple
// always produces the same output state. This is what makes the
// simulation deterministically re-computable from a recorded input
// stream (the map and slice are both static for a given session, and
// `suit` is a stateless, all-constexpr value type, so neither breaks
// that property).
//
// Templated on the concrete suit type (LightSuit/MediumSuit/HeavySuit,
// see suit.hpp) -- no virtual dispatch, per this project's CRTP
// PhysicsEntity convention (entity.hpp). A runtime suit choice (e.g. the
// respawn screen's 1/2/3 picker) bridges to this via a plain value
// switch at the call site, choosing which already-compiled monomorphic
// instantiation to call -- see main.cpp's RunPhysicsThread.
//
// slice.direction sets which way "left/right" move in world space.
// Every tick, the resulting position and horizontal velocity are also
// *projected back onto the slice line* -- not just given a preferred
// direction -- because the real 3D terrain's normal generally isn't
// symmetric about an arbitrarily chosen line, so slope/gravity
// interactions would otherwise drift the player off it, silently
// desyncing from the 2D renderer (which only ever draws the ground along
// the ideal line). This is what lets the playable 2D slice through the
// (genuinely 3D) map be reoriented to any angle while staying internally
// consistent. Defaults to the original line: through the origin, along x.
template <typename Suit>
PlayerState step(PlayerState const& prev, PlayerInputState const& input, GameMap const& map,
                 Suit const& suit, Slice const& slice = Slice{});

// Resolves a collision with a surface of the given unit normal: splits
// the velocity component pointing into the surface into a small
// reflected bounce, a redirection into the existing tangential motion,
// and dissipation, weighted by impact angle (see kImpactBounceFraction
// in constants.hpp for the derivation). `bounce_fraction` defaults to
// kImpactBounceFraction (the ego's own near-flat "barely bounces, mostly
// redirects/dissipates" feel) but is a parameter so other bodies with
// their own restitution (e.g. a bouncy projectile) can reuse the exact
// same formula -- see ResolveBodyCollision (collision.hpp) for the
// different, *mass-aware* formula used when the other side of the
// impact is a second moving body instead of static terrain. No-op if
// velocity isn't actually moving into the surface. Exposed publicly
// (not just used internally by step()) so it's unit-testable.
Vec3d resolveImpactVelocity(Vec3d const& velocity, Vec3d const& normal,
                            double bounce_fraction = k_impact_bounce_fraction);

// Resolves a collision with a vertical wall (a purely horizontal unit
// normal). Unlike a sloped ground contact, a wall must never affect
// vertical (falling) motion -- ResolveImpactVelocity's "tangential
// plane" for a horizontal normal spans the other horizontal axis *and*
// the full vertical axis, so feeding it the raw 3D velocity would
// redistribute horizontal impact energy into fall speed (the bug behind
// "sticks to the wall instead of falling"). This excludes z from the
// redistribution entirely and restores it untouched.
Vec3d resolveWallImpact(Vec3d const& velocity, Vec3d const& wall_normal,
                        double bounce_fraction = k_impact_bounce_fraction);

// Projects position and horizontal velocity onto the slice line, in
// place. Real 3D slope/normal effects (and the wall/ground impact
// resolution, whose "tangential" redistribution isn't generally aligned
// with the slice either) can inject a small sideways component every
// tick; left uncorrected, that accumulates into visible drift off the
// chosen line, desyncing the 2D renderer (which only ever draws things
// along the ideal line) from a body's actual position. step() applies
// this to the player every tick; any other slice-confined body (e.g. a
// projectile in the 2D test view) needs the same treatment.
void projectOntoSlice(Slice const& slice, Vec3d* pos, Vec3d* vel);

}  // namespace fpsz
