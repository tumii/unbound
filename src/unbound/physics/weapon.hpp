#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"
#include "unbound/common/weapon/projectiles.hpp"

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
[[nodiscard]] constexpr weapon::ProjectileType projectileKindFor(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return weapon::ProjectileType::k_grenade;
        case ArmItem::k_protector_turret:
            return weapon::ProjectileType::k_grenade;
        case ArmItem::k_weapon:
            return weapon::ProjectileType::k_grenade;
        case ArmItem::k_grapple:
            return weapon::ProjectileType::k_grenade;
        case ArmItem::k_flag:
            return weapon::ProjectileType::k_grenade;
    }
    return weapon::ProjectileType::k_grenade;
}

/// \brief The display name for `item`, for HUD text that names what the arm currently holds --
///   `weapon::describe(weapon::k_default_arm_throw).display_name` ("Arm") names the throw
///   mechanism, not the item, so it is looked up separately here (`ArmItem` carries no catalogue
///   row of its own).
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

/// \brief The arm's own reload after launching `item`: `weapon::describe(an arm
/// throwable).cooldown`
///   for a grenade, the protector, or the flag, `k_grapple_fire_cooldown_ns` (1.5s, draft "as
///   railgun") for the grapple, 0 for `k_weapon` (the arm weapon reloads through
///   `PlayerState::slot_cooldown_remaining[k_arm]` like any other weapon slot, not this value --
///   unread for it, documented rather than left undefined).
[[nodiscard]] constexpr NanosecondI64 armFireCooldownNs(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
        case ArmItem::k_protector_turret:
        case ArmItem::k_flag:
            return weapon::describe(weapon::k_default_arm_throw).cooldown;
        case ArmItem::k_grapple:
            return k_grapple_fire_cooldown_ns;
        case ArmItem::k_weapon:
            return 0 * ns;
    }
    return weapon::describe(weapon::k_default_arm_throw).cooldown;
}

/// \brief Whether launching `item` is driven by the throw key (`PlayerInputState::throw_held`)
///   through `stepArm`: false for `k_weapon` (F instead selects `InventorySlot::k_arm`, and fire
///   fires it through the ordinary weapon-slot path), true for every other item (grenade,
///   protector, grapple, flag).
[[nodiscard]] constexpr bool armUsesThrowKey(ArmItem item) { return item != ArmItem::k_weapon; }

/// \brief True when launching `item` with `arm_weapon` places a deployable instead of throwing:
///   `item == k_protector_turret` (whatever `arm_weapon` is), or `item == k_grenade` with an arm
///   throwable (`weapon::isArmThrowable`) whose behavior is `k_placed` (a ground mine); false for
///   `k_flag` and every other combination (`stepWorld`'s throw loop branches on `k_flag` before
///   this is ever consulted, so that case is belt-and-braces).
[[nodiscard]] constexpr bool armPlaces(ArmItem item, weapon::WeaponType arm_weapon) {
    if (item == ArmItem::k_protector_turret) return true;
    return item == ArmItem::k_grenade && weapon::isArmThrowable(arm_weapon) &&
           weapon::behavior(arm_weapon) == weapon::ImpactBehavior::k_placed;
}

/// \brief True when `item == k_grenade` and `arm_weapon`'s behavior is `k_hover` (a mine that
///   settles mid-air/on contact) or `k_placed` (a ground mine, placed directly) -- either way the
///   pouch's items become `DeployableKind::k_mine` deployables that outlive their own throw
///   (2026-09-07 developer finding), unlike every other throwable. False for every other `item`,
///   `k_flag` included.
[[nodiscard]] constexpr bool armCarriesMines(ArmItem item, weapon::WeaponType arm_weapon) {
    return item == ArmItem::k_grenade &&
           (weapon::behavior(arm_weapon) == weapon::ImpactBehavior::k_hover ||
            weapon::behavior(arm_weapon) == weapon::ImpactBehavior::k_placed);
}

/// \brief What `main.cpp`'s fire-input handling and `step()`'s firing/cooldown-reset logic need
///   (cooldown gating, aim velocity) -- not needed by `stepProjectile`'s per-tick math, hence a
///   separate lookup rather than folding into `weapon::ProjectileDescription` (projectile.hpp).
struct WeaponFiringProperties {
    NanosecondI64 fire_cooldown = 0 * ns;
    double launch_speed_mm_per_second = 0.0;
};

/// \brief `weapon_type`'s cooldown and muzzle speed, read from the catalogue.
[[nodiscard]] inline WeaponFiringProperties firingPropertiesForWeapon(
    weapon::WeaponType weapon_type) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon_type);
    return {spec.cooldown, launchSpeedMmPerSecond(spec.type)};
}

}  // namespace unbound
