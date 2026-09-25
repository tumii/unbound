#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/projectile_kind.hpp"
#include "src/unbound/physics/slot.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/damage_profile.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

using weapon::DamageProfile;
using weapon::WeaponType;

/// \brief Number of `WeaponType` values, `k_none` included (a `Loadout` slot rides it on the
///   wire) -- the range check every wire decoder of a `WeaponType` byte rejects at or past.
inline constexpr std::size_t k_weapon_type_count = toUnderlying(WeaponType::k_count);

/// \brief Whether `t` is thrown or placed by the arm (a grenade or mine, any behavior x payload)
///   -- what the former single an arm throwable (`isArmThrowable`) row stood for.
[[nodiscard]] constexpr bool isArmThrowable(WeaponType t) {
    weapon::WeaponDescription const& d = weapon::describe(t);
    return d.category == weapon::WeaponCategoryType::k_arm &&
           (d.projectile == weapon::ProjectileType::k_grenade ||
            d.projectile == weapon::ProjectileType::k_mine);
}

/// \brief Whether `t` is an arm item rather than a weapon for an inventory slot (a throwable,
///   the grapple, the protector): never a loadout slot's contents, never a weapon-select target.
///   The railgun is arm-only too, but it is a slot weapon (`InventorySlot::k_arm`).
[[nodiscard]] constexpr bool isArmItemWeapon(WeaponType t) {
    return weapon::category(t) == weapon::WeaponCategoryType::k_arm && t != WeaponType::k_railgun;
}

/// \brief Whether `t` fits only `InventorySlot::k_arm` (the railgun): an arm-category weapon that
///   is no arm item.
[[nodiscard]] constexpr bool isArmOnly(WeaponType t) {
    return weapon::category(t) == weapon::WeaponCategoryType::k_arm && !isArmItemWeapon(t);
}

/// \brief The body `t` fires (`weapon::projectile`).
[[nodiscard]] constexpr weapon::ProjectileType projectileKindForWeapon(WeaponType t) {
    return weapon::projectile(t);
}

/// \brief `t`'s launch speed in mm/s, as the double the projectile spawn math works in.
[[nodiscard]] constexpr double launchSpeedMmPerSecond(WeaponType t) {
    return static_cast<double>(weapon::describe(t).launch_speed.numerical_value_in(mm / s));
}

/// \brief `t`'s damage scale in percent (`weapon::WeaponDescription::Firing::damage`), as the
///   byte a projectile/deployable state carries.
[[nodiscard]] constexpr std::uint8_t damagePercent(WeaponType t) {
    return static_cast<std::uint8_t>(weapon::describe(t).firing.damage.numerical_value_in(percent));
}

/// \brief Rounds a fresh magazine of `t` holds, 0 for a weapon without magazine.
[[nodiscard]] constexpr std::uint8_t magazineRounds(WeaponType t) {
    weapon::Magazine const* const magazine = extension<weapon::Magazine>(t);
    return magazine != nullptr ? static_cast<std::uint8_t>(magazine->rounds) : 0;
}

/// \brief Time a fully spent magazine of `t` takes to refill, 0 for a weapon without magazine.
[[nodiscard]] constexpr NanosecondI64 magazineReload(WeaponType t) {
    weapon::Magazine const* const magazine = extension<weapon::Magazine>(t);
    return magazine != nullptr ? magazine->reload : NanosecondI64{0 * ns};
}

/// \brief Whether `t` is a magazine weapon -- see `physics/physics_world.hpp`'s `stepMagazine`
///   for the per-tick rule this gates.
[[nodiscard]] constexpr bool hasMagazine(WeaponType t) { return hasExtension<weapon::Magazine>(t); }

/// \brief `t`'s lowercase snake_case config token (`k_disc_launcher_s` -> "disc_launcher_s",
///   `k_none` -> "none"), derived one-to-one from the `WeaponType` enumerator name. What the
///   `loadouts` config domain's suit/weapon-slot fields store on disk and round-trip through
///   (config/game_config_fields.hpp's `EnumField::choices`, filled by
///   app/loadout_config.hpp's `installLoadoutChoices`) -- as opposed to `weapon::describe(t).name`,
///   which is the capitalized text a screen or a form label shows a player.
/// \pre `t` is a valid `WeaponType` (`static_cast<std::size_t>(t) < k_weapon_type_count`).
[[nodiscard]] constexpr std::string_view weaponConfigToken(WeaponType t) { return weapon::name(t); }

/// \brief The inverse of `weaponConfigToken`: the `WeaponType` whose token equals `token`, or
///   `k_none` for any token that names no row (an unrecognized string reads as an empty slot; the
///   literal "none" resolves the same way, since `weaponConfigToken(k_none)` is itself "none" and
///   the row is still in `weapon::k_weapons`).
/// \detail Linear scan over every row of `weapon::k_weapons` -- what the `loadouts` config domain's
///   read side (`app/loadout_config.hpp`'s `loadoutFromConfig`) round-trips a saved token through.
[[nodiscard]] constexpr WeaponType weaponFromConfigToken(std::string_view token) {
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (weaponConfigToken(row.type) == token) return row.type;
    }
    return WeaponType::k_none;
}

/// \brief `t`'s family token: `weaponConfigToken(t)` with a trailing `_s`/`_m`/`_l` size suffix
///   removed (`k_disc_launcher_m` -> "disc_launcher", `k_chaingun_l` -> "chaingun"); every other
///   weapon is its own family (`k_pistol` -> "pistol", an arm throwable (`isArmThrowable`) ->
///   "arm", `k_railgun` -> "railgun"). What a crosshair file's `family:<token>` selector spells.
/// \pre `t` is a valid WeaponType other than `k_none` (`k_none` has no family).
[[nodiscard]] constexpr std::string_view weaponFamilyToken(WeaponType t) {
    return weapon::describe(t).family;
}

/// \brief The inverse of weaponConfigToken: the WeaponType whose config token equals `token`
///   exactly, std::nullopt for any other string. "none" maps to `k_none` (it IS a config token,
///   the loadouts domain stores it); callers that must exclude an empty slot check for it.
[[nodiscard]] constexpr std::optional<WeaponType> weaponTypeFromConfigToken(
    std::string_view token) {
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (weaponConfigToken(row.type) == token) return row.type;
    }
    return std::nullopt;
}

/// \brief One shotgun pellet's aim offset, as mixes of the fire direction's right/up basis
///   (see `spawnFiredProjectile`'s `pellet_index`) -- baked as small `tan`-like fractions rather
///   than an angle, so pellet spawning stays trig-free.
struct ShotgunPelletMix {
    double right_mix = 0.0;
    double up_mix = 0.0;
};

/// \brief The shotgun's fixed 6-pellet spread pattern (an engineering choice, ~2 degree cones):
///   one centred pellet plus five offset around it. Indexed by `spawnFiredProjectile`'s
///   `pellet_index`.
/// \detail Every row's `up_mix` is distinct on purpose: in a clamped (2D) session,
///   `physics_world.cpp`'s `projectOntoSlice` collapses a projectile's velocity onto the slice
///   line, which zeroes exactly the `right_mix` axis (perpendicular to the slice) -- only
///   `up_mix` (vertical) survives. Two rows sharing an `up_mix` would land on the literal same
///   post-projection trajectory in that mode; keeping all six unique means the fan stays visibly
///   six-wide in both movement modes.
inline constexpr std::array<ShotgunPelletMix, 6> k_shotgun_pattern = {{
    {0.000, 0.000},
    {0.030, 0.010},
    {-0.030, -0.010},
    {0.010, 0.030},
    {-0.010, -0.025},
    {0.020, 0.020},
}};

}  // namespace unbound
