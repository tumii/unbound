#pragma once

#include <cstddef>
#include <string_view>

#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/projectile_kind.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {

/// \brief The projectile body an arm item becomes when thrown.
[[nodiscard]] constexpr ProjectileKind projectileKindFor(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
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
    }
    return "Grenade";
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
