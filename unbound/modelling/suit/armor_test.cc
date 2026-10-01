#include "unbound/modelling/suit/armor.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

// PLAN-deep-plates test contract: armorLayout's static_asserted relations, checked at run time
// for every suit, and its use in a constant expression. No layout number is pinned.
namespace unbound {
namespace {

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

// Constant-expression use: the layout of a suit is usable at compile time.
constexpr ArmorLayout k_medium_layout = armorLayout(suit::SuitType::k_medium);
static_assert(k_medium_layout.plate_thickness > 0 * mm);

TEST(ArmorLayoutTest, IsTheTableEntryOfTheSuit) {
    for (suit::SuitType const s : k_suits) {
        EXPECT_EQ(armorLayout(s), k_armor_layouts[static_cast<std::size_t>(s)]);
    }
}

void expectBandValid(PlateBand const& band) {
    if (band.rows == 0) return;
    EXPECT_GE(band.plates, 3);
    EXPECT_GT(band.arc_percent, 0);
    EXPECT_LE(band.arc_percent, 100);
}

TEST(ArmorLayoutTest, EverySuitsLayoutKeepsThePerSuitRelations) {
    for (suit::SuitType const s : k_suits) {
        SCOPED_TRACE(static_cast<int>(s));
        ArmorLayout const a = armorLayout(s);
        EXPECT_GT(a.plate_thickness, 0 * mm);
        expectBandValid(a.upper_arm);
        expectBandValid(a.forearm);
        expectBandValid(a.thigh);
        expectBandValid(a.shin);
        EXPECT_LT(a.limb_overlap_percent, 100);
        EXPECT_LT(a.chevron_overlap_percent, 100);
        EXPECT_GE(a.helmet_facets, 6);
        EXPECT_GE(a.helmet_optics, 6);
        EXPECT_LE(a.helmet_optics, 8);
        EXPECT_GT(a.forearm.rows, 0);
        EXPECT_GT(a.shin.rows, 0);
        EXPECT_GT(a.chest_chevrons, 0);
    }
}

TEST(ArmorLayoutTest, TheLightHasNoUpperArmBandNoThighBandAndNoAbdomenChevrons) {
    ArmorLayout const light = armorLayout(suit::SuitType::k_light);
    EXPECT_EQ(light.upper_arm.rows, 0);
    EXPECT_EQ(light.thigh.rows, 0);
    EXPECT_EQ(light.abdomen_chevrons, 0);
}

TEST(ArmorLayoutTest, TheHeavyEqualsTheMediumButForANotThinnerPlate) {
    ArmorLayout const medium = armorLayout(suit::SuitType::k_medium);
    ArmorLayout heavy = armorLayout(suit::SuitType::k_heavy);
    EXPECT_GE(heavy.plate_thickness, medium.plate_thickness);
    heavy.plate_thickness = medium.plate_thickness;
    EXPECT_EQ(heavy, medium);
}

}  // namespace
}  // namespace unbound
