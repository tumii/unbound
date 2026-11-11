#pragma once

#include <array>
#include <cstdint>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/suit/hold_table.hpp"

// The accepted deviations of the shipped hold rows: the robot-arm samples (`k_large`, `k_arm`)
// that break the reach, clip or gun-share rule while keeping the barrel along the aim. Data only;
// the predicates that find them live in tools/arm_layout/hold_search.hpp, and
// `search --hold --report` prints this table.
namespace unbound::tools {

/// \brief Which hold rule a robot-arm sample is allowed to break: `k_reach` the holder's
///   comfortable reach, `k_arm_clip` the holder's clip count, `k_gun_clip` the gun's clip count,
///   `k_gun_share` the gun's view share inside the strict band.
enum class HoldYieldKind : U8 { k_reach, k_arm_clip, k_gun_clip, k_gun_share };

/// \brief One accepted deviation of the shipped hold rows: `suit` holding `weapon` on `cls`
///   (`k_large` or `k_arm`) at view pitch `pitch_deg` (whole degrees) breaks `kind`'s rule;
///   `value` the report's measure of that sample (`holdYieldValue`).
struct HoldYield {
    suit::SuitType suit;
    HoldClass cls;
    weapon::WeaponType weapon;
    std::int16_t pitch_deg;
    HoldYieldKind kind;
    double value;
};

/// \brief Every yield of the shipped rows (`k_hold_curves`), as `search --hold --report` prints
///   them, in its order (suit, class, weapon, pitch; kinds in `HoldYieldKind` order within one
///   sample). Complete and exact: every sample of `holdReport` with a `holdYieldKinds` entry has
///   its entry here at `holdYieldValue`, and every entry here is such a sample. The barrel rule
///   (2 degrees at every pitch) comes first; a tuning pass that moves a key to remove a yield
///   deletes its entry (the report prints the new list).
inline constexpr std::array<HoldYield, 0> k_hold_yields{{}};

}  // namespace unbound::tools
