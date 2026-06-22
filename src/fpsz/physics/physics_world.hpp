#pragma once

#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// Pure function: the same (prev, input, map, slice) quadruple always
// produces the same output state. This is what makes the simulation
// deterministically re-computable from a recorded input stream (the map
// and slice are both static for a given session, so neither breaks that
// property).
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
PlayerState step(const PlayerState& prev, const PlayerInputState& input, const GameMap& map,
                  const Slice& slice = Slice{});

// Resolves a collision with a surface of the given unit normal: splits
// the velocity component pointing into the surface into a small
// reflected bounce, a redirection into the existing tangential motion,
// and dissipation, weighted by impact angle (see kImpactBounceFraction
// in constants.hpp for the derivation). No-op if velocity isn't actually
// moving into the surface. Exposed publicly (not just used internally by
// step()) so it's unit-testable, and reusable later for vehicles/other
// bouncing objects.
Vec3d ResolveImpactVelocity(const Vec3d& velocity, const Vec3d& normal);

// Resolves a collision with a vertical wall (a purely horizontal unit
// normal). Unlike a sloped ground contact, a wall must never affect
// vertical (falling) motion -- ResolveImpactVelocity's "tangential
// plane" for a horizontal normal spans the other horizontal axis *and*
// the full vertical axis, so feeding it the raw 3D velocity would
// redistribute horizontal impact energy into fall speed (the bug behind
// "sticks to the wall instead of falling"). This excludes z from the
// redistribution entirely and restores it untouched.
Vec3d ResolveWallImpact(const Vec3d& velocity, const Vec3d& wall_normal);

}  // namespace fpsz
