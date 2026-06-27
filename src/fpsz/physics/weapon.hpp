#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/slot.hpp"
#include "src/fpsz/physics/suit.hpp"

namespace fpsz {

// The 5 equippable weapons -- numbers sourced from "csvs/unbound -
// numbers - weapons.csv"'s "small" (s-slot) variants where available
// (matches using Light as the starting point for the suit refactor too).
// The CSV gives no cooldown/launch-speed numbers beyond qualitative
// rate-of-fire tags -- every value below is an invented, clearly-flagged
// assumption, tune later, same spirit as the suit refactor's
// radius-proportional-to-height assumption.
//
// Each weapon fires a common projectile (see projectile.hpp's
// ProjectileEntity/ProjectileKind) -- a weapon owns *how often* and *how
// fast*, the projectile owns *what flies and what it does on impact*.
enum class WeaponType {
    k_melee,
    k_chaingun,
    k_disc_launcher,
    k_grenade_launcher,
    k_mortar,
};

inline constexpr std::size_t k_weapon_type_count = 5;

// CRTP base for Chaingun/DiscLauncher/GrenadeLauncher -- a marker, not a
// PhysicsEntity (a weapon isn't itself a dynamic body in the simulation;
// it's an inventory item that fires one). No shared formula to hoist
// today (unlike SuitEntity's thrust/friction derivations), but exists so
// WeaponEntityType has something to anchor to, same CRTP+concept pairing
// convention as every other *Entity in this module.
template <typename Derived>
class WeaponEntity {};

template <typename T>
concept WeaponEntityType = std::derived_from<T, WeaponEntity<T>>;

// Placeholder melee weapon -- "all kinds of the usual (sword, axe,
// mace,...) ... all identical stats" per the design doc, i.e. mechanically
// it doesn't matter which skin is equipped. Fires the original TestBall,
// now exclusively as *this* weapon's projectile rather than a standalone
// test fixture -- reuses TestBall's historical firing numbers (unlimited
// cooldown, 130 m/s) since they were always really this weapon's, not the
// projectile's.
class Melee : public WeaponEntity<Melee> {
   public:
    static constexpr WeaponType weaponType() { return WeaponType::k_melee; }
    static constexpr std::string_view name() { return "Melee"; }
    static constexpr SlotCategory slotCategory() { return SlotCategory::k_melee; }
    static constexpr NanosecondI64 fireCooldownNs() { return k_fire_cooldown_ns; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_test_ball; }

   private:
    static constexpr double k_launch_speed_mm_per_second = 130'000.0;  // 130 m/s
    static constexpr NanosecondI64 k_fire_cooldown_ns = 0 * ns;  // unlimited -- the original test
                                                                 // weapon, predates rate limiting
};

// Hold-to-fire, very fast, small spinup-free chaingun -- fires
// ChaingunRound (projectile.hpp).
class Chaingun : public WeaponEntity<Chaingun> {
   public:
    static constexpr WeaponType weaponType() { return WeaponType::k_chaingun; }
    static constexpr std::string_view name() { return "Chaingun"; }
    static constexpr SlotCategory slotCategory() { return SlotCategory::k_sidearm; }
    static constexpr NanosecondI64 fireCooldownNs() { return k_fire_cooldown_ns; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_chaingun_round; }

   private:
    static constexpr double k_launch_speed_mm_per_second = 833'333.33;  // 3000 kph
    static constexpr NanosecondI64 k_fire_cooldown_ns =
        66'666'667 * ns;  // ~15 rounds/s ("fast" rof)
};

// Basically a rocket launcher -- fires DiscProjectile (projectile.hpp),
// which explodes on impact.
class DiscLauncher : public WeaponEntity<DiscLauncher> {
   public:
    static constexpr WeaponType weaponType() { return WeaponType::k_disc_launcher; }
    static constexpr std::string_view name() { return "Disc Launcher"; }
    static constexpr SlotCategory slotCategory() { return SlotCategory::k_small; }
    static constexpr NanosecondI64 fireCooldownNs() { return k_fire_cooldown_ns; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_disc; }

   private:
    static constexpr double k_launch_speed_mm_per_second = 138'888.89;  // 500 kph
    static constexpr NanosecondI64 k_fire_cooldown_ns =
        666'666'667 * ns;  // ~1.5 shots/s ("medium" rof)
};

// Slow, high-arcing -- fires GrenadeProjectile (projectile.hpp), which
// bounces for a while before its next impact (or proximity to the ego,
// or a hard fuse) detonates it.
class GrenadeLauncher : public WeaponEntity<GrenadeLauncher> {
   public:
    static constexpr WeaponType weaponType() { return WeaponType::k_grenade_launcher; }
    static constexpr std::string_view name() { return "Grenade Launcher"; }
    static constexpr SlotCategory slotCategory() { return SlotCategory::k_medium; }
    static constexpr NanosecondI64 fireCooldownNs() { return k_fire_cooldown_ns; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_grenade; }

   private:
    static constexpr double k_launch_speed_mm_per_second = 69'444.44;  // 250 kph
    static constexpr NanosecondI64 k_fire_cooldown_ns =
        666'666'667 * ns;  // ~1.5 shots/s, same as disc
                           // ("medium" rof for both)
};

// Heavy-armor-only, large-slot artillery piece -- fires MortarShell
// (projectile.hpp), a heavier/slower/huger cousin of GrenadeProjectile.
// Same 250 kph muzzle velocity as GrenadeLauncher per the CSV; cooldown
// invented as slower than grenade's ("slow-" rof vs "medium") since
// nothing more specific is given -- tune later.
class Mortar : public WeaponEntity<Mortar> {
   public:
    static constexpr WeaponType weaponType() { return WeaponType::k_mortar; }
    static constexpr std::string_view name() { return "Mortar"; }
    static constexpr SlotCategory slotCategory() { return SlotCategory::k_large; }
    static constexpr NanosecondI64 fireCooldownNs() { return k_fire_cooldown_ns; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_mortar; }

   private:
    // Slower than GrenadeLauncher's 250 kph, per a later tuning pass --
    // a heavier shell lobbed less briskly.
    static constexpr double k_launch_speed_mm_per_second = 55'555.56;  // 200 kph
    static constexpr NanosecondI64 k_fire_cooldown_ns =
        1'500'000'000 * ns;  // ~0.67 shots/s ("slow-" rof)
};

// HUD/debug text and the loadout/firing-control runtime lookups -- a
// switch over WeaponType rather than a template parameter, mirroring
// projectile.hpp's ProjectileKind lookups, since both the physics thread
// (firing/weapon-switch validation in step()) and the HUD now need these,
// not just one app-layer call site.
inline std::string_view weaponName(WeaponType weapon_type) {
    switch (weapon_type) {
        case WeaponType::k_melee:
            return Melee::name();
        case WeaponType::k_chaingun:
            return Chaingun::name();
        case WeaponType::k_disc_launcher:
            return DiscLauncher::name();
        case WeaponType::k_grenade_launcher:
            return GrenadeLauncher::name();
        case WeaponType::k_mortar:
            return Mortar::name();
    }
    return Melee::name();
}

inline SlotCategory slotCategoryForWeapon(WeaponType weapon_type) {
    switch (weapon_type) {
        case WeaponType::k_melee:
            return Melee::slotCategory();
        case WeaponType::k_chaingun:
            return Chaingun::slotCategory();
        case WeaponType::k_disc_launcher:
            return DiscLauncher::slotCategory();
        case WeaponType::k_grenade_launcher:
            return GrenadeLauncher::slotCategory();
        case WeaponType::k_mortar:
            return Mortar::slotCategory();
    }
    return Melee::slotCategory();
}

inline ProjectileKind projectileKindForWeapon(WeaponType weapon_type) {
    switch (weapon_type) {
        case WeaponType::k_melee:
            return Melee::projectileKind();
        case WeaponType::k_chaingun:
            return Chaingun::projectileKind();
        case WeaponType::k_disc_launcher:
            return DiscLauncher::projectileKind();
        case WeaponType::k_grenade_launcher:
            return GrenadeLauncher::projectileKind();
        case WeaponType::k_mortar:
            return Mortar::projectileKind();
    }
    return Melee::projectileKind();
}

// What main.cpp's fire-input handling and step()'s firing/cooldown-reset
// logic need (cooldown gating, aim velocity) -- not needed by
// stepProjectile's per-tick math, hence a separate lookup rather than
// folding into ProjectilePhysicsProperties (projectile.hpp).
struct WeaponFiringProperties {
    NanosecondI64 fire_cooldown_ns = 0 * ns;
    double launch_speed_mm_per_second = 0.0;
};
inline WeaponFiringProperties firingPropertiesForWeapon(WeaponType weapon_type) {
    switch (weapon_type) {
        case WeaponType::k_melee:
            return {Melee::fireCooldownNs(), Melee::launchSpeedMmPerSecond()};
        case WeaponType::k_chaingun:
            return {Chaingun::fireCooldownNs(), Chaingun::launchSpeedMmPerSecond()};
        case WeaponType::k_disc_launcher:
            return {DiscLauncher::fireCooldownNs(), DiscLauncher::launchSpeedMmPerSecond()};
        case WeaponType::k_grenade_launcher:
            return {GrenadeLauncher::fireCooldownNs(), GrenadeLauncher::launchSpeedMmPerSecond()};
        case WeaponType::k_mortar:
            return {Mortar::fireCooldownNs(), Mortar::launchSpeedMmPerSecond()};
    }
    return {Melee::fireCooldownNs(), Melee::launchSpeedMmPerSecond()};
}

// True iff `suit` has some slot whose capacity covers the weapon's own
// slotCategory() -- see slot.hpp's slotMeetsCapacity. Templated on Suit
// (not a runtime SuitType) since this is called from step(), which is
// already templated on the concrete suit; a runtime-SuitType caller (the
// HUD) gets its own small local switch, same "dispatch at call sites"
// precedent as capsuleForSuitType.
template <SuitEntityType Suit>
constexpr bool weaponAvailableForSuit(WeaponType weapon_type) {
    SlotCategory const required = slotCategoryForWeapon(weapon_type);
    for (SlotCategory available : Suit::slots()) {
        if (slotMeetsCapacity(required, available)) return true;
    }
    return false;
}

}  // namespace fpsz
