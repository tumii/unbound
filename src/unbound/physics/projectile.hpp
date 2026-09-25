#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/entity.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/projectile_properties.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/volume.hpp"
#include "src/unbound/physics/weapon_table.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_primitive.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"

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
/// \pre `Derived` defines `lifetime()`: it has deliberately no default here, since every
///   projectile needs its own real backstop.
template <typename Derived>
class ProjectileEntity : public PhysicsEntity<Derived> {
   public:
    static constexpr double restitution() { return 0.0; }
    static constexpr bool bouncesOnImpact() { return false; }
    static constexpr bool affectedByGravity() { return true; }
    static constexpr bool hasExplosion() { return false; }
    static constexpr MilliMeterF64 explosionRadiusMm() { return 0.0 * mm; }
    static constexpr MomentumF64 explosionPeakImpulse() { return 0.0 * kg * mm / s; }
    // Peak splash-damage hitpoints at the blast center, falling off with
    // distance (see explosion.hpp) -- separate from, and in addition to,
    // every kind's direct-hit damage (always its own mass(), applied on
    // contact regardless of whether it explodes; see
    // resolveProjectileCollisions). Defaults to 0 for non-exploding kinds.
    static constexpr double explosionPeakDamage() { return 0.0; }
};

/// \brief Standard CRTP+concept pairing (entity.hpp's PhysicsEntityType): anything that publicly
///   derives from ProjectileEntity<T> -- as every concrete projectile does -- satisfies this
///   automatically.
template <typename T>
concept ProjectileEntityType = PhysicsEntityType<T> && std::derived_from<T, ProjectileEntity<T>>;

/// \brief One live projectile in flight -- the element type of WorldState::projectiles, which can
///   hold a live mix of every weapon::ProjectileType at once.
/// \detail Field-by-field semantics are documented per field below.
struct ProjectileState {
    // Stable, deterministic identity: (owner << 32) | the firer's own
    // per-agent spawn counter, minted by stepWorld -- unique across owners and
    // reproducible from the input stream (used e.g. for per-ball trail
    // rendering and, later, network reference).
    std::uint64_t id = 0;
    // The stable agent id (PlayerState::agent_id, NOT a vector index) of the
    // agent that fired this projectile (ego = 0; bots and networked players
    // get their own). Scopes the self-collision grace to *its* firer only -- a
    // shot passes through the agent that fired it for the first few ticks but
    // hits any OTHER agent immediately (see resolveProjectileCollisions /
    // k_owner_collision_grace). Being a stable id (not an index), it stays
    // correct even as agents are added/removed mid-round.
    std::uint64_t owner = 0;
    // The firer's PlayerState::team_id, stamped once at spawn (world_step.cpp) and carried forward
    // unchanged by every stepProjectile call after -- unlike `owner` (looked up live against
    // `agents` by resolveProjectileCollisions to attribute a direct hit), applyExplosionForce reads
    // this field directly so a splash still resolves the correct friendly-fire team even once its
    // firer has been pruned from the agent list (see ISSUES.md "A dead firer's splash ignores
    // friendly fire"). 0 (no team / FFA) for an owner with no team.
    std::uint8_t owner_team = 0;
    TickPoint spawn_timestamp = tickFromNanos(0);
    Vec3Point<ExactLength> position;  // mm, the ball's *center*, after this tick
    Vec3Point<ExactLength>
        prev_position;          // mm, its center before this tick -- the other end of this
                                // tick's swept path, for both collision (sweptSphere*Overlap)
                                // and rendering (a continuous capsule between the two, since a
                                // fast ball's position can visibly "jump" tick to tick otherwise)
    Vec3<ExactSpeed> velocity;  // mm/s (typed authoritative state)
    weapon::ProjectileType kind =
        weapon::ProjectileType::k_ball;  // mirrors PlayerState::suit_type --
                                         // which entity below this element
                                         // represents, since the vector can
                                         // hold a live mix of every
                                         // weapon::ProjectileType at once (fire a
                                         // chaingun burst, then switch to
                                         // grenades -- both coexist), unlike
                                         // the single-typed ego/suit
    bool should_despawn = false;         // set by stepProjectile/resolveProjectileCollisions on a
                                         // despawn-triggering impact (or a grenade's hard fuse);
                                         // read by the tick loop to both erase this entry AND, if
                                         // yieldPropertiesForWeapon(kind).has_explosion,
                                         // spawn an Explosion at its last position
    // The firing weapon's own catalogue damage_percent (weapon_table.hpp's
    // weapon::WeaponDescription), set once at spawn by spawnFiredProjectile -- scales this
    // projectile's yield (both the direct-hit damage resolveProjectileCollisions deals and, for an
    // exploding kind, the splash damage applyExplosionForce deals) relative to its
    // weapon::ProjectileType's own numbers. 100 = unscaled; never mutated after spawn.
    std::uint8_t damage_percent = 100;
    // The firing weapon's own catalogue row (weapon_table.hpp's weapon::WeaponType), set once at
    // spawn by spawnFiredProjectile/spawnThrownProjectile/the protector -- the projectile's
    // identity: its body, impact behavior and payload are the weapon's (projectileBody,
    // projectileBehavior, projectilePayload), and resolveProjectileCollisions reads
    // weapon::describe(weapon).firing.flat_hit_damage to add to a direct hit's kinetic-energy
    // damage before damage_percent scales the sum. Never k_none on a live projectile; defaults to
    // the ball launcher (a k_ball body).
    weapon::WeaponType weapon = weapon::WeaponType::k_ball_launcher;
    // Meaningful only when kind == k_grenade (a grenade launcher round, the thumper's round, or
    // the arm's own throw) -- which of the four chassis behaviors this particular grenade is, set
    // once at spawn (see spawnFiredProjectile/spawnThrownProjectile's own comments) and read by
    // stepProjectile/resolveProjectileCollisions every tick via chassisProperties. Left at its
    // default for every other kind.
    weapon::ImpactBehavior chassis = weapon::ImpactBehavior::k_bouncy;
    // Meaningful only when kind == k_grenade -- which payload this grenade carries, set once at
    // spawn. A k_impulse payload's damage_percent is already halved by the time it lands here --
    // either the arm throw's own halving (spawnThrownProjectile) or the fired weapon's own
    // catalogue row (weapon_table.hpp's k_thumper/k_grenade_launcher_s/m/l, already halved,
    // PLAN-night1-launcher-kinetic). The blast does NOT read this field: world_step.cpp takes the
    // Explosion's payload and impulse_percent from weapon::payload(weapon) and the weapon's own
    // weapon::Explosion::push. This field only drives the direct-hit shock damage and the forced
    // flag drop, until PLAN-projectile-weapon-identity removes it. Left at its default for every
    // other kind.
    weapon::PayloadType payload = weapon::PayloadType::k_explosive;
    // The projectile's current motion regime -- k_free for every kind but a sticky grenade that
    // has stuck (k_stuck) or a mine that has settled (k_hover); see ProjectileMotion's own
    // comment. Drives stepProjectile's early-out for a stuck/hovering grenade.
    ProjectileMotion motion = ProjectileMotion::k_free;
    // Countdown to detonation once armed (a sticky grenade after it has stuck): decremented by
    // stepProjectile each tick while motion == k_stuck, 0 meaning "not armed" (every other
    // state), and reaching 0 while stuck detonates it. Unused (stays 0) for every other
    // kind/chassis/motion.
    NanosecondI64 armed_remaining_ns = 0 * ns;
    // Transient, never serialized, reset to -1 by every stepProjectile call before it decides
    // this tick's contacts: the index, into the `solids` span that tick's kernel calls shared
    // (physics/deployable_step.hpp's worldSolids -- map structures first, then one entry per
    // WorldState::deployables element, in order), of the structure/deployable this round
    // impacted this tick, or -1 on a tick with no structure/deployable impact at all. An index
    // `>= map.structures.size()` names deployables[index - map.structures.size()] -- how
    // stepWorld (world_step.cpp) attributes a round's direct-hit damage to a deployable without
    // stepProjectile itself needing to know about DeployableState.
    std::int32_t impact_solid = -1;
};

/// \brief The body `p` flies as: `weapon::projectile(p.weapon)`.
/// \pre `p.weapon != weapon::WeaponType::k_none` (every spawn path sets it; the default is
///   `k_ball_launcher`). Violated: asserts in debug, returns `k_none` in release.
[[nodiscard]] constexpr weapon::ProjectileType projectileBody(ProjectileState const& p) {
    assert(p.weapon != weapon::WeaponType::k_none);
    return weapon::projectile(p.weapon);
}

/// \brief How `p` reacts to contact: `weapon::behavior(p.weapon)`.
/// \pre as `projectileBody` (violated: asserts in debug, returns `k_none` in release).
[[nodiscard]] constexpr weapon::ImpactBehavior projectileBehavior(ProjectileState const& p) {
    assert(p.weapon != weapon::WeaponType::k_none);
    return weapon::behavior(p.weapon);
}

/// \brief What `p`'s hit does: `weapon::payload(p.weapon)`.
/// \pre as `projectileBody` (violated: asserts in debug, returns `k_none` in release).
[[nodiscard]] constexpr weapon::PayloadType projectilePayload(ProjectileState const& p) {
    assert(p.weapon != weapon::WeaponType::k_none);
    return weapon::payload(p.weapon);
}

/// \brief Whether `body` is a grenade-shaped body: `k_grenade` or `k_mine` -- the bodies the
///   grenade chassis rules (`chassisProperties`) apply to; false for every other body, `k_none`
///   included.
[[nodiscard]] constexpr bool isGrenadeBody(weapon::ProjectileType body) {
    return body == weapon::ProjectileType::k_grenade || body == weapon::ProjectileType::k_mine;
}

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
    static constexpr bool bouncesOnImpact() { return true; }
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
/// \detail Sized per the CSV's "large projectile" tag (same size class as pistol/shotgun rounds,
///   not a tiny bullet): a much smaller/lighter round would both render as a near-invisible dot
///   and imply a physically absurd density relative to TestBall's 150mm/5kg scale.
class ChaingunRound : public ProjectileEntity<ChaingunRound> {
   public:
    static constexpr weapon::ProjectileType projectileKind() {
        return weapon::ProjectileType::k_bullet_light;
    }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr NanosecondI64 lifetime() { return k_lifetime; }

   private:
    // Kept very light: at this round's 833 m/s ("3000 kph") muzzle
    // velocity, even 1kg carries more momentum than a 10kg mortar shell's
    // (much-slower) flight speed, flinging targets far more than its mass
    // suggests. resolveBodyCollision conserves momentum correctly; the
    // fix belongs in this number, not the formula -- restitution can't
    // reduce the effect (it scales the impulse up, not down).
    // PLAN-chaingun-mass-mortar-unique (developer 2026-09-19): dropped from 0.25kg to 0.15kg --
    // even lighter, so a stream nudges a colliding body (another projectile, a flying flag) 40%
    // less; every weapon_table.hpp row firing this kind has its own flat_hit_damage raised by the
    // exact kinetic hitpoints this loses at muzzle speed, so per-shot damage and dps are
    // unchanged.
    static constexpr KilogramF64 k_mass = 0.15 * kg;
    static constexpr MilliMeterF64 k_radius_mm = 60.0 * mm;
    static constexpr NanosecondI64 k_lifetime = 1'500'000'000 * ns;  // fallback backstop only --
                                                                     // impact-despawn is primary
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 5e-8 / mm;
};

/// \brief Basically a rocket launcher: explodes on impact (ground/wall/ego), "perfect
///   aerodynamic" payload -> very low drag.
class DiscProjectile : public ProjectileEntity<DiscProjectile> {
   public:
    static constexpr weapon::ProjectileType projectileKind() {
        return weapon::ProjectileType::k_disc;
    }
    static constexpr KilogramF64 mass() { return k_mass; }
    // Self-propelled: flies flat, the only kind gravity ignores.
    static constexpr bool affectedByGravity() { return false; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr NanosecondI64 lifetime() { return k_lifetime; }
    static constexpr bool hasExplosion() { return true; }
    static constexpr MilliMeterF64 explosionRadiusMm() { return k_explosion_radius_mm; }
    static constexpr MomentumF64 explosionPeakImpulse() { return k_explosion_peak_impulse; }
    static constexpr double explosionPeakDamage() { return k_explosion_peak_damage; }

   private:
    static constexpr KilogramF64 k_mass = 6.0 * kg;
    static constexpr MilliMeterF64 k_radius_mm = 160.0 * mm;
    static constexpr NanosecondI64 k_lifetime = 5'000'000'000 * ns;  // fallback backstop only
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 1e-8 / mm;  // "perfect aerodynamic"
    // ~40 m/s knockback on a 100kg Light suit at distance 0, falling off
    // linearly to 0 at 3m (~20 m/s at half radius) -- see explosion.hpp
    // for the falloff formula. Tuned deliberately high for the rocket-jump
    // maneuver (a self-inflicted ground shot, landing well short of
    // distance 0 in practice). No test compares this splash with
    // suit.dashImpulse() (suit.hpp) any more.
    static constexpr MilliMeterF64 k_explosion_radius_mm =
        4500.0 * mm;  // "medium" splash, +50% (PLAN-weapons-balance, draft: 3000 * 1.5)
    static constexpr MomentumF64 k_explosion_peak_impulse = 4'000'000.0 * kg * mm / s;
    static constexpr double k_explosion_peak_damage = 500.0;  // per the user's tuning pass
};

/// \brief Safety margin past a fused kind's own fuse() for its lifetime() backstop -- see
///   GrenadeProjectile/MortarShell's lifetime() comments.
inline constexpr NanosecondI64 k_fuse_lifetime_margin = 1'000'000'000 * ns;  // 1s

/// \brief Slow, high-arcing, bouncy spheres.
/// \detail Bounces normally off ground/walls for the first bounceWindow; after that, the *next*
///   ground/wall impact detonates instead of bouncing. A hard fuse timer detonates regardless even
///   with no impact at all. Past the bounce window, proximity to an agent detonates it early too
///   (see resolveProjectileCollisions's doc comment for why this naturally covers "direct hit on an
///   agent" without a separate code path).
class GrenadeProjectile : public ProjectileEntity<GrenadeProjectile> {
   public:
    static constexpr weapon::ProjectileType projectileKind() {
        return weapon::ProjectileType::k_grenade;
    }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr double restitution() { return k_restitution; }
    static constexpr bool bouncesOnImpact() { return true; }
    // Derived from fuse() (plus a safety margin), not a separately
    // tracked constant -- the fuse is what's actually *meant* to detonate
    // this, so isProjectileExpired must never fire first; an independent
    // lifetime constant can silently fall behind a fuse() retune and
    // despawn the projectile with no explosion at all. Deriving it makes
    // retuning fuse() alone always safe.
    static constexpr NanosecondI64 lifetime() { return fuse() + k_fuse_lifetime_margin; }
    static constexpr bool hasExplosion() { return true; }
    static constexpr MilliMeterF64 explosionRadiusMm() { return k_explosion_radius_mm; }
    static constexpr MomentumF64 explosionPeakImpulse() { return k_explosion_peak_impulse; }
    static constexpr double explosionPeakDamage() { return k_explosion_peak_damage; }
    // "Time to prime"/impact-behavior timing -- grenade-only, not part of
    // ProjectileEntity's general interface (every other kind has no use
    // for it at all), so it's read directly from inside the
    // weapon::ProjectileType::k_grenade branch of stepProjectile/
    // resolveProjectileCollisions instead of folded into a switch.
    static constexpr NanosecondI64 bounceWindow() { return k_bounce_window; }
    static constexpr NanosecondI64 fuse() { return k_fuse; }
    static constexpr MilliMeterF64 proximityRadiusMm() { return k_proximity_radius_mm; }

   private:
    static constexpr KilogramF64 k_mass = 1.2 * kg;
    static constexpr MilliMeterF64 k_radius_mm = 70.0 * mm;
    static constexpr double k_restitution = 0.5;  // duller bounce than TestBall's 0.9
    static constexpr PerMilliMeterF64 k_air_drag_coeff =
        1e-6 / mm;  // "non-aerodynamic", higher than TestBall
    // "large" splash -- wider but softer than the disc's: ~8 m/s at
    // distance 0 on a Light suit, reaching twice as far outward. +50% (PLAN-weapons-balance,
    // draft: 4000 * 1.5).
    static constexpr MilliMeterF64 k_explosion_radius_mm = 6000.0 * mm;
    static constexpr MomentumF64 k_explosion_peak_impulse = 800'000.0 * kg * mm / s;
    static constexpr double k_explosion_peak_damage = 300.0;  // per the user's tuning pass
    static constexpr NanosecondI64 k_bounce_window = 1'000'000'000 * ns;  // 1s
    static constexpr NanosecondI64 k_fuse = 2'000'000'000 * ns;           // 2s
    static constexpr MilliMeterF64 k_proximity_radius_mm = 500.0 * mm;
};

/// \brief Heavy-armor-only artillery shell -- modeled directly on GrenadeProjectile (the CSV's
///   mortar entry uses the same "explodes on impact after min 2s" phrasing), just heavier, duller,
///   and with a far huger blast: invented, clearly-flagged assumptions, tune later.
class MortarShell : public ProjectileEntity<MortarShell> {
   public:
    static constexpr weapon::ProjectileType projectileKind() {
        return weapon::ProjectileType::k_mortar_shell;
    }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr double restitution() { return k_restitution; }
    static constexpr bool bouncesOnImpact() { return true; }
    // Derived from fuse(), same reasoning as GrenadeProjectile's own
    // lifetime(): isProjectileExpired must never fire before the fuse.
    static constexpr NanosecondI64 lifetime() { return fuse() + k_fuse_lifetime_margin; }
    static constexpr bool hasExplosion() { return true; }
    static constexpr MilliMeterF64 explosionRadiusMm() { return k_explosion_radius_mm; }
    static constexpr MomentumF64 explosionPeakImpulse() { return k_explosion_peak_impulse; }
    static constexpr double explosionPeakDamage() { return k_explosion_peak_damage; }
    // Same "time to prime"/impact-behavior special-casing as
    // GrenadeProjectile -- see its own comment above.
    static constexpr NanosecondI64 bounceWindow() { return k_bounce_window; }
    static constexpr NanosecondI64 fuse() { return k_fuse; }
    static constexpr MilliMeterF64 proximityRadiusMm() { return k_proximity_radius_mm; }

   private:
    static constexpr KilogramF64 k_mass =
        10.0 * kg;  // a real artillery shell, heavier than a grenade
    static constexpr MilliMeterF64 k_radius_mm = 150.0 * mm;
    static constexpr double k_restitution = 0.2;  // duller bounce than the grenade's 0.5
    static constexpr PerMilliMeterF64 k_air_drag_coeff =
        4.5e-6 / mm;  // "non-aerodynamic", heavier than grenade -- developer's hand-tuning pass
    // "HUGE" splash/knockback per the user's spec -- clearly bigger than both DiscProjectile's and
    // GrenadeProjectile's. Developer's hand-tuning pass; kept in sync with
    // projectile_properties.hpp's k_mortar row (this class is the one place these numbers are
    // authored -- see this header's own comment above weapon::ProjectileDescription).
    static constexpr MilliMeterF64 k_explosion_radius_mm = 12'000.0 * mm;
    static constexpr MomentumF64 k_explosion_peak_impulse = 12'000'000.0 * kg * mm / s;
    static constexpr double k_explosion_peak_damage = 1200.0;  // "huge", per the developer's tuning
    static constexpr NanosecondI64 k_bounce_window =
        500'000'000 * ns;                                         // 0.5s -- heavier, less bouncy
    static constexpr NanosecondI64 k_fuse = 20'000'000'000 * ns;  // 20s, hand-tuned
    static constexpr MilliMeterF64 k_proximity_radius_mm = 900.0 * mm;  // matches the huge blast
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

/// \brief Whether `kind` is a "small" projectile -- a fast, low-mass round (the chaingun's, and
///   PLAN-arm-alternatives' railgun slug) whose ball-vs-ball collisions against another small
///   round are cut entirely (see resolveProjectileCollisions): two smalls pass through each
///   other, while small-vs-large still deflects and large-vs-large is unchanged.
/// \detail Trims the O(n^2) pair work fast bullet swarms dominate and drops the least predictable
///   interaction from the look-ahead sound lead.
inline constexpr bool isSmall(weapon::ProjectileType kind) {
    return kind == weapon::ProjectileType::k_bullet_light ||
           kind == weapon::ProjectileType::k_rail_slug;
}

/// \brief "Time to prime"/impact-behavior timing -- shared only by grenade and mortar (every other
///   kind has no use for it at all), so this isn't folded into the general per-kind structs above;
///   it's read directly from inside the k_grenade/k_mortar branches of
///   stepProjectile/resolveProjectileCollisions instead.
struct FuseProperties {
    NanosecondI64 bounce_window = 0 * ns;
    NanosecondI64 fuse = 0 * ns;
    MilliMeterF64 proximity_radius_mm = 0.0 * mm;
};

/// \brief `kind`'s FuseProperties, or all-zero for a kind with no fuse (every kind but
///   k_grenade/k_mortar).
inline FuseProperties fuseProperties(weapon::ProjectileType kind) {
    switch (kind) {
        case weapon::ProjectileType::k_grenade: {
            GrenadeProjectile const grenade;
            return {grenade.bounceWindow(), grenade.fuse(), grenade.proximityRadiusMm()};
        }
        case weapon::ProjectileType::k_mortar_shell: {
            MortarShell const mortar;
            return {mortar.bounceWindow(), mortar.fuse(), mortar.proximityRadiusMm()};
        }
        default:
            return {};
    }
}

/// \brief The hover chassis's own air-drag coefficient (PLAN-mine-behaviour), replacing the plain
///   grenade row's `k_air_drag_coeff` (`GrenadeProjectile`) while `ChassisProperties::hovers` is
///   set: engineering value tuned so a level throw at the arm's own launch speed (41.7 m/s) slows
///   below `k_mine_settle_speed_mm_s` and settles into `k_hover`, measured (the discrete 100 Hz
///   `stepProjectile` integration, not a continuous approximation) at 940 ms after spawn having
///   travelled 3.07 m -- inside the "slows down rapidly", "3-5 m" target.
inline constexpr PerMilliMeterF64 k_mine_air_drag_coeff = 1e-3 / mm;
/// \brief Below this speed (mm/s) a hover-chassis grenade settles into `k_hover` -- see
///   `k_mine_air_drag_coeff`'s own doc for how quickly a thrown mine reaches it.
inline constexpr std::int64_t k_mine_settle_speed_mm_s = 1000;
/// \brief Backstop: a hover-chassis grenade settles into `k_hover` once this long has elapsed
///   since spawn regardless of speed (defends against a chassis/coefficient retune that would
///   otherwise leave it flying indefinitely; not expected to fire before the speed threshold
///   above does at today's `k_mine_air_drag_coeff`).
inline constexpr NanosecondI64 k_mine_settle_max_ns = 3'000'000'000 * ns;

/// \brief Per-chassis timing for a `k_grenade` projectile (see `weapon::ImpactBehavior`):
/// `bounce_window`
///   is how long a bouncy grenade keeps bouncing before its next impact detonates it;
///   `fuse_after_impact` is how long a sticky grenade counts down once stuck
///   (`ProjectileState::armed_remaining_ns`); `hard_fuse` detonates a still-flying (`k_free`)
///   grenade regardless of any impact, the pre-stick/pre-hover backstop for impact/bouncy/sticky;
///   `settle`/`lifetime` are unused (0) by every chassis today (PLAN-mine-behaviour: the hover
///   chassis's own settle/backstop timing lives in `k_mine_settle_speed_mm_s`/
///   `k_mine_settle_max_ns` instead, and a settled mine deployable has no lifetime of its own,
///   2026-09-07 developer finding); `proximity_radius_mm` is the detonation-by-nearness radius for
///   a bouncy grenade past its bounce window; `bounces` is whether the chassis reflects off
///   terrain at all (`k_bouncy` within its window, and the hover chassis for as long as it is
///   still `k_free` -- PLAN-mine-behaviour: "may have bounced off a surface/wall"); `hovers`
///   (PLAN-mine-behaviour) marks the chassis whose flight has no gravity, drags at
///   `k_mine_air_drag_coeff` instead of its kind's own coefficient, and settles by speed/backstop
///   instead of `bounce_window`/`hard_fuse` (see `stepProjectile`'s own hover-chassis doc).
struct ChassisProperties {
    NanosecondI64 bounce_window = 0 * ns;
    NanosecondI64 fuse_after_impact = 0 * ns;
    NanosecondI64 hard_fuse = 0 * ns;
    NanosecondI64 settle = 0 * ns;
    NanosecondI64 lifetime = 0 * ns;
    MilliMeterF64 proximity_radius_mm = 0.0 * mm;
    bool bounces = false;
    bool hovers = false;
};

/// \brief `chassis`'s ChassisProperties: the timings are the `weapon::Fuse` of the arm grenade
///   with that behavior (`unbound/common/weapon/fuse.hpp` -- every weapon sharing a behavior
///   shares its fuse), none for a behavior without one. `bounces` for `k_bouncy` and the hover
///   chassis (a mine may bounce until it settles), `hovers` for the hover chassis only -- no
///   gravity, `k_mine_air_drag_coeff` drag, settles by `k_mine_settle_speed_mm_s`/
///   `k_mine_settle_max_ns`; PLAN-mine-behaviour's timed-arming rule (physics/deployable_step.hpp's
///   `stepMine`) then replaces proximity once the mine has become a deployable. `k_placed` (a
///   ground mine) never flies -- placed directly as a deployable, see `armPlaces`.
[[nodiscard]] constexpr ChassisProperties chassisProperties(weapon::ImpactBehavior chassis) {
    ChassisProperties props;
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(
        armThrowWeapon(GrenadeSpec{chassis, weapon::PayloadType::k_explosive}));
    if (fuse != nullptr) {
        props.bounce_window = fuse->bounce_window;
        props.fuse_after_impact = fuse->fuse_after_impact;
        props.hard_fuse = fuse->hard_fuse;
        props.proximity_radius_mm = fuse->proximity_radius;
    }
    props.bounces =
        chassis == weapon::ImpactBehavior::k_bouncy || chassis == weapon::ImpactBehavior::k_hover;
    props.hovers = chassis == weapon::ImpactBehavior::k_hover;
    return props;
}

/// \brief Advances one projectile by one physics tick: gravity, air drag, and bouncing/despawning
///   off terrain/map edges.
/// \detail Pure function of (prev, map, now, constraint), like step() for the player -- but unlike
///   step(), NOT templated on a compile-time entity type: prev.kind selects which entity's
///   properties apply, via a runtime switch (weapon::describe et al.), because a
///   std::vector<ProjectileState> can hold a live mix of every weapon::ProjectileType at once (fire
///   a chaingun burst, then switch to grenades -- both coexist), so a single compile-time template
///   parameter can't describe it the way step()'s single Suit parameter can for the
///   always-single-typed ego. This is a real trade (a runtime branch table per element per tick
///   instead of one monomorphized body per fixed type) made deliberately, not virtual/inheritance
///   dispatch (no vtable). The ball's own ground/wall bounce reuses
///   ResolveImpactVelocity/ResolveWallImpact -- the same formulas the suit's landing uses -- just
///   parameterized with the projectile's own restitution. Non-bouncing kinds (chaingun round, disc,
///   and a grenade past its bounce window) skip the bounce formulas entirely on impact and set
///   out.should_despawn instead; a grenade's hard fuse also despawns it even with no impact at all,
///   mid-air. Doesn't know about other projectiles or the ego; that's resolved separately, once per
///   tick, across every body at once -- see resolveProjectileCollisions (also where a grenade's
///   proximity-to-ego detonation and the despawn-on-ego-contact decision for the other kinds live,
///   since only that function has the ego available).
/// \detail A ground/ceiling hit (the terrain/layer face classifyVolumeContact reports, as opposed
///   to a map-edge wall, a region boundary or a free-standing structure -- each of those already
///   solves its own crossing point in closed form or by its own swept test) does NOT just clamp the
///   tick's end-of-tick z to `height +/- radius`: since the face's height varies with (x, y) on a
///   slope, that alone would leave the tick's END x/y at the clamped z -- not where the sphere's
///   surface actually first crossed the face along its path. `out.position` is instead the actual
///   crossing point, found by bisecting the tick's segment (already resolved against every other
///   this-tick clamp) to `k_ground_crossing_bisection_iterations` (20) bounded
///   classifyVolumeContact calls -- halving the remaining segment each time, so the result is
///   within segment_length / 2^20 of the true crossing (sub-micrometre even for the chaingun
///   round's ~8.3 m/tick, the fastest kind) -- see findGroundCrossing (projectile.cpp, file-local).
///   This is what lets resolveProjectileCollisions's own swept agent sweep, run against
///   `prev_position` -> this corrected `position`, catch an agent standing between the tick's start
///   and the true ground crossing instead of silently skipping past it (see ISSUES.md "Fast
///   projectiles can tunnel past an agent above a ground hit"). A body already within
///   `k_ground_epsilon_mm` of its bearing ground/ceiling at the START of this tick (a
///   resting/sliding ball, re-clamped onto the same surface every tick) skips the bisection
///   entirely and keeps the plain single-point z clamp instead: from a near-zero starting gap,
///   gravity's one-tick nudge alone already reads as "penetrating" almost immediately, which would
///   make the search report a crossing at essentially the tick's START rather than its end,
///   freezing a sliding/rolling body's horizontal motion in place tick after tick instead of
///   letting it advance.
/// \detail For `kind == k_grenade`, `prev.chassis` (not `prev.kind`) picks the impact behaviour via
///   `chassisProperties`: a `k_free`-motion grenade whose chassis `bounces` (and does not `hover`)
///   follows the same bounce-window-then-despawn rule as before (`k_bouncy`); a non-bouncing,
///   non-hovering chassis instead despawns (and so explodes) on its first surface/structure
///   contact (`k_impact`), OR, if `k_sticky`, sticks instead of despawning -- `out.motion` becomes
///   `k_stuck`, velocity is zeroed, and `out.armed_remaining_ns` is seeded from
///   `chassisProperties(...).fuse_after_impact` -- OR, if `hovers` (`k_mine`, PLAN-mine-behaviour),
///   neither gravity nor its kind's own `weapon::describe` drag coefficient apply
///   (`k_mine_air_drag_coeff` instead, see its own doc); it still bounces off terrain/structures at
///   its kind's restitution for as long as it stays `k_free` (`chassis_props.bounces`, ungated by
///   `bounce_window`, unlike `k_bouncy`) -- "may have bounced off a surface/wall" -- but hovers
///   (`out.motion = k_hover`, velocity zeroed, no despawn) once this tick's post-drag speed drops
///   below `k_mine_settle_speed_mm_s`, or once `now - prev.spawn_timestamp` reaches
///   `k_mine_settle_max_ns` regardless of speed (whichever comes first), matching mid-air, at rest
///   on the ground, or against a wall alike. Every chassis but the hovering one still despawns at
///   `chassisProperties(...).hard_fuse` since spawn while still `k_free`, a backstop matching the
///   pre-chassis hard fuse (the hover chassis's own `hard_fuse` is 0, i.e. none -- its settle rule
///   above is what ends its flight). A `prev.motion == k_stuck` grenade skips all physics/collision
///   and only decrements `armed_remaining_ns` by one tick, despawning at 0. A `prev.motion ==
///   k_hover` grenade likewise skips all physics and despawns once `now - prev.spawn_timestamp`
///   reaches `chassisProperties(...).lifetime` -- 0 (unused) for every chassis today, so this never
///   fires in practice (world_step.cpp removes a `k_hover` mine from the projectile list the very
///   tick it settles, see `mineFromProjectile`); proximity/contact-triggered mine detonation once
///   it is a deployable is `stepMine`'s job (physics/deployable_step.hpp), not
///   `resolveProjectileCollisions`'s. Mortar (`k_mortar`) is unaffected -- its own
///   bounce-window-then-despawn rule via `fuseProperties` is unchanged.
/// \detail `constraint` defaults to `freeHeading()`, NOT `MovementConstraint{}`'s own clamped
///   default: a bare projectile is a free 3D body (a ball can fly off the firer's clamp plane even
///   in a 2D session), and `stepWorld`'s one production call site (world_step.cpp) always forwards
///   its own explicit session constraint rather than relying on this default anyway -- so the
///   default only ever matters to a caller (a test) that omits the argument, and clamping it there
///   would silently flatten any y-off-axis setup's `position`/`velocity` onto the x-slice via
///   `projectOntoSlice`, undoing this function's own ground/ceiling crossing search along the way.
/// \detail This four-argument form forwards to the five-argument (`solids`) overload below with
///   `map.structures` -- byte-identical to before deployables existed, since that overload's own
///   `impact_solid` then never exceeds `map.structures.size()`.
ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint = freeHeading());

/// \brief Same as the four-argument stepProjectile, but resolves structure/deployable contact
///   against `solids` (physics/deployable_step.hpp's worldSolids) instead of `map.structures`
///   directly, and sets the returned state's `impact_solid` to the `solid_index` of whichever
///   element of `solids` this tick's structure contact hit (the earliest swept contact on a
///   genuine mid-sweep hit, or the first contact on the already-overlapping-at-tick-start path;
///   see stepProjectile's own structure-contact block in projectile.cpp) -- -1 when this tick had
///   no structure/deployable contact at all. `solids` is not defaulted: `stepWorld` always builds
///   and forwards it (worldSolids(map, next.deployables)) so a solids-empty session is
///   byte-identical to `map.structures` alone.
ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint,
                               std::span<StructurePrimitive const> solids);

/// \brief Whether the projectile has outlived its kind's lifetime() -- the pure lifetime-based
///   backstop.
/// \detail Every kind's *primary* removal path is the impact-driven should_despawn above; this
///   only catches a projectile that flew off without ever hitting (or getting close to) anything.
bool isProjectileExpired(ProjectileState const& projectile_state, TickPoint now);

/// \brief Resolves this tick's ball-vs-ball and ball-vs-agent overlaps: checks every pair of
///   projectiles (except small-vs-small, see isSmall), and every projectile against each agent's
///   capsule, adjusting velocities (resolveBodyCollision, collision.hpp) and nudging ball positions
///   apart wherever they currently overlap -- or, for a non-bouncing kind hitting an agent, setting
///   should_despawn instead of bouncing (mirrors stepProjectile's terrain-impact handling, but only
///   this function has the agents available, so agent contact has to happen here).
/// \detail Proximity detonation (distance to an agent capsule <= a proximity radius, which is
///   comfortably larger than any actual contact distance, so this naturally covers "the grenade
///   directly hit an agent" too, without a separate code path for that case) is now per-chassis,
///   read off `ProjectileState::chassis` for `kind == k_grenade` (`k_mortar` is unchanged, gated
///   by its own `fuseProperties(k_mortar).bounce_window`): `k_bouncy` gates it the same way as
///   before -- active only once `now - spawn_timestamp >= chassisProperties(k_bouncy).
///   bounce_window`, so a grenade necessarily spawning close to whoever just fired it (within the
///   spawn-clearance margin) doesn't detonate on its own firer's first tick; `k_mine` gates it
///   instead on `ProjectileState::motion == k_hover` (set by `stepProjectile` once the mine has
///   settled), the same "not immediately next to its own placer" grace expressed as a state
///   rather than a timer, and applies to every agent including the mine's own owner; `k_impact`
///   and `k_sticky` run NO proximity check at all here -- impact explodes via the generic
///   non-bouncing-contact despawn `stepProjectile` already set, and sticky explodes via its own
///   `armed_remaining_ns` countdown (or an agent's direct contact before it sticks, the generic
///   direct-hit path below). `agents` is every dynamic capsule on the field -- the player ego at
///   index 0, then the uncontrolled bots. Each is a projectile target; its suit shape/mass is
///   dispatched at runtime from `PlayerState::suit_type` (the vector is genuinely mixed-suit).
///   Each agent sweeps its own capsule from `prev_position` to `position` (both set by step()
///   this tick), and each projectile likewise carries its own `prev_position` -- both are needed
///   so a fast body isn't missed by an end-of-tick-only check (tunneling). NOT templated on a
///   Projectile type either: the projectiles vector is heterogeneous, each element's
///   radius/mass/restitution looked up via weapon::describe(p.kind). The
///   self-collision grace (k_owner_collision_grace) is scoped by `ProjectileState::owner`: a fresh
///   shot passes through *its firer* for the first few ticks but hits any OTHER agent immediately.
///   `now` drives that grace and the chassis-specific proximity gates above. A direct hit's damage
///   is `k_damage_per_joule * impact kinetic energy +
///   weapon::describe(p.weapon).firing.flat_hit_damage` (0 for every exploding kind's own row),
///   then scaled by `p.damage_percent / 100` and floored at 1 -- EXCEPT a `k_grenade` round whose
///   `payload` is `k_shock` (physics/grenade.hpp's weapon::PayloadType), whose direct-hit damage is
///   instead `shockHitpoints(agent.energy, 1.0)` (physics/shock.hpp, a direct/centre hit) and
///   which, on landing (damageLands), also raises the target's `overcharge_remaining_ns` to
///   `k_overcharge_ns` (never lowers it), even when the computed hitpoints round to 0. Agents are
///   mutated in place: armor/shield damage (via applyDamage) on every kind, but velocity knockback
///   only for `k_ball` (the one bouncing kind, via `resolveBodyCollision` -- see
///   ChaingunRoundDespawnsOnEgoContactInsteadOfBouncing)
///   -- every other kind despawns on contact and imparts none, however light its own mass. A
///   landing hit's `flag_drop` (see `FlagDropKind`'s own
///   doc) is `k_conc`/`k_in_place` when the round is a `k_grenade` whose `payload` is
///   `k_impulse`/`k_shock` respectively, the target is not the round's own owner (no self-drop),
///   and the target is not currently spawn-held (`spawn_hold_remaining_ns > 0`, materialising and
///   invulnerable); `k_none` for every other kind/payload/self-hit/spawn-held case.
///   `damage_out` (optional) receives one DamageEvent per direct hit {projectile owner, agent id,
///   hitpoints removed, ..., flag_drop} for attribution stats and, via
///   `physics/flag_step.hpp`'s `applyForcedFlagDrops`, the forced flag drop -- EMITTED WHEN
///   `removed > 0` OR `flag_drop != k_none` (a `k_shock` direct hit on a zero-energy target has
///   `removed == 0` yet still emits the event so the drop lands: the developer's decision "direct
///   hit on a carrier drops the flag in place" carries no energy floor). `friendly_fire` is the
///   session rule (WorldState::friendly_fire): with it off, a round still despawns/bounces on a
///   teammate but deals no damage AND drops no flag (the whole block, including `flag_drop`, is
///   inside the `damageLands` gate); the firer's team is read off `agents` by owner id. A landing
///   hit (`removed > 0`) also calls `recordDamageDirection` (physics_world.hpp) on the target with
///   the round's OWN velocity negated -- where it flew in from, not where it struck the capsule,
///   so a ricochet still points back at the wall it bounced off, not at the agent's own capsule
///   surface.
/// \detail A projectile whose OWN `stepProjectile` this tick already set `should_despawn` (a
///   ground/ceiling/wall/region/structure contact, or a fuse) still runs the direct-hit sweep
///   below, against its ACTUAL `prev_position` -> `position` segment (`stepProjectile`'s own
///   crossing point for a ground/ceiling hit, see its own doc comment) -- only the proximity
///   detonation soft-check above is skipped for it (moot once already despawning; it would only
///   ever set the same flag again). Before this, any already-despawning projectile skipped the
///   sweep entirely, so an agent standing between the tick's start and wherever the terrain/fuse
///   contact stopped it took neither damage nor knockback and the later explosion's own position
///   (world_step.cpp reads this function's own `position` output) was wherever the pre-fix
///   end-of-tick clamp had left it, not the true crossing (ISSUES.md "Fast projectiles can tunnel
///   past an agent above a ground hit").
/// \detail Ball-vs-ball pair rule addition (PLAN-deployables): of a hitting pair (the swept-sphere
///   overlap the ball-vs-ball loop already finds), if exactly one is `isSmall` (a bullet) and the
///   OTHER's `yieldPropertiesForWeapon(kind).has_explosion` is true, both move to the hit point
///   and both get `should_despawn = true` -- no velocity exchange, no separation nudge. This is a
///   general rule, not special-cased to the protector turret's own rounds: any hand-fired chaingun
///   round detonates a grenade/disc/mortar it sweeps through the same way. Every other hitting pair
///   (two larges, or a small against a non-exploding large) keeps today's `resolveBodyCollision`
///   bounce.
void resolveProjectileCollisions(std::vector<PlayerState>* agents, TickPoint now,
                                 std::vector<ProjectileState>* projectiles,
                                 std::vector<DamageEvent>* damage_out = nullptr,
                                 bool friendly_fire = false);

/// \brief Hitpoints a direct hit by `projectile` deals at relative impact velocity
///   `relative_velocity`: `max(1, llround((k_damage_per_joule * 0.5 * mass * |v|^2 +
///   weapon::describe(projectile.weapon).firing.flat_hit_damage) * projectile.damage_percent /
///   100))`, with `mass` from weapon::describe(projectile.kind).
/// \pre None.
/// \detail Exactly the expression resolveProjectileCollisions applied inline before this plan
///   -- pinned by a test comparing both paths on the same inputs. A zero relative velocity still
///   deals `max(1, flat_hit_damage * damage_percent / 100)`. Pure.
[[nodiscard]] std::int32_t projectileImpactDamage(ProjectileState const& projectile,
                                                  Vec3<Speed> const& relative_velocity);

/// \brief Below this 3D distance (magnitude, not a per-axis measure) from the spawn point --
///   `magnitude(aim_target - spawn_position)` -- ANDed with a non-positive forward component
///   (`dot(aim_target - spawn_position, aim_direction) <= 0`, i.e. the aim point projects behind
///   the muzzle along the capsule-center-relative direction) -- `spawnFiredProjectile`/
///   `spawnThrownProjectile` treat `aim_target` as degenerate relative to the spawn position and
///   fall back to `aim_direction` (the capsule-center-relative direction) for the launch
///   direction instead of `normalize(aim_target - spawn_position)`. Either condition alone is
///   sufficient (the two are ORed together, i.e. the fallback fires if TOO CLOSE OR BEHIND): a
///   near-zero displacement would blow up `normalize`, and a backward-pointing one would fire
///   back through the wielder.
inline constexpr MilliMeterF64 k_degenerate_aim_from_spawn_mm = 5.0 * mm;

/// \brief Builds the ProjectileState a just-fired shot becomes.
/// \detail `state` (the *post*-step PlayerState, already carrying the resolved `current_slot`/
///   `weapons` and this tick's timestamp/position/velocity) plus `input.aim_target` (the
///   fixed-point world-space point the crosshair is on, computed main-thread-side from
///   screen/camera -- see input_sampler.hpp) are almost all this needs. It first derives a
///   capsule-center-relative `aim_direction` from `aim_target - ego_capsule_center` (the {base,
///   target} pair), so the physics thread never touches camera/screen state directly, only this
///   one plain world-space point; `constraint` is only this direction's degenerate-aim fallback
///   (mouse exactly on the capsule center): the clamped plane's direction, or the input's
///   view_yaw heading when unclamped. The spawn position is `physics/weapon_pose.hpp`'s
///   `muzzlePoint(state, aim_direction)` -- the held weapon box's own muzzle, the SAME point for
///   every pellet of a multi-pellet weapon (see below), offset from the capsule center by the
///   suit's own muzzle mount. The LAUNCH direction is then re-derived as `normalize(aim_target -
///   spawn_position)` -- NOT `aim_direction` itself -- so the shot's trajectory actually passes
///   through the crosshair target despite leaving from the offset muzzle rather than the eye
///   line; it falls back to `aim_direction` only when `aim_target` is degenerate relative to the
///   spawn position -- see `k_degenerate_aim_from_spawn_mm`'s own doc comment for the exact
///   epsilon and its measure. Launch velocity along that direction is added on top of the ego's
///   own. Sets the returned state's damage_percent from
///   damagePercent(currentWeapon(state)); for `pellet_index > 0`, rotates the
///   corrected launch direction by weapon_table.hpp's k_shotgun_pattern[pellet_index] (a
///   trig-free right/up mix) before deriving the launch velocity ONLY -- the spawn position
///   stays at the unrotated `aim_direction`'s muzzle for every pellet, since they are one
///   weapon's one box, not six separate muzzles. pellet_index == 0 is the unrotated centre shot,
///   what every weapon but the shotgun ever passes. Stamps the returned state's `owner_team` from
///   `state.team_id` (the firer's own team at spawn, carried forward unchanged by every later
///   stepProjectile call -- see ProjectileState::owner_team's own comment). Also sets the returned
///   state's `weapon` to
///   `currentWeapon(state)` (what `resolveProjectileCollisions` later reads `flat_hit_damage`
///   off) and, for a `k_grenade`-kind row (the thumper and every grenade launcher),
///   `chassis`/`payload`: `k_impact`/`k_impulse` for the thumper specifically, `k_bouncy`/
///   `k_impulse` for every other `k_grenade`-kind row (a grenade launcher round) --
///   PLAN-night1-launcher-kinetic: every fired grenade round is kinetic (the table's own row
///   already carries the halved damage_percent/cooldown; the spawned Explosion's impulse and the
///   forced-flag-drop rule both key off `weapon != weapon::k_default_arm_throw` to treat this as
///   FIRED, not thrown -- see the weapon's `weapon::Explosion::push` and `FlagDropKind`,
///   events.hpp) -- neither chassis nor payload is ever configurable from the loadout screen,
///   unlike the arm's own grenade (see spawnThrownProjectile). Called by runPhysicsThread/stepWorld
///   exactly when
///   PlayerState::fire_requested_this_tick is set by step(), once per
///   weapon::describe(currentWeapon(state)).firing.pellets.
/// \pre pellet_index < weapon::describe(currentWeapon(state)).firing.pellets.
template <SuitEntityType Suit>
ProjectileState spawnFiredProjectile(PlayerState const& state, PlayerInputState const& input,
                                     Suit const& suit, MovementConstraint const& constraint,
                                     std::size_t pellet_index = 0);

/// \brief Builds the ProjectileState a thrown arm item becomes.
/// \detail Identical aim derivation (including the spawn-position-relative launch direction
///   correction -- see spawnFiredProjectile's own doc comment) and velocity inheritance as
///   spawnFiredProjectile, but firing through weapon_table.hpp's weapon::describe(an arm throwable)
///   (fire cooldown/launch speed) and projectileKindFor(state.arm_item) instead of
///   currentWeapon(state)
///   -- so the arm never touches the hand weapon's own firing properties. The spawn origin also
///   differs: it is `physics/weapon_pose.hpp`'s `throwOrigin(state, aim_direction)` -- the
///   eye-frame top-right offset, suit-scaled the same way the hand/shoulder muzzles are -- rather
///   than spawnFiredProjectile's held-box muzzle, since the arm has no held box to leave from; the
///   launch direction is still re-derived from THAT throw origin toward `aim_target`, the same
///   correction as the hand path. Stamps the returned state's `owner_team` from `state.team_id`,
///   same as spawnFiredProjectile. Sets
///   the returned state's `weapon` to an arm throwable (`weapon::isArmThrowable`) (never
///   `currentWeapon(state)`) and, for a `k_grenade` item, `chassis`/`payload` copied straight from
///   `state.grenade` (the player's own loadout-chosen grenade, unlike spawnFiredProjectile's two
///   fixed chassis/payload pairs) -- a `k_impulse` payload additionally halves the arm's own
///   `damage_percent` BEFORE it is stored on the returned state, so both the direct-hit damage
///   (`resolveProjectileCollisions`) and, later, the splash damage
///   (`damagePercent(an arm throwable)` is never read again after spawn) see the
///   already-halved value; every other item/payload combination -- including a `k_shock` grenade,
///   whose own damage rule (`resolveProjectileCollisions`/`applyExplosionForce`) reads
///   `PlayerState::energy` instead of this field -- leaves it unscaled. Called by stepWorld
///   exactly when PlayerState::throw_requested_this_tick is set.
template <SuitEntityType Suit>
ProjectileState spawnThrownProjectile(PlayerState const& state, PlayerInputState const& input,
                                      Suit const& suit, MovementConstraint const& constraint);

}  // namespace unbound
