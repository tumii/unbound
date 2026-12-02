/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// weaponSpinup's documented table invariants -- only the three chainguns spin
// up, S < M < L, each a whole number of physics ticks. The numbers themselves are not pinned.

#include "gtest/gtest.h"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr NanosecondI64 k_tick = 10'000'000 * ns;

bool isChaingun(WeaponType w) {
    return w == WeaponType::k_chaingun_s || w == WeaponType::k_chaingun_m ||
           w == WeaponType::k_chaingun_l;
}

TEST(WeaponSpinupTest, ChaingunsSpinUpStrictlyLongerBySize) {
    NanosecondI64 const s = weaponSpinup(WeaponType::k_chaingun_s);
    NanosecondI64 const m = weaponSpinup(WeaponType::k_chaingun_m);
    NanosecondI64 const l = weaponSpinup(WeaponType::k_chaingun_l);
    EXPECT_GT(s, 0 * ns);
    EXPECT_LT(s, m);
    EXPECT_LT(m, l);
}

TEST(WeaponSpinupTest, ChaingunSpinupsAreWholeTicks) {
    for (WeaponType const w :
         {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l}) {
        EXPECT_EQ(weaponSpinup(w) % k_tick, 0 * ns) << static_cast<int>(w);
    }
}

TEST(WeaponSpinupTest, EveryOtherWeaponHasNoSpinup) {
    for (auto i = 0U; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (isChaingun(w)) continue;
        EXPECT_EQ(weaponSpinup(w), 0 * ns) << i;
    }
}

}  // namespace
}  // namespace unbound
