#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/projectile_kind.hpp"

namespace unbound {

// DATA, not algorithm: every ProjectileKind's physics/yield numbers as one
// constexpr table row each, with no dependency on the entity classes
// (TestBall/ChaingunRound/DiscProjectile/GrenadeProjectile/MortarShell,
// projectile.hpp) or the step/collision kernel that operate over them. Split
// out so a neutral consumer that only ever *reads* these two lookups --
// audio's explosion timbre, the render layer's ball radius/trail geometry --
// depends on physics:types alone instead of physics:sim (previously the only
// definition of these two functions lived in projectile.cpp, :sim's object
// code, which pulled the whole simulation kernel into every such consumer's
// link for two data reads). projectile.hpp's entity classes remain the one
// place each kind's own numbers are authored; the rows below are copied
// verbatim from them and projectile.hpp's stepProjectile/
// resolveProjectileCollisions read the same two functions this header
// defines, so there is exactly one source of truth per kind.

/// \brief What stepProjectile/resolveProjectileCollisions need for every element of a
///   heterogeneous std::vector<ProjectileState> (which can hold a live mix of all ProjectileKinds
///   at once), uniformly, every tick.
struct ProjectilePhysicsProperties {
    MilliMeterF64 radius_mm = 0.0 * mm;
    KilogramF64 mass = 0.0 * kg;
    double restitution = 0.0;
    PerMilliMeterF64 air_drag_coeff = 0.0 / mm;
    // Discs self-propel on a flat trajectory (the one kind that ignores
    // gravity); everything else drops ballistically.
    bool affected_by_gravity = true;
};

/// \brief The ProjectileEntity-level (as opposed to PhysicsEntity-level) data: lifetime backstop,
///   terrain bounce-vs-despawn behavior, and explosion yield.
/// \detail `has_explosion` is false for k_test_ball/k_chaingun_round/k_rail_slug/k_shuriken/k_bolt
///   (silent despawn, no blast).
struct ProjectileYieldProperties {
    NanosecondI64 lifetime = 0 * ns;
    bool bounces_on_impact = false;
    bool has_explosion = false;
    MilliMeterF64 explosion_radius_mm = 0.0 * mm;
    MomentumF64 explosion_peak_impulse = 0.0 * kg * mm / s;
    double explosion_peak_damage = 0.0;  // hitpoints, see ProjectileEntity::explosionPeakDamage()
};

namespace detail {

// Row order mirrors ProjectileKind's declaration order (projectile_kind.hpp):
// k_test_ball, k_chaingun_round, k_disc, k_grenade, k_mortar, k_rail_slug, k_shuriken, k_bolt,
// k_bolt_ex.
inline constexpr std::array<ProjectilePhysicsProperties, k_projectile_kind_count>
    k_projectile_physics_properties{{
        {150.0 * mm, 5.0 * kg, 0.9, 2e-7 / mm, true},     // k_test_ball
        {60.0 * mm, 0.15 * kg, 0.0, 5e-8 / mm, true},     // k_chaingun_round -- PLAN-chaingun-
                                                          // mass-mortar-unique, 0.25kg -> 0.15kg
        {160.0 * mm, 6.0 * kg, 0.0, 1e-8 / mm, false},    // k_disc
        {70.0 * mm, 1.2 * kg, 0.5, 1e-6 / mm, true},      // k_grenade
        {150.0 * mm, 10.0 * kg, 0.2, 4.5e-6 / mm, true},  // k_mortar
        // rail_slug (PLAN-arm-alternatives): a 40mm, 0.1kg slug, no gravity/drag ("nigh-hitscan").
        {40.0 * mm, 0.1 * kg, 0.0, 0.0 / mm, false},  // k_rail_slug
        // shuriken (PLAN-shuriken-launcher): 140mm/4kg, no gravity, "perfect aerodynamic" drag --
        // the disc's own 1e-8/mm.
        {140.0 * mm, 4.0 * kg, 0.0, 1e-8 / mm, false},  // k_shuriken
        // bolt / bolt_ex (PLAN-impaler): a 40mm, 0.3kg arrow, no bounce, gravity true (CSV
        // "arced"), drag 2e-8/mm (CSV "highly-aerodynamic": between the disc's 1e-8 and the
        // chaingun round's 5e-8). Both kinds share the same physical body.
        {40.0 * mm, 0.3 * kg, 0.0, 2e-8 / mm, true},  // k_bolt
        {40.0 * mm, 0.3 * kg, 0.0, 2e-8 / mm, true},  // k_bolt_ex
    }};

// Explosion radii are +50% over the original 3000/4000/6000mm (disc/grenade/mortar) per
// PLAN-weapons-balance -- see projectile.hpp's DiscProjectile/GrenadeProjectile/MortarShell for
// the same numbers' own derivation comments.
inline constexpr std::array<ProjectileYieldProperties, k_projectile_kind_count>
    k_projectile_yield_properties{{
        {3'000'000'000 * ns, true, false, 0.0 * mm, 0.0 * kg * mm / s, 0.0},   // k_test_ball
        {1'500'000'000 * ns, false, false, 0.0 * mm, 0.0 * kg * mm / s, 0.0},  // k_chaingun_round
        {5'000'000'000 * ns, false, true, 4'500.0 * mm, 4'000'000.0 * kg * mm / s,
         500.0},  // k_disc
        {3'000'000'000 * ns, true, true, 6'000.0 * mm, 800'000.0 * kg * mm / s,
         300.0},  // k_grenade
        {21'000'000'000 * ns, true, true, 12'000.0 * mm, 12'000'000.0 * kg * mm / s,
         1200.0},  // k_mortar
        // rail_slug: 100ms lifetime (draft: 500m range at 5000 m/s), never bounces, no explosion.
        {100'000'000 * ns, false, false, 0.0 * mm, 0.0 * kg * mm / s, 0.0},  // k_rail_slug
        // shuriken (PLAN-shuriken-launcher): "shatters after 5[s] travel time" -- lifetime only,
        // never bounces, no splash (all damage is on the direct hit).
        {5'000'000'000 * ns, false, false, 0.0 * mm, 0.0 * kg * mm / s, 0.0},  // k_shuriken
        // bolt (PLAN-impaler): 4s lifetime, never bounces, no splash (all damage is on the direct
        // hit, like the shuriken).
        {4'000'000'000 * ns, false, false, 0.0 * mm, 0.0 * kg * mm / s, 0.0},  // k_bolt
        // bolt_ex (PLAN-impaler): same 4s lifetime, never bounces, a small splash (two-thirds of
        // the disc's 4500mm) on top of its own smaller direct-hit damage.
        {4'000'000'000 * ns, false, true, 3000.0 * mm, 500'000.0 * kg * mm / s,
         400.0},  // k_bolt_ex
    }};

}  // namespace detail

/// \brief The physical body of each ProjectileKind (radius, mass, drag, bounce...), one constexpr
///   table row per kind.
[[nodiscard]] constexpr ProjectilePhysicsProperties const& physicsPropertiesForProjectile(
    ProjectileKind kind) {
    return detail::k_projectile_physics_properties[static_cast<std::size_t>(kind)];
}

/// \brief The yield of each ProjectileKind (explosion radius, peak damage, fuse...), one
///   constexpr table row per kind.
[[nodiscard]] constexpr ProjectileYieldProperties const& yieldPropertiesForProjectile(
    ProjectileKind kind) {
    return detail::k_projectile_yield_properties[static_cast<std::size_t>(kind)];
}

/// \brief Whether `kind` is drawn and reconstructed as a beam (one straight muzzle-to-end
///   segment) rather than a chain of discrete samples: true only for the railgun's near-hitscan
///   slug, `k_rail_slug`; false for every other `ProjectileKind`.
/// \detail The one place this kind list is spelled out (PLAN-rail-beam-visibility) -- both
///   `render/visuals.hpp`'s `isBeamTrailProjectile` (drawing) and
///   `client/remote_projectile_reconstructor.cpp` (a remote beam round's own linger past its
///   despawn) forward to this instead of restating the switch.
[[nodiscard]] constexpr bool isBeamProjectile(ProjectileKind kind) {
    return kind == ProjectileKind::k_rail_slug;
}

}  // namespace unbound
