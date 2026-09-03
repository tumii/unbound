#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {

/// \brief One of a suit's five weapon slots. Declaration order doubles as the `SlotCategory` it
///   holds (see `categoryOfSlot`) and as the wire/array index every `Loadout`/`PlayerState`
///   inventory field uses.
enum class InventorySlot : std::uint8_t {
    k_melee,
    k_sidearm,
    k_small,
    k_medium,
    k_large,
};

/// \brief Number of `InventorySlot` values -- the fixed width of every per-slot array
///   (`Loadout::weapons`, `PlayerState::weapons`/`slot_cooldown_remaining`).
inline constexpr std::size_t k_inventory_slot_count = 5;

/// \brief The slot category an inventory slot index holds.
/// \detail Identity: slot `i` has capacity `SlotCategory(i)` -- `InventorySlot` and
///   `SlotCategory` are declared in the same melee/sidearm/small/medium/large order on purpose.
[[nodiscard]] constexpr SlotCategory categoryOfSlot(InventorySlot s) {
    return static_cast<SlotCategory>(static_cast<std::uint8_t>(s));
}

/// \brief Whether `suit` has inventory slot `s` at all.
/// \detail Per "csvs/unbound - numbers - armors.csv"'s weaponslots row: light has
///   melee/sidearm/small; medium adds medium; heavy adds large. Reuses `slotMeetsCapacity`
///   against each suit's own highest slot category (light: small, medium: medium, heavy: large),
///   since `InventorySlot`'s declaration order already ranks capacity the same way
///   `SlotCategory`'s does.
[[nodiscard]] constexpr bool suitHasSlot(SuitType suit, InventorySlot s) {
    SlotCategory highest = SlotCategory::k_small;
    switch (suit) {
        case SuitType::k_light:
            highest = SlotCategory::k_small;
            break;
        case SuitType::k_medium:
            highest = SlotCategory::k_medium;
            break;
        case SuitType::k_heavy:
            highest = SlotCategory::k_large;
            break;
    }
    return slotMeetsCapacity(categoryOfSlot(s), highest);
}

/// \brief Whether a weapon whose own catalogue category is `weapon_category` may sit in an
///   inventory slot of category `inventory_category`.
/// \detail Per the loadout CSV, melee and sidearm are flat categories (a melee weapon fits only
///   the melee slot, a sidearm weapon only the sidearm slot) while small/medium/large are a
///   capacity-ranked ladder (a small weapon also fits a medium or large slot, matching
///   `slotMeetsCapacity`'s ordinal ranking) -- e.g. a small disc launcher fits a heavy suit's
///   large slot. `slotMeetsCapacity` alone would additionally let a sidearm weapon fit a
///   small/medium/large slot (sidearm's ordinal sits below them); this rules that out.
[[nodiscard]] constexpr bool weaponCategoryFitsInventoryCategory(SlotCategory weapon_category,
                                                                 SlotCategory inventory_category) {
    if (weapon_category == SlotCategory::k_melee || weapon_category == SlotCategory::k_sidearm) {
        return inventory_category == weapon_category;
    }
    return slotMeetsCapacity(weapon_category, inventory_category);
}

/// \brief A player's suit plus what sits in each of its five inventory slots
///   (`WeaponType::k_none` = empty). The one source of truth for "what can this player fire" --
///   `PlayerState` carries a copy of `weapons` (see `state.hpp`), the wire carries it in
///   `SpawnRequestData`, and the loadout screen (a later plan) is the only place a player edits
///   one.
struct Loadout {
    SuitType suit = SuitType::k_light;
    std::array<WeaponType, k_inventory_slot_count> weapons{};
};

/// \brief The server's admission rule for a loadout: whether `loadout` may be spawned as-is.
/// \detail True iff, for every slot `i`: the weapon byte is a valid `WeaponType`
///   (`< k_weapon_type_count`, checked before any table lookup -- an out-of-range wire byte reads
///   as invalid rather than indexing `k_weapon_table` out of bounds); if `!suitHasSlot(suit, i)`
///   then `weapons[i] == k_none`; otherwise `weapons[i]` is `k_none` or a table row whose own slot
///   category fits slot `i` (`weaponCategoryFitsInventoryCategory`); and `weapons[i] !=
///   k_arm_throw` for every slot. The melee slot (`k_melee`) may never be empty. Pure.
[[nodiscard]] constexpr bool validateLoadout(Loadout const& loadout) {
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        WeaponType const w = loadout.weapons[i];
        if (static_cast<std::size_t>(w) >= k_weapon_type_count) return false;
        if (!suitHasSlot(loadout.suit, slot)) {
            if (w != WeaponType::k_none) return false;
            continue;
        }
        if (w == WeaponType::k_none) continue;
        if (w == WeaponType::k_arm_throw) return false;
        if (!weaponCategoryFitsInventoryCategory(weaponSpec(w).slot, categoryOfSlot(slot))) {
            return false;
        }
    }
    return loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] != WeaponType::k_none;
}

/// \brief Repairs `loadout` so `validateLoadout` holds on the result. Pure.
/// \detail Per slot: an out-of-range weapon byte, or `k_arm_throw`, or a weapon in a slot the
///   suit lacks, or a weapon whose category does not fit the slot
///   (`weaponCategoryFitsInventoryCategory`) becomes `k_none`; a `k_none` in a slot the suit has
///   stays `k_none`. After every slot is fixed, an empty melee slot (always present -- every suit
///   has it) becomes `k_melee`.
[[nodiscard]] constexpr Loadout sanitizeLoadout(Loadout const& loadout) {
    Loadout result = loadout;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        WeaponType& w = result.weapons[i];
        if (static_cast<std::size_t>(w) >= k_weapon_type_count) {
            w = WeaponType::k_none;
            continue;
        }
        if (w == WeaponType::k_arm_throw) {
            w = WeaponType::k_none;
            continue;
        }
        if (!suitHasSlot(result.suit, slot)) {
            w = WeaponType::k_none;
            continue;
        }
        if (w == WeaponType::k_none) continue;
        if (!weaponCategoryFitsInventoryCategory(weaponSpec(w).slot, categoryOfSlot(slot))) {
            w = WeaponType::k_none;
        }
    }
    std::size_t const melee_index = static_cast<std::size_t>(InventorySlot::k_melee);
    if (result.weapons[melee_index] == WeaponType::k_none) {
        result.weapons[melee_index] = WeaponType::k_melee;
    }
    return result;
}

/// \brief The inventory index of the n-th OCCUPIED non-melee slot (1-based) of `weapons`, in
///   `InventorySlot` order (sidearm, small, medium, large), skipping `k_none`.
/// \pre None; every input is answered.
/// \detail Returns nullopt when `n == 0`, `n > 4`, or fewer than `n` non-melee slots are occupied.
///   The melee slot (index 0) is never counted and never returned. Pure, constexpr.
[[nodiscard]] constexpr std::optional<std::uint8_t> nthWeaponSlot(
    std::array<WeaponType, k_inventory_slot_count> const& weapons, std::uint8_t n) {
    if (n == 0 || n > k_inventory_slot_count - 1) return std::nullopt;
    std::uint8_t occupied_seen = 0;
    for (std::size_t i = 1; i < k_inventory_slot_count; ++i) {
        if (weapons[i] == WeaponType::k_none) continue;
        ++occupied_seen;
        if (occupied_seen == n) return static_cast<std::uint8_t>(i);
    }
    return std::nullopt;
}

/// \brief The loadout a suit spawns with when the player has chosen none of its own.
/// \detail light: {melee, pistol, disc_launcher_s, none, none}; medium: {melee, pistol,
///   chaingun_s, disc_launcher_m, none}; heavy: {melee, shotgun, chaingun_s, disc_launcher_m,
///   mortar}. Every one of the three always satisfies `validateLoadout`.
[[nodiscard]] constexpr Loadout defaultLoadout(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return Loadout{SuitType::k_light,
                           {WeaponType::k_melee, WeaponType::k_pistol,
                            WeaponType::k_disc_launcher_s, WeaponType::k_none, WeaponType::k_none}};
        case SuitType::k_medium:
            return Loadout{SuitType::k_medium,
                           {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_chaingun_s,
                            WeaponType::k_disc_launcher_m, WeaponType::k_none}};
        case SuitType::k_heavy:
            return Loadout{SuitType::k_heavy,
                           {WeaponType::k_melee, WeaponType::k_shotgun, WeaponType::k_chaingun_s,
                            WeaponType::k_disc_launcher_m, WeaponType::k_mortar}};
    }
    return Loadout{SuitType::k_light,
                   {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
                    WeaponType::k_none, WeaponType::k_none}};
}

}  // namespace unbound
