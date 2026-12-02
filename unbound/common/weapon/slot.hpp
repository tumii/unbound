/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/enum.hpp"                      // for toUnderlying
#include "unbound/common/weapon/weapon_categories.hpp"  // for WeaponCategoryType

namespace unbound {
inline namespace common {

/// \brief Whether a slot of category `available` can hold a weapon whose own category is
///   `required`.
/// \detail Melee and sidearm are always available; small/medium/large are the "default" weapon
///   sizes, gated by armor class. Declaration order of
///   `weapon::WeaponCategoryType` from melee to large doubles as a capacity ranking: a slot of
///   category `available` can hold any weapon whose own category is <= `available` (a large slot
///   can also take a small weapon; a small slot can't take a large one). melee/sidearm aren't
///   really "smaller" militarily, but they sit lowest on the same ranking for this prototype's
///   simplified check. `k_arm` sits outside the ranking: an arm slot holds only arm weapons and an
///   arm weapon fits only an arm slot; `k_none` fits nothing.
constexpr bool slotMeetsCapacity(weapon::WeaponCategoryType required,
                                 weapon::WeaponCategoryType available) {
    if (required == weapon::WeaponCategoryType::k_none ||
        available == weapon::WeaponCategoryType::k_none) {
        return false;
    }
    if (required == weapon::WeaponCategoryType::k_arm ||
        available == weapon::WeaponCategoryType::k_arm) {
        return required == available;
    }
    return toUnderlying(available) >= toUnderlying(required);
}

}  // namespace common
}  // namespace unbound
