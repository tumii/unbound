// steady_pitch.hpp's grip tops: gripPitchTop is a gun's own entry of k_grip_pitch_tops (one per
// suit and gun) and k_grip_everywhere_deg, the steepest view pitch, for a gun without one.

#include "unbound/modelling/suit/steady_pitch.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

TEST(GripPitchTopTest, IsTheGunsEntryOfTheTable) {
    for (GripPitchEntry const& e : k_grip_pitch_tops) {
        EXPECT_EQ(gripPitchTop(e.suit, e.weapon), e.top_deg)
            << suit::name(e.suit) << " " << weapon::name(e.weapon);
    }
}

// "Its entry": no suit and gun is listed twice, so the lookup is unambiguous.
TEST(GripPitchTopTest, NoSuitAndGunIsListedTwice) {
    for (std::size_t i = 0; i < k_grip_pitch_tops.size(); ++i) {
        for (std::size_t j = i + 1; j < k_grip_pitch_tops.size(); ++j) {
            EXPECT_FALSE(k_grip_pitch_tops[i].suit == k_grip_pitch_tops[j].suit &&
                         k_grip_pitch_tops[i].weapon == k_grip_pitch_tops[j].weapon)
                << i << " " << j;
        }
    }
}

// A gun without an entry grips at every pitch: k_grip_everywhere_deg, the steepest view pitch.
TEST(GripPitchTopTest, AGunWithoutAnEntryGripsEverywhere) {
    EXPECT_EQ(k_grip_everywhere_deg, 89);
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(gripPitchTop(s, weapon::WeaponType::k_none), k_grip_everywhere_deg)
            << suit::name(s);
    }
}

// No top lies above the steepest view pitch.
TEST(GripPitchTopTest, NoTopIsAboveTheSteepestPitch) {
    for (GripPitchEntry const& e : k_grip_pitch_tops) {
        EXPECT_LE(e.top_deg, k_grip_everywhere_deg) << weapon::name(e.weapon);
    }
}

}  // namespace
}  // namespace unbound
