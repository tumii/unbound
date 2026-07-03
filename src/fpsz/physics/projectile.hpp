#pragma once

#include <cstdint>
#include <vector>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/core/vec3.hpp"
#include "src/fpsz/physics/entity.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/volume.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// Forward-declared, not included: this header only ever uses PlayerState/
// PlayerInputState by pointer or reference in declarations below (never
// accesses a member), so it doesn't need state.hpp's full definitions --
// and mustn't include it, since state.hpp needs WeaponType (weapon.hpp),
// which needs ProjectileKind (this file), which would otherwise cycle
// back here. The .cpp includes state.hpp directly for the actual member
// access.
struct PlayerState;
struct PlayerInputState;

// The physical body a fired weapon becomes -- numbers sourced from
// "csvs/unbound - numbers - weapons.csv" where it gives one (muzzle
// velocity), and otherwise an invented, clearly-flagged assumption (the
// CSV gives no projectile mass/radius/drag/restitution/explosion numbers,
// only qualitative rate-of-fire/splash-size tags), same spirit as the
// suit refactor's radius-proportional-to-height assumption. Named after
// the body, not the weapon that fires it -- weapon.hpp's Chaingun/
// DiscLauncher/GrenadeLauncher reference these, not the other way around,
// since multiple weapons (e.g. different sizes of the same gun) can fire
// the same physical projectile.
enum class ProjectileKind {
    k_test_ball,
    k_chaingun_round,
    k_disc,
    k_grenade,
    k_mortar,
};

// Number of ProjectileKind values -- the wire-decode range check
// (sync/serialization) rejects any raw byte at/past this.
inline constexpr std::size_t k_projectile_kind_count = 5;

// CRTP base for TestBall/ChaingunRound/DiscProjectile/GrenadeProjectile,
// on top of PhysicsEntity's generic (mass/airDragCoeff/collisionVolume)
// contract. Unlike PhysicsEntity's mandatory forwarders (every Derived
// *must* define those), the members here are optional defaults for a
// plain, inert body -- doesn't bounce, doesn't explode -- that a concrete
// class only overrides (via ordinary name hiding, no virtual dispatch)
// when it actually differs. This is what lets ChaingunRound, for
// instance, simply not mention restitution()/explosion at all instead of
// restating "0.0"/"false" itself.
template <typename Derived>
class ProjectileEntity : public PhysicsEntity<Derived> {
   public:
    static constexpr double restitution() { return 0.0; }
    static constexpr bool bouncesOnImpact() { return false; }
    static constexpr bool hasExplosion() { return false; }
    static constexpr double explosionRadiusMm() { return 0.0; }
    static constexpr double explosionPeakImpulse() { return 0.0; }
    // Peak splash-damage hitpoints at the blast center, falling off with
    // distance (see explosion.hpp) -- separate from, and in addition to,
    // every kind's direct-hit damage (always its own mass(), applied on
    // contact regardless of whether it explodes; see
    // resolveProjectileCollisions). Defaults to 0 for non-exploding kinds.
    static constexpr double explosionPeakDamage() { return 0.0; }
    // lifetime() has deliberately no default -- every projectile needs
    // its own real backstop, so Derived must always define it.
};

// Standard CRTP+concept pairing (entity.hpp's PhysicsEntityType): anything
// that publicly derives from ProjectileEntity<T> -- as every concrete
// projectile does -- satisfies this automatically.
template <typename T>
concept ProjectileEntityType = PhysicsEntityType<T> && std::derived_from<T, ProjectileEntity<T>>;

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
    TickPoint spawn_timestamp = tickFromNanos(0);
    Vec3Point<ExactLength> position;  // mm, the ball's *center*, after this tick
    Vec3Point<ExactLength>
        prev_position;          // mm, its center before this tick -- the other end of this
                                // tick's swept path, for both collision (sweptSphere*Overlap)
                                // and rendering (a continuous capsule between the two, since a
                                // fast ball's position can visibly "jump" tick to tick otherwise)
    Vec3<ExactSpeed> velocity;  // mm/s (typed authoritative state)
    ProjectileKind kind = ProjectileKind::k_test_ball;  // mirrors PlayerState::suit_type --
                                                        // which entity below this element
                                                        // represents, since the vector can
                                                        // hold a live mix of every
                                                        // ProjectileKind at once (fire a
                                                        // chaingun burst, then switch to
                                                        // grenades -- both coexist), unlike
                                                        // the single-typed ego/suit
    bool should_despawn = false;  // set by stepProjectile/resolveProjectileCollisions on a
                                  // despawn-triggering impact (or a grenade's hard fuse);
                                  // read by the tick loop to both erase this entry AND, if
                                  // yieldPropertiesForProjectile(kind).has_explosion,
                                  // spawn an Explosion at its last position
};

// A thrown/fired ball -- the first non-suit dynamic body in the
// simulation, and the first entity to implement PhysicsEntity besides the
// player suits (see suit.hpp). Not part of the default 1/2/3 playable
// loadout (nothing in weapon.hpp wields it) -- kept as a real,
// constructible kind since existing tests depend on it directly.
class TestBall : public ProjectileEntity<TestBall> {
   public:
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_test_ball; }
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
    static constexpr double k_radius_mm = 150.0;  // 30cm diameter
    static constexpr double k_restitution = 0.9;
    static constexpr NanosecondI64 k_lifetime = 3'000'000'000 * ns;  // 3s
    // Smaller, denser, and far less aerodynamically draggy per kg than
    // an armored suit -- a placeholder until projectiles need their own
    // tuning pass.
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 2e-7 / mm;
};

// Hold-to-fire, very fast, dies silently on any impact (no bounce, no
// explosion) -- "yellow tracer" rounds. Mass/radius revised up from an
// initial smaller guess: the CSV tags this payload "large projectile"
// (same size class as pistol/shotgun rounds, not a tiny bullet), and a
// much smaller/lighter round would both render as a near-invisible dot
// and imply a physically absurd density relative to TestBall's existing
// 150mm/5kg scale.
class ChaingunRound : public ProjectileEntity<ChaingunRound> {
   public:
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_chaingun_round; }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr NanosecondI64 lifetime() { return k_lifetime; }

   private:
    // Lowered from an initial 1.0kg per a momentum-correctness tuning
    // pass: at this round's 833 m/s ("3000 kph") muzzle velocity, even
    // 1kg carries more momentum than a 10kg mortar shell's own
    // (much-slower) flight speed -- so a ball-vs-ball hit could fling
    // the mortar around far more than its mass alone would suggest.
    // resolveBodyCollision (collision.cpp) conserves momentum correctly;
    // the fix belongs in this number, not the formula -- restitution
    // can't reduce the effect (it scales the impulse up, not down). 0.25kg
    // is closer to a real tracer round's mass-to-velocity ratio while
    // staying the lightest of the 5 projectile kinds.
    static constexpr KilogramF64 k_mass = 0.25 * kg;
    static constexpr double k_radius_mm = 60.0;
    static constexpr NanosecondI64 k_lifetime = 1'500'000'000 * ns;  // fallback backstop only --
                                                                     // impact-despawn is primary
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 5e-8 / mm;
};

// Basically a rocket launcher: explodes on impact (ground/wall/ego),
// "perfect aerodynamic" payload -> very low drag.
class DiscProjectile : public ProjectileEntity<DiscProjectile> {
   public:
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_disc; }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr NanosecondI64 lifetime() { return k_lifetime; }
    static constexpr bool hasExplosion() { return true; }
    static constexpr double explosionRadiusMm() { return k_explosion_radius_mm; }
    static constexpr double explosionPeakImpulse() { return k_explosion_peak_impulse; }
    static constexpr double explosionPeakDamage() { return k_explosion_peak_damage; }

   private:
    static constexpr KilogramF64 k_mass = 6.0 * kg;
    static constexpr double k_radius_mm = 130.0;
    static constexpr NanosecondI64 k_lifetime = 5'000'000'000 * ns;  // fallback backstop only
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 1e-8 / mm;  // "perfect aerodynamic"
    // ~40 m/s knockback on a 100kg Light suit at distance 0, falling off
    // linearly to 0 at 3m (~20 m/s at half radius) -- see explosion.hpp
    // for the falloff formula. Tuned deliberately high: a self-inflicted
    // ground shot (a "rocket jump", landing well short of distance 0 in
    // practice) must still clearly out-launch a dash
    // (k_shared_dash_impulse_mm_per_second, suit.hpp, ~4.5 m/s) --
    // that's the whole point of the maneuver. See
    // GroundShotKnockbackClearlyExceedsDashImpulse in explosion_test.cc.
    static constexpr double k_explosion_radius_mm = 3000.0;          // "medium" splash
    static constexpr double k_explosion_peak_impulse = 4'000'000.0;  // engine units: kg*mm/s
    static constexpr double k_explosion_peak_damage = 500.0;         // per the user's tuning pass
};

// Safety margin past a fused kind's own fuse() for its lifetime()
// backstop -- see GrenadeProjectile/MortarShell's lifetime() comments.
inline constexpr NanosecondI64 k_fuse_lifetime_margin = 1'000'000'000 * ns;  // 1s

// Slow, high-arcing, bouncy spheres. Bounces normally off ground/walls
// for the first bounceWindow; after that, the *next* ground/wall
// impact detonates instead of bouncing. A hard fuse timer detonates
// regardless even with no impact at all. Proximity to the ego detonates
// early too, *independent* of bounceWindow (see
// resolveProjectileCollisions's doc comment for why this naturally
// covers "direct hit on the ego" as well, at any age, without a
// separate code path).
class GrenadeProjectile : public ProjectileEntity<GrenadeProjectile> {
   public:
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_grenade; }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr double restitution() { return k_restitution; }
    static constexpr bool bouncesOnImpact() { return true; }
    // Derived from fuse() (plus a safety margin), not a separately
    // tracked constant -- the fuse is always what's actually *meant* to
    // detonate this, so isProjectileExpired must never fire first (it
    // did, silently and explosion-lessly, when MortarShell's fuse was
    // tuned past its own then-independent lifetime constant; see that
    // class's history). Deriving it here makes that class of bug
    // impossible to reintroduce by retuning fuse() alone.
    static constexpr NanosecondI64 lifetime() { return fuse() + k_fuse_lifetime_margin; }
    static constexpr bool hasExplosion() { return true; }
    static constexpr double explosionRadiusMm() { return k_explosion_radius_mm; }
    static constexpr double explosionPeakImpulse() { return k_explosion_peak_impulse; }
    static constexpr double explosionPeakDamage() { return k_explosion_peak_damage; }
    // "Time to prime"/impact-behavior timing -- grenade-only, not part of
    // ProjectileEntity's general interface (every other kind has no use
    // for it at all), so it's read directly from inside the
    // ProjectileKind::k_grenade branch of stepProjectile/
    // resolveProjectileCollisions instead of folded into a switch.
    static constexpr NanosecondI64 bounceWindow() { return k_bounce_window; }
    static constexpr NanosecondI64 fuse() { return k_fuse; }
    static constexpr double proximityRadiusMm() { return k_proximity_radius_mm; }

   private:
    static constexpr KilogramF64 k_mass = 1.2 * kg;
    static constexpr double k_radius_mm = 70.0;
    static constexpr double k_restitution = 0.5;  // duller bounce than TestBall's 0.9
    static constexpr PerMilliMeterF64 k_air_drag_coeff =
        1e-6 / mm;  // "non-aerodynamic", higher than TestBall
    // "large" splash -- wider but softer than the disc's: ~8 m/s at
    // distance 0 on a Light suit, reaching twice as far outward.
    static constexpr double k_explosion_radius_mm = 4000.0;
    static constexpr double k_explosion_peak_impulse = 800'000.0;
    static constexpr double k_explosion_peak_damage = 300.0;  // per the user's tuning pass
    static constexpr NanosecondI64 k_bounce_window = 1'000'000'000 * ns;  // 1s
    static constexpr NanosecondI64 k_fuse = 2'000'000'000 * ns;           // 2s
    static constexpr double k_proximity_radius_mm = 500.0;
};

// Heavy-armor-only artillery shell -- modeled directly on
// GrenadeProjectile (the CSV's mortar entry uses the same "explodes on
// impact after min 2s" phrasing), just heavier, duller, and with a far
// huger blast: invented, clearly-flagged assumptions, tune later.
class MortarShell : public ProjectileEntity<MortarShell> {
   public:
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_mortar; }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr Sphere collisionVolume() { return {k_radius_mm}; }
    static constexpr double restitution() { return k_restitution; }
    static constexpr bool bouncesOnImpact() { return true; }
    // Derived from fuse(), same reasoning as GrenadeProjectile's own
    // lifetime() -- this is exactly the bug that motivated that: an
    // independently-tracked lifetime constant silently fell behind after
    // a manual fuse() retune (40s), so isProjectileExpired removed the
    // shell with no explosion at all, well before its fuse ever fired.
    static constexpr NanosecondI64 lifetime() { return fuse() + k_fuse_lifetime_margin; }
    static constexpr bool hasExplosion() { return true; }
    static constexpr double explosionRadiusMm() { return k_explosion_radius_mm; }
    static constexpr double explosionPeakImpulse() { return k_explosion_peak_impulse; }
    static constexpr double explosionPeakDamage() { return k_explosion_peak_damage; }
    // Same "time to prime"/impact-behavior special-casing as
    // GrenadeProjectile -- see its own comment above.
    static constexpr NanosecondI64 bounceWindow() { return k_bounce_window; }
    static constexpr NanosecondI64 fuse() { return k_fuse; }
    static constexpr double proximityRadiusMm() { return k_proximity_radius_mm; }

   private:
    static constexpr KilogramF64 k_mass =
        10.0 * kg;  // a real artillery shell, heavier than a grenade
                    // (bumped further per a later tuning pass)
    static constexpr double k_radius_mm = 150.0;
    static constexpr double k_restitution = 0.2;  // duller bounce than the grenade's 0.5
    static constexpr PerMilliMeterF64 k_air_drag_coeff =
        1.5e-6 / mm;  // "non-aerodynamic", heavier than grenade
    // "HUGE" splash/knockback per the user's spec -- clearly bigger than
    // both DiscProjectile's and GrenadeProjectile's.
    static constexpr double k_explosion_radius_mm = 6000.0;
    static constexpr double k_explosion_peak_impulse = 10'000'000.0;
    static constexpr double k_explosion_peak_damage = 1000.0;  // "huge", per the user's tuning pass
    static constexpr NanosecondI64 k_bounce_window =
        500'000'000 * ns;                                         // 0.5s -- heavier, less bouncy
    static constexpr NanosecondI64 k_fuse = 20'000'000'000 * ns;  // 20s, per a manual tuning pass
    static constexpr double k_proximity_radius_mm = 900.0;        // matches the huge blast
};

// What stepProjectile/resolveProjectileCollisions need for every element
// of a heterogeneous std::vector<ProjectileState> (which can hold a live
// mix of all ProjectileKinds at once), uniformly, every tick -- a switch
// over ProjectileKind rather than a template parameter, since a single
// compile-time type can't describe a runtime-mixed collection, invoked
// once per projectile per tick. Exported from this module (not pushed to
// a call site) because, unlike a runtime SuitType, there's no point where
// the heterogeneous-vector-ness goes away: the physics engine itself
// needs this lookup, not just the application layer.
struct ProjectilePhysicsProperties {
    double radius_mm = 0.0;
    KilogramF64 mass = 0.0 * kg;
    double restitution = 0.0;
    PerMilliMeterF64 air_drag_coeff = 0.0 / mm;
};
ProjectilePhysicsProperties physicsPropertiesForProjectile(ProjectileKind kind);

// The ProjectileEntity-level (as opposed to PhysicsEntity-level) data:
// lifetime backstop, terrain bounce-vs-despawn behavior, and explosion
// yield. has_explosion is false for k_test_ball/k_chaingun_round (silent
// despawn, no blast).
struct ProjectileYieldProperties {
    NanosecondI64 lifetime = 0 * ns;
    bool bounces_on_impact = false;
    bool has_explosion = false;
    double explosion_radius_mm = 0.0;
    double explosion_peak_impulse = 0.0;  // engine units: kg*mm/s, see explosion.hpp
    double explosion_peak_damage = 0.0;   // hitpoints, see ProjectileEntity::explosionPeakDamage()
};
ProjectileYieldProperties yieldPropertiesForProjectile(ProjectileKind kind);

// "Time to prime"/impact-behavior timing -- shared only by grenade and
// mortar (every other kind has no use for it at all), so this isn't
// folded into the general per-kind structs above; it's read directly
// from inside the k_grenade/k_mortar branches of stepProjectile/
// resolveProjectileCollisions instead.
struct FuseProperties {
    NanosecondI64 bounce_window = 0 * ns;
    NanosecondI64 fuse = 0 * ns;
    double proximity_radius_mm = 0.0;
};
inline FuseProperties fuseProperties(ProjectileKind kind) {
    switch (kind) {
        case ProjectileKind::k_grenade: {
            GrenadeProjectile const grenade;
            return {grenade.bounceWindow(), grenade.fuse(), grenade.proximityRadiusMm()};
        }
        case ProjectileKind::k_mortar: {
            MortarShell const mortar;
            return {mortar.bounceWindow(), mortar.fuse(), mortar.proximityRadiusMm()};
        }
        default:
            return {};
    }
}

// Advances one projectile by one physics tick: gravity, air drag, and
// bouncing/despawning off terrain/map edges. Pure function of (prev,
// map, now, slice), like step() for the player -- but unlike step(),
// NOT templated on a compile-time entity type: prev.kind selects which
// entity's properties apply, via a runtime switch
// (physicsPropertiesForProjectile et al.), because a std::vector<
// ProjectileState> can hold a live mix of every ProjectileKind at once
// (fire a chaingun burst, then switch to grenades -- both coexist), so a
// single compile-time template parameter can't describe it the way
// step()'s single Suit parameter can for the always-single-typed ego.
// This is a real trade (a runtime branch table per element per tick
// instead of one monomorphized body per fixed type) made deliberately,
// not virtual/inheritance dispatch (no vtable).
//
// The ball's own ground/wall bounce reuses ResolveImpactVelocity/
// ResolveWallImpact -- the same formulas the suit's landing uses -- just
// parameterized with the projectile's own restitution. Non-bouncing
// kinds (chaingun round, disc, and a grenade past its bounce window) skip
// the bounce formulas entirely on impact and set out.should_despawn
// instead; a grenade's hard fuse also despawns it even with no impact at
// all, mid-air. Doesn't know about other projectiles or the ego; that's
// resolved separately, once per tick, across every body at once -- see
// ResolveProjectileCollisions (also where a grenade's proximity-to-ego
// detonation and the despawn-on-ego-contact decision for the other kinds
// live, since only that function has the ego available).
ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               Slice const& slice = Slice{});

// True once a projectile has outlived its kind's lifetime() -- the
// pure lifetime-based backstop. Every kind's *primary* removal path is
// the impact-driven should_despawn above; this only catches a
// projectile that flew off without ever hitting (or getting close to)
// anything.
bool isProjectileExpired(ProjectileState const& projectile_state, TickPoint now);

// Resolves this tick's ball-vs-ball and ball-vs-ego overlaps: checks
// every pair of projectiles, and every projectile against the ego's
// capsule (suit.collisionVolume()), adjusting velocities
// (ResolveBodyCollision, collision.hpp) and nudging ball positions apart
// wherever they currently overlap -- or, for a non-bouncing kind hitting
// the ego, setting should_despawn instead of bouncing (mirrors
// stepProjectile's terrain-impact handling, but this is the only place
// the ego is available, so it has to happen here for ego contact
// specifically). A grenade past its bounce window additionally detonates
// via a proximity check (distance to the ego capsule <=
// proximityRadiusMm) -- since that radius is comfortably larger than any
// actual ego-contact distance, this naturally covers "the grenade
// directly hit the ego" too, without a separate code path for that case.
//
// The proximity check is gated by the *same* bounceWindow as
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
// `agents` is every dynamic capsule on the field -- the player ego at index
// 0, then the uncontrolled bots (a step toward multiplayer). Each is a
// projectile target; its suit shape/mass is dispatched at runtime from
// `PlayerState::suit_type` (the vector is genuinely mixed-suit, so this is
// no longer templated on one Suit). Each agent sweeps its own capsule from
// `prev_position` to `position` (both set by step() this tick), and each
// projectile likewise carries its own `prev_position` -- both are needed so
// a fast body isn't missed by an end-of-tick-only check (tunneling). NOT
// templated on a Projectile type either: the projectiles vector is
// heterogeneous, each element's radius/mass/restitution looked up via
// physicsPropertiesForProjectile(p.kind).
//
// The self-collision grace (k_owner_collision_grace) is scoped by
// `ProjectileState::owner`: a fresh shot passes through *its firer* for the
// first few ticks but hits any OTHER agent immediately. `now` drives that
// grace and the grenade bounce-window gate. Agents are mutated in place
// (velocity knockback + armor/shield damage via applyDamage).
void resolveProjectileCollisions(std::vector<PlayerState>* agents, TickPoint now,
                                 std::vector<ProjectileState>* projectiles);

// Builds the ProjectileState a just-fired shot becomes: `state` (the
// *post*-step PlayerState, already carrying the resolved `current_weapon`
// and this tick's timestamp/position/velocity) plus `input.aim_target`
// (the fixed-point world-space point the crosshair is on, computed
// main-thread-side from screen/camera -- see input_sampler.hpp) are almost all
// this needs; it derives the aim *direction* itself from
// `aim_target - ego_capsule_center` (the {base, target} pair), so the physics
// thread never touches camera/screen state directly, only this one plain
// world-space point. `slice` is only a degenerate-aim fallback direction (mouse
// exactly on the capsule center), same as step()'s own use of it
// elsewhere. Ports main.cpp's old fire_projectile spawn-position/velocity
// math verbatim (capsule-surface spawn clearance via
// capsuleSurfacePointFromCenter, launch velocity added on top of the
// ego's own). Called by runPhysicsThread exactly when
// PlayerState::fire_requested_this_tick is set by step().
template <SuitEntityType Suit>
ProjectileState spawnFiredProjectile(PlayerState const& state, PlayerInputState const& input,
                                     Suit const& suit, Slice const& slice);

}  // namespace fpsz
