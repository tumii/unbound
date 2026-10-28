#include "unbound/kinematics/weapon_ttk.hpp"

#include <gtest/gtest.h>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

TEST(WeaponTtk, EverySlotRowHasATimeToKillForEverySuit) {
    for (weapon::WeaponDescription const& weapon : weapon::k_weapons) {
        if (!isSlotDamageRow(weapon.type)) continue;
        for (suit::SuitDescription const& suit : suit::k_suits) {
            EXPECT_TRUE(timeToKill(weapon.type, suit.type).has_value()) << weapon.name;
            EXPECT_GT(hitsToKill(weapon.type, suit.type), 0) << weapon.name;
        }
    }
}

}  // namespace
}  // namespace unbound
