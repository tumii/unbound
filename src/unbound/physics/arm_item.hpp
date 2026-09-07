#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace unbound {

/// \brief What the arm currently holds and would throw/place: `k_grenade` throws the loadout's
///   modular grenade (or places it, for the `k_ground_mine` chassis); `k_protector_turret` places
///   the protector turret deployable instead (heavy suits with >= 5 grenade slots only -- see
///   `validateLoadout`); `k_weapon` (PLAN-arm-alternatives) turns the arm into a sixth weapon
///   slot (`InventorySlot::k_arm`) whose exclusive occupant is the railgun -- F selects the slot
///   instead of throwing; `k_grapple` (PLAN-arm-alternatives) turns the arm into a dummy
///   grappling hook -- F release casts a line, no physics effect yet. ctf/roughball later add the
///   flag and the ball (on pickup the item changes and the throw launches it instead -- CSV "on
///   flag pickup, grenades are lost, throw key now triggers flag throw").
enum class ArmItem : std::uint8_t {
    k_grenade,
    k_protector_turret,
    k_weapon,
    k_grapple,
};

/// \brief Number of ArmItem values -- the wire-decode range check (sync/serialization) rejects
///   any raw byte at/past this.
inline constexpr std::size_t k_arm_item_count = 4;

/// \brief `item`'s config token: "grenade" / "protector" / "weapon" / "grapple" -- what the
///   `loadouts` config domain's `loadout_N_arm_item` field stores on disk.
[[nodiscard]] constexpr std::string_view armItemToken(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return "grenade";
        case ArmItem::k_protector_turret:
            return "protector";
        case ArmItem::k_weapon:
            return "weapon";
        case ArmItem::k_grapple:
            return "grapple";
    }
    return "grenade";
}

/// \brief The inverse of `armItemToken`: the `ArmItem` whose token equals `token`, or the default
///   (`k_grenade`) for an unrecognized token.
[[nodiscard]] constexpr ArmItem armItemFromToken(std::string_view token) {
    if (token == "protector") return ArmItem::k_protector_turret;
    if (token == "weapon") return ArmItem::k_weapon;
    if (token == "grapple") return ArmItem::k_grapple;
    return ArmItem::k_grenade;
}

}  // namespace unbound
