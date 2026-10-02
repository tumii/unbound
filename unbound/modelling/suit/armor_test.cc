#include "unbound/modelling/suit/armor.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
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
        EXPECT_GT(a.scale_width, 0 * mm);
        EXPECT_LE(a.scale_width, a.scale_length);
        expectBandValid(a.thigh);
        EXPECT_LT(a.scale_overlap_percent, 100);
        EXPECT_LT(a.chevron_overlap_percent, 100);
        for (U8 const span : {a.neck_chevron_span_percent, a.chest_chevron_span_percent,
                              a.abdomen_top_span_percent, a.abdomen_bottom_span_percent}) {
            EXPECT_GT(span, 0);
            EXPECT_LT(span, 100);
        }
        EXPECT_LE(a.neck_chevron_span_percent, a.chest_chevron_span_percent);
        EXPECT_LE(a.abdomen_bottom_span_percent, a.abdomen_top_span_percent);
        EXPECT_LE(a.abdomen_top_span_percent, a.chest_chevron_span_percent);
        EXPECT_EQ(a.chest_scales, a.chest_chevrons == 0);
        if (a.abdomen_chevrons > 0) EXPECT_GT(a.chest_chevrons, 0);
        EXPECT_GE(a.helmet_facets, 6);
        EXPECT_EQ(a.helmet_optics % 2, 0);
        EXPECT_GE(a.helmet_optics, 6);
        EXPECT_LE(a.helmet_optics, 8);
        EXPECT_GE(a.shin_chevrons, 1);
        EXPECT_GE(a.helmet_crest_plates, 1);
        EXPECT_TRUE(detail::armorLayoutValid(a));
    }
}

TEST(ArmorLayoutTest, ASpanIsValidExactlyStrictlyBetweenZeroAndAHundred) {
    EXPECT_FALSE(detail::spanValid(0));
    EXPECT_TRUE(detail::spanValid(1));
    EXPECT_TRUE(detail::spanValid(99));
    EXPECT_FALSE(detail::spanValid(100));
    EXPECT_FALSE(detail::spanValid(255));
}

TEST(ArmorLayoutTest, ALayoutBreakingAPerSuitClauseIsNotValid) {
    ArmorLayout const medium = armorLayout(suit::SuitType::k_medium);
    ArmorLayout a = medium;
    a.helmet_crest_plates = 0;
    EXPECT_FALSE(detail::armorLayoutValid(a));
    a = medium;
    a.shin_chevrons = 0;
    EXPECT_FALSE(detail::armorLayoutValid(a));
    a = medium;
    a.chest_scales = true;  // breast covered two ways
    EXPECT_FALSE(detail::armorLayoutValid(a));
    a = medium;
    a.neck_chevron_span_percent = static_cast<U8>(a.chest_chevron_span_percent + 1);
    EXPECT_FALSE(detail::armorLayoutValid(a));
    a = medium;
    a.helmet_optics = 7;
    EXPECT_FALSE(detail::armorLayoutValid(a));
}

TEST(ArmorLayoutTest, TheLightWearsNoScaleMailNoTorsoChevronsAndFewerShoulderChevrons) {
    ArmorLayout const light = armorLayout(suit::SuitType::k_light);
    EXPECT_FALSE(light.scale_mail);
    EXPECT_EQ(light.chest_chevrons, 0);
    EXPECT_EQ(light.abdomen_chevrons, 0);
    EXPECT_LT(light.shoulder_chevrons, armorLayout(suit::SuitType::k_medium).shoulder_chevrons);
}

TEST(ArmorLayoutTest, TheMediumHasMoreShinChevronsAndMoreOpticsThanTheLight) {
    ArmorLayout const light = armorLayout(suit::SuitType::k_light);
    ArmorLayout const medium = armorLayout(suit::SuitType::k_medium);
    EXPECT_GT(medium.shin_chevrons, light.shin_chevrons);
    EXPECT_GT(medium.helmet_optics, light.helmet_optics);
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
