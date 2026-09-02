#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/suit.hpp"

namespace unbound {

// The 5 equippable weapons -- numbers sourced from "csvs/unbound -
// numbers - weapons.csv"'s "small" (s-slot) variants where available.
// The CSV gives no cooldown/launch-speed numbers beyond qualitative
// rate-of-fire tags -- every such value below is an invented,
// clearly-flagged assumption, tune later.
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
    // The suit's arm as a second, independent launcher (PLAN-arm-weapon) --
    // never carried in hand, never selected by weapon-switch/cycle. Kept as a
    // WeaponType (rather than a second taxonomy) so it reuses firingPropertiesForWeapon/
    // projectileKindForWeapon/fired_weapon's existing lookup path.
    k_arm_throw,
};

inline constexpr std::size_t k_weapon_type_count = 6;
/// \brief Number of weapons a player can hold in hand (cycle / slot keys); k_arm_throw is not one
/// of
///   them.
inline constexpr std::size_t k_hand_weapon_count = 5;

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
// it doesn't matter which skin is equipped. Fires TestBall (unlimited
// cooldown, 130 m/s).
class Melee : public WeaponEntity<Melee> {
   public:
    static constexpr WeaponType weaponType() { return WeaponType::k_melee; }
    static constexpr std::string_view name() { return "Melee"; }
    static constexpr SlotCategory slotCategory() { return SlotCategory::k_melee; }
    static constexpr NanosecondI64 fireCooldown() { return k_fire_cooldown; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_test_ball; }

   private:
    static constexpr double k_launch_speed_mm_per_second = 130'000.0;  // 130 m/s
    static constexpr NanosecondI64 k_fire_cooldown = 0 * ns;           // unlimited
};

// Hold-to-fire, very fast, small spinup-free chaingun -- fires
// ChaingunRound (projectile.hpp).
class Chaingun : public WeaponEntity<Chaingun> {
   public:
    static constexpr WeaponType weaponType() { return WeaponType::k_chaingun; }
    static constexpr std::string_view name() { return "Chaingun"; }
    static constexpr SlotCategory slotCategory() { return SlotCategory::k_sidearm; }
    static constexpr NanosecondI64 fireCooldown() { return k_fire_cooldown; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_chaingun_round; }

   private:
    static constexpr double k_launch_speed_mm_per_second = 833'333.33;  // 3000 kph
    static constexpr NanosecondI64 k_fire_cooldown = 66'666'667 * ns;   // ~15 rounds/s ("fast" rof)
};

// Basically a rocket launcher -- fires DiscProjectile (projectile.hpp),
// which explodes on impact.
class DiscLauncher : public WeaponEntity<DiscLauncher> {
   public:
    static constexpr WeaponType weaponType() { return WeaponType::k_disc_launcher; }
    static constexpr std::string_view name() { return "Disc Launcher"; }
    static constexpr SlotCategory slotCategory() { return SlotCategory::k_small; }
    static constexpr NanosecondI64 fireCooldown() { return k_fire_cooldown; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_disc; }

   private:
    static constexpr double k_launch_speed_mm_per_second = 138'888.89;  // 500 kph
    static constexpr NanosecondI64 k_fire_cooldown =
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
    static constexpr NanosecondI64 fireCooldown() { return k_fire_cooldown; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_grenade; }

   private:
    static constexpr double k_launch_speed_mm_per_second = 69'444.44;  // 250 kph
    static constexpr NanosecondI64 k_fire_cooldown =
        666'666'667 * ns;  // ~1.5 shots/s, same as disc
                           // ("medium" rof for both)
};

// Heavy-armor-only, large-slot artillery piece -- fires MortarShell
// (projectile.hpp), a heavier/slower/huger cousin of GrenadeProjectile.
// Muzzle velocity hand-tuned below GrenadeLauncher's; cooldown invented
// as slower than grenade's ("slow-" rof vs "medium") since nothing more
// specific is given -- tune later.
class Mortar : public WeaponEntity<Mortar> {
   public:
    static constexpr WeaponType weaponType() { return WeaponType::k_mortar; }
    static constexpr std::string_view name() { return "Mortar"; }
    static constexpr SlotCategory slotCategory() { return SlotCategory::k_large; }
    static constexpr NanosecondI64 fireCooldown() { return k_fire_cooldown; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_mortar; }

   private:
    // Slower than GrenadeLauncher's 250 kph -- a heavier shell lobbed
    // less briskly.
    static constexpr double k_launch_speed_mm_per_second = 55'555.56;  // 200 kph
    static constexpr NanosecondI64 k_fire_cooldown =
        1'500'000'000 * ns;  // ~0.67 shots/s ("slow-" rof)
};

/// \brief The suit's arm as a launcher: what a thrown grenade leaves the arm with. Never
///   `current_weapon` -- excluded from `k_weapon_cycle_order` and never selected by step()'s
///   weapon-switch (PLAN-arm-weapon); reused only through the same firingPropertiesForWeapon /
///   projectileKindForWeapon lookup the hand weapons go through.
class ArmThrow : public WeaponEntity<ArmThrow> {
   public:
    static constexpr WeaponType weaponType() { return WeaponType::k_arm_throw; }
    static constexpr std::string_view name() { return "Arm"; }
    // The CSV files the arm under "melee" rate-of-fire, and every suit
    // already satisfies a k_melee slot -- so the arm needs no slot of its
    // own to be available on every suit.
    static constexpr SlotCategory slotCategory() { return SlotCategory::k_melee; }
    static constexpr NanosecondI64 fireCooldown() { return k_fire_cooldown; }
    static constexpr double launchSpeedMmPerSecond() { return k_launch_speed_mm_per_second; }
    static constexpr ProjectileKind projectileKind() { return ProjectileKind::k_grenade; }

   private:
    // 60% of GrenadeLauncher's 250 kph -- "less force" than the launcher per
    // the backlog, hand-tuned by playtest.
    static constexpr double k_launch_speed_mm_per_second = 41'666.67;  // 150 kph
    // Slower than GrenadeLauncher's 0.67s "medium" rof -- the arm is filed
    // under "melee" rof in the CSV, read as slower than a launcher;
    // hand-tuned by playtest.
    static constexpr NanosecondI64 k_fire_cooldown = 1'000'000'000 * ns;  // 1s
};

/// \brief The projectile body an arm item becomes when thrown.
[[nodiscard]] constexpr ProjectileKind projectileKindFor(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return ProjectileKind::k_grenade;
    }
    return ProjectileKind::k_grenade;
}

// HUD/debug text and the loadout/firing-control runtime lookups -- a
// switch over WeaponType rather than a template parameter, mirroring
// projectile.hpp's ProjectileKind lookups, since both the physics thread
// (firing/weapon-switch validation in step()) and the HUD need these.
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
        case WeaponType::k_arm_throw:
            return ArmThrow::name();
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
        case WeaponType::k_arm_throw:
            return ArmThrow::slotCategory();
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
        case WeaponType::k_arm_throw:
            return ArmThrow::projectileKind();
    }
    return Melee::projectileKind();
}

// What main.cpp's fire-input handling and step()'s firing/cooldown-reset
// logic need (cooldown gating, aim velocity) -- not needed by
// stepProjectile's per-tick math, hence a separate lookup rather than
// folding into ProjectilePhysicsProperties (projectile.hpp).
struct WeaponFiringProperties {
    NanosecondI64 fire_cooldown = 0 * ns;
    double launch_speed_mm_per_second = 0.0;
};
inline WeaponFiringProperties firingPropertiesForWeapon(WeaponType weapon_type) {
    switch (weapon_type) {
        case WeaponType::k_melee:
            return {Melee::fireCooldown(), Melee::launchSpeedMmPerSecond()};
        case WeaponType::k_chaingun:
            return {Chaingun::fireCooldown(), Chaingun::launchSpeedMmPerSecond()};
        case WeaponType::k_disc_launcher:
            return {DiscLauncher::fireCooldown(), DiscLauncher::launchSpeedMmPerSecond()};
        case WeaponType::k_grenade_launcher:
            return {GrenadeLauncher::fireCooldown(), GrenadeLauncher::launchSpeedMmPerSecond()};
        case WeaponType::k_mortar:
            return {Mortar::fireCooldown(), Mortar::launchSpeedMmPerSecond()};
        case WeaponType::k_arm_throw:
            return {ArmThrow::fireCooldown(), ArmThrow::launchSpeedMmPerSecond()};
    }
    return {Melee::fireCooldown(), Melee::launchSpeedMmPerSecond()};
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

inline constexpr WeaponType k_weapon_cycle_order[k_hand_weapon_count] = {
    WeaponType::k_melee,         WeaponType::k_chaingun,
    WeaponType::k_disc_launcher, WeaponType::k_grenade_launcher,
    WeaponType::k_mortar,
};

inline bool weaponAvailableForSuitRuntime(WeaponType weapon_type, SuitType suit) {
    SlotCategory const required = slotCategoryForWeapon(weapon_type);
    switch (suit) {
        case SuitType::k_light:
            for (SlotCategory s : LightSuit::slots())
                if (slotMeetsCapacity(required, s)) return true;
            return false;
        case SuitType::k_medium:
            for (SlotCategory s : MediumSuit::slots())
                if (slotMeetsCapacity(required, s)) return true;
            return false;
        case SuitType::k_heavy:
            for (SlotCategory s : HeavySuit::slots())
                if (slotMeetsCapacity(required, s)) return true;
            return false;
    }
    return false;
}

inline WeaponType nextAvailableWeapon(WeaponType current, SuitType suit, int direction) {
    int idx = 0;
    for (int i = 0; i < static_cast<int>(k_hand_weapon_count); ++i) {
        if (k_weapon_cycle_order[i] == current) {
            idx = i;
            break;
        }
    }
    for (int step = 1; step < static_cast<int>(k_hand_weapon_count); ++step) {
        int const n = static_cast<int>(k_hand_weapon_count);
        int const next = ((idx + direction * step) % n + n) % n;
        if (weaponAvailableForSuitRuntime(k_weapon_cycle_order[next], suit))
            return k_weapon_cycle_order[next];
    }
    return current;
}

}  // namespace unbound
