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

/// \brief One of a suit's six inventory slots: the melee slot, four numbered weapon POSITIONS
///   (`k_weapon_1..4`, no size of their own -- capacity is a per-suit count, `suitCapacity`),
///   and the arm slot. Declaration order is the wire/array index every `Loadout`/`PlayerState`
///   inventory field uses. A suit exposes `suitWeaponSlotCount` of the four positions, always the
///   lowest ones. `k_arm` (PLAN-arm-alternatives): the utility arm as a small-capacity weapon
///   slot, occupied iff `Loadout::arm_item == ArmItem::k_weapon`; never selected by the numbered
///   keys nor `defaultSpawnSlot` (see `nthWeaponSlot`).
enum class InventorySlot : std::uint8_t {
    k_melee,
    k_weapon_1,
    k_weapon_2,
    k_weapon_3,
    k_weapon_4,
    k_arm,
};

/// \brief Number of `InventorySlot` values -- the fixed width of every per-slot array
///   (`Loadout::weapons`, `PlayerState::weapons`/`slot_cooldown_remaining`).
inline constexpr std::size_t k_inventory_slot_count = 6;

/// \brief Weapon positions a suit has: light 2, medium 3, heavy 4 (armors CSV "weaponslots":
///   "cc--sa--s / cc--sa--s--m / cc--sa--s--m--l" minus the always-present melee slot).
[[nodiscard]] constexpr std::uint8_t suitWeaponSlotCount(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return 2;
        case SuitType::k_medium:
            return 3;
        case SuitType::k_heavy:
            return 4;
    }
    return 2;
}

/// \brief Whether `suit` has inventory slot `s` at all.
/// \detail The melee slot and the arm slot are always present, on every suit. `k_weapon_n` (n in
///   1..4) is present iff `n <= suitWeaponSlotCount(suit)` -- the numbered positions are always
///   the lowest ones a suit exposes.
[[nodiscard]] constexpr bool suitHasSlot(SuitType suit, InventorySlot s) {
    if (s == InventorySlot::k_melee || s == InventorySlot::k_arm) return true;
    return static_cast<std::uint8_t>(s) <= suitWeaponSlotCount(suit);
}

/// \brief How many weapons of each class a suit may carry across its four numbered positions,
///   wherever they sit -- the loadout CSV's "light: comes with no additional slot; medium: an
///   additional medium slot; heavy: a medium and a large slot" read as counts rather than fixed
///   positions.
struct SuitCapacity {
    std::uint8_t sidearm;
    std::uint8_t small;
    std::uint8_t medium;
    std::uint8_t large;
};

/// \brief `suit`'s own capacity: light {1,1,0,0}, medium {1,1,1,0}, heavy {1,1,1,1}.
[[nodiscard]] constexpr SuitCapacity suitCapacity(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return {1, 1, 0, 0};
        case SuitType::k_medium:
            return {1, 1, 1, 0};
        case SuitType::k_heavy:
            return {1, 1, 1, 1};
    }
    return {1, 1, 0, 0};
}

/// \brief The capacity rule over `weapons`' four positions (`k_weapon_1..4`; the melee and arm
///   entries are ignored, `k_none` is ignored): for each class c from large down to sidearm, the
///   number of carried weapons whose own `weaponSpec(w).slot` ranks >= c is at most the suit's
///   own capacity summed over classes >= c. A melee-category weapon parked in a position always
///   fails (a position never holds a melee weapon; the melee slot is not one of the four
///   positions this rule counts).
/// \pre Every entry of `weapons` is a valid `WeaponType`.
/// \detail Example: heavy with two mediums and no large: mediums+larges = 2 <= 1 + 1 -- one
///   medium rides the large slot's own share of the capacity; three mediums: 3 <= 2 is false,
///   rejected. A medium suit may carry three sidearm-category weapons (a pistol in every
///   position it has): count(>= sidearm) = 3 <= 1+1+1 = 3, accepted (ISSUES "a medium may carry
///   three pistols", kept by developer decision).
[[nodiscard]] constexpr bool capacityHolds(
    SuitType suit, std::array<WeaponType, k_inventory_slot_count> const& weapons) {
    SuitCapacity const cap = suitCapacity(suit);
    std::uint8_t n_sidearm = 0;
    std::uint8_t n_small = 0;
    std::uint8_t n_medium = 0;
    std::uint8_t n_large = 0;
    std::size_t const first = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const last = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    for (std::size_t i = first; i <= last; ++i) {
        WeaponType const w = weapons[i];
        if (w == WeaponType::k_none) continue;
        switch (weaponSpec(w).slot) {
            case SlotCategory::k_melee:
                return false;
            case SlotCategory::k_sidearm:
                ++n_sidearm;
                break;
            case SlotCategory::k_small:
                ++n_small;
                break;
            case SlotCategory::k_medium:
                ++n_medium;
                break;
            case SlotCategory::k_large:
                ++n_large;
                break;
        }
    }
    if (n_large > cap.large) return false;
    if (static_cast<std::uint8_t>(n_large + n_medium) > cap.large + cap.medium) return false;
    if (static_cast<std::uint8_t>(n_large + n_medium + n_small) >
        cap.large + cap.medium + cap.small) {
        return false;
    }
    if (static_cast<std::uint8_t>(n_large + n_medium + n_small + n_sidearm) >
        cap.large + cap.medium + cap.small + cap.sidearm) {
        return false;
    }
    return true;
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

/// \brief Whether putting `t` into `slot` of `loadout` keeps the per-slot rules (`suit` has
///   `slot`; `k_none` always fits a slot the suit has; not `k_arm_throw`; an `arm_only` row (the
///   railgun) only in `k_arm`; a melee-category weapon only in `k_melee`) and, for the four
///   numbered positions, `capacityHolds` once `t` is placed there -- the loadout screen's live
///   option filter. For `slot == k_arm`: `k_none`, or a sidearm- or small-category row --
///   `arm_only` does NOT bypass this category check (unchanged from before this plan: the arm
///   slot's own capacity is small regardless of `arm_only`; today's one `arm_only` row, the
///   railgun, happens to be small-category, so this has no visible effect yet, but a future
///   `arm_only` row of a bigger category would still be rejected here). Ignores the
///   melee-not-empty, grenade, protector and arm_item rules `validateLoadout` also checks -- this
///   is a per-slot/per-weapon question only.
/// \pre `loadout.weapons`' entries and `t` are valid `WeaponType`s.
/// \detail A slot the suit lacks never fits anything, not even `k_none` -- the caller (the
///   loadout screen) never draws a combo for such a slot in the first place, so this only matters
///   to a direct caller.
[[nodiscard]] constexpr bool weaponFitsLoadout(Loadout const& loadout, InventorySlot slot,
                                               WeaponType t) {
    if (!suitHasSlot(loadout.suit, slot)) return false;
    if (t == WeaponType::k_none) return true;
    if (t == WeaponType::k_arm_throw) return false;
    WeaponSpec const& spec = weaponSpec(t);
    if (spec.arm_only && slot != InventorySlot::k_arm) return false;
    if (slot == InventorySlot::k_melee) return spec.slot == SlotCategory::k_melee;
    if (spec.slot == SlotCategory::k_melee) return false;
    if (slot == InventorySlot::k_arm) {
        return spec.slot == SlotCategory::k_sidearm || spec.slot == SlotCategory::k_small;
    }
    std::array<WeaponType, k_inventory_slot_count> trial = loadout.weapons;
    trial[static_cast<std::size_t>(slot)] = t;
    return capacityHolds(loadout.suit, trial);
}

/// \brief The server's admission rule for a loadout: whether `loadout` may be spawned as-is.
/// \detail True iff, for every slot `i`: the weapon byte is a valid `WeaponType`
///   (`< k_weapon_type_count`, checked before any table lookup -- an out-of-range wire byte reads
///   as invalid rather than indexing `k_weapon_table` out of bounds); if `!suitHasSlot(suit, i)`
///   then `weapons[i] == k_none`; `weapons[i] != k_arm_throw` for every slot; and an `arm_only`
///   row (PLAN-arm-alternatives, e.g. the railgun) is rejected in every slot but `k_arm`. The
///   melee slot additionally requires its own weapon to be melee-category (so it may never be
///   empty -- checked again explicitly below); the arm slot additionally requires the weapon
///   there to be sidearm- or small-category, `arm_only` rows included (unchanged from before this
///   plan -- the arm's own capacity is small regardless of `arm_only`; today's one `arm_only`
///   row, the railgun, happens to be small-category, so this has no visible effect yet). The four
///   numbered positions carry no per-slot category rule of their
///   own -- instead, once every slot above passes, `capacityHolds(loadout.suit, loadout.weapons)`
///   must hold across them. Additionally, `grenade.chassis` must be `< k_grenade_chassis_count`
///   and `grenade.payload` must be `< k_grenade_payload_count` (both range checks against the raw
///   enum byte, the same "an out-of-range wire byte is invalid" rule as a weapon slot); `arm_item`
///   must be `< k_arm_item_count`; `arm_item == ArmItem::k_flag` is always rejected (PLAN-flag: a
///   loadout may never request the flag, only a grab sets it); `arm_item == k_protector_turret`
///   additionally requires `grenadeCountForSuit(suit) >= k_protector_min_grenade_slots` (heavy
///   only, CSV "needs at least 5 gren slots"); `arm_item == ArmItem::k_weapon` requires
///   `weapons[k_arm] != k_none` (already fit-checked by the per-slot loop above); every other
///   `arm_item` requires `weapons[k_arm] == k_none`. Pure.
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
        WeaponSpec const& spec = weaponSpec(w);
        if (spec.arm_only && slot != InventorySlot::k_arm) return false;
        if (slot == InventorySlot::k_melee) {
            if (spec.slot != SlotCategory::k_melee) return false;
        } else if (slot == InventorySlot::k_arm) {
            if (spec.slot != SlotCategory::k_sidearm && spec.slot != SlotCategory::k_small) {
                return false;
            }
        }
    }
    if (!capacityHolds(loadout.suit, loadout.weapons)) return false;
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
///   suit lacks, or an `arm_only` row (e.g. the railgun) outside `k_arm`, or a non-melee weapon
///   in the melee slot, or a non-sidearm/non-small weapon in the arm slot (`arm_only` rows
///   included -- the arm's own capacity is small regardless of `arm_only`; today's one
///   `arm_only` row, the railgun, happens to be small-category, so this has no visible effect
///   yet) becomes `k_none`; a `k_none` in a slot the suit has stays `k_none`. After every slot is
///   fixed, an
///   empty melee slot (always present -- every suit has it) becomes `k_melee`. Then the four
///   numbered positions (`k_weapon_1..4`) are walked in order, greedily: each position's weapon
///   is kept only if `capacityHolds(loadout.suit, weapons)` still holds with every earlier
///   position's own (already-decided) contents and this one's -- so the FIRST weapon that would
///   push a class over capacity survives and every later one that would is cleared to `k_none`
///   (deterministic, left to right). An out-of-range `grenade.chassis`/`grenade.payload` byte
///   resets just that one field to its default (`k_bouncy`/`k_explosive`), independently of the
///   other field. An out-of-range `arm_item` byte, `arm_item == ArmItem::k_flag`, or
///   `k_protector_turret` on a suit with fewer than `k_protector_min_grenade_slots` grenade
///   slots, resets `arm_item` to `k_grenade`. Finally, `weapons[k_arm]` is reconciled with the
///   (by-then-final) `arm_item`: `k_weapon` with an empty (or just-cleared) arm slot becomes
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
        WeaponSpec const& spec = weaponSpec(w);
        if (spec.arm_only && slot != InventorySlot::k_arm) {
            w = WeaponType::k_none;
            continue;
        }
        if (slot == InventorySlot::k_melee && spec.slot != SlotCategory::k_melee) {
            w = WeaponType::k_none;
            continue;
        }
        if (slot == InventorySlot::k_arm && spec.slot != SlotCategory::k_sidearm &&
            spec.slot != SlotCategory::k_small) {
            w = WeaponType::k_none;
        }
    }
    std::size_t const melee_index = static_cast<std::size_t>(InventorySlot::k_melee);
    if (result.weapons[melee_index] == WeaponType::k_none) {
        result.weapons[melee_index] = WeaponType::k_melee;
    }

    std::size_t const first = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const last = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    std::array<WeaponType, k_inventory_slot_count> trial = result.weapons;
    for (std::size_t i = first; i <= last; ++i) trial[i] = WeaponType::k_none;
    for (std::size_t i = first; i <= last; ++i) {
        trial[i] = result.weapons[i];
        if (!capacityHolds(result.suit, trial)) {
            trial[i] = WeaponType::k_none;
            result.weapons[i] = WeaponType::k_none;
        }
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
///   `weapons`, in `InventorySlot` order (`k_weapon_1..4`), skipping `k_none`.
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
///   non-melee, non-arm positions, the one whose weapon's own catalogue category
///   (`weaponSpec(...).slot`, the sidearm < small < medium < large ladder `slot.hpp`'s
///   `SlotCategory` declares) ranks highest.
/// \pre None; every input is answered, including an all-empty-non-melee loadout.
/// \detail A tie (two occupied positions whose weapons share a category, e.g. two sidearm-
///   category weapons in a medium suit's `k_weapon_1`/`k_weapon_2`) resolves to the HIGHER slot
///   index. Falls back to the melee slot (`InventorySlot::k_melee`) when no non-melee, non-arm
///   position is occupied -- the arm slot (`InventorySlot::k_arm`) is never returned, even when
///   it is the loadout's only occupied non-melee slot (PLAN-arm-alternatives: not the spawn
///   default). Pure, constexpr.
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
///   `validateLoadout` (and, in particular, `capacityHolds`).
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
