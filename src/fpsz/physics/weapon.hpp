#pragma once

#include <cstdint>

#include "src/fpsz/physics/entity.hpp"

namespace fpsz {

// Weapons beyond the original test ball -- numbers sourced from
// "csvs/unbound - numbers - weapons.csv"'s "small" (s-slot) variants,
// since Light's weapon-slot loadout is "cc/sa/s" only (matches using
// Light as the starting point for the suit refactor too). The CSV gives
// no projectile mass/radius/drag/restitution/explosion numbers, only
// muzzle velocity and qualitative rate-of-fire/splash-size tags -- every
// such value below is an invented, clearly-flagged assumption, tune
// later, same spirit as the suit refactor's radius-proportional-to-
// height assumption.
//
// k_test_ball is kept as a real, constructible kind (existing tests
// depend on TestBall directly) but is not part of the default 1/2/3
// playable loadout, which maps to the 3 real weapons only.
enum class WeaponType {
    k_test_ball,
    k_chaingun,
    k_disc_launcher,
    k_grenade_launcher,
};

// Hold-to-fire, very fast, dies silently on any impact (no bounce, no
// explosion) -- "yellow tracer" rounds. Mass/radius revised up from an
// initial smaller guess: the CSV tags this payload "large projectile"
// (same size class as pistol/shotgun rounds, not a tiny bullet), and a
// much smaller/lighter round would both render as a near-invisible dot
// and imply a physically absurd density relative to TestBall's existing
// 150mm/5kg scale.
class ChaingunRound : public PhysicsEntity<ChaingunRound> {
   public:
    static WeaponType weaponType() { return WeaponType::k_chaingun; }
    double massKg() const { return k_mass_kg; }
    double airDragCoeff() const { return k_air_drag_coeff; }
    CollisionVolume collisionVolume() const { return {k_radius_mm, 0.0}; }
    double restitution() const { return k_restitution; }
    std::int64_t lifetimeNs() const { return k_lifetime_ns; }
    double launchSpeedMmPerSecond() const { return k_launch_speed_mm_per_second; }
    std::int64_t fireCooldownNs() const { return k_fire_cooldown_ns; }

   private:
    static constexpr double k_mass_kg = 1.0;
    static constexpr double k_radius_mm = 60.0;
    // Unused in practice -- chaingun rounds despawn on any impact and
    // never bounce -- but defined for API completeness/symmetry with the
    // other weapons' restitution() rather than needing a sentinel.
    static constexpr double k_restitution = 0.0;
    static constexpr std::int64_t k_lifetime_ns = 1'500'000'000;        // fallback backstop only --
                                                                        // impact-despawn is primary
    static constexpr double k_launch_speed_mm_per_second = 833'333.33;  // 3000 kph
    static constexpr double k_air_drag_coeff = 5e-8;
    static constexpr std::int64_t k_fire_cooldown_ns = 66'666'667;  // ~15 rounds/s ("fast" rof)
};

// Basically a rocket launcher: explodes on impact (ground/wall/ego),
// "perfect aerodynamic" payload -> very low drag.
class DiscProjectile : public PhysicsEntity<DiscProjectile> {
   public:
    static WeaponType weaponType() { return WeaponType::k_disc_launcher; }
    double massKg() const { return k_mass_kg; }
    double airDragCoeff() const { return k_air_drag_coeff; }
    CollisionVolume collisionVolume() const { return {k_radius_mm, 0.0}; }
    double restitution() const { return k_restitution; }
    std::int64_t lifetimeNs() const { return k_lifetime_ns; }
    double launchSpeedMmPerSecond() const { return k_launch_speed_mm_per_second; }
    std::int64_t fireCooldownNs() const { return k_fire_cooldown_ns; }
    double explosionRadiusMm() const { return k_explosion_radius_mm; }
    double explosionPeakImpulse() const { return k_explosion_peak_impulse; }

   private:
    static constexpr double k_mass_kg = 6.0;
    static constexpr double k_radius_mm = 130.0;
    static constexpr double k_restitution = 0.0;  // unused -- explodes on first impact
    static constexpr std::int64_t k_lifetime_ns = 5'000'000'000;        // fallback backstop only
    static constexpr double k_launch_speed_mm_per_second = 138'888.89;  // 500 kph
    static constexpr double k_air_drag_coeff = 1e-8;                    // "perfect aerodynamic"
    static constexpr std::int64_t k_fire_cooldown_ns = 666'666'667;  // ~1.5 shots/s ("medium" rof)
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
};

// Slow, high-arcing, bouncy spheres. Bounces normally off ground/walls
// for the first bounceWindowNs; after that, the *next* ground/wall
// impact detonates instead of bouncing. A hard fuseNs timer detonates
// regardless even with no impact at all. Proximity to the ego detonates
// early too, *independent* of bounceWindowNs (see
// resolveProjectileCollisions's doc comment for why this naturally
// covers "direct hit on the ego" as well, at any age, without a
// separate code path).
class GrenadeProjectile : public PhysicsEntity<GrenadeProjectile> {
   public:
    static WeaponType weaponType() { return WeaponType::k_grenade_launcher; }
    double massKg() const { return k_mass_kg; }
    double airDragCoeff() const { return k_air_drag_coeff; }
    CollisionVolume collisionVolume() const { return {k_radius_mm, 0.0}; }
    double restitution() const { return k_restitution; }
    std::int64_t lifetimeNs() const { return k_lifetime_ns; }
    double launchSpeedMmPerSecond() const { return k_launch_speed_mm_per_second; }
    std::int64_t fireCooldownNs() const { return k_fire_cooldown_ns; }
    double explosionRadiusMm() const { return k_explosion_radius_mm; }
    double explosionPeakImpulse() const { return k_explosion_peak_impulse; }
    std::int64_t bounceWindowNs() const { return k_bounce_window_ns; }
    std::int64_t fuseNs() const { return k_fuse_ns; }
    double proximityRadiusMm() const { return k_proximity_radius_mm; }

   private:
    static constexpr double k_mass_kg = 1.2;
    static constexpr double k_radius_mm = 70.0;
    static constexpr double k_restitution = 0.5;  // duller bounce than TestBall's 0.9
    // Superseded in practice by the 2s hard fuse -- kept for API
    // completeness/the isProjectileExpired backstop pattern.
    static constexpr std::int64_t k_lifetime_ns = 2'000'000'000;
    static constexpr double k_launch_speed_mm_per_second = 69'444.44;  // 250 kph
    static constexpr double k_air_drag_coeff = 1e-6;  // "non-aerodynamic", higher than TestBall
    static constexpr std::int64_t k_fire_cooldown_ns = 666'666'667;  // ~1.5 shots/s, same as disc
                                                                     // ("medium" rof for both)
    // "large" splash -- wider but softer than the disc's: ~8 m/s at
    // distance 0 on a Light suit, reaching twice as far outward.
    static constexpr double k_explosion_radius_mm = 4000.0;
    static constexpr double k_explosion_peak_impulse = 800'000.0;
    static constexpr std::int64_t k_bounce_window_ns = 1'000'000'000;  // 1s
    static constexpr std::int64_t k_fuse_ns = 2'000'000'000;           // 2s
    static constexpr double k_proximity_radius_mm = 500.0;
};

// What stepProjectile/resolveProjectileCollisions need for every element
// of a heterogeneous std::vector<ProjectileState> (which can hold a live
// mix of all WeaponTypes at once), uniformly, every tick -- a switch
// over WeaponType rather than a template parameter, since a single
// compile-time type can't describe a runtime-mixed collection. Mirrors
// collisionVolumeForSuit's pattern (suit.hpp), just invoked once per
// projectile per tick instead of once per tick total.
struct ProjectilePhysicsProperties {
    double radius_mm = 0.0;
    double mass_kg = 0.0;
    double restitution = 0.0;
    double air_drag_coeff = 0.0;
};
ProjectilePhysicsProperties physicsPropertiesForWeapon(WeaponType weapon_type);

// What main.cpp's fire-input handling needs (cooldown gating, aim
// velocity, the lifetime backstop) -- not needed by stepProjectile's
// per-tick math, hence a separate lookup rather than folding into
// ProjectilePhysicsProperties above.
struct WeaponFiringProperties {
    std::int64_t fire_cooldown_ns = 0;
    double launch_speed_mm_per_second = 0.0;
    std::int64_t lifetime_ns = 0;
};
WeaponFiringProperties firingPropertiesForWeapon(WeaponType weapon_type);

// Whether/how this weapon's projectiles explode on a despawn-triggering
// impact. has_explosion is false for k_test_ball/k_chaingun (silent
// despawn, no blast).
struct WeaponExplosionProperties {
    bool has_explosion = false;
    double explosion_radius_mm = 0.0;
    double explosion_peak_impulse = 0.0;  // engine units: kg*mm/s, see explosion.hpp
};
WeaponExplosionProperties explosionPropertiesForWeapon(WeaponType weapon_type);

// Grenade-only fuse timing -- not one-value-per-kind like the structs
// above (every other weapon has no use for it at all), so this isn't
// folded into a WeaponType switch; it's read directly from inside the
// k_grenade_launcher branch of stepProjectile/resolveProjectileCollisions.
struct GrenadeFuseProperties {
    std::int64_t bounce_window_ns = 0;
    std::int64_t fuse_ns = 0;
    double proximity_radius_mm = 0.0;
};
inline GrenadeFuseProperties grenadeFuseProperties() {
    GrenadeProjectile const grenade;
    return {grenade.bounceWindowNs(), grenade.fuseNs(), grenade.proximityRadiusMm()};
}

// HUD/debug text, mirrors suitName (suit.hpp).
inline char const* weaponName(WeaponType weapon_type) {
    switch (weapon_type) {
        case WeaponType::k_test_ball:
            return "Test Ball";
        case WeaponType::k_chaingun:
            return "Chaingun";
        case WeaponType::k_disc_launcher:
            return "Disc Launcher";
        case WeaponType::k_grenade_launcher:
            return "Grenade Launcher";
    }
    return "Test Ball";
}

}  // namespace fpsz
