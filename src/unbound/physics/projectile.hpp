/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/entity.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

// Forward-declared, not included: this header only ever uses PlayerState/
// PlayerInputState by pointer or reference in declarations below (never
// accesses a member), so it doesn't need state.hpp's full definitions --
// and mustn't include it, since state.hpp needs weapon::WeaponType (weapon.hpp),
// which needs weapon::ProjectileType (this file), which would otherwise cycle
// back here. The .cpp includes state.hpp directly for the actual member
// access.
struct PlayerState;
struct PlayerInputState;

/// \brief CRTP base for TestBall/ChaingunRound/DiscProjectile/GrenadeProjectile, on top of
///   PhysicsEntity's generic (mass/airDragCoeff/collisionVolume) contract.
/// \detail Unlike PhysicsEntity's mandatory forwarders (every Derived *must* define those), the
///   members here are optional defaults for a plain, inert body -- doesn't bounce, doesn't explode
///   -- that a concrete class only overrides (via ordinary name hiding, no virtual dispatch) when
///   it actually differs. This is what lets ChaingunRound, for instance, simply not mention
///   restitution()/explosion at all instead of restating "0.0"/"false" itself.
/// \detail A projectile's lifetime, bounce and fuse rules are its firing weapon's, not its
///   class's (see `contactRule`, `isProjectileExpired`).
/// \todo ISSUE 26-09-26-01 Projectile table duplication, stuck rounds, crossing velocity
template <typename Derived>
class ProjectileEntity : public PhysicsEntity<Derived> {
   public:
    static constexpr double restitution() { return 0.0; }
    static constexpr bool affectedByGravity() { return true; }
    static constexpr bool hasExplosion() { return false; }
    static constexpr MilliMeterF64 explosionRadiusMm() { return 0.0 * mm; }
    static constexpr MomentumF64 explosionPeakImpulse() { return 0.0 * kg * mm / s; }
    // Hitpoints at the blast centre on top of the push's own (weapon::Explosion::blast_yield),
    // with the same falloff (see explosion.hpp). Defaults to 0 for non-exploding kinds.
    static constexpr double explosionBlastYield() { return 0.0; }
};

/// \brief Standard CRTP+concept pairing (entity.hpp's PhysicsEntityType): anything that publicly
///   derives from ProjectileEntity<T> -- as every concrete projectile does -- satisfies this
///   automatically.
template <typename T>
concept ProjectileEntityType = PhysicsEntityType<T> && std::derived_from<T, ProjectileEntity<T>>;

/// \brief How long a just-fired round ignores its owner agent (`ProjectileSpawn::owner`): while
///   its age (`now - spawn_timestamp`) is below this, `resolveProjectileCollisions` skips the
///   owner's capsule in its direct-hit test (the proximity detonation of a fused round has no
///   grace), so firing back through or around
///   yourself (e.g. a disc fired downward while jetting up) does not hit your own capsule before
///   the round has cleared it. Terrain, other projectiles and every other agent still collide
///   immediately. The first un-graced step is the one at age `k_owner_collision_grace`; it
///   sweeps from the round's position at age `k_owner_collision_grace - k_physics_tick_ns`, its
///   last graced position. 100 ms (10 ticks at 100 Hz).
/// \todo ISSUE 26-09-29-08 Throw origin inside thrower capsule or solid
inline constexpr NanosecondI64 k_owner_collision_grace = std::int64_t{100'000'000} * ns;

/// \brief How far (mm) beyond its own radius a round's resolved map contact may lie from the
///   tick's swept segment before stepProjectile re-takes the contact along the segment: 250.
///   Engineering choice: every ordinary resolution stays within the radius; a contact moved onto
///   another face of the column lies a metre or more off.
inline constexpr double k_impact_off_path_mm = 250.0;

/// \brief A thrown/fired test ball.
/// \detail Not part of the default 1/2/3 playable loadout (nothing in weapon.hpp wields it) --
///   kept as a real, constructible kind since existing tests depend on it directly.
class TestBall : public ProjectileEntity<TestBall> {
   public:
    static constexpr weapon::ProjectileType projectileKind() {
        return weapon::ProjectileType::k_ball;
    }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }

    // Coefficient of restitution (not an energy fraction): the *speed*
    // separating after a bounce is this fraction of the speed
    // approaching before it, so energy retention is the square of this
    // (90% bounciness here is ~81% of kinetic energy kept per bounce,
    // ~19% lost).
    static constexpr double restitution() { return k_restitution; }
    static constexpr NanosecondI64 lifetime() { return k_lifetime; }

   private:
    static constexpr KilogramF64 k_mass = 5.0 * kg;
    static constexpr MilliMeterF64 k_radius_mm = 150.0 * mm;  // 30cm diameter
    static constexpr double k_restitution = 0.9;
    static constexpr NanosecondI64 k_lifetime = 3'000'000'000 * ns;  // 3s
    // Smaller, denser, and far less aerodynamically draggy per kg than
    // an armored suit -- a placeholder until projectiles need their own
    // tuning pass.
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 2e-7 / mm;
};

/// \brief Hold-to-fire, very fast, dies silently on any impact (no bounce, no explosion) --
///   "yellow tracer" rounds.
/// \detail Its 60 mm sphere is a hit volume sized to be seen and hit, not the bullet's size; its
///   mass is the `k_bullet_light` body's, the ejected projectile's (`weapon::describe`).
class ChaingunRound : public ProjectileEntity<ChaingunRound> {
   public:
    static constexpr weapon::ProjectileType projectileKind() {
        return weapon::ProjectileType::k_bullet_light;
    }
    static constexpr KilogramF64 mass() { return weapon::describe(projectileKind()).mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr NanosecondI64 lifetime() { return k_lifetime; }

   private:
    static constexpr MilliMeterF64 k_radius_mm = 60.0 * mm;
    static constexpr NanosecondI64 k_lifetime = 1'500'000'000 * ns;  // fallback backstop only --
                                                                     // impact-despawn is primary
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 5e-8 / mm;
};

/// \brief Basically a rocket launcher: explodes on impact (ground/wall/ego), "perfect
///   aerodynamic" payload -> very low drag. Its mass is the `k_disc` body's, the S launchers'
///   round; the M and L launchers fire heavier rounds (`weapon::roundMass`).
class DiscProjectile : public ProjectileEntity<DiscProjectile> {
   public:
    static constexpr weapon::ProjectileType projectileKind() {
        return weapon::ProjectileType::k_disc;
    }
    static constexpr KilogramF64 mass() { return weapon::describe(projectileKind()).mass; }
    // Self-propelled: flies flat, the only kind gravity ignores.
    static constexpr bool affectedByGravity() { return false; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr NanosecondI64 lifetime() { return k_lifetime; }
    static constexpr bool hasExplosion() { return true; }
    static constexpr MilliMeterF64 explosionRadiusMm() { return k_explosion_radius_mm; }
    static constexpr MomentumF64 explosionPeakImpulse() { return explosionRow().peak_impulse; }
    static constexpr double explosionBlastYield() { return explosionRow().blast_yield; }

   private:
    static constexpr MilliMeterF64 k_radius_mm = 160.0 * mm;
    static constexpr NanosecondI64 k_lifetime = 5'000'000'000 * ns;  // fallback backstop only
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 1e-8 / mm;  // "perfect aerodynamic"
    // The push and yield are the disc launcher S row's (explosion.hpp), tuned deliberately high
    // for the rocket-jump maneuver.
    static constexpr MilliMeterF64 k_explosion_radius_mm = 4500.0 * mm;  // "medium" splash, +50%
    /// \brief The class's row of `weapon::k_explosion_extensions`: its push and yield.
    static constexpr weapon::Explosion const& explosionRow() {
        return *extension<weapon::Explosion>(weapon::WeaponType::k_disc_launcher_s);
    }
};

/// \brief Slow, high-arcing, bouncy spheres.
/// \detail When it bounces, explodes or detonates by proximity is its firing weapon's
///   (`contactRule`), not this class's.
/// \todo ISSUE 26-09-19-14 Single source of truth for projectile and payload numbers
class GrenadeProjectile : public ProjectileEntity<GrenadeProjectile> {
   public:
    static constexpr weapon::ProjectileType projectileKind() {
        return weapon::ProjectileType::k_grenade;
    }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr double restitution() { return k_restitution; }
    static constexpr bool hasExplosion() { return true; }
    static constexpr MilliMeterF64 explosionRadiusMm() { return k_explosion_radius_mm; }
    static constexpr MomentumF64 explosionPeakImpulse() { return explosionRow().peak_impulse; }
    static constexpr double explosionBlastYield() { return explosionRow().blast_yield; }

   private:
    static constexpr KilogramF64 k_mass = 1.2 * kg;
    static constexpr MilliMeterF64 k_radius_mm = 70.0 * mm;
    static constexpr double k_restitution = 0.5;  // duller bounce than TestBall's 0.9
    static constexpr PerMilliMeterF64 k_air_drag_coeff =
        1e-6 / mm;  // "non-aerodynamic", higher than TestBall
    // "large" splash -- wider but softer than the disc's; push and yield are the impact
    // explosive grenade row's (explosion.hpp).
    static constexpr MilliMeterF64 k_explosion_radius_mm = 6000.0 * mm;
    /// \brief The class's row of `weapon::k_explosion_extensions`: its push and yield.
    static constexpr weapon::Explosion const& explosionRow() {
        return *extension<weapon::Explosion>(weapon::WeaponType::k_grenade_impact_explosive);
    }
};

/// \brief Heavy-armor-only artillery shell -- modeled directly on GrenadeProjectile (explodes on
///   impact after a minimum time), just heavier, duller, and with a far huger blast: invented,
///   clearly-flagged assumptions, tune later. The shell arms at 0.5 s and bounces for 1 s
///   (weapon::Fuse).
/// \todo ISSUE 26-09-20-20 Mortar shell self-splash question
class MortarShell : public ProjectileEntity<MortarShell> {
   public:
    static constexpr weapon::ProjectileType projectileKind() {
        return weapon::ProjectileType::k_mortar_shell;
    }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr double restitution() { return k_restitution; }
    static constexpr bool hasExplosion() { return true; }
    static constexpr MilliMeterF64 explosionRadiusMm() { return k_explosion_radius_mm; }
    static constexpr MomentumF64 explosionPeakImpulse() { return explosionRow().peak_impulse; }
    static constexpr double explosionBlastYield() { return explosionRow().blast_yield; }

   private:
    static constexpr KilogramF64 k_mass =
        10.0 * kg;  // a real artillery shell, heavier than a grenade
    static constexpr MilliMeterF64 k_radius_mm = 150.0 * mm;
    static constexpr double k_restitution = 0.15;
    static constexpr PerMilliMeterF64 k_air_drag_coeff =
        4.5e-6 / mm;  // "non-aerodynamic", heavier than grenade
    // "HUGE" splash/knockback -- clearly bigger than both DiscProjectile's and
    // GrenadeProjectile's. The radius is kept in sync with projectile_properties.hpp's k_mortar
    // row; the push and yield are the k_mortar explosion row's (explosion.hpp).
    static constexpr MilliMeterF64 k_explosion_radius_mm = 12'000.0 * mm;
    /// \brief The class's row of `weapon::k_explosion_extensions`: its push and yield.
    static constexpr weapon::Explosion const& explosionRow() {
        return *extension<weapon::Explosion>(weapon::WeaponType::k_mortar);
    }
};

// weapon::ProjectileDescription/weapon::describe and
// ProjectileYieldProperties/yieldPropertiesForWeapon: what
// stepProjectile/resolveProjectileCollisions need for every element of a
// heterogeneous std::vector<ProjectileState> (which can hold a live mix of
// all ProjectileKinds at once), uniformly, every tick -- a switch over
// weapon::ProjectileType rather than a template parameter, since a single
// compile-time type can't describe a runtime-mixed collection, invoked once
// per projectile per tick. Split into their own data leaf
// (projectile_properties.hpp) rather than declared alongside the entity
// classes above: a neutral consumer (audio, render) that only ever reads
// these two lookups depends on physics:types without pulling in this
// header's algorithms.

/// \brief Whether `kind` is a "small" projectile -- a bullet (`weapon::isBullet(kind)`) or the
///   railgun slug (`k_rail_slug`), fast low-mass rounds whose ball-vs-ball collisions against
///   another small round are cut entirely (see resolveProjectileCollisions): two smalls pass
///   through each other, while small-vs-large and large-vs-large pairs still meet by the pair rules
///   there.
/// \detail Trims the O(n^2) pair work fast bullet swarms dominate and drops the least predictable
///   interaction from the look-ahead sound lead.
inline constexpr bool isSmall(weapon::ProjectileType kind) {
    return weapon::isBullet(kind) || kind == weapon::ProjectileType::k_rail_slug;
}

/// \brief Below this speed (mm/s) a hover-chassis projectile (a thrown mine, body `k_mine`)
///   settles into `k_hover`. The `k_mine` body's own heavy drag and missing gravity
///   (unbound/common/weapon/projectiles.hpp) slow a level throw at the arm's launch speed below it
///   within about a second, a few metres from the thrower.
inline constexpr std::int64_t k_mine_settle_speed_mm_s = 1000;
/// \brief Backstop: a hover-chassis projectile settles into `k_hover` once this long has elapsed
///   since spawn regardless of speed (defends against a body/drag retune that would otherwise
///   leave it flying indefinitely; not expected to fire before the speed threshold above does at
///   the `k_mine` drag).
inline constexpr NanosecondI64 k_mine_settle_max_ns = 3'000'000'000 * ns;

/// \brief The smallest into-face speed (mm/s) of a reflection that counts as a bounce event
///   (ProjectileScratch::bounced_this_tick): a resting or rolling round re-clamped onto its face
///   every tick stays below it. Engineering choice for the bounce sound.
inline constexpr std::int64_t k_bounce_event_min_speed_mm_s = 2'000;

/// \brief What the contact rules are for a projectile at one tick -- the one place a weapon's
///   behavior and `weapon::Fuse` turn into kernel decisions (see `contactRule`).
struct ContactRule {
    bool bounces = false;                       ///< a surface contact this tick reflects it
    bool sticks = false;                        ///< a surface contact this tick sticks it (k_stuck)
    bool hovers = false;                        ///< hover-mine flight: settles by speed/backstop
    MilliMeterF64 proximity_radius = 0.0 * mm;  ///< > 0: an agent this close triggers it
    bool hard_fuse_due = false;  ///< the hard fuse has run out on a free round without a countdown
    bool lands = false;  ///< a floor-facing contact (outward normal z >= k_walk_support_cos) brings
                         ///< it to rest (k_stuck, never despawned by countdown); other contacts
                         ///< bounce it
    bool armed = true;   ///< false before the weapon's weapon::Fuse::arm_delay: nothing triggers it
};

/// \brief The contact rule of `p` at `now`, from `projectileBehavior(p)` and
///   `extension<weapon::Fuse>(p.spawn.weapon)`.
/// \pre `p.spawn.weapon != k_none`; `now >= p.spawn.spawn_timestamp`.
/// \detail With `f` the weapon's fuse (may be absent) and `age = now - p.spawn.spawn_timestamp`:
///   `k_impact` sets nothing. `k_bouncy` bounces while `f` is absent or `age < f->bounce_window`,
///   and from `age >= f->bounce_window` (only with `f`) has `proximity_radius =
///   f->proximity_radius`; without `f` it never has a proximity radius. `k_sticky` sticks.
///   `k_hover` bounces and hovers. `k_landing` bounces and lands. `k_placed`/`k_none` set nothing.
///   `hard_fuse_due` holds iff `f`
///   has `hard_fuse > 0`, `age >= f->hard_fuse`, `p.live.motion == k_free`,
///   `p.live.armed_remaining_ns == 0` (a round that came loose from an agent with its countdown
///   running ends by that countdown, not by the hard fuse) and the behavior is not `k_hover`.
///   `armed` is true iff `f` is absent or `age >= f->arm_delay`. While not armed:
///   `proximity_radius` is 0, `hard_fuse_due` is false and a `k_bouncy` round bounces, whatever
///   the other rules say. Every other field keeps its default. Pure.
[[nodiscard]] ContactRule contactRule(ProjectileState const& p, TickPoint now);

/// \brief Whether `p` ends at a contact with another projectile (true) or keeps flying (false):
///   `!contactRule(p, now).bounces`.
/// \pre `p.spawn.weapon != k_none`; `now >= p.spawn.spawn_timestamp` (contactRule's own).
/// \detail True for every `k_impact` and `k_sticky` weapon, for a `k_bouncy` weapon from its
///   `weapon::Fuse::bounce_window` on, and for `k_placed`/`k_none`. False for `k_hover`,
///   `k_landing` (the flag) and a `k_bouncy` weapon inside its bounce window or without a Fuse.
///   Pure.
[[nodiscard]] bool triggersOnProjectileContact(ProjectileState const& p, TickPoint now);

/// \brief Advances one projectile by one physics tick: gravity, air drag, and bouncing/despawning
///   off terrain/map edges.
/// \detail Pure function of (prev, map, now, constraint), like step() for the player, and like
///   step() (which reads `prev.spawn.suit_type`) NOT templated on a compile-time entity type: the
///   body of prev.weapon (`projectileBody(prev)`) selects which entity's properties apply, via a
///   runtime lookup (weapon::describe et al.), because a std::vector<ProjectileState> can hold a
///   live mix of every weapon at once (fire a chaingun burst, then switch to grenades -- both
///   coexist). A runtime table lookup per element per tick, not virtual/inheritance dispatch (no
///   vtable). The ball's own ground/wall bounce reuses resolveContactVelocity -- the same
///   contact rule the suit's surface contacts use -- just parameterized with the projectile's own
///   restitution, and applied to the velocity after this tick's gravity and air drag. Whether a
///   contact bounces, sticks or despawns is `contactRule(prev, now)`'s alone (see the per-motion
///   rules below). Doesn't know about other projectiles or the agents; that's resolved separately,
///   once per tick, across every body at once -- see resolveProjectileCollisions (also where
///   proximity detonation and agent contact live, since only that function has the agents
///   available).
/// \detail A ground/ceiling hit (the terrain/layer face classifyVolumeContact reports, as opposed
///   to a map-edge wall, a region boundary or a free-standing structure -- each of those already
///   solves its own crossing point in closed form or by its own swept test) does NOT just clamp the
///   tick's end-of-tick z to `height +/- radius`: since the face's height varies with (x, y) on a
///   slope, that alone would leave the tick's END x/y at the clamped z -- not where the sphere's
///   surface actually first crossed the face along its path. `out.body.position` is instead the
///   actual crossing point, found by bisecting the tick's segment (as the stages before it, below,
///   left it) to `k_ground_crossing_bisection_iterations` (20) bounded
///   classifyVolumeContact calls -- halving the remaining segment each time, so the result is
///   within segment_length / 2^20 of the true crossing (sub-micrometre even for the chaingun
///   round's ~8.3 m/tick, the fastest kind) -- see findGroundCrossing (projectile.cpp, file-local).
///   This is what lets resolveProjectileCollisions's own swept agent sweep, run against
///   `prev_position` -> this corrected `position`, catch an agent standing between the tick's start
///   and the true ground crossing instead of silently skipping past it. A body already within
///   `k_ground_epsilon_mm` of its bearing ground/ceiling at the START of this tick (a
///   resting/sliding ball, re-clamped onto the same surface every tick) skips the bisection
///   entirely and keeps the plain single-point z clamp instead: from a near-zero starting gap,
///   gravity's one-tick nudge alone already reads as "penetrating" almost immediately, which would
///   make the search report a crossing at essentially the tick's START rather than its end,
///   freezing a sliding/rolling body's horizontal motion in place tick after tick instead of
///   letting it advance.
/// \detail Contacts of a free round. The path `S` runs from the tick-start centre to the
///   unconstrained end (cut at the map exit, see the map-edge paragraph). The stages below run in
///   order. A stage that finds a new contact on `S` shortens `S` to it, x, y and z by the same
///   fraction, and replaces the contact kept so far, because it lies earlier; the one exception is
///   the set-back of stage 3. A face the round already touches at the start is a slide: it does not
///   shorten `S`. The velocity is answered once, after the last stage: first every slide, then the
///   kept contact, so a face the round did not reach never changes it. The round has a contact this
///   tick when it has a kept contact, a slide or a hold.
///   1. Solids (structures and deployables) touched at the start. A round that does not bounce
///      (`!rule.bounces`) and overlaps a solid at the start centre has its contact there: `S` has
///      length 0 from here on, and the round despawns, sticks or lands where it started. For a
///      bouncing round the solids within `k_ground_epsilon_mm` of its surface are judged, 0.01 mm
///      behind the start along `S`:
///      - One `S` does not lead into, or whose surface passes through the judged centre, is
///        touched: the sweeps leave it out, and it is no slide.
///      - The others are taken from the least to the most opposed. Each is judged again from the
///        start plus the lift so far (below): within 0.25 mm once the round counts as lifted,
///        else within `k_ground_epsilon_mm`. One out of that reach is not touched, and stage 3
///        decides whether the round meets it: the end edge of a flush solid beside the one the
///        round rolls on. One within reach is touched, and a slide when `S` leads into the normal
///        found there.
///      - Leaving a solid: a judged centre more than 1 mm inside a solid, but outside it
///        `k_ground_epsilon_mm` further along `S`, leaves through the face seen from there, for
///        example a pipe's end face. The solid is touched, no slide, and lifts the round off that
///        face.
///      - Leaving a face: `a = sqrt(2 r k_ground_epsilon_mm)` is the farthest an edge within reach
///        can lie ahead of a round of radius `r`. While such a round touches a solid but does not
///        count as lifted, one of the others that opposes `S` only slightly
///        (`-dot(S, n) r < 1.5 a |S|`) is judged once more, `a` further along `S`, within
///        `k_ground_epsilon_mm`. Without a contact there it is not touched; else the normal found
///        there replaces `n`, and the solid is no slide when `S` does not lead into it. So a round
///        that leaves a face at a shallow angle passes the joint to a flush solid without a kick.
///      - The lift is a displacement that gives the round 1 mm of clearance, in turn, from the
///        ground when it starts within `k_ground_epsilon_mm` of it, and from every touched solid.
///        Only the sweeps against solids start lifted, never the round itself. So a round rolls or
///        flies over joints between solids, and from ground onto a solid, past edges up to about
///        1 mm high; a higher step stops it. That holds on a floor, a wall and a ceiling, on the
///        surface or up to 1 mm inside it, also for a round whose path runs exactly along the face.
///      - The round counts as lifted when it starts on the ground, when a solid's surface passes
///        through the judged centre, when `S` runs along a touched face (it leaves the face by at
///        most 0.01 of its length), and once one of the others was within reach. A face it leaves
///        more steeply adds to the lift but does not count, so a solid it moves into on the other
///        side is still found within `k_ground_epsilon_mm`.
///      - `S` becomes its longest part that leads into none of the slides: itself, without its part
///        along one normal, along the crease of two faces, or zero. A round in a groove rolls along
///        it.
///   2. Map edge walls (`k_landing` only): a new contact.
///   3. Solids on the path, without the touched ones (`sweepPastTouched`): `firstSolidHit` of a
///      sphere with the contact radius, from the start plus the lift. For a round that starts on
///      the ground, the swept motion ends no lower than on the ground, read in the column `S` ends
///      in. If another face bears that column (`VolumeContact::face`) than the one the round starts
///      on, such as the top of a region wall `S` runs into (stage 4 comes later), that ground
///      counts only up to the start's ground plane continued to the end of `S`: a solid standing
///      before the wall stops the round, and one overhead changes nothing. The fraction found
///      applies to `S` itself. A new contact; a solid of any thickness stops a round of any size
///      and speed. Set-back, only for a round that touches a solid at its start: `S` is straight, a
///      touched concave wall is not, so the round can be inside that wall where it meets the next,
///      flush one, also across a gap of a fraction of a millimetre. There it is moved out of the
///      touched solids, to 1 mm of clearance from their faces; if it then does not touch the solid
///      it met, it flies on from there with the rest of `S`. `S` then ends moved by all set-backs,
///      or at the contact found after them, less the lift. So a round follows the inside of a pipe
///      across the joint to a flush next one; the end face of a narrower one that stands out from
///      the wall is still a contact. A small gain in speed off the wall can remain at such a joint.
///   4. Region boundaries: a crossing where a boundary at the round's own height opposes `S` is a
///      new contact, and the round is pushed out of every boundary it touches there. A crossing at
///      a height without a wall is passed in a straight line. Without a new contact, the
///      boundaries touched at the end of `S` push the round out, as slides.
///   5. Pinch: a new contact where the void closes to less than the round's diameter; a round that
///      already does not fit at its start keeps its x and y, as a slide.
///   6. Ceiling, then ground: a crossing (paragraph above) is a new contact and drops the slides
///      of stages 4 and 5. The plain z clamp, of a round already on the face or without a crossing,
///      is a slide.
///   7. Containment backstop: a round whose centre is now inside rock is held at its start with
///      velocity zero (a bouncing one); every contact and slide is dropped.
///   8. The path rule, below.
///   9. The touched solids of stage 1 the round penetrates at its final centre push it out; a push
///      from deeper than 1 mm is a slide, a lesser one only corrects the position. The map has the
///      last word: a round pushed beyond the ceiling or ground of its column has its z clamped to
///      that face, as a slide. If it then still overlaps a touched solid by more than 1 mm, the gap
///      is too small for it and it stays at its start, its contacts answered as usual. A held round
///      skips this stage.
/// \detail Per motion, with `rule = contactRule(prev, now)` and `tick` one physics tick:
///   - `prev.motion == k_stuck`: no motion; velocity zero, position and `prev_position` both the
///     held position, `impact_solid` -1; `armed_remaining_ns` counts down by `tick` (floored at 0)
///     and `should_despawn` is set once it reaches 0 -- except a round whose behavior is
///     `k_landing` (a flag at rest), whose `armed_remaining_ns` is kept unchanged and which is
///     never despawned here (`should_despawn` false; `physics/flag_step.hpp`'s `advanceFlags`
///     removes it).
///   - `prev.motion == k_attached`: as `k_stuck` (no motion of its own, `prev_position` = position,
///     `impact_solid` -1, countdown, despawn at 0), except its velocity, `attached_agent` and
///     `attach_offset` are kept -- `carryAttachedProjectiles` moves it, never this function.
///   - `prev.motion == k_hover`: held in place (velocity zero, `prev_position == position`), never
///     despawned here (`stepWorld` turns a settled mine into a deployable the tick it settles).
///   - `prev.motion == k_free`: flies under its body's gravity and drag. A running countdown
///     (`prev.armed_remaining_ns > 0`, a sticky round that came loose) keeps counting down by
///     `tick` and sets `should_despawn` when it reaches 0. A surface contact this tick (terrain,
///     ceiling, map edge (a `k_landing` round only, see the map-edge paragraph below), region
///     boundary, pinch, rock, structure or deployable): if `rule.sticks`, the round becomes
///     `k_stuck` at the contact point with velocity zero, and `armed_remaining_ns` is set to the
///     weapon's `weapon::Fuse::fuse_after_impact` (0 without a `Fuse`) unless a countdown was
///     already running, which then continues unchanged; `should_despawn` iff the resulting
///     countdown is 0; `stuck_this_tick` is set iff no countdown was running (every other result,
///     every non-free motion included, clears it). Else if `rule.bounces`, its velocity becomes
///     `resolveContactVelocity(v, n, restitution)` of its body, applied for each slide and then
///     for the kept contact, with `n` the contact's outward normal and `v` the velocity after this
///     tick's gravity and air drag as the slides before it left it, and it stays live. Else
///     `should_despawn` is set. A
///     `rule.lands` round (it also bounces) whose contacts this tick include a floor-facing one --
///     outward normal z `>= k_walk_support_cos`: a terrain/layer ground face, a structure or
///     deployable top -- or the containment backstop (a round whose settled centre is inside
///     rock is held at its tick-start position; there is no face normal, and it counts as a floor
///     contact) comes to rest: `motion = k_stuck`, velocity zero, `armed_remaining_ns` 0,
///     `should_despawn` false, `stuck_this_tick` set, at the resolved contact position.
///     Such a round's `scratch.rest_normal` is the floor-facing contact normal that landed it
///     (the greatest z of the tick's floor-facing contacts, the first on a tie), `(0, 0, 1)` for
///     the containment backstop; every other result leaves `rest_normal` the zero vector. Its other
///     contacts (map edges, region boundaries, pinches, ceilings, walls and faces steeper than
///     that) only bounce it with its body's restitution; at restitution 0 the into-surface
///     velocity component is removed and it slides on, still `k_free`. A
///     `rule.hovers` round that is still flying (after any bounce this tick) becomes `k_hover`
///     (velocity zero, no despawn) once its post-drag speed is below `k_mine_settle_speed_mm_s` or
///     `now - prev.spawn_timestamp` reaches `k_mine_settle_max_ns`, whichever comes first, mid-air
///     or not. Finally, a round still `k_free` after this tick with `rule.hard_fuse_due` gets
///     `should_despawn` regardless of contact.
///   Only the ball's own agent bounce (in `resolveProjectileCollisions`) depends on the body; every
///   rule here depends on the weapon's behavior and `Fuse` only.
/// \detail Map edge (every behavior but `k_landing`): the edge is not a surface. A `k_free` round
///   without `left_map_at` whose unconstrained end-of-tick centre is outside the map rectangle
///   (centre `|x| <= width/2`, `|y| <= depth/2`, edges inside) is resolved against every other
///   contact (region boundaries, pinches, ground and ceiling, rock, structures, deployables) on
///   the part of its segment up to the segment's first crossing of that rectangle's boundary (the
///   start, for a round already outside). A contact there holds the round back only when, after
///   resolving it, the round's horizontal position lies more than `k_ground_epsilon_mm` from the
///   crossing point, or its resolved horizontal velocity no longer points along the segment's
///   horizontal direction (dot product `<= 0`): then the result is the ordinary one for that
///   contact and no stamp is set. A contact that leaves the round at the crossing and still moving
///   outward (a round resting, rolling or sliding on ground or on a structure top at the edge, a
///   grazing hit at the crossing itself) does not: it crosses like a round without contact.
///   Without a holding contact the round (its stored position rounded to whole mm, so on the
///   crossing tick a slow round's centre can sit exactly on the edge) takes its full unconstrained
///   motion (position and velocity under gravity and drag, unclamped), `left_map_at = now`,
///   `should_despawn` false, motion `k_free`, `armed_remaining_ns` unchanged (a running countdown
///   does not count down that tick), `impact_solid` -1, `stuck_this_tick` false, no hard fuse and
///   no hover settle. A round inside the rectangle whose surface pokes over the edge touches
///   nothing there. A `k_free` round with `left_map_at` set flies under its body's gravity and
///   drag only (`velocity = prev.velocity + (gravity + drag) * tick`, `position = prev.position +
///   velocity * tick`): no contact of any kind, no bounce, stick, land or settle,
///   `armed_remaining_ns` unchanged, no hard fuse, `should_despawn` false, `impact_solid` -1,
///   `stuck_this_tick` false, motion `k_free`, `left_map_at` kept. In both cases a clamped
///   `constraint` still projects position and velocity onto its slice and a velocity below
///   `k_zero_velocity_threshold` is zeroed, as for every free round. `k_landing` rounds keep the
///   map edge as a wall, their surface (centre inset by the radius) touching it: the segment is
///   scaled back to its first crossing, and the contact bounces or lands them as above; they are
///   never stamped.
/// \todo ISSUE 26-11-19-07 Path rule can put the flag beyond the map-edge wall
/// \todo ISSUE 26-11-19-08 Path rule zero-length guard has no test
/// \detail Path rule (a `k_free` round without `left_map_at`, stage 8): with `S` the path as stage
///   1 left it, before any stop, and `p` the centre stages 2 to 7 produced, a tick with a map
///   contact (map edge, region, pinch, ground, ceiling or rock, kept or slide) whose `p` lies
///   farther than `radius + k_impact_off_path_mm` from `S` is resolved along `S` instead, dropping
///   the map contacts and the kept contact with every effect on velocity and landing; the slides
///   of stage 1 stay. A start centre inside solid
///   (`insideSolid` with `k_ground_epsilon_mm`), or a zero-length `S` (a round that does not move
///   this tick) whose start centre is inside solid with no tolerance, holds the round there, as
///   the rock backstop does.
///   Otherwise the centre becomes the last point of `S` before its first point inside solid (no
///   tolerance), found by marching `S` in steps of at most `max(radius, 10 mm)` and bisecting to
///   1 mm, then stepped back along `S` in 1 mm steps only while its whole-millimetre rounding is
///   inside solid by more than `k_ground_epsilon_mm`, so the stored centre can lie up to that
///   epsilon past the face. Unlike an ordinary contact, which keeps the round's surface on the
///   face, a re-taken contact puts its centre on the face, so its surface reaches a radius into the
///   rock. That counts as a map contact with outward normal
///   `-normalize(S)` (bounce, stick, land or despawn by the same rules as any contact; a landing
///   round lands when that normal's z is at least
///   `k_walk_support_cos`). When no sampled point of `S` is inside solid, the centre is `S`'s end,
///   and the tick has no map contact. The re-taken path is then swept against the solids (without
///   the touched ones, from the start plus the lift of stage 1, with the set-back of stage 3) once
///   more, and a hit there replaces the re-taken contact. So a map contact always lies within
///   `radius + k_impact_off_path_mm` of the path the round flew.
/// \detail `constraint` defaults to `freeHeading()`, NOT `MovementConstraint{}`'s own clamped
///   default: a bare projectile is a free 3D body (a ball can fly off the firer's clamp plane even
///   in a 2D session), and `stepWorld`'s one production call site (world_step.cpp) always forwards
///   its own explicit session constraint rather than relying on this default anyway -- so the
///   default only ever matters to a caller (a test) that omits the argument, and clamping it there
///   would silently flatten any y-off-axis setup's `position`/`velocity` onto the x-slice via
///   `projectOntoSlice`, undoing this function's own ground/ceiling crossing search along the way.
/// \detail Shockwave parts (body `k_shockwave`): every solid contact above (map edge walls aside,
///   region boundaries, pinches, ground, ceiling, rock, structures and deployables) is resolved
///   for the part's centre point (contact radius 0; region boundaries with 1 mm so the face's
///   horizontal normal is found), not its growing push radius. A part is a `k_bouncy` round
///   without a `Fuse`, so it bounces for its whole life and never despawns on a contact; each
///   bounce is a pure mirror reflection, `v - 2 (v . n) n` for a velocity into the face (`v . n <
///   0`, unchanged otherwise): speed kept exactly, no friction or wall-damping rule. The
///   exceptions are the holds: the containment backstop and the path rule's hold keep a part at
///   its start with zero velocity, as they do every bouncing round. Every
///   tick on which it touches a solid adds one to `live.shockwave_hits.bounces` (saturating at
///   255); `bounced_this_tick` stays false for a part (no bounce cue). Every other round carries
///   `live.shockwave_hits` through unchanged.
/// \detail This four-argument form forwards to the five-argument (`solids`) overload below with
///   `map.structures` -- byte-identical to before deployables existed, since that overload's own
/// \todo ISSUE 26-09-27-01 Projectile map-edge crossing rules and tests
///   `impact_solid` then never exceeds `map.structures.size()`.
/// \todo ISSUE 26-08-03-02 Capsule and projectile map-collision ordering
ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint = freeHeading());

/// \brief Same as the four-argument stepProjectile, but resolves structure/deployable contact
///   against `solids` (`SolidSet{map, deployableSolids(...)}`: the map structures first, then the
///   deployables) instead of `map.structures` directly, and sets the returned state's
///   `impact_solid` to the index in `solids` of the kept contact's solid (the lowest index when
///   several are met at once), -1 when the kept contact is with the map or the round is held; with
///   slides only, the first solid it slid on; -1 without any structure/deployable contact. `solids`
///   is not defaulted: `stepWorld` always builds and forwards it (`SolidSet{map,
///   deployableSolids(next.deployables)}`: the map structures first, then the deployables) so a
///   solids-empty session is byte-identical to `map.structures` alone.
/// \detail `rubber_patches`: a round whose contact rule bounces this tick, on a face contact (map
///   edge, region wall, pinch, floor, ceiling, structure or deployable face) for which
///   `touchesRubberPatch(rubber_patches, now, centre, centre, body radius, n)`
///   (physics/rubber_patch.hpp) holds and `rubberBounce(velocity, n)` has a value, takes that
///   reflection instead of its restitution response, and a landing round (`k_landing`) does not
///   land on that contact. The centre is the round's position at the end of the tick. Rounds
///   that do not bounce and shockwave parts are unaffected. An empty span (the default) gives
///   exactly the result without patches.
ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint, SolidSet solids,
                               std::span<RubberPatch const> rubber_patches = {});

/// \brief Whether `projectile_state` has outlived its weapon's lifetime at `now` -- the pure
///   lifetime backstop for a round that flew off without ever hitting anything.
/// \detail False for an infinite lifetime (`weapon::k_infinite_lifetime`), while
///   `projectile_state.motion != k_free` (a stuck or attached round ends by its countdown only),
///   and while
///   `projectile_state.armed_remaining_ns > 0` (a sticky round's countdown, not its lifetime, ends
///   it); else `now - projectile_state.spawn_timestamp >= weapon::describe(weapon).lifetime`.
///   Also true when `left_map_at` is set and `now - *left_map_at >= k_out_of_map_fade`, regardless
///   of lifetime, motion and countdown. `stepWorld` drops an expired round silently (no
///   explosion, no event).
bool isProjectileExpired(ProjectileState const& projectile_state, TickPoint now);

/// \brief Resolves this tick's ball-vs-ball and ball-vs-agent overlaps: checks every pair of
///   projectiles (except small-vs-small, see isSmall), and every projectile against each agent's
///   capsule, adjusting velocities (resolveBodyCollision, collision.hpp) and nudging ball positions
///   apart wherever they currently overlap -- or, for a non-bouncing kind hitting an agent, setting
///   should_despawn instead of bouncing (mirrors stepProjectile's terrain-impact handling, but only
///   this function has the agents available, so agent contact has to happen here).
/// \detail A round whose behavior is `k_landing` (the flag) takes no part in the proximity and
///   agent passes at all, whatever its motion: it passes through every agent capsule, deals no
///   damage, emits no `DamageEvent`/`AttachEvent`, is never despawned or attached by an agent and
///   keeps its position and velocity there. Its part in the ball-vs-ball pass is the "Flag rounds
///   in the pair pass" paragraph below.
/// \detail Only rounds that were `k_free` at the start of the tick take part in the proximity and
///   agent passes: a round that is `k_free` here, or one with `stuck_this_tick` (it stuck at the
///   end of this tick's segment; it gets the direct-hit sweep below over that whole segment, but
///   no proximity check). Every other `k_stuck` or `k_attached` round sitting inside an agent's
///   capsule neither hits nor detonates by it. An agent a `stuck_this_tick` round's segment
///   crosses lies before the surface it stuck to, so the agent contact wins: the round is resolved
///   exactly as a free round hitting that agent (direct hit, then attach, or despawn when the fuse
///   is 0) and is no longer `k_stuck`; its impact velocity (kinetic damage, the recorded damage
///   direction, the `DamageEvent` velocity and so a forced flag drop's direction) is its segment
///   velocity `(position - prev_position) / tick`, since `stepProjectile` zeroed its stored
///   velocity when it stuck. A stuck round that hits no agent keeps its zero velocity.
///   Proximity detonation:
///   a `k_free` round not already despawning whose `contactRule(p, now).proximity_radius` is
///   positive (a bouncy fused round past its bounce window) despawns when its swept centre comes
///   within that radius of any agent's swept capsule (owner included), without touching it or
///   dealing a direct hit. `agents` is every dynamic capsule on the field -- the player ego at
///   index 0, then the uncontrolled bots. Each is a projectile target; its suit shape/mass is
///   dispatched at runtime from `AgentSpawn::suit_type` (the vector is genuinely mixed-suit).
///   Each agent sweeps its own capsule from `prev_position` to `position` (both set by step()
///   this tick), and each projectile likewise carries its own `prev_position` -- both are needed
///   so a fast body isn't missed by an end-of-tick-only check (tunneling). NOT templated on a
///   Projectile type either: the projectiles vector is heterogeneous, each element's
///   radius and restitution looked up via `weapon::describe(projectileBody(p))`, mass via
///   `weapon::roundMass(p.spawn.weapon)`. The
///   self-collision grace (k_owner_collision_grace) is scoped by `ProjectileSpawn::owner`: a fresh
///   shot passes through *its firer* for the first few ticks but hits any OTHER agent immediately.
///   `now` drives that grace and the proximity rule above. Agents are mutated in place (velocity,
///   and a direct hit's damage through `applyFrontalDamage` (physics/buckler_block.hpp) with
///   `toward_source` = for a capsule touch the round's velocity relative to the agent, negated,
///   in mm/s, so a blocking buckler facing the round pays in energy before the shield, and for a
///   dome touch the cap's outward normal times 1000 (see Buckler dome); friendly fire is decided
///   first, so the buckler never pays for a hit that would not land). Two kinds of contact:
///   - A direct hit is a round that despawns or sticks on the agent: armed, not a `k_ball`
///     body (and not a `k_landing` round, which never reaches an agent). With `n` the contact
///     normal (from the capsule toward the round; for a dome touch the cap's outward normal) and
///     `w = -dot(round velocity − agent velocity, n)` the normal closing speed, the agent's
///     velocity changes by
///     `-n · directImpactImpulse(weapon, agent mass, w) / agent mass` (game/direct_hit.hpp; the
///     suit's mass), whether or not `damageLands`, before a sticky round attaches, so the attached
///     round takes the pushed velocity. Its damage is `directImpactHitpoints(weapon, agent mass,
///     w)`: the contact's push part plus the row's `hit_yield`. A hit with `w <= 0` pushes nothing
///     and deals the yield alone.
///   - A bouncing contact (a round whose weapon `alwaysBouncesOffAgents`, or an unarmed round:
///     `!contactRule(p, now).armed`, see the unarmed paragraph below) keeps `resolveBodyCollision`
///     with the round body's restitution (the round bounces off and keeps flying, see
///     ChaingunRoundDespawnsOnEgoContactInsteadOfBouncing). Its damage is
///     `bounceContactHitpoints(weapon, agent mass, w)`, `w` measured before the bounce.
///   Of either kind, a contact whose demand rounds to 0 removes
///   nothing and emits no `DamageEvent`, except that a non-`k_none` `flag_drop` still emits one
///   with `removed == 0`, whether or not the target carries a flag (see `damage_out` below). Either
///   way, a round whose `projectilePayload(p)` is `k_shock` (only the arm's shock throwables)
///   adds `shockHitpoints(agent.live.vitals.energy, 1.0)` (unbound/game/shock.hpp, a
///   direct/centre hit) to its contact damage (its yield is the shock's energy share), and on
///   landing (damageLands) also raises the target's `overcharge_remaining_ns` to `k_overcharge_ns`
///   (never lowers it), even when the computed hitpoints round to 0. Damage is applied only when
///   `damageLands`; the push or bounce applies regardless. A `k_ball` body is also exempt from the
///   owner grace above. An unarmed round is NOT exempt: it passes through its owner for
///   `k_owner_collision_grace` only, so a shell that comes back to its shooter after that grace but
///   before its `weapon::Fuse::arm_delay` (0.1 s to 0.5 s for the mortar) hits the shooter, dealing
///   its bouncing-contact damage (self-damage always lands) and bouncing off without a blast. A
///   landing hit's `flag_drop` (see `FlagDropKind`'s own doc) is `k_conc`/`k_in_place` when the
///   round's weapon is an arm throwable
///   (`weapon::isArmThrowable(p.spawn.weapon)`) whose payload is `k_impulse`/`k_shock`
///   respectively, the target is not the round's own owner (no self-drop), and the target is not
///   currently spawn-held (`spawn_hold_remaining_ns > 0`, materialising and invulnerable); `k_none`
///   for every other weapon/payload/self-hit/spawn-held case. `damage_out` (optional) receives one
///   DamageEvent per direct hit {projectile owner, agent id, hitpoints removed, ..., flag_drop} for
///   attribution stats and, via `physics/flag_step.hpp`'s `applyForcedFlagDrops`, the forced flag
///   drop -- EMITTED WHEN `removed > 0` OR `flag_drop != k_none` (a `k_shock` direct hit on a
///   zero-energy target has `removed == 0` yet still emits the event so the drop lands: a direct
///   hit on a carrier drops the flag in place and carries no energy floor). A hit a blocking
///   buckler absorbs whole removes no hitpoints, so it raises no `DamageEvent` unless it forces a
///   flag drop, which still raises its event; the push and a shock hit's overcharge apply as
///   without the buckler. `friendly_fire` is the
///   session rule (SessionRules::friendly_fire): with it off, a round still despawns/bounces on a
///   teammate but deals no damage AND drops no flag (the whole block, including `flag_drop`, is
///   inside the `damageLands` gate); the firer's team is read off `agents` by owner id. The hit's
///   `DamageEvent` has `shield_blocked` = the target's shield dropped and, for a landing hit
///   (`removed > 0`), `source_yaw = damageYawToward(` the round's OWN velocity negated`)`
///   (physics_world.hpp) -- where it flew in from, not where it struck the capsule, so a ricochet
///   still points back at the wall it bounced off, not at the agent's own capsule surface; empty
///   otherwise.
/// \detail Sticky rounds (`contactRule(p, now).sticks`): a `k_free` one with
///   `armed_remaining_ns == 0` that hits an agent deals the direct hit above (push; damage,
///   shock overcharge, forced flag drop, `DamageEvent`, all under the same `damageLands` gate) and
///   then,
///   instead of despawning, attaches: `motion = k_attached`, `attached_agent =
///   agent.spawn.agent_id`, `position` the hit point (rounded to whole mm), `attach_offset =
///   position - agent.live.body.position`, `velocity = agent.live.body.velocity` (after the push),
///   `armed_remaining_ns` the weapon's `weapon::Fuse::fuse_after_impact`, and one `AttachEvent{now,
///   owner, id, agent_id, attach_offset}` goes to `attach_out` (if non-null). A weapon whose
///   `fuse_after_impact` is 0 (or that has no `Fuse`) instead despawns at the hit point, like an
///   impact round, and records no `AttachEvent`. A `k_free` sticky round with `armed_remaining_ns >
///   0` (one that came loose from a dead agent) passes through agents: no hit, no attach. The
///   attach does not depend on `friendly_fire` (a teammate still carries the round, only its damage
///   is gated).
/// \detail Unarmed rounds (`!contactRule(p, now).armed`, before the weapon's
///   `weapon::Fuse::arm_delay`): a round that touches an agent bounces off the capsule like a
///   `k_ball` (`resolveBodyCollision` with its own restitution and the agent's mass, which also
///   changes the agent's velocity; pushed out along the contact normal by the penetration), deals
///   the bouncing-contact damage above (same `damageLands` gate, `DamageEvent`) and keeps flying;
///   it is not despawned, does not stick and makes no explosion.
/// \detail A projectile whose OWN `stepProjectile` this tick already set `should_despawn` (a
///   ground/ceiling/wall/region/structure contact, or a fuse) still runs the direct-hit sweep
///   below, against its ACTUAL `prev_position` -> `position` segment (`stepProjectile`'s own
///   crossing point for a ground/ceiling hit, see its own doc comment) -- only the proximity
///   detonation soft-check above is skipped for it (moot once already despawning; it would only
///   ever set the same flag again). An already-despawning projectile still sweeps, so an agent
///   standing between the tick's start and wherever the terrain/fuse contact stopped it takes
///   damage and knockback, and the later explosion's own position (world_step.cpp reads this
///   function's own `position` output) is the true crossing.
/// \detail Ball-vs-ball pass. Pairs come from the swept broad phase in ascending (i, j) order;
///   two `isSmall` rounds never interact, and a round already `should_despawn` is skipped. Each
///   round's segment runs from its `prev_position` to the position it holds when this pair is
///   resolved (its `stepProjectile` end position, unless the agent pass above or an earlier pair
///   already moved it); its `hit_t` position is the point `hit_t` along that segment. A round in
///   several pairs is therefore approximated: a later pair sweeps the straight line from its
///   `prev_position` to wherever an earlier pair left it. The contact normal `n` points from the
///   higher index toward the lower one and is the swept one, `+z` when that has zero length. For
///   a hitting pair (swept sphere-sphere overlap, earliest contact parameter `hit_t` in [0, 1], 0
///   when the two already overlap at tick start):
///   (1) exactly one `isSmall` and the other's weapon has a `weapon::Explosion`: both despawn at
///   their `hit_t` positions, velocities unchanged. (2) Else, if either round is not `k_free` or
///   has `armed_remaining_ns > 0`: nothing happens. (3) Else each round with
///   `triggersOnProjectileContact(round, now)` moves to its `hit_t` position and despawns with
///   its velocity unchanged (a sticky round despawns, it never sticks to a projectile). Both
///   trigger: nothing else changes. Exactly one triggers: the other round keeps the position it
///   holds when this pair is resolved, and its velocity becomes the perfectly inelastic outcome of
///   the two along `n` (`resolveBodyCollision`, restitution 0, masses `weapon::roundMass` of each
///   round's weapon), applied only while the pair approaches along `n` (relative normal velocity
///   below 0), else left unchanged. Neither triggers: both exchange velocity along `n` at the
///   lesser restitution of the two (`resolveBodyCollision`, likewise only while approaching along
///   `n`). Then, if `hit_t > 0`, each is placed at its `hit_t` position (a point on the path
///   `stepProjectile` already checked against terrain, structures and map edges) with its new
///   velocity and is not advanced further this tick, so a fast pair meets and rebounds instead of
///   passing through; if `hit_t == 0` (overlapping at tick start) each keeps the position it holds
///   when this pair is resolved. No round is ever moved back to its `prev_position` for a contact
///   at tick start. Last, two non-triggering rounds whose resulting positions overlap are pushed
///   apart by half the overlap each along the line between their centres, `+z` for the lower index
///   (and `-z` for the other) when the centres coincide within 1e-6 mm.
/// \detail Flag rounds in the pair pass. A flag round (body `k_flag`) meets another round through
///   `sweptSphereFlagHit` (physics/flag_hit_volume.hpp; the other round's `prev_position` ->
///   position segment and radius, the flag's pole base = its centre - (0, 0, r) at
///   `prev_position` and at its position, r its body radius), not sphere-sphere; its broad-phase
///   box encloses that hit volume at both pole bases. `hit_t` and the normal (turned to point
///   from the higher index toward the lower one) come from that contact. The outcome follows the
///   pair rule above, and the flag round's own velocity change is multiplied by
///   `k_flag_impulse_scale` (new velocity `v + k_flag_impulse_scale * (v_rule - v)`); its
///   partner's outcome is not scaled. When neither round triggers, the exchange uses the
///   partner's OWN body restitution (not the lesser of the two), as the planted-flag obstacle
///   does, so a bouncing partner separates through its own velocity. No end-of-tick separation push
///   for a pair with a flag round. Two flag rounds never interact.
/// \detail Planted flags as obstacles. After the pair pass, every round that is `k_free`, not
///   `should_despawn`, without a running countdown (`armed_remaining_ns == 0`, i.e. not a loose
///   sticky round) and not a flag round is swept (`sweptSphereFlagHit`, its `prev_position` ->
///   the position it holds after the pair pass) against every `flags` element with `phase ==
///   k_dropped`, as a static volume (`base_start == base_end == flag.live.position`). At the
///   earliest contact over all of them (the lower `flags` index on a tie): a round with
///   `triggersOnProjectileContact(round, now)` moves to its contact position (`hit_t` along that
///   segment) and despawns with its velocity unchanged. Any other round whose velocity `v` points
///   into the contact normal `n` (`v . n < 0`) moves to its contact position and takes `v - (1 +
///   e)(v . n) n` with `e` its own body's restitution (at `e == 0` only the into-normal component
///   is removed); one moving away or along the surface (`v . n >= 0`, e.g. still overlapping the
///   volume the tick after a reflection) keeps its position and velocity, so a reflected round
///   leaves the flag instead of freezing beside it. `flags` is never modified; `k_home`,
///   `k_carried` and `k_flying` flags have no volume here (a flying flag's volume is its round's,
///   in the pair pass). An empty `flags` skips the pass.
/// \detail A shockwave part (body `k_shockwave`) takes part in no pass (agent, proximity, pair,
///   planted flag) and no other round meets it: it passes through agents, rounds and flags here
///   unchanged (its pushes are `applyShockwavePushes`').
/// \detail A round with `left_map_at` set takes part in no pass (agent, proximity, pair, planted
///   flag) and no other round meets it: its position, velocity and `should_despawn` are left as
///   `stepProjectile` produced them, and it causes no `DamageEvent` or `AttachEvent`. One
///   exception: a round whose `left_map_at == now` (it left the map on this very tick) still takes
///   the direct-hit agent sweep over its whole `prev_position` -> `position` segment (no proximity
///   check), since an agent inside the map lies before the edge; on a hit it is resolved exactly
///   as any free round hitting that agent (damage, bounce, attach or despawn at the hit point)
///   and its `left_map_at` is cleared, after which it also takes part in the pair and
///   planted-flag passes. Without a hit it keeps its stamp and skips every other pass.
/// \detail Round allegiance. Every damage gate of a round (a direct agent hit here, a direct hit
///   on a deployable in stepWorld, and its explosion) and its midair mark use the round's stored
///   `spawn.owner_team`, the firer's team at firing: a round in flight keeps that team through
///   the firer's team switch, death or departure.
/// \detail Midair marking. Every round's `struck_agent` is reset first; a direct agent hit that
///   despawns a round which neither bounces nor sticks sets it to that agent's id. The DamageEvent
///   of a direct hit carries `midair = removed > 0 && isMidairHit(HitDelivery::k_direct, round's
///   weapon, owner, the round's owner_team, the hit agent)` (physics/midair.hpp), read on the
///   agent as stepped this tick.
/// \detail Buckler dome: an agent with `bucklerBlocking(agent, now)` also offers its dome's front
///   cap (`sweptSphereDomeEntry` (physics/buckler_dome_hit.hpp) with the capsule centres at tick
///   start and end, radius `bucklerDomeRadius(suit)` (kinematics/buckler_dome.hpp) and pole
///   `aimDirFromViewAngles(agent)`). The owner grace applies to it as to the capsule. Every
///   round that can hit a capsule here can hit a dome. The earliest touch over all capsules and
///   domes wins, a dome on a tie with a capsule. A dome touch is that agent's hit at the touch
///   point with the cap's outward normal and no penetration: stop, bounce, impulse, attach and
///   damage exactly as a capsule hit, except that `applyFrontalDamage` receives that normal
///   (times 1000 mm) as `toward_source_mm`, so the buckler takes the damage whatever the round's
///   direction.
/// \detail `block_out` (optional) receives one `BucklerBlockEvent` (state/events.hpp) per hit whose
///   `applyFrontalDamage` absorbed > 0, appended in the same order as its `DamageEvent`s; nullptr
///   skips it. Never changes the agents.
/// \todo ISSUE 26-09-26-02 Projectile pair/flag passes: terrain clamp, ordering, tunnelling
/// \todo ISSUE 26-11-09-09 A blocked round's tracer runs through the buckler dome to the body
/// \todo ISSUE 26-09-03-04 Complete the projectile-resolution Doxygen and the scene trace for mines
void resolveProjectileCollisions(std::vector<PlayerState>* agents, TickPoint now,
                                 std::vector<ProjectileState>* projectiles,
                                 std::vector<DamageEvent>* damage_out = nullptr,
                                 bool friendly_fire = false,
                                 std::vector<AttachEvent>* attach_out = nullptr,
                                 std::span<FlagState const> flags = {},
                                 std::vector<BucklerBlockEvent>* block_out = nullptr);

/// \brief Moves every `k_attached` projectile with the agent it is attached to, or detaches it.
/// \detail For each `p` with `p.live.motion == k_attached`: if `agents` holds an agent with
///   `agent_id == p.live.attached_agent`, `armor > 0` and `spawn_hold_remaining_ns == 0`, then
///   `p.live.prev_position = p.live.position`, `p.live.position = agent.live.body.position +
///   p.live.attach_offset`, `p.live.velocity = agent.live.body.velocity`. Otherwise `p` detaches:
///   `motion = k_free`, `attached_agent = 0`, `attach_offset = 0`, position, `prev_position` and
///   velocity unchanged, and its `armed_remaining_ns` is kept (not reset), so it keeps counting
///   down in free flight. A round whose countdown ended this tick (`should_despawn`) is still
///   carried, so its blast is at the carried position. Every other projectile is untouched. Pure;
///   order-independent.
void carryAttachedProjectiles(std::vector<PlayerState> const& agents,
                              std::vector<ProjectileState>* projectiles);

/// \brief Builds the ProjectileState a just-fired shot becomes: `spawnFromBasis`
///   (physics/action_gate.hpp) of a `k_fire` from `state`'s current slot, with
///   `first_projectile_id = (state.spawn.agent_id << 32) | state.live.projectiles_spawned` and
///   basis `fireLaunchBasis(author, effectiveAimTarget(author, input.controls.aim_target),
///   first_projectile_id)` (free heading: no clamp), where `author` = `state` taking the input's
///   view angles and aim point.
/// \detail `state` is the *post*-step PlayerState (already carrying the resolved current slot,
///   weapons and this tick's position/velocity). The spawn position is therefore
///   `muzzlePoint(author, aim, state.live.projectiles_spawned)` rounded to mm (`aim` = `weaponAim`
///   of the aim point with the input's view direction): a point of the held box, the SAME point for
///   every pellet of one shot; for a two-muzzle weapon the barrel alternates with the spawn count
///   (`muzzleIndexForShot`). The launch direction is `roundDirection(rounded spawn position, aim)`
///   -- through the aim point from the spawn position itself, or `aim.frame` when the aim point
///   is within `k_degenerate_aim_from_spawn_mm` of the spawn position or not ahead of it along the
///   frame. That direction `f` is turned by weapon_table.hpp's
///   `pelletMix(weapon, pellet_index)` (a trig-free right/up mix: the shotgun's and the boom
///   blaster's patterns, `{0, 0}` for every other weapon) to `normalize(f + right_mix * right +
///   up_mix * up)`, right = normalize(f x (0, 0, 1)) and up = right x f, or right = (1, 0, 0) and
///   up = (0, 1, 0) when |f.z| > 0.999, before the launch velocity is derived;
///   pellet_index == 0 is the unrotated centre shot, the only index a single-pellet weapon passes.
///   The launch speed along it is added to the author's own velocity, and the sum is rounded to
///   whole mm/s per axis (the launch direction bound in `spawnFromBasis`'s
///   `\detail`). The returned state's `owner`/`owner_team` are
///   `state.spawn.agent_id`/`state.spawn.team_id`, `id` is `first_projectile_id + pellet_index`,
///   and `weapon` is `currentWeapon(state)` -- the round's whole identity: its body, behavior and
///   payload are that weapon's row, and `resolveProjectileCollisions` deals and pushes its direct
///   hit by `directImpactHitpoints` / `directImpactImpulse` (game/direct_hit.hpp).
/// \pre `state.spawn.suit_type` valid (see suit::describe); pellet_index <
///   weapon::describe(currentWeapon(state)).firing.pellets.
///   The returned state's `spawn_timestamp` is `spawn_tick`.
/// \detail The origin is `state`'s own pose point; `tickStartLaunchBasis` is not applied
///   (stepWorld applies it).
/// \todo ISSUE 26-07-18-01 Weapon trajectory prediction overlay (hold a button)
ProjectileState spawnFiredProjectile(PlayerState const& state, PlayerInputState const& input,
                                     TickPoint spawn_tick, std::size_t pellet_index = 0);

/// \brief Builds the ProjectileState a thrown arm item becomes: a projectile whose `weapon` is
///   `state.spawn.arm_weapon` (so its body is `weapon::projectile(state.spawn.arm_weapon)` --
///   `k_grenade` for a grenade, `k_mine` for a hover mine); `spawnFromBasis` of a `k_arm_throw`
///   with `first_projectile_id = (state.spawn.agent_id << 32) | state.live.projectiles_spawned` and
///   basis `throwLaunchBasis(author, effectiveAimTarget(author, input.controls.aim_target))` (free
///   heading: no clamp), where `author` = `state` taking the input's view angles and aim point.
/// \detail The spawn position is `throwOrigin(author, aim.frame)` rounded to mm, the launch
///   direction `roundDirection` from it toward the aim point (as spawnFiredProjectile), with the
///   launch speed of `weapon::describe(state.spawn.arm_weapon)` added to the author's velocity and
///   rounded to whole mm/s per axis (the bound in `spawnFromBasis`'s `\detail`) -- the
///   arm never touches the hand weapon's own firing properties. `owner`/`owner_team` are
///   `state.spawn.agent_id`/`state.spawn.team_id`, `id` is `first_projectile_id`, and `weapon` is
///   `state.spawn.arm_weapon`, whose row decides the direct-hit and splash yield. The origin is
///   `state`'s own pose point; `tickStartLaunchBasis` is not applied (stepWorld applies it).
/// \pre `weapon::projectile(state.spawn.arm_weapon) != weapon::ProjectileType::k_none` (the
///   returned projectile's helpers assert on a body-less weapon; `AgentSpawn::arm_weapon`'s legal
///   set guarantees it whenever `arm_item == k_grenade`); `state.spawn.suit_type` valid (see
///   suit::describe). The returned state's `spawn_timestamp` is `spawn_tick`, as for
///   spawnFiredProjectile.
ProjectileState spawnThrownProjectile(PlayerState const& state, PlayerInputState const& input,
                                      TickPoint spawn_tick);

}  // namespace unbound
