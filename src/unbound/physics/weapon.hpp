#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/projectile_kind.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {

/// \brief The projectile body an arm item becomes when thrown.
/// \detail `k_protector_turret` never actually reaches this: `armPlaces(k_protector_turret, ...)`
///   is always true, so `stepWorld` places it instead of calling `spawnThrownProjectile` at all --
///   the `k_grenade` return here is unread in that case, documented rather than left undefined.
[[nodiscard]] constexpr ProjectileKind projectileKindFor(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return ProjectileKind::k_grenade;
        case ArmItem::k_protector_turret:
            return ProjectileKind::k_grenade;
    }
    return ProjectileKind::k_grenade;
}

/// \brief The display name for `item`, for HUD text that names what the arm currently holds --
///   `weaponSpec(WeaponType::k_arm_throw).name` ("Arm") names the throw mechanism, not the item,
///   so it is looked up separately here (`ArmItem` carries no catalogue row of its own).
[[nodiscard]] constexpr std::string_view armItemName(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return "Grenade";
        case ArmItem::k_protector_turret:
            return "Protector";
    }
    return "Grenade";
}

/// \brief How many of `item` a `suit` carries when full: `grenadeCountForSuit(suit)` for
///   `k_grenade` (3/4/5), 1 for `k_protector_turret` (CSV: a deployable takes every grenade slot).
[[nodiscard]] constexpr std::uint8_t armCapacity(SuitType suit, ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return grenadeCountForSuit(suit);
        case ArmItem::k_protector_turret:
            return 1;
    }
    return grenadeCountForSuit(suit);
}

/// \brief The refill time of one `item`: `k_grenade_reload_ns` (10 s) for a grenade,
///   `k_protector_reload_ns` (50 s) for the protector.
[[nodiscard]] constexpr NanosecondI64 armReloadNs(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return k_grenade_reload_ns;
        case ArmItem::k_protector_turret:
            return k_protector_reload_ns;
    }
    return k_grenade_reload_ns;
}

/// \brief True when a launch of `item` with `grenade` PLACES a deployable (protector, or a
///   grenade with `chassis == k_ground_mine`) instead of throwing a projectile.
[[nodiscard]] constexpr bool armPlaces(ArmItem item, GrenadeSpec grenade) {
    if (item == ArmItem::k_protector_turret) return true;
    return grenade.chassis == GrenadeChassis::k_ground_mine;
}

/// \brief The display name for `weapon_type`, read straight from the catalogue
///   (`weapon_table.hpp`) -- the loadout screen and every HUD text read this, never a duplicated
///   string.
[[nodiscard]] inline std::string_view weaponName(WeaponType weapon_type) {
    return weaponSpec(weapon_type).name;
}

/// \brief The inventory-slot category `weapon_type` needs to be carried in.
[[nodiscard]] inline SlotCategory slotCategoryForWeapon(WeaponType weapon_type) {
    return weaponSpec(weapon_type).slot;
}

/// \brief The physical projectile body `weapon_type` fires.
[[nodiscard]] inline ProjectileKind projectileKindForWeapon(WeaponType weapon_type) {
    return weaponSpec(weapon_type).kind;
}

/// \brief What `main.cpp`'s fire-input handling and `step()`'s firing/cooldown-reset logic need
///   (cooldown gating, aim velocity) -- not needed by `stepProjectile`'s per-tick math, hence a
///   separate lookup rather than folding into `ProjectilePhysicsProperties` (projectile.hpp).
struct WeaponFiringProperties {
    NanosecondI64 fire_cooldown = 0 * ns;
    double launch_speed_mm_per_second = 0.0;
};

/// \brief `weapon_type`'s cooldown and muzzle speed, read from the catalogue.
[[nodiscard]] inline WeaponFiringProperties firingPropertiesForWeapon(WeaponType weapon_type) {
    WeaponSpec const& spec = weaponSpec(weapon_type);
    return {spec.fire_cooldown, spec.launch_speed_mm_per_second};
}

/// \brief Whether `t` may sit in inventory slot `s` of `suit`.
/// \detail True iff `suit` has slot `s` (`suitHasSlot`) and either `t == k_none` (an empty slot is
///   always allowed where the suit has one) or `t`'s own catalogue slot category fits `s`
///   (`weaponCategoryFitsInventoryCategory`). `k_arm_throw` never fits any slot -- it is never
///   carried in hand.
[[nodiscard]] constexpr bool weaponFitsSlot(WeaponType t, SuitType suit, InventorySlot s) {
    if (!suitHasSlot(suit, s)) return false;
    if (t == WeaponType::k_none) return true;
    if (t == WeaponType::k_arm_throw) return false;
    return weaponCategoryFitsInventoryCategory(weaponSpec(t).slot, categoryOfSlot(s));
}

}  // namespace unbound
