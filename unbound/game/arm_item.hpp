/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace unbound {
inline namespace game {

/// \brief What the arm currently holds and would throw/place: `k_grenade` throws the loadout's
///   modular grenade (or places it, for the `k_ground_mine` chassis); `k_protector_turret` places
///   the protector turret deployable instead (heavy suits with >= 5 grenade slots only -- see
///   `validateLoadout`); `k_marker_turret` places the marker turret deployable
///   (one per 2 grenade slots -- see `armCapacity`); `k_weapon` turns the
///   arm into a sixth weapon slot (`InventorySlot::k_arm`) whose exclusive occupant is the railgun
///   -- F selects the slot instead of throwing; `k_grapple` turns the arm
///   into a dummy grappling hook -- F release casts a line, no physics effect yet; `k_flag`
///   is never requested by a loadout (`validateLoadout` rejects it, `sanitizeLoadout`
///   resets it) and is set only by a grab (physics/flag_step.hpp's `resolveFlagTouches`), which
///   overwrites whatever the arm held -- release restores
///   `armItemForWeapon(AgentSpawn::arm_weapon)`. roughball later adds the ball the same way.
/// \todo ISSUE 26-09-03-20 Ball arm item and emp grenade payload
/// \todo ISSUE 26-09-03-19 Melee and grenade usable as equip slot or direct-use
enum class ArmItem : std::uint8_t {
    k_grenade,
    k_protector_turret,
    k_marker_turret,
    k_weapon,
    k_grapple,
    k_flag,
};

/// \brief Number of ArmItem values -- the wire-decode range check (sync/serialization) rejects
///   any raw byte at/past this.
inline constexpr std::size_t k_arm_item_count = 6;

/// \brief `item`'s config token: "grenade" / "protector" / "marker" / "weapon" / "grapple" /
///   "flag" -- what
///   the `loadouts` config domain's `loadout_N_arm_item` field stores on disk. A loadout may never
///   validly request "flag" (`validateLoadout` rejects it), but the token round-trips one-to-one
///   regardless.
[[nodiscard]] constexpr std::string_view armItemToken(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return "grenade";
        case ArmItem::k_protector_turret:
            return "protector";
        case ArmItem::k_marker_turret:
            return "marker";
        case ArmItem::k_weapon:
            return "weapon";
        case ArmItem::k_grapple:
            return "grapple";
        case ArmItem::k_flag:
            return "flag";
    }
    return "grenade";
}

/// \brief The inverse of `armItemToken`: the `ArmItem` whose token equals `token`, or the default
///   (`k_grenade`) for an unrecognized token.
[[nodiscard]] constexpr ArmItem armItemFromToken(std::string_view token) {
    if (token == "protector") return ArmItem::k_protector_turret;
    if (token == "marker") return ArmItem::k_marker_turret;
    if (token == "weapon") return ArmItem::k_weapon;
    if (token == "grapple") return ArmItem::k_grapple;
    if (token == "flag") return ArmItem::k_flag;
    return ArmItem::k_grenade;
}

}  // namespace game
}  // namespace unbound
