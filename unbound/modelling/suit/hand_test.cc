/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/suit/hand.hpp"

#include <gtest/gtest.h>

#include <array>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};

DigitGeometry const& digitOf(HandGeometry const& hand, Digit d) {
    return hand.digits[toUnderlying(d)];
}

// The \detail formulas, recomputed from each suit's proportions.
TEST(BuildHandTest, FollowsTheDocumentedFormulasOnEverySuit) {
    for (suit::SuitType const t : k_suits) {
        BodyProportions const& p = suitGeometry(t).body_proportions;
        HandGeometry const hand = buildHand(p);
        MilliMeterI32 const lh = p.forearm_length * 18 / 25;
        MilliMeterI32 const a = lh * 11 / 50;
        MilliMeterI32 const b = lh / 4;
        MilliMeterI32 const c = lh / 12;
        MilliMeterI32 const t16 = lh / 16;
        EXPECT_EQ(hand.palm_half, (FrameOffsetMm{.right = a, .forward = b, .up = c}))
            << suit::name(t);
        EXPECT_TRUE(hand.wrist_to_palm == b + p.forearm_radius.end) << suit::name(t);
        EXPECT_TRUE(hand.grip_span == a + t16) << suit::name(t);

        DigitGeometry const& thumb = digitOf(hand, Digit::k_thumb);
        EXPECT_EQ(thumb.knuckle, (FrameOffsetMm{.right = -a, .forward = 0 * mm, .up = 0 * mm}))
            << suit::name(t);
        EXPECT_TRUE(thumb.proximal_length == lh / 4) << suit::name(t);
        EXPECT_TRUE(thumb.distal_length == lh / 5) << suit::name(t);
        EXPECT_TRUE(thumb.half_width == t16) << suit::name(t);

        DigitGeometry const& index = digitOf(hand, Digit::k_index);
        EXPECT_EQ(index.knuckle, (FrameOffsetMm{.right = -(a * 3 / 4), .forward = b, .up = 0 * mm}))
            << suit::name(t);
        EXPECT_TRUE(index.proximal_length == lh * 3 / 10) << suit::name(t);
        EXPECT_TRUE(index.distal_length == lh / 5) << suit::name(t);
        EXPECT_TRUE(index.half_width == a / 4) << suit::name(t);

        DigitGeometry const& mitt = digitOf(hand, Digit::k_mitt);
        EXPECT_EQ(mitt.knuckle, (FrameOffsetMm{.right = a / 4, .forward = b, .up = 0 * mm}))
            << suit::name(t);
        EXPECT_TRUE(mitt.proximal_length == index.proximal_length) << suit::name(t);
        EXPECT_TRUE(mitt.distal_length == index.distal_length) << suit::name(t);
        EXPECT_TRUE(mitt.half_width == a * 3 / 4) << suit::name(t);

        for (DigitGeometry const& d : hand.digits) {
            EXPECT_TRUE(d.half_thickness == t16) << suit::name(t);
        }
    }
}

TEST(BuildHandTest, IndexAndMittSitSideBySideOnThePalmsFrontEdge) {
    for (suit::SuitType const t : k_suits) {
        HandGeometry const hand = buildHand(suitGeometry(t).body_proportions);
        MilliMeterI32 const a = hand.palm_half.right;
        DigitGeometry const& index = digitOf(hand, Digit::k_index);
        DigitGeometry const& mitt = digitOf(hand, Digit::k_mitt);
        EXPECT_TRUE(index.knuckle.forward == hand.palm_half.forward) << suit::name(t);
        EXPECT_TRUE(mitt.knuckle.forward == hand.palm_half.forward) << suit::name(t);
        // The index is on the thumb side (-right) of the mitt, and they touch.
        EXPECT_TRUE(index.knuckle.right < mitt.knuckle.right) << suit::name(t);
        EXPECT_TRUE(index.knuckle.right + index.half_width == mitt.knuckle.right - mitt.half_width)
            << suit::name(t);
        // Both within the palm's width.
        EXPECT_TRUE(index.knuckle.right - index.half_width >= -a) << suit::name(t);
        EXPECT_TRUE(mitt.knuckle.right + mitt.half_width <= a) << suit::name(t);
    }
}

TEST(BuildHandTest, ThumbKnuckleIsOnThePalmsThumbSideEdge) {
    for (suit::SuitType const t : k_suits) {
        HandGeometry const hand = buildHand(suitGeometry(t).body_proportions);
        DigitGeometry const& thumb = digitOf(hand, Digit::k_thumb);
        EXPECT_TRUE(thumb.knuckle.right == -hand.palm_half.right) << suit::name(t);
        EXPECT_TRUE(thumb.knuckle.right < 0 * mm) << suit::name(t);
    }
}

TEST(BuildHandTest, DigitHalfThicknessIsBelowThePalmsHalfThickness) {
    for (suit::SuitType const t : k_suits) {
        HandGeometry const hand = buildHand(suitGeometry(t).body_proportions);
        for (DigitGeometry const& d : hand.digits) {
            EXPECT_TRUE(d.half_thickness < hand.palm_half.up) << suit::name(t);
        }
    }
}

TEST(SuitHandTest, IsBuildHandOfTheSuitsProportions) {
    for (suit::SuitType const t : k_suits) {
        EXPECT_EQ(suitHand(t), buildHand(suitGeometry(t).body_proportions)) << suit::name(t);
    }
}

TEST(SuitHandTest, HoldsTheStaticAssertedRelations) {
    for (suit::SuitType const t : k_suits) {
        HandGeometry const& hand = suitHand(t);
        EXPECT_TRUE(hand.palm_half.right >= k_weapon_trigger_half_extents.up) << suit::name(t);
        DigitGeometry const& mitt = digitOf(hand, Digit::k_mitt);
        EXPECT_TRUE(mitt.proximal_length >=
                    2 * k_weapon_trigger_half_extents.right + mitt.half_thickness)
            << suit::name(t);
        EXPECT_TRUE(mitt.proximal_length - mitt.half_thickness >
                    k_weapon_trigger_half_extents.right + hand.palm_half.up)
            << suit::name(t);
        EXPECT_TRUE(hand.palm_half.right > 0 * mm) << suit::name(t);
        EXPECT_TRUE(hand.palm_half.forward > 0 * mm) << suit::name(t);
        EXPECT_TRUE(hand.palm_half.up > 0 * mm) << suit::name(t);
        for (DigitGeometry const& d : hand.digits) {
            EXPECT_TRUE(d.proximal_length > 0 * mm) << suit::name(t);
            EXPECT_TRUE(d.distal_length > 0 * mm) << suit::name(t);
            EXPECT_TRUE(d.half_width > 0 * mm) << suit::name(t);
            EXPECT_TRUE(d.half_thickness > 0 * mm) << suit::name(t);
        }
        EXPECT_TRUE(hand.wrist_to_palm > hand.palm_half.forward) << suit::name(t);
    }
}

// Constant-expression use.
static_assert(buildHand(suitGeometry(suit::SuitType::k_medium).body_proportions) ==
                  suitHand(suit::SuitType::k_medium),
              "BuildHandIsConstexpr");
static_assert(suitHand(suit::SuitType::k_heavy).grip_span > 0 * mm, "SuitHandIsConstexpr");

}  // namespace
}  // namespace unbound
