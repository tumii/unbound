#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/slot.hpp"

// What the loadout screen (and the browser panel's own JSON mirror, PLAN-loadout-screen-v2) show
// per loadout row: the suit's own numbers, the per-class capacity counters, each slot's weapon
// readout and the arm's own line/warning -- every number read straight from the game's own tables
// (physics/suit.hpp, physics/loadout.hpp, physics/weapon_table.hpp, physics/weapon_rating.hpp,
// physics/projectile_properties.hpp, physics/grenade.hpp, physics/arm_item.hpp, physics/flag.hpp),
// never duplicated here (GUIDELINES.md). Pure, renderer-free leaf.
namespace unbound {

/// \brief One weapon's readout, every number from `weaponSpec` and the rating leaf
///   (physics/weapon_rating.hpp), for a screen or a JSON endpoint to show without re-deriving any
///   of it.
struct WeaponStats {
    WeaponType type = WeaponType::k_none;
    std::string_view name;                               ///< `weaponSpec(type).name`.
    SlotCategory category = SlotCategory::k_melee;       ///< `weaponSpec(type).slot`.
    DamageProfile profile = DamageProfile::k_explosive;  ///< `weaponSpec(type).profile`.
    double dps = 0.0;                                    ///< `nominalDps(type)`.
    double shot_damage = 0.0;                            ///< `nominalShotDamage(type)`.
    /// `weaponSpec(type).pellets * 1e9 / fire_cooldown_ns`, 0 when `fire_cooldown == 0`. The
    /// burst-interval rate, NOT `nominalDps`'s own magazine-cycle-averaged rate for a magazine
    /// weapon (physics/weapon_rating.hpp's `nominalDps` already covers that number separately).
    double shots_per_second = 0.0;
    double muzzle_speed_kph = 0.0;  ///< `launch_speed_mm_per_second * 3.6 / 1000`.
    /// `yieldPropertiesForProjectile(weaponSpec(type).kind).explosion_radius_mm / 1000`, 0 when
    /// that kind has no explosion.
    double splash_radius_m = 0.0;
    std::uint8_t magazine = 0;       ///< `weaponSpec(type).magazine`; 0 = no magazine.
    double magazine_reload_s = 0.0;  ///< `magazine_reload` in seconds; 0 while `magazine == 0`.
    bool arm_only = false;           ///< `weaponSpec(type).arm_only`.
};

/// \brief One weapon class's carried-vs-capacity counter, one of `LoadoutStats::class_counts`'
///   four entries.
struct ClassCount {
    SlotCategory category = SlotCategory::k_sidearm;  ///< One of sidearm/small/medium/large.
    std::uint8_t used = 0;      ///< Weapons of exactly `category` across the four numbered slots.
    std::uint8_t capacity = 0;  ///< The suit's own `suitCapacity` count for `category`.
};

/// \brief The pip count of a capacity row or a weapon of `category`: sidearm 1, small 2, medium 3,
///   large 4, melee 0. Pure.
[[nodiscard]] constexpr std::uint8_t capacityPipCount(SlotCategory category) {
    switch (category) {
        case SlotCategory::k_sidearm:
            return 1;
        case SlotCategory::k_small:
            return 2;
        case SlotCategory::k_medium:
            return 3;
        case SlotCategory::k_large:
            return 4;
        case SlotCategory::k_melee:
            return 0;
    }
    return 0;
}

/// \brief One of the suit's capacity slots with the weapon (if any) the pip view assigns to it.
struct CapacityPipRow {
    SlotCategory category = SlotCategory::k_sidearm;  ///< The row's own class.
    std::uint8_t pips = 0;                            ///< `capacityPipCount(category)`.
    std::uint8_t filled = 0;  ///< `capacityPipCount` of the occupant's class; 0 when free.
    std::optional<InventorySlot> position;  ///< The occupant's `k_weapon_n`; `nullopt` when free.
};

/// \brief `loadout`'s capacity as pip rows: one row per unit of `suitCapacity(loadout.suit)`, in
///   sidearm/small/medium/large order (a class with capacity 0 has no row), each carrying the
///   weapon the pip view assigns to it.
/// \detail The carried weapons are those in `k_weapon_1..4` that are neither `k_none` nor
///   melee-category. Taken in order of class descending (large first), ties by position
///   ascending, each takes the smallest-class row that is still free and whose class is at least
///   its own. For every loadout `capacityHolds` accepts, every carried weapon gets a row; a weapon
///   left without one (a loadout `capacityHolds` rejects) is simply absent from the result. Each
///   position appears at most once; `filled <= pips` on every row. The melee and arm slots are
///   never counted. Pure.
/// \pre `loadout.weapons`' entries are valid `WeaponType`s.
[[nodiscard]] std::vector<CapacityPipRow> capacityPipRows(Loadout const& loadout);

/// \brief One display line for `chassis`: "<Name>: <what it does>" -- "Impact: ...",
///   "Bouncy: ...", "Sticky: ...", "Mine: ...", "Ground mine: ...". Behaviour only, no timing
///   numbers. Pure.
/// \pre `chassis < k_grenade_chassis_count`.
[[nodiscard]] std::string grenadeChassisDescription(GrenadeChassis chassis);

/// \brief One display line for `payload`: "Explosive: ...", "Kinetic: ...", "Shock: ...". The
///   shock line carries `k_shock_damage_percent_of_energy` and `k_overcharge_ns` in seconds
///   (physics/shock.hpp), formatted like `meleeStatLines` (one decimal, a whole number without
///   ".0"), never literals. Pure.
/// \pre `payload < k_grenade_payload_count`.
[[nodiscard]] std::string grenadePayloadDescription(GrenadePayload payload);

/// \brief One loadout's full readout: the suit's own numbers, the four class capacity counters,
///   every slot's weapon readout and the arm's own line/warning.
struct LoadoutStats {
    std::string_view suit_name;  ///< `suitDisplayName(loadout.suit)`.
    double mass_kg = 0.0;
    int armor_max = 0;
    /// The shield pool: `k_shield_max_hitpoints` (sim_constants.hpp) -- the same for every suit,
    /// unlike armor/energy/mass.
    int shield_max = 0;
    int energy_max = 0;
    int energy_regen_per_s = 0;
    int thruster_count = 0;
    int dash_energy_cost = 0;
    std::uint8_t weapon_slot_count = 0;  ///< `suitWeaponSlotCount(loadout.suit)`.
    /// One entry per class, in sidearm/small/medium/large order -- see `ClassCount`'s own doc for
    /// `used`/`capacity`. `used` counts a class strictly (a medium-category weapon is `used` only
    /// in the medium entry, never the large one), even though `capacityHolds`'s admission rule
    /// lets a medium weapon ride a spare large slot: heavy {disc_m, disc_m, pistol, none} reads
    /// medium `used = 2, capacity = 1` and large `used = 0, capacity = 1` while the loadout is
    /// still valid (`capacityHolds`: 2 mediums+larges <= 1+1).
    std::array<ClassCount, 4> class_counts;
    /// `capacityPipRows(loadout)`.
    std::vector<CapacityPipRow> capacity_rows;
    /// Indexed by `InventorySlot`, same as `Loadout::weapons`. `nullopt` for a slot whose weapon
    /// never spawns a projectile (`weaponSpec(w).pellets == 0`): an empty (`k_none`) slot, and the
    /// melee slot's own fixed `k_melee` occupant -- `weaponStats`' own precondition needs
    /// `pellets > 0`. Every other slot (including `k_arm` when it holds a firing weapon) is
    /// `weaponStats(loadout.weapons[i])`.
    std::array<std::optional<WeaponStats>, k_inventory_slot_count> weapons;
    std::uint8_t arm_capacity = 0;  ///< `armCapacity(loadout.suit, loadout.arm_item)`.
    /// Always starts with "Arm: " (PLAN-loadout-screen-v2: one labelled shape for all four
    /// loadout-eligible arm items), then, per `arm_item`: "<count> x Protector turret" for the
    /// protector; "<count> shots (middle dot) Railgun" for `k_weapon` with the railgun; the
    /// weapon's own name for `k_weapon` with any other arm weapon; "<count> x Grapple" for the
    /// grapple; otherwise "<count> x <chassis> <payload>" with the chassis/payload tokens
    /// capitalized, e.g. "Arm: 3 x Bouncy Explosive".
    std::string arm_line;
    bool arm_can_handle_flag = false;  ///< `armCanHandleFlag(loadout.arm_item)`.
};

/// \brief `loadout`'s stats readout, read from `suit.hpp`, `k_weapon_table`,
///   `physics/weapon_rating.hpp`, `physics/grenade.hpp`'s token functions, `physics/weapon.hpp`'s
///   `armCapacity` and `physics/flag.hpp`'s `armCanHandleFlag` only.
/// \detail `suit_name`/`mass_kg`/`armor_max`/`energy_max`/`energy_regen_per_s`/`thruster_count`/
///   `dash_energy_cost` are `loadout.suit`'s own concrete-suit-class accessors; `shield_max` is the
///   flat `k_shield_max_hitpoints`; `weapon_slot_count` is `suitWeaponSlotCount(loadout.suit)`.
///   `class_counts` tallies `loadout.weapons[k_weapon_1..4]` by `weaponSpec(w).slot` (a `k_none`
///   entry counts toward nothing) against `suitCapacity(loadout.suit)`, per `ClassCount`'s own
///   doc; `capacity_rows` is `capacityPipRows(loadout)`. `weapons[i]` is
///   `weaponStats(loadout.weapons[i])` unless that slot's weapon has `pellets == 0`, in which case
///   it is `nullopt` (see `LoadoutStats::weapons`' own doc). This covers `InventorySlot::k_arm`'s
///   own entry too, e.g. the railgun's full readout, even though the railgun is exempt from the
///   rating rule itself (`ratingApplies`). `arm_capacity` is `armCapacity(loadout.suit,
///   loadout.arm_item)`; `arm_line` is per `arm_item` as documented on the struct field itself;
///   `arm_can_handle_flag` is `armCanHandleFlag(loadout.arm_item)`. Pure.
[[nodiscard]] LoadoutStats loadoutStats(Loadout const& loadout);

/// \brief `t`'s readout (the `WeaponStats` row documented above), read straight off `weaponSpec`,
///   `physics/weapon_rating.hpp` and `physics/projectile_properties.hpp`. Pure.
/// \pre `t` is a valid `WeaponType` (`static_cast<std::size_t>(t) < k_weapon_type_count`) whose
///   `weaponSpec(t).pellets > 0` (every row but `k_melee`/`k_none`).
[[nodiscard]] WeaponStats weaponStats(WeaponType t);

/// \brief The fixed warning shown when the loadout's arm cannot carry or return the flag.
inline constexpr std::string_view k_arm_flag_warning =
    "You cannot carry or return the flag without the utility arm.";

/// \brief The melee slot's own descriptive lines for weapon `t`, PLAN-night8-shock-lance: empty
///   for a non-shock melee weapon (today, the default blade -- its own numbers show nowhere else
///   in this panel either), else the weapon's display name (`weaponSpec(t).name`) followed by
///   "Energy cost <meleeSpec(t).energy_cost>" and "Hit: <percent> % of target energy, overcharge
///   <seconds> s" with `<percent>` = `k_shock_damage_percent_of_energy` and `<seconds>` =
///   `k_overcharge_ns` in seconds (both `physics/shock.hpp`) -- every number read off those
///   constants and `meleeSpec(t)`, never a literal.
/// \pre `t`'s own catalogue slot category is `SlotCategory::k_melee`.
[[nodiscard]] std::vector<std::string> meleeStatLines(WeaponType t);

}  // namespace unbound
