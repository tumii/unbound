#include "unbound/modelling/suit/gripper.hpp"

#include <gtest/gtest.h>

#include <array>
#include <utility>
#include <vector>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};

// Several radii: odd values to exercise truncation, plus every arm radius the suits use.
std::vector<MilliMeterI32> radii() {
    std::vector<MilliMeterI32> out{1 * mm, 7 * mm, 13 * mm, 35 * mm, 101 * mm};
    for (suit::SuitType const t : k_suits) {
        out.push_back(suitGeometry(t).arm.segment_radius);
        CarrierArms const& c = suitGeometry(t).carriers;
        for (CarrierArmGeometry const& arm : {c.small_pair, c.medium_pair, c.large_arm}) {
            if (arm.segment_count > 0) out.push_back(arm.segment_radius);
        }
    }
    return out;
}

TEST(HandGripperTest, FollowsTheDocumentedFormulas) {
    for (MilliMeterI32 const r : radii()) {
        GripperGeometry const g = handGripper(r);
        MilliMeterI32 const hub = r * 6 / 5;
        MilliMeterI32 const length = r * 3 / 2;
        MilliMeterI32 const hw = r * 2 / 5;
        EXPECT_EQ(g.kind, GripperKind::k_hand);
        EXPECT_TRUE(g.hub_radius == hub);
        EXPECT_TRUE(g.segment_length == length);
        EXPECT_TRUE(g.half_width == hw);
        EXPECT_TRUE(g.half_thickness == r * 3 / 10);
        EXPECT_TRUE(g.grasp_offset == hub + length / 2);
        EXPECT_EQ(g.digit_count, 3);
        EXPECT_EQ(g.segment_count, 2);
        EXPECT_EQ(g.knuckle[0],
                  (FrameOffsetMm{.right = -(hw * 6 / 5), .forward = 0 * mm, .up = hub * 4 / 5}));
        EXPECT_EQ(g.knuckle[1],
                  (FrameOffsetMm{.right = hw * 6 / 5, .forward = 0 * mm, .up = hub * 4 / 5}));
        EXPECT_EQ(g.knuckle[2],
                  (FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = -(hub * 4 / 5)}));
    }
}

TEST(HandGripperTest, FingersMirrorAcrossRightAndThumbOpposes) {
    for (MilliMeterI32 const r : radii()) {
        GripperGeometry const g = handGripper(r);
        EXPECT_TRUE(g.knuckle[0].right == -g.knuckle[1].right);
        EXPECT_TRUE(g.knuckle[0].up == g.knuckle[1].up);
        EXPECT_TRUE(g.knuckle[0].forward == g.knuckle[1].forward);
        if (r >= 2 * mm) {
            EXPECT_TRUE(g.knuckle[0].up > 0 * mm);
            EXPECT_TRUE(g.knuckle[2].up < 0 * mm);
        }
    }
}

TEST(ClampGripperTest, FollowsTheDocumentedFormulas) {
    for (MilliMeterI32 const r : radii()) {
        GripperGeometry const g = clampGripper(r);
        MilliMeterI32 const hub = r * 6 / 5;
        MilliMeterI32 const length = r * 3;
        EXPECT_EQ(g.kind, GripperKind::k_clamp);
        EXPECT_TRUE(g.hub_radius == hub);
        EXPECT_TRUE(g.segment_length == length);
        EXPECT_TRUE(g.half_width == r * 4 / 5);
        EXPECT_TRUE(g.half_thickness == r / 2);
        EXPECT_TRUE(g.grasp_offset == hub + length * 3 / 4);
        EXPECT_EQ(g.digit_count, 2);
        EXPECT_EQ(g.segment_count, 1);
        EXPECT_EQ(g.knuckle[0],
                  (FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = hub * 4 / 5}));
        EXPECT_EQ(g.knuckle[1],
                  (FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = -(hub * 4 / 5)}));
        EXPECT_EQ(g.knuckle[2], (FrameOffsetMm{}));
    }
}

TEST(ClampGripperTest, JawsMirrorAcrossUp) {
    for (MilliMeterI32 const r : radii()) {
        GripperGeometry const g = clampGripper(r);
        EXPECT_EQ(g.knuckle[0].right, g.knuckle[1].right);
        EXPECT_EQ(g.knuckle[0].forward, g.knuckle[1].forward);
        EXPECT_TRUE(g.knuckle[0].up == -g.knuckle[1].up);
    }
}

// Both builders are usable in constant expressions.
static_assert(handGripper(35 * mm).digit_count == 3);
static_assert(clampGripper(35 * mm).digit_count == 2);
static_assert(handGripper(20 * mm) == handGripper(20 * mm));

TEST(UtilityGripperTest, IsTheHandOfTheArmRadiusWithGraspInsideTheLastSegment) {
    for (suit::SuitType const t : k_suits) {
        GripperGeometry const g = utilityGripper(t);
        EXPECT_EQ(g, handGripper(suitGeometry(t).arm.segment_radius)) << suit::name(t);
        EXPECT_TRUE(g.grasp_offset < suitGeometry(t).arm.segment_lengths.back()) << suit::name(t);
    }
}

TEST(CarrierGripperTest, IsTheDocumentedGripperOfEveryPresentCarrier) {
    for (suit::SuitType const t : k_suits) {
        CarrierArms const& c = suitGeometry(t).carriers;
        std::array<std::pair<CarrierArmGeometry, weapon::WeaponCategoryType>, 3> const arms{{
            {c.small_pair, weapon::WeaponCategoryType::k_small},
            {c.medium_pair, weapon::WeaponCategoryType::k_medium},
            {c.large_arm, weapon::WeaponCategoryType::k_large},
        }};
        for (auto const& [arm, category] : arms) {
            if (arm.segment_count == 0) continue;
            GripperGeometry const g = carrierGripper(t, category);
            GripperGeometry const expected = category == weapon::WeaponCategoryType::k_large
                                                 ? handGripper(arm.segment_radius)
                                                 : clampGripper(arm.segment_radius);
            EXPECT_EQ(g, expected) << suit::name(t);
            EXPECT_TRUE(g.grasp_offset < arm.segment_length) << suit::name(t);
        }
    }
}

}  // namespace
}  // namespace unbound
