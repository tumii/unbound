#pragma once

#include <cstdint>
#include <vector>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/physics/entity.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

struct ProjectileState {
    std::uint64_t id = 0;  // stable identity across ticks, e.g. for per-ball trail rendering
    std::int64_t spawn_timestamp_ns = 0;
    Vec3i position;       // mm, the ball's *center*, after this tick
    Vec3i prev_position;  // mm, its center before this tick -- the other end of this
                          // tick's swept path, for both collision (sweptSphere*Overlap)
                          // and rendering (a continuous capsule between the two, since a
                          // fast ball's position can visibly "jump" tick to tick otherwise)
    Vec3iVel velocity;    // mm/s
    WeaponType kind = WeaponType::k_test_ball;  // mirrors PlayerState::suit_type -- which
                                                // weapon.hpp entity this element represents,
                                                // since the vector can hold a live mix of
                                                // every WeaponType at once (fire a chaingun
                                                // burst, then switch to grenades -- both
                                                // coexist), unlike the single-typed ego/suit
    bool should_despawn = false;  // set by stepProjectile/resolveProjectileCollisions on a
                                  // despawn-triggering impact (or a grenade's hard fuse);
                                  // read by the tick loop to both erase this entry AND, if
                                  // explosionPropertiesForWeapon(kind).has_explosion,
                                  // spawn an Explosion at its last position
};

// A thrown/fired ball -- the first non-suit dynamic body in the
// simulation, and the first entity to implement PhysicsEntity besides
// the player suits (see suit.hpp). Holds its own mass/shape/restitution/
// lifetime/launch-speed/drag, same CRTP convention as the suits: no
// data members in PhysicsEntity itself.
class TestBall : public PhysicsEntity<TestBall> {
   public:
    static WeaponType weaponType() { return WeaponType::k_test_ball; }
    double massKg() const { return k_mass_kg; }
    double airDragCoeff() const { return k_air_drag_coeff; }
    CollisionVolume collisionVolume() const { return {k_radius_mm, 0.0}; }

    // Coefficient of restitution (not an energy fraction): the *speed*
    // separating after a bounce is this fraction of the speed
    // approaching before it, so energy retention is the square of this
    // (90% bounciness here is ~81% of kinetic energy kept per bounce,
    // ~19% lost).
    double restitution() const { return k_restitution; }
    std::int64_t lifetimeNs() const { return k_lifetime_ns; }
    double launchSpeedMmPerSecond() const { return k_launch_speed_mm_per_second; }
    std::int64_t fireCooldownNs() const { return k_fire_cooldown_ns; }

   private:
    static constexpr double k_mass_kg = 5.0;
    static constexpr double k_radius_mm = 150.0;  // 30cm diameter
    static constexpr double k_restitution = 0.9;
    static constexpr std::int64_t k_lifetime_ns = 3'000'000'000;       // 3s
    static constexpr double k_launch_speed_mm_per_second = 130'000.0;  // 130 m/s
    // Smaller, denser, and far less aerodynamically draggy per kg than
    // an armored suit -- a placeholder until projectiles need their own
    // tuning pass.
    static constexpr double k_air_drag_coeff = 2e-7;
    static constexpr std::int64_t k_fire_cooldown_ns = 0;  // unlimited -- the original test
                                                           // weapon, predates rate limiting
};

// Advances one projectile by one physics tick: gravity, air drag, and
// bouncing/despawning off terrain/map edges. Pure function of (prev,
// map, now_ns, slice), like step() for the player -- but unlike step(),
// NOT templated on a compile-time entity type: prev.kind selects which
// weapon.hpp entity's properties apply, via a runtime switch
// (physicsPropertiesForWeapon et al.), because a std::vector<
// ProjectileState> can hold a live mix of every WeaponType at once (fire
// a chaingun burst, then switch to grenades -- both coexist), so a
// single compile-time template parameter can't describe it the way
// step()'s single Suit parameter can for the always-single-typed ego.
// This is a real trade (a runtime branch table per element per tick
// instead of one monomorphized body per fixed type) made deliberately,
// not virtual/inheritance dispatch (no vtable) -- see weapon.hpp's
// top-of-file comment.
//
// The ball's own ground/wall bounce reuses ResolveImpactVelocity/
// ResolveWallImpact -- the same formulas the suit's landing uses -- just
// parameterized with the projectile's own restitution. Non-bouncing
// weapons (chaingun, disc launcher, and a grenade past its bounce
// window) skip the bounce formulas entirely on impact and set
// out.should_despawn instead; a grenade's hard fuse also despawns it
// even with no impact at all, mid-air. Doesn't know about other
// projectiles or the ego; that's resolved separately, once per tick,
// across every body at once -- see ResolveProjectileCollisions (also
// where a grenade's proximity-to-ego detonation and the despawn-on-
// ego-contact decision for the other weapons live, since only that
// function has the ego available).
ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, std::int64_t now_ns,
                               Slice const& slice = Slice{});

// True once a projectile has outlived its kind's lifetimeNs() -- the
// pure lifetime-based backstop. Every weapon's *primary* removal path is
// the impact-driven should_despawn above; this only catches a
// projectile that flew off without ever hitting (or getting close to)
// anything.
bool isProjectileExpired(ProjectileState const& projectile_state, std::int64_t now_ns);

// Resolves this tick's ball-vs-ball and ball-vs-ego overlaps: checks
// every pair of projectiles, and every projectile against the ego's
// capsule (suit.collisionVolume()), adjusting velocities
// (ResolveBodyCollision, collision.hpp) and nudging ball positions apart
// wherever they currently overlap -- or, for a non-bouncing weapon kind
// hitting the ego, setting should_despawn instead of bouncing (mirrors
// stepProjectile's terrain-impact handling, but this is the only place
// the ego is available, so it has to happen here for ego contact
// specifically). A grenade past its bounce window additionally detonates
// via a proximity check (distance to the ego capsule <=
// proximityRadiusMm) -- since that radius is comfortably larger than any
// actual ego-contact distance, this naturally covers "the grenade
// directly hit the ego" too, without a separate code path for that case.
//
// The proximity check is gated by the *same* bounceWindowNs as
// stepProjectile's ground/wall bounce-vs-despawn decision -- not active
// from spawn. A grenade necessarily spawns close to whoever just fired
// it (within the spawn-clearance margin, a few hundred mm), which is
// itself well inside the ~800mm proximity radius (ego radius +
// proximityRadiusMm) -- an ungated check detonated every grenade on its
// very first tick, before it could ever leave the firer's vicinity (the
// bug this is guarding against). Gating it the same way ground/wall
// impacts already are gives the grenade the same grace period to
// actually travel before anything (terrain *or* the ego) can detonate
// it early.
//
// Templated on `Suit` only (the ego is genuinely single-typed at any
// moment, same as step()) -- NOT on a Projectile type, since the
// projectiles vector is heterogeneous; each element's own radius/mass/
// restitution is looked up via physicsPropertiesForWeapon(p.kind)
// inside both the ball-vs-ego and ball-vs-ball loops.
//
// `ego_prev` is the ego's state *before* this tick's intrinsic step
// (`*ego` is the state *after*); each projectile carries its own
// equivalent (`prev_position`) already. Both are used to sweep each
// body's actual path across the tick rather than only checking the
// end-of-tick positions -- a fast-moving projectile can otherwise cover
// more than its own radius in a single 10ms tick and tunnel straight
// through a target without the two ever overlapping at either sampled
// instant. `now_ns` is needed for the grenade's bounce-window gate.
template <typename Suit>
void resolveProjectileCollisions(PlayerState* ego, PlayerState const& ego_prev, Suit const& suit,
                                 std::int64_t now_ns, std::vector<ProjectileState>* projectiles);

}  // namespace fpsz
