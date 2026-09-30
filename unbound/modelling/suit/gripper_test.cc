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
    std::vector<MilliMeterI32> out{13 * mm, 35 * mm, 101 * mm};
    for (suit::SuitType const t : k_suits) {
        out.push_back(suitGeometry(t).arm.segment_radius);
        CarrierArms const& c = suitGeometry(t).carriers;
        for (CarrierArmGeometry const& arm : {c.small_pair, c.medium_pair, c.large_arm}) {
            if (arm.segment_count > 0) out.push_back(arm.segment_radius);
        }
    }
    return out;
}

// Relations every gripper keeps, whatever its ratios: the hub is wider than the arm, knuckles sit
// on the hub, digits have positive size and the held point lies beyond the hub.
void expectGripperRelations(GripperGeometry const& g, MilliMeterI32 r) {
    EXPECT_TRUE(g.hub_radius > r) << r.numerical_value_in(mm);
    EXPECT_TRUE(g.segment_length > 0 * mm);
    EXPECT_TRUE(g.half_width > 0 * mm);
    EXPECT_TRUE(g.half_thickness > 0 * mm);
    EXPECT_TRUE(g.grasp_offset > g.hub_radius);
    for (std::size_t i = 0; i < g.digit_count; ++i) {
        FrameOffsetMm const& k = g.knuckle[i];
        EXPECT_TRUE(k.right <= g.hub_radius && -k.right <= g.hub_radius) << i;
        EXPECT_TRUE(k.up <= g.hub_radius && -k.up <= g.hub_radius) << i;
        EXPECT_TRUE(k.up != 0 * mm) << i;
    }
    for (std::size_t i = g.digit_count; i < k_gripper_digit_max; ++i) {
        EXPECT_EQ(g.knuckle[i], FrameOffsetMm{}) << i;
    }
}

// Every size of the gripper is non-decreasing in the arm radius.
void expectMonotonicInRadius(GripperGeometry (*build)(MilliMeterI32)) {
    for (int r = 20; r < 120; ++r) {
        GripperGeometry const a = build(r * mm);
        GripperGeometry const b = build((r + 1) * mm);
        EXPECT_TRUE(a.hub_radius <= b.hub_radius) << r;
        EXPECT_TRUE(a.segment_length <= b.segment_length) << r;
        EXPECT_TRUE(a.half_width <= b.half_width) << r;
        EXPECT_TRUE(a.half_thickness <= b.half_thickness) << r;
        EXPECT_TRUE(a.grasp_offset <= b.grasp_offset) << r;
    }
}

TEST(HandGripperTest, KindAndRelationsHoldForEveryRadius) {
    for (MilliMeterI32 const r : radii()) {
        GripperGeometry const g = handGripper(r);
        EXPECT_EQ(g.kind, GripperKind::k_hand);
        expectGripperRelations(g, r);
    }
    expectMonotonicInRadius([](MilliMeterI32 r) { return handGripper(r); });
}

TEST(HandGripperTest, FingersMirrorAcrossRightAndThumbOpposes) {
    for (MilliMeterI32 const r : radii()) {
        GripperGeometry const g = handGripper(r);
        EXPECT_TRUE(g.knuckle[0].right == -g.knuckle[1].right);
        EXPECT_TRUE(g.knuckle[0].up == g.knuckle[1].up);
        EXPECT_TRUE(g.knuckle[0].forward == g.knuckle[1].forward);
        EXPECT_TRUE(g.knuckle[0].up > 0 * mm);
        EXPECT_TRUE(g.knuckle[2].up < 0 * mm);
    }
}

TEST(ClampGripperTest, KindAndRelationsHoldForEveryRadius) {
    for (MilliMeterI32 const r : radii()) {
        GripperGeometry const g = clampGripper(r);
        EXPECT_EQ(g.kind, GripperKind::k_clamp);
        expectGripperRelations(g, r);
    }
    expectMonotonicInRadius([](MilliMeterI32 r) { return clampGripper(r); });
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
static_assert(handGripper(35 * mm).segment_count == 2);
static_assert(clampGripper(35 * mm).segment_count == 1);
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
