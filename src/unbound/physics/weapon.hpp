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
///   `k_weapon`/`k_grapple` never reach this either -- `stepWorld` branches on `arm_item` before
///   ever calling this (`k_weapon` fires as an ordinary hand weapon through the fire path, not the
///   throw path; `k_grapple`'s cast is its own function, `grappleCast`) -- the `k_grenade` return
///   for them is likewise unread, documented rather than left undefined. `k_flag` never reaches
///   this either -- `stepWorld`'s throw loop branches on `k_flag` before any projectile spawn
///   (`launchFlag`, physics/flag_step.hpp) -- unread, documented like `k_weapon`.
[[nodiscard]] constexpr ProjectileKind projectileKindFor(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return ProjectileKind::k_grenade;
        case ArmItem::k_protector_turret:
            return ProjectileKind::k_grenade;
        case ArmItem::k_weapon:
            return ProjectileKind::k_grenade;
        case ArmItem::k_grapple:
            return ProjectileKind::k_grenade;
        case ArmItem::k_flag:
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
        case ArmItem::k_weapon:
            return "Arm weapon";
        case ArmItem::k_grapple:
            return "Grapple";
        case ArmItem::k_flag:
            return "Flag";
    }
    return "Grenade";
}

/// \brief How many of `item` a `suit` carries when full: `grenadeCountForSuit(suit)` for
///   `k_grenade` (3/4/5), 1 for `k_protector_turret` (CSV: a deployable takes every grenade
///   slot), `grenadeCountForSuit(suit)` for `k_weapon`/`k_grapple` too (draft: railgun/grapple
///   carry "3/4/5" shots, the same pouch-sized ladder as grenades), 1 for `k_flag` (a carrier holds
///   exactly one flag).
[[nodiscard]] constexpr std::uint8_t armCapacity(SuitType suit, ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return grenadeCountForSuit(suit);
        case ArmItem::k_protector_turret:
            return 1;
        case ArmItem::k_weapon:
            return grenadeCountForSuit(suit);
        case ArmItem::k_grapple:
            return grenadeCountForSuit(suit);
        case ArmItem::k_flag:
            return 1;
    }
    return grenadeCountForSuit(suit);
}

/// \brief The refill time of one `item`: `k_grenade_reload_ns` (10 s) for a grenade,
///   `k_protector_reload_ns` (50 s) for the protector, `k_railgun_reload_ns` (30 s) for the arm
///   weapon's pouch, `k_grapple_reload_ns` (30 s) for the grapple's pouch, `k_grenade_reload_ns`
///   for `k_flag` (unread: `armCapacity`/`grenades_ready` are both 1 for the whole time the arm
///   holds the flag, so the refill rule never fires -- documented rather than left undefined).
[[nodiscard]] constexpr NanosecondI64 armReloadNs(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return k_grenade_reload_ns;
        case ArmItem::k_protector_turret:
            return k_protector_reload_ns;
        case ArmItem::k_weapon:
            return k_railgun_reload_ns;
        case ArmItem::k_grapple:
            return k_grapple_reload_ns;
        case ArmItem::k_flag:
            return k_grenade_reload_ns;
    }
    return k_grenade_reload_ns;
}

/// \brief Spin-up before the arm launches `item`: `k_arm_spinup_ns` (0.5s) for a grenade, the
///   protector, or the flag (CSV "throw the flag like a grenade"), 0 for the grapple (fires on
///   release, no spin-up -- draft) and for `k_weapon` (never spun up -- the arm weapon fires
///   through the ordinary hand-weapon fire path, not `stepArm`, so this value is unread for it,
///   documented rather than left undefined).
[[nodiscard]] constexpr NanosecondI64 armSpinupNs(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
        case ArmItem::k_protector_turret:
        case ArmItem::k_flag:
            return k_arm_spinup_ns;
        case ArmItem::k_grapple:
        case ArmItem::k_weapon:
            return 0 * ns;
    }
    return k_arm_spinup_ns;
}

/// \brief The arm's own reload after launching `item`: `weaponSpec(k_arm_throw).fire_cooldown`
///   for a grenade, the protector, or the flag, `k_grapple_fire_cooldown_ns` (1.5s, draft "as
///   railgun") for the grapple, 0 for `k_weapon` (the arm weapon reloads through
///   `PlayerState::slot_cooldown_remaining[k_arm]` like any other weapon slot, not this value --
///   unread for it, documented rather than left undefined).
[[nodiscard]] constexpr NanosecondI64 armFireCooldownNs(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
        case ArmItem::k_protector_turret:
        case ArmItem::k_flag:
            return weaponSpec(WeaponType::k_arm_throw).fire_cooldown;
        case ArmItem::k_grapple:
            return k_grapple_fire_cooldown_ns;
        case ArmItem::k_weapon:
            return 0 * ns;
    }
    return weaponSpec(WeaponType::k_arm_throw).fire_cooldown;
}

/// \brief Whether launching `item` is driven by the throw key (`PlayerInputState::throw_held`)
///   through `stepArm`: false for `k_weapon` (F instead selects `InventorySlot::k_arm`, and fire
///   fires it through the ordinary weapon-slot path), true for every other item (grenade,
///   protector, grapple, flag).
[[nodiscard]] constexpr bool armUsesThrowKey(ArmItem item) { return item != ArmItem::k_weapon; }

/// \brief True when a launch of `item` with `grenade` PLACES a deployable (protector, or a
///   grenade with `chassis == k_ground_mine`) instead of throwing a projectile; always false for
///   `k_flag` (`grenade` is the carrier's own stowed loadout field, unrelated to the flag --
///   `stepWorld`'s throw loop branches on `k_flag` before this is ever consulted, so this is
///   belt-and-braces).
[[nodiscard]] constexpr bool armPlaces(ArmItem item, GrenadeSpec grenade) {
    if (item == ArmItem::k_protector_turret) return true;
    if (item == ArmItem::k_flag) return false;
    return grenade.chassis == GrenadeChassis::k_ground_mine;
}

/// \brief True when `item`/`grenade` is a mine loadout: `item == k_grenade` and `grenade.chassis`
///   is `k_mine` (settles mid-air/on contact) or `k_ground_mine` (placed directly) -- either way
///   the grenade pouch's items become `DeployableKind::k_mine` deployables that outlive their own
///   throw (2026-09-07 developer finding), unlike every other chassis. Always false for `k_flag`
///   (falls out of the `item == k_grenade` guard).
[[nodiscard]] constexpr bool armCarriesMines(ArmItem item, GrenadeSpec grenade) {
    return item == ArmItem::k_grenade && (grenade.chassis == GrenadeChassis::k_mine ||
                                          grenade.chassis == GrenadeChassis::k_ground_mine);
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
///   (`weaponCategoryFitsInventoryCategory`), AND -- PLAN-arm-alternatives -- `t` is not an
///   `arm_only` row (the railgun) outside `s == InventorySlot::k_arm`. `k_arm_throw` never fits
///   any slot -- it is never carried in hand. For `s == InventorySlot::k_arm` specifically this
///   reduces to: `k_none`, the railgun (`arm_only`, category fits by construction), or any row
///   whose own category is `k_sidearm` or `k_small` (the arm slot's own capacity, `categoryOfSlot`
///   -- so a pistol or a chaingun S also fit there, a chaingun M/L or anything larger does not).
[[nodiscard]] constexpr bool weaponFitsSlot(WeaponType t, SuitType suit, InventorySlot s) {
    if (!suitHasSlot(suit, s)) return false;
    if (t == WeaponType::k_none) return true;
    if (t == WeaponType::k_arm_throw) return false;
    if (weaponSpec(t).arm_only && s != InventorySlot::k_arm) return false;
    return weaponCategoryFitsInventoryCategory(weaponSpec(t).slot, categoryOfSlot(s));
}

}  // namespace unbound
