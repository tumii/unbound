/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// buckler_dome.hpp's bucklerDomeRadius: the relation to the suit capsule it promises.
#include "unbound/kinematics/buckler_dome.hpp"

#include <gtest/gtest.h>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"

namespace unbound {
namespace {

TEST(BucklerDomeRadiusTest, IsLargerThanHalfTheCapsuleHeightForEverySuit) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        Length const half_height = suitCapsule(row.type).heightMm() / 2.0;
        EXPECT_GT(bucklerDomeRadius(row.type), half_height) << row.name;
    }
}

TEST(BucklerDomeRadiusTest, ContainsTheCapsuleRadiusSoTheBodyIsInsideTheDome) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        Length const capsule_r = suitCapsule(row.type).radius_mm;
        EXPECT_GT(bucklerDomeRadius(row.type), capsule_r) << row.name;
    }
}

TEST(BucklerDomeRadiusTest, ScalesWithTheCapsuleHeight) {
    for (suit::SuitDescription const& a : suit::k_suits) {
        for (suit::SuitDescription const& b : suit::k_suits) {
            if (suitCapsule(a.type).heightMm() < suitCapsule(b.type).heightMm())
                EXPECT_LT(bucklerDomeRadius(a.type), bucklerDomeRadius(b.type))
                    << a.name << " vs " << b.name;
        }
    }
}

}  // namespace
}  // namespace unbound
