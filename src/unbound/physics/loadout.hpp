#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {

/// \brief One of a suit's six weapon slots. Declaration order doubles as the `SlotCategory` the
///   first five hold (see `categoryOfSlot`) and as the wire/array index every `Loadout`/
///   `PlayerState` inventory field uses. `k_arm` (PLAN-arm-alternatives): the utility arm as a
///   small-capacity weapon slot, occupied iff `Loadout::arm_item == ArmItem::k_weapon`; never
///   selected by the numbered keys nor `defaultSpawnSlot` (see `nthWeaponSlot`).
enum class InventorySlot : std::uint8_t {
    k_melee,
    k_sidearm,
    k_small,
    k_medium,
    k_large,
    k_arm,
};

/// \brief Number of `InventorySlot` values -- the fixed width of every per-slot array
///   (`Loadout::weapons`, `PlayerState::weapons`/`slot_cooldown_remaining`).
inline constexpr std::size_t k_inventory_slot_count = 6;

/// \brief The slot category an inventory slot index holds.
/// \detail Identity for the first five: slot `i` has capacity `SlotCategory(i)` -- `InventorySlot`
///   and `SlotCategory` are declared in the same melee/sidearm/small/medium/large order on
///   purpose. `k_arm` is the one exception -- its own capacity is `SlotCategory::k_small` (draft:
///   "capacity: small"), independent of its wire index.
[[nodiscard]] constexpr SlotCategory categoryOfSlot(InventorySlot s) {
    if (s == InventorySlot::k_arm) return SlotCategory::k_small;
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
/// \detail Per PLAN-weapons-balance's loadout rule, melee is the one flat category (a melee weapon
///   fits only the melee slot, and nothing else ever fits the melee slot); sidearm/small/medium/
///   large form a single capacity-ranked ladder (`slotMeetsCapacity`'s ordinal ranking) -- a
///   weapon fits any non-melee slot whose category ranks at or above its own, so a sidearm weapon
///   (pistol/shotgun/thumper) fits every non-melee slot a suit has (e.g. a medium suit may carry
///   three sidearms: the sidearm slot, the small slot, AND the medium slot), and e.g. a small disc
///   launcher fits a heavy suit's large slot.
[[nodiscard]] constexpr bool weaponCategoryFitsInventoryCategory(SlotCategory weapon_category,
                                                                 SlotCategory inventory_category) {
    if (weapon_category == SlotCategory::k_melee || inventory_category == SlotCategory::k_melee) {
        return weapon_category == inventory_category;
    }
    return slotMeetsCapacity(weapon_category, inventory_category);
}

/// \brief A player's suit plus what sits in each of its six inventory slots (the sixth,
///   `InventorySlot::k_arm`, is occupied iff `arm_item == ArmItem::k_weapon` -- PLAN-arm-
///   alternatives) (`WeaponType::k_none` = empty), plus the modular grenade the arm throws, plus
///   what the arm currently holds (`arm_item`). The one source of truth for "what can this player
///   fire" --
///   `PlayerState` carries a copy of `weapons`/`grenade`/`arm_item` (see `state.hpp`), the wire
///   carries it in `SpawnRequestData`, and the loadout screen is the only place a player edits
///   one. `grenade` defaults to `{k_bouncy, k_explosive}` -- today's plain grenade -- and
///   `arm_item` defaults to `k_grenade`, so a positional-initialized `Loadout{suit, weapons}`
///   (existing call sites) still gets a valid default.
struct Loadout {
    SuitType suit = SuitType::k_light;
    std::array<WeaponType, k_inventory_slot_count> weapons{};
    GrenadeSpec grenade;
    ArmItem arm_item = ArmItem::k_grenade;
};

/// \brief The server's admission rule for a loadout: whether `loadout` may be spawned as-is.
/// \detail True iff, for every slot `i`: the weapon byte is a valid `WeaponType`
///   (`< k_weapon_type_count`, checked before any table lookup -- an out-of-range wire byte reads
///   as invalid rather than indexing `k_weapon_table` out of bounds); if `!suitHasSlot(suit, i)`
///   then `weapons[i] == k_none`; otherwise `weapons[i]` is `k_none` or a table row whose own slot
///   category fits slot `i` (`weaponCategoryFitsInventoryCategory`); `weapons[i] != k_arm_throw`
///   for every slot; and an `arm_only` row (PLAN-arm-alternatives, e.g. the railgun) is rejected
///   in every slot but `k_arm` (its own category already fits `k_arm`, so no separate acceptance
///   rule is needed there). The melee slot (`k_melee`) may never be empty. Additionally,
///   `grenade.chassis` must be `< k_grenade_chassis_count` and `grenade.payload` must be
///   `< k_grenade_payload_count` (both range checks against the raw enum byte, the same "an
///   out-of-range wire byte is invalid" rule as a weapon slot); `arm_item` must be `<
///   k_arm_item_count`; `arm_item == ArmItem::k_flag` is always rejected (PLAN-flag: a loadout may
///   never request the flag, only a grab sets it); `arm_item == k_protector_turret` additionally
///   requires `grenadeCountForSuit(suit) >= k_protector_min_grenade_slots` (heavy only, CSV "needs
///   at least 5 gren slots"); `arm_item == ArmItem::k_weapon` requires `weapons[k_arm] != k_none`
///   (already fit-checked by the per-slot loop above); every other `arm_item` requires
///   `weapons[k_arm] == k_none`. Pure.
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
        if (weaponSpec(w).arm_only && slot != InventorySlot::k_arm) return false;
        if (!weaponCategoryFitsInventoryCategory(weaponSpec(w).slot, categoryOfSlot(slot))) {
            return false;
        }
    }
    if (static_cast<std::size_t>(loadout.grenade.chassis) >= k_grenade_chassis_count) return false;
    if (static_cast<std::size_t>(loadout.grenade.payload) >= k_grenade_payload_count) return false;
    if (static_cast<std::size_t>(loadout.arm_item) >= k_arm_item_count) return false;
    if (loadout.arm_item == ArmItem::k_flag) return false;
    if (loadout.arm_item == ArmItem::k_protector_turret &&
        grenadeCountForSuit(loadout.suit) < k_protector_min_grenade_slots) {
        return false;
    }
    WeaponType const arm_weapon = loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)];
    if (loadout.arm_item == ArmItem::k_weapon) {
        if (arm_weapon == WeaponType::k_none) return false;
    } else if (arm_weapon != WeaponType::k_none) {
        return false;
    }
    return loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] != WeaponType::k_none;
}

/// \brief Repairs `loadout` so `validateLoadout` holds on the result. Pure.
/// \detail Per slot: an out-of-range weapon byte, or `k_arm_throw`, or a weapon in a slot the
///   suit lacks, or a weapon whose category does not fit the slot
///   (`weaponCategoryFitsInventoryCategory`), or an `arm_only` row (e.g. the railgun) outside
///   `k_arm` becomes `k_none`; a `k_none` in a slot the suit has stays `k_none`. After every slot
///   is fixed, an empty melee slot (always present -- every suit has it) becomes `k_melee`. An
///   out-of-range `grenade.chassis`/`grenade.payload` byte resets just that one field to its
///   default (`k_bouncy`/`k_explosive`), independently of the other. An out-of-range `arm_item`
///   byte, `arm_item == ArmItem::k_flag`, or `k_protector_turret` on a suit with fewer than
///   `k_protector_min_grenade_slots` grenade slots, resets `arm_item` to `k_grenade`. Finally,
///   `weapons[k_arm]` is reconciled with
///   the (by-then-final) `arm_item`: `k_weapon` with an empty (or just-cleared) arm slot becomes
///   `k_railgun` (always a valid fit, `arm_only`); any other `arm_item` clears the arm slot to
///   `k_none`, whatever it held.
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
        if (weaponSpec(w).arm_only && slot != InventorySlot::k_arm) {
            w = WeaponType::k_none;
            continue;
        }
        if (!weaponCategoryFitsInventoryCategory(weaponSpec(w).slot, categoryOfSlot(slot))) {
            w = WeaponType::k_none;
        }
    }
    std::size_t const melee_index = static_cast<std::size_t>(InventorySlot::k_melee);
    if (result.weapons[melee_index] == WeaponType::k_none) {
        result.weapons[melee_index] = WeaponType::k_melee;
    }
    if (static_cast<std::size_t>(result.grenade.chassis) >= k_grenade_chassis_count) {
        result.grenade.chassis = GrenadeChassis::k_bouncy;
    }
    if (static_cast<std::size_t>(result.grenade.payload) >= k_grenade_payload_count) {
        result.grenade.payload = GrenadePayload::k_explosive;
    }
    if (static_cast<std::size_t>(result.arm_item) >= k_arm_item_count) {
        result.arm_item = ArmItem::k_grenade;
    }
    if (result.arm_item == ArmItem::k_flag) {
        result.arm_item = ArmItem::k_grenade;
    }
    if (result.arm_item == ArmItem::k_protector_turret &&
        grenadeCountForSuit(result.suit) < k_protector_min_grenade_slots) {
        result.arm_item = ArmItem::k_grenade;
    }
    std::size_t const arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    if (result.arm_item == ArmItem::k_weapon) {
        if (result.weapons[arm_index] == WeaponType::k_none) {
            result.weapons[arm_index] = WeaponType::k_railgun;
        }
    } else {
        result.weapons[arm_index] = WeaponType::k_none;
    }
    return result;
}

/// \brief The inventory index of the n-th OCCUPIED non-melee, non-arm slot (1-based) of
///   `weapons`, in `InventorySlot` order (sidearm, small, medium, large), skipping `k_none`.
/// \pre None; every input is answered.
/// \detail Returns nullopt when `n == 0`, `n > 4`, or fewer than `n` such slots are occupied. The
///   melee slot (index 0) and the arm slot (`InventorySlot::k_arm`, PLAN-arm-alternatives -- F
///   alone selects it, never a numbered key) are never counted and never returned. Pure,
///   constexpr.
[[nodiscard]] constexpr std::optional<std::uint8_t> nthWeaponSlot(
    std::array<WeaponType, k_inventory_slot_count> const& weapons, std::uint8_t n) {
    std::size_t const arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    if (n == 0 || n > arm_index - 1) return std::nullopt;
    std::uint8_t occupied_seen = 0;
    for (std::size_t i = 1; i < arm_index; ++i) {
        if (weapons[i] == WeaponType::k_none) continue;
        ++occupied_seen;
        if (occupied_seen == n) return static_cast<std::uint8_t>(i);
    }
    return std::nullopt;
}

/// \brief The inventory slot a fresh spawn should have equipped: among `weapons`' OCCUPIED
///   non-melee, non-arm slots, the one whose weapon's own catalogue category
///   (`weaponSpec(...).slot`, the sidearm < small < medium < large ladder `slot.hpp`'s
///   `SlotCategory` declares) ranks highest.
/// \pre None; every input is answered, including an all-empty-non-melee loadout.
/// \detail A tie (two occupied slots whose weapons share a category, e.g. two sidearm-category
///   weapons in a medium suit's sidearm and small slots) resolves to the HIGHER slot index. Falls
///   back to the melee slot (`InventorySlot::k_melee`) when no non-melee, non-arm slot is
///   occupied -- the arm slot (`InventorySlot::k_arm`) is never returned, even when it is the
///   loadout's only occupied non-melee slot (PLAN-arm-alternatives: not the spawn default). Pure,
///   constexpr.
[[nodiscard]] constexpr std::uint8_t defaultSpawnSlot(
    std::array<WeaponType, k_inventory_slot_count> const& weapons) {
    std::uint8_t best_index = static_cast<std::uint8_t>(InventorySlot::k_melee);
    std::optional<SlotCategory> best_category;
    std::size_t const arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    for (std::size_t i = 1; i < arm_index; ++i) {
        WeaponType const w = weapons[i];
        if (w == WeaponType::k_none) continue;
        SlotCategory const category = weaponSpec(w).slot;
        if (!best_category.has_value() ||
            static_cast<int>(category) >= static_cast<int>(*best_category)) {
            best_category = category;
            best_index = static_cast<std::uint8_t>(i);
        }
    }
    return best_index;
}

/// \brief The loadout a suit spawns with when the player has chosen none of its own.
/// \detail light: {melee, pistol, disc_launcher_s, none, none, none}; medium: {melee, pistol,
///   chaingun_s, disc_launcher_m, none, none}; heavy: {melee, shotgun, chaingun_s,
///   disc_launcher_m, mortar, none} -- the arm slot (sixth entry) is always `k_none` (the arm
///   defaults to the utility arm, `ArmItem::k_grenade`). Every one of the three always satisfies
///   `validateLoadout`.
[[nodiscard]] constexpr Loadout defaultLoadout(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return Loadout{
                SuitType::k_light,
                {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
                 WeaponType::k_none, WeaponType::k_none, WeaponType::k_none}};
        case SuitType::k_medium:
            return Loadout{SuitType::k_medium,
                           {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_chaingun_s,
                            WeaponType::k_disc_launcher_m, WeaponType::k_none, WeaponType::k_none}};
        case SuitType::k_heavy:
            return Loadout{
                SuitType::k_heavy,
                {WeaponType::k_melee, WeaponType::k_shotgun, WeaponType::k_chaingun_s,
                 WeaponType::k_disc_launcher_m, WeaponType::k_mortar, WeaponType::k_none}};
    }
    return Loadout{SuitType::k_light,
                   {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
                    WeaponType::k_none, WeaponType::k_none, WeaponType::k_none}};
}

}  // namespace unbound
