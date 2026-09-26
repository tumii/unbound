#pragma once

#include <string_view>  // for string_view

#include "unbound/common/fundamental_types.hpp"  // for U8, I32
#include "unbound/common/suit/suit_type.hpp"     // for SuitType
#include "unbound/common/units.hpp"              // for KilogramF64, MilliMeterF64, PerMilliMeterF64

namespace unbound {
inline namespace common {
namespace suit {

/// \brief How many weapons of each size class a suit may carry across its numbered weapon
///   positions, wherever they sit. A weapon of class c may also use a slot of any larger class
///   (the rule lives in physics/loadout.hpp `capacityHolds`).
struct WeaponCapacity {
    U8 sidearm = 0;
    U8 small = 0;
    U8 medium = 0;
    U8 large = 0;
};

/// \brief Static properties of one \ref SuitType, the design data of csvs/unbound - numbers -
///   armors.csv. Everything derived from it (capsule, thrust, dash) lives in physics/suit.hpp.
struct SuitDescription {
    SuitType type;                  ///< key; equals the entry's index in \ref k_suits
    std::string_view name;          ///< lowercase, as spelled in config files ("light")
    std::string_view display_name;  ///< what a player reads ("Light")
    KilogramF64 mass;
    MilliMeterF64 height;  ///< capsule height, feet to head top
    MilliMeterF64 radius;  ///< capsule radius
    I32 armor;             ///< armor hitpoints at spawn
    I32 energy;            ///< energy pool
    I32 energy_regen_per_second;
    I32 dash_energy_cost;
    U8 thruster_count;
    PerMilliMeterF64 air_drag;  ///< times speed times velocity gives the drag deceleration
    WeaponCapacity capacity;
    U8 grenades;  ///< grenade pouch size
};

}  // namespace suit
}  // namespace common
}  // namespace unbound
