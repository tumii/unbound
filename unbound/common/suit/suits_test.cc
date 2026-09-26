#include "unbound/common/suit/suits.hpp"

#include <gtest/gtest.h>

#include <cctype>
#include <optional>
#include <string>
#include <string_view>

namespace unbound::suit {
namespace {

constexpr SuitType k_all[] = {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy};

TEST(DescribeTest, EachRowIsKeyedByItsType) {
    for (SuitType const t : k_all) EXPECT_EQ(describe(t).type, t) << name(t);
}

TEST(DescribeTest, EachRowKeepsTheDocumentedInvariants) {
    for (SuitType const t : k_all) {
        SuitDescription const& d = describe(t);
        EXPECT_GT(d.mass, 0.0 * kg) << d.name;
        EXPECT_GT(d.radius, 0.0 * mm) << d.name;
        EXPECT_GT(d.energy, 0) << d.name;
        EXPECT_GT(d.energy_regen_per_second, 0) << d.name;
        EXPECT_GT(d.air_drag, 0.0 / mm) << d.name;
        EXPECT_GT(d.height, 2.0 * d.radius) << d.name;
        EXPECT_GT(d.dash_energy_cost, 0) << d.name;
        EXPECT_LE(d.dash_energy_cost, d.energy) << d.name;
        EXPECT_GE(d.thruster_count, 1) << d.name;
    }
}

TEST(SuitNameTest, NamesAndDisplayNamesArePairwiseDistinct) {
    for (SuitType const a : k_all) {
        for (SuitType const b : k_all) {
            if (a == b) continue;
            EXPECT_NE(name(a), name(b));
            EXPECT_NE(displayName(a), displayName(b));
        }
    }
}

TEST(SuitNameTest, NamesAreLowercase) {
    for (SuitType const t : k_all) {
        std::string lower{name(t)};
        for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        EXPECT_EQ(name(t), lower);
    }
}

TEST(SuitFromNameTest, EveryNameRoundTrips) {
    for (SuitType const t : k_all) EXPECT_EQ(suitFromName(name(t)), t) << name(t);
}

TEST(SuitFromNameTest, NonNamesGiveNothing) {
    EXPECT_EQ(suitFromName(""), std::nullopt);
    EXPECT_EQ(suitFromName(" light"), std::nullopt);
    EXPECT_EQ(suitFromName("light "), std::nullopt);
    EXPECT_EQ(suitFromName("LIGHT"), std::nullopt);
    EXPECT_EQ(suitFromName("bot_light"), std::nullopt);
    EXPECT_EQ(suitFromName("unknown"), std::nullopt);
}

TEST(SuitFromNameTest, DisplayNamesThatDifferFromTheNameGiveNothing) {
    for (SuitType const t : k_all) {
        if (displayName(t) == name(t)) continue;
        EXPECT_EQ(suitFromName(displayName(t)), std::nullopt) << displayName(t);
    }
}

TEST(WeaponPositionCountTest, EqualsTheSumOfTheCapacityCounts) {
    for (SuitType const t : k_all) {
        WeaponCapacity const& c = describe(t).capacity;
        EXPECT_EQ(weaponPositionCount(t), c.sidearm + c.small + c.medium + c.large) << name(t);
    }
}

TEST(WeaponPositionCountTest, StrictlyIncreasesLightMediumHeavy) {
    EXPECT_LT(weaponPositionCount(SuitType::k_light), weaponPositionCount(SuitType::k_medium));
    EXPECT_LT(weaponPositionCount(SuitType::k_medium), weaponPositionCount(SuitType::k_heavy));
}

}  // namespace
}  // namespace unbound::suit
