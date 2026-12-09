/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/game/loadout.hpp"

// What the loadout screen (and the browser panel's own JSON mirror) show
// per loadout row: the suit's own numbers, the capacity pip rows, each slot's weapon
// readout and the arm's own line/warning -- every number read straight from the game's own tables
// (unbound/common/suit/suits.hpp, the unbound/common/weapon tables, and unbound/game's loadout.hpp,
// arm.hpp, arm_item.hpp, flag.hpp, shield.hpp, shock.hpp, weapon_rating.hpp and weapon_ttk.hpp),
// never duplicated here (GUIDELINES.md). Pure, renderer-free leaf over //unbound/common and
// //unbound/game.
namespace unbound {
inline namespace game {

/// \brief One weapon's readout, every number from `weapon::describe`, the rating leaf
///   (unbound/game/weapon_rating.hpp) and the output model (unbound/game/weapon_ttk.hpp), for a
///   screen or a JSON endpoint to show without re-deriving any of it.
struct WeaponStats {
    weapon::WeaponType type = weapon::WeaponType::k_none;
    std::string_view name;  ///< `weapon::describe(type).display_name`.
    weapon::WeaponCategoryType category =
        weapon::WeaponCategoryType::k_melee;  ///< `weapon::describe(type).category`.
    weapon::DamageProfile profile =
        weapon::DamageProfile::k_explosive;  ///< `weapon::describe(type).firing.profile`.
    double dps = 0.0;         ///< `sustainedDps(type)`; 0 for a row the model does not cover.
    double splash_dps = 0.0;  ///< `sustainedSplashDps(type)`; 0 for a row without a blast.
    /// `hitsToKill(k_railgun, suit)` in `k_suits` order for `k_railgun`, all 0 for every other row.
    std::array<std::int32_t, suit::k_suits.size()> hits_to_kill{};
    /// `armReloadNs(ArmItem::k_weapon)` in seconds for `k_railgun`, 0 for every other row.
    double pouch_refill_s = 0.0;
    double shot_damage = 0.0;   ///< `nominalShotDamage(type)`.
    double knockback_ns = 0.0;  ///< `nominalShotImpulse(type)` in N·s (kg·m/s).
    /// `weapon::describe(type).firing.pellets * 1e9 / fire_cooldown_ns`, 0 when `fire_cooldown ==
    /// 0`. The burst-interval rate, NOT `sustainedDps`'s own reload-inclusive rate for a magazine
    /// weapon.
    double shots_per_second = 0.0;
    double muzzle_speed_kph = 0.0;  ///< `launch_speed_mm_per_second * 3.6 / 1000`.
    /// `yieldPropertiesForWeapon(weapon::projectile(type)).explosion_radius_mm / 1000`, 0 when
    /// that kind has no explosion.
    double splash_radius_m = 0.0;
    std::uint8_t magazine = 0;       ///< `magazineRounds(type)`; 0 = no magazine.
    double magazine_reload_s = 0.0;  ///< `magazine_reload` in seconds; 0 while `magazine == 0`.
    bool arm_only = false;           ///< `weapon::isArmOnly(type)`.
};

/// \brief The pip count of a capacity row or a weapon of `category`: sidearm 1, small 2, medium 3,
///   large 4, melee 0. Pure.
[[nodiscard]] constexpr std::uint8_t capacityPipCount(weapon::WeaponCategoryType category) {
    switch (category) {
        case weapon::WeaponCategoryType::k_side_arm:
            return 1;
        case weapon::WeaponCategoryType::k_small:
            return 2;
        case weapon::WeaponCategoryType::k_medium:
            return 3;
        case weapon::WeaponCategoryType::k_large:
            return 4;
        case weapon::WeaponCategoryType::k_melee:
        default:
            return 0;
    }
}

/// \brief One of the suit's capacity slots with the weapon (if any) the pip view assigns to it.
struct CapacityPipRow {
    weapon::WeaponCategoryType category =
        weapon::WeaponCategoryType::k_side_arm;  ///< The row's own class.
    std::uint8_t pips = 0;                       ///< `capacityPipCount(category)`.
    std::uint8_t filled = 0;  ///< `capacityPipCount` of the occupant's class; 0 when free.
    std::optional<InventorySlot> position;  ///< The occupant's `k_weapon_n`; `nullopt` when free.
};

/// \brief `loadout`'s capacity as pip rows: one row per unit of
///   `suit::describe(loadout.suit).capacity`, in sidearm/small/medium/large order (a class with
///   capacity 0 has no row), each carrying the weapon the pip view assigns to it.
/// \detail The carried weapons are those in `k_weapon_1..4` that are neither `k_none` nor
///   melee-category. Taken in order of class descending (large first), ties by position
///   ascending, each takes the smallest-class row that is still free and whose class is at least
///   its own. For every loadout `capacityHolds` accepts, every carried weapon gets a row; a weapon
///   left without one (a loadout `capacityHolds` rejects) is simply absent from the result. Each
///   position appears at most once; `filled <= pips` on every row. The melee and arm slots are
///   never counted. Pure.
/// \pre `loadout.weapons`' entries are valid `weapon::WeaponType`s; `loadout.suit` is a valid
///   suit (`< suit::SuitType::k_count`, see suit::describe).
[[nodiscard]] std::vector<CapacityPipRow> capacityPipRows(Loadout const& loadout);

/// \brief One display line for `chassis`: "<Name>: <what it does>" -- "Impact: ...",
///   "Bouncy: ...", "Sticky: ...", "Mine: ...", "Ground mine: ...". Behaviour only, no timing
///   numbers. Pure.
/// \pre `chassis` is one of `armThrowBehaviors()` (unbound/game/loadout.hpp).
[[nodiscard]] std::string grenadeChassisDescription(weapon::ImpactBehavior chassis);

/// \brief One display line for `payload`: "Explosive: ...", "Impulse: ...", "Shock: ...",
///   "Rubber: ...". The shock line carries `k_shock_damage_percent_of_energy` and `k_overcharge_ns`
///   (unbound/game/shock.hpp), never literals. Pure.
/// \detail The shock line is exactly "Shock: damage equal to <pct> % of the target's current
///   energy; overcharges it for <s> s (no energy regen, arm disabled); a direct hit drops a
///   carried flag." with <pct> = `k_shock_damage_percent_of_energy` as a decimal integer and <s> =
///   `k_overcharge_ns` in seconds with one decimal, a whole number without ".0" (the form of
///   `meleeStatLines`' seconds); "<pct> %" and "<s> s" are joined by a plain space.
///   The rubber line is exactly "Rubber: no damage or push; for <T> s every surface within
///   its splash that faces the burst returns a bounce at full speed and deals no landing damage."
///   with <T> = `k_rubber_patch_lifetime_ns` (unbound/game/rubber_patch.hpp) in seconds formatted
///   like `formatSecondsTrimmed` (one decimal, a whole number without ".0").
/// \pre `payload` is one of `armThrowPayloads()` (unbound/game/loadout.hpp).
[[nodiscard]] std::string grenadePayloadDescription(weapon::PayloadType payload);

/// \brief The numeric line of the arm grenade `w = weapon::armThrowWeapon(chassis, payload)`:
///   "Blast <hp> hp, knockback <n> N·s, splash <r> m" with `hp = llround(blastCentreHitpoints(w))`,
///   `n` = its `weapon::Explosion::peak_impulse` in N·s rounded to an integer, `r` = its radius
///   in m printed with one decimal ("%.1f"); for a `k_shock` payload "<hp> hp" reads
///   "<hp> hp + shock". "N·s" is spelled with U+00B7. Each number is joined to its unit by a
///   non-breaking space (U+00A0, UTF-8 "\xC2\xA0") instead of the plain space shown above
///   ("<hp>", "<n>" and "<r>" before "hp", "N·s" and "m"), so a word-wrapping renderer never
///   splits a number from its unit; every other separator is a plain space. A `k_rubber` payload,
///   which deals no damage or push, gives instead "Patch radius <r> m, lasts <T> s" with `r` as
///   above and `T` = `k_rubber_patch_lifetime_ns` (unbound/game/rubber_patch.hpp) in seconds with
///   one decimal, a whole number without ".0", both numbers joined to their units by U+00A0.
///   Pure.
/// \pre `chassis` is one of `armThrowBehaviors()` and `payload` one of `armThrowPayloads()`
///   (game/loadout.hpp); every such pair has a throwable with a `weapon::Explosion`.
[[nodiscard]] std::string grenadeBlastLine(weapon::ImpactBehavior chassis,
                                           weapon::PayloadType payload);

/// \brief One loadout's full readout: the suit's own numbers, the capacity pip rows,
///   every slot's weapon readout and the arm's own line/warning.
struct LoadoutStats {
    std::string_view suit_name;  ///< `suit::displayName(loadout.suit)`.
    double mass_kg = 0.0;
    int armor_max = 0;
    /// The shield pool: `k_shield_max_hitpoints` (unbound/game/shield.hpp) -- the same for every
    /// suit, unlike armor/energy/mass.
    int shield_max = 0;
    int energy_max = 0;
    int energy_regen_per_s = 0;
    int thruster_count = 0;
    int dash_energy_cost = 0;
    std::uint8_t weapon_slot_count = 0;  ///< `suit::weaponPositionCount(loadout.suit)`.
    /// `capacityPipRows(loadout)`.
    std::vector<CapacityPipRow> capacity_rows;
    /// Indexed by `InventorySlot`, same as `Loadout::weapons`. `nullopt` for a slot whose weapon
    /// never spawns a projectile (`weapon::describe(w).firing.pellets == 0`): an empty (`k_none`)
    /// slot, and the melee slot's own fixed `k_sword` occupant -- `weaponStats`' own precondition
    /// needs `pellets > 0`. Every other slot (including `k_arm` when it holds a firing weapon) is
    /// `weaponStats(loadout.weapons[i])`.
    std::array<std::optional<WeaponStats>, k_inventory_slot_count> weapons;
    std::uint8_t arm_capacity = 0;  ///< `armCapacity(loadout.suit, armItem(loadout))`.
    /// Always starts with "Arm: " (one labelled shape for every
    /// loadout-eligible arm item), then, per `arm_item`: "<count> x Protector turret" for the
    /// protector; "<count> x Marker turret" for the marker; "<count> shots (middle dot) Railgun"
    /// for `k_weapon` with the railgun; the weapon's own name for `k_weapon` with any other arm
    /// weapon; "<count> x Grapple" for the grapple; otherwise "<count> x <chassis> <payload>" with
    /// the chassis/payload tokens' first letters upper-cased and each '_' spelled as a space,
    /// e.g. "Arm: 3 x Bouncy Explosive", "Arm: 3 x Ground mine Explosive".
    std::string arm_line;
    bool arm_can_handle_flag = false;  ///< `armCanHandleFlag(armItem(loadout))`.
};

/// \brief `loadout`'s stats readout, read from the suit table (`suit::describe`),
///   `weapon::k_weapons`, `unbound/game/weapon_rating.hpp`, `unbound/game/loadout.hpp`'s arm
///   throwables,
///   `unbound/game/arm.hpp`'s `armCapacity` and `unbound/game/flag.hpp`'s `armCanHandleFlag` only.
/// \detail `suit_name`/`mass_kg`/`armor_max`/`energy_max`/`energy_regen_per_s`/`thruster_count`/
///   `dash_energy_cost` are `suit::describe(loadout.suit)`'s `display_name`/`mass` (in kg)/`armor`/
///   `energy`/`energy_regen_per_second`/`thruster_count`/`dash_energy_cost`; `shield_max` is the
///   flat `k_shield_max_hitpoints`; `weapon_slot_count` is
///   `suit::weaponPositionCount(loadout.suit)`. `capacity_rows` is `capacityPipRows(loadout)`.
///   `weapons[i]` is `weaponStats(loadout.weapons[i])` unless that slot's weapon has `pellets ==
///   0`, in which case it is `nullopt` (see `LoadoutStats::weapons`' own doc). This covers
///   `InventorySlot::k_arm`'s own entry too, e.g. the railgun's full readout, even though the
///   railgun is exempt from the rating rule itself (`ratingApplies`). `arm_capacity` is
///   `armCapacity(loadout.suit, armItem(loadout))`; `arm_line` is per `arm_item` as documented on
///   the struct field itself; `arm_can_handle_flag` is `armCanHandleFlag(armItem(loadout))`. Pure.
/// \pre `loadout.suit` is a valid suit (`< suit::SuitType::k_count`, see suit::describe).
/// \todo ISSUE 26-09-27-03 Comments and Doxygen name old physics paths of moved headers
[[nodiscard]] LoadoutStats loadoutStats(Loadout const& loadout);

/// \brief `t`'s readout (the `WeaponStats` row documented above), read straight off
/// `weapon::describe`, `unbound/game/weapon_rating.hpp`, `unbound/game/weapon_ttk.hpp`,
///   `unbound/game/arm.hpp` and `unbound/common/weapon/projectile_properties.hpp`.
/// \detail `dps` is `sustainedDps(t)` and `splash_dps` is `sustainedSplashDps(t)`, so both are 0
///   for a row outside `isSlotDamageRow`, the railgun and thrown grenades included.
///   `hits_to_kill` and `pouch_refill_s` are set for `k_railgun` only. `knockback_ns` is
///   `nominalShotImpulse(t)` in kg·m/s. Pure.
/// \pre `t` is a valid `weapon::WeaponType` (`static_cast<std::size_t>(t) <
/// toUnderlying(weapon::WeaponType::k_count)`) whose
///   `weapon::describe(t).firing.pellets > 0` (every row but `k_sword`/`k_none`).
[[nodiscard]] WeaponStats weaponStats(weapon::WeaponType t);

/// \brief The fixed warning shown when the loadout's arm cannot carry or return the flag.
inline constexpr std::string_view k_arm_flag_warning =
    "You cannot carry or return the flag without the utility arm.";

/// \brief The melee slot's own descriptive lines for weapon `t`, for every melee weapon: the
///   display name (`weapon::describe(t).display_name`), then "per hit <meleeHitArmorDamage(t)>
///   (armor)", then "knockback <n> N·s" with `n` = `meleeOf(t).hit_impulse` in N·s rounded to
///   an integer ("N·s" spelled with U+00B7). A shock weapon (`meleeIsShock(t)`) then adds
///   "Energy cost <meleeOf(t).energy_cost>" and "Hit: <percent> % of target energy, overcharge
///   <seconds> s" with `<percent>` = `k_shock_damage_percent_of_energy` and `<seconds>` =
///   `k_overcharge_ns` in seconds (both `unbound/game/shock.hpp`). So the blade gives 3 lines
///   and the shock baton 5; every number is read off those functions and
///   constants, never a literal. The speed lance (`k_speed_lance`) gives instead: the display name,
///   "per hit <b> + speed² (armor)" with `<b>` = `k_speed_lance_base_hitpoints` ("²" spelled
///   U+00B2), the knockback line as above, and "one-shot <l> / <m> / <h> km/h" with each value
///   `speedLanceOneShotSpeed(suit)` in km/h rounded to an integer for light, medium, heavy, so four
///   lines. The buckler (`k_buckler`) gives its name, the block cost, the drain and the setup, four
///   lines, every number read off `game/buckler.hpp`: the display name, "frontal block
///   <k_buckler_energy_per_hitpoint> energy per hp", "drain <k_buckler_drain_per_second> energy/s,
///   no regen" and "setup <s> s" with `<s>` = `k_buckler_setup` in seconds, formatted like the
///   shock line's seconds. Pure.
/// \pre `t`'s own catalogue slot category is `weapon::WeaponCategoryType::k_melee`.
/// \todo ISSUE 26-09-20-08 Loadout stat text, labels and card wording
[[nodiscard]] std::vector<std::string> meleeStatLines(weapon::WeaponType t);

}  // namespace game
}  // namespace unbound
