#pragma once

#include <cstdint>
#include <vector>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// A thrown/fired ball -- the first non-ego dynamic body in the
// simulation. Mass/radius/restitution/lifetime are shared constants for
// now (see kProjectileMassKg etc. in constants.hpp), since there's only
// the one kind; per-instance fields would replace those if/when more
// projectile types exist.
struct ProjectileState {
    std::uint64_t m_id = 0;  // stable identity across ticks, e.g. for per-ball trail rendering
    std::int64_t m_spawn_timestamp_ns = 0;
    Vec3i m_position;     // mm, the ball's *center*
    Vec3iVel m_velocity;  // mm/s
};

// Advances one projectile by one physics tick: gravity, air drag, and
// bouncing off terrain/map edges. Pure function of (prev, map, slice),
// like step() for the player. The ball's own ground/wall bounce reuses
// ResolveImpactVelocity/ResolveWallImpact -- the same formulas the ego's
// landing uses -- just parameterized with the ball's own (much higher)
// restitution instead of the ego's. Doesn't know about other
// projectiles or the ego; that's resolved separately, once per tick,
// across every body at once -- see ResolveProjectileCollisions.
ProjectileState stepProjectile(const ProjectileState& prev, const GameMap& map,
                               const Slice& slice = Slice{});

// True once a projectile has outlived kProjectileLifetimeNs.
bool isProjectileExpired(const ProjectileState& projectile, std::int64_t now_ns);

// Resolves this tick's ball-vs-ball and ball-vs-ego overlaps: checks
// every pair of projectiles, and every projectile against the ego's
// capsule (kEgoHeightMm/kEgoRadiusMm), adjusting velocities
// (ResolveBodyCollision, collision.hpp) and nudging ball positions apart
// wherever they currently overlap. The ego's own position is left alone
// here -- only its velocity changes -- since it's ~20x heavier than a
// ball and slice/ground-constrained, so a positional nudge would just
// get re-clamped by step() next tick anyway. Called once per tick, after
// each body's own intrinsic step (the one above, and step() for the
// ego): multi-body interaction needs to see every body at once, so it
// can't live inside either of those.
void resolveProjectileCollisions(PlayerState* ego, std::vector<ProjectileState>* projectiles);

}  // namespace fpsz
