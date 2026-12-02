/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string_view>  // for string_view

#include "unbound/common/fundamental_types.hpp"  // for U8, I32
#include "unbound/common/suit/suit_type.hpp"     // for SuitType
#include "unbound/common/units.hpp"  // for KilogramF64, MilliMeterI32, NanosecondI64, PerMilliMeterF64

namespace unbound {
inline namespace common {
namespace suit {

/// \brief How many weapons of each size class a suit may carry across its numbered weapon
///   positions, wherever they sit. A weapon of class c may also use a slot of any larger class.
struct WeaponCapacity {
    U8 sidearm = 0;
    U8 small = 0;
    U8 medium = 0;
    U8 large = 0;
};

/// \brief Static properties of one \ref SuitType, the design data of a suit.
///   Everything derived from it (capsule, thrust, dash) lives in kinematics/suit.hpp.
/// \todo ISSUE 26-09-28-15 Remaining floats in //unbound/common
struct SuitDescription {
    SuitType type;                  ///< key; equals the entry's index in \ref k_suits
    std::string_view name;          ///< lowercase, as spelled in config files ("light")
    std::string_view display_name;  ///< what a player reads ("Light")
    KilogramF64 mass;
    MilliMeterI32 height;  ///< capsule height, feet to head top
    MilliMeterI32 radius;  ///< capsule radius
    I32 armor;             ///< armor hitpoints at spawn
    /// Hitpoints taken off each damage instance that reaches armor. Never applies to the shield.
    /// >= 0 for every row.
    I32 armor_damage_reduction;
    I32 energy;  ///< energy pool
    I32 energy_regen_per_second;
    I32 dash_energy_cost;  ///< energy one dash spends; its share of `energy` rises with the suit
                           ///< (see `k_suits`)
    U8 thruster_count;
    /// The suit's air drag force relative to the light suit's; the drag deceleration it causes is
    /// `airDrag` (suits.hpp), which divides by mass. > 0.
    U8 relative_air_drag;
    WeaponCapacity capacity;
    U8 grenades;  ///< grenade pouch size
    /// Time from a weapon-slot switch until the new slot may fire; also the swap animation's
    /// length (animation/weapon_motion.hpp `slotSwitchProgress`). > 0 for every row.
    NanosecondI64 slot_switch_duration;
};

}  // namespace suit
}  // namespace common
}  // namespace unbound
