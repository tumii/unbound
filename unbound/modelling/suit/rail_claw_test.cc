/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/suit/rail_claw.hpp"

#include <gtest/gtest.h>

#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/gripper.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

MilliMeterI32 absMm(MilliMeterI32 v) { return v < 0 * mm ? -v : v; }

// The equalities railClaw's \detail promises for every `r` and `q`.
void expectClampEqualities(MilliMeterI32 r, FrameOffsetMm const& q) {
    RailClawGeometry const c = railClaw(r, q);
    int const r_mm = r.numerical_value_in(mm);
    for (FrameOffsetMm const& jaw : c.jaw_offset) {
        EXPECT_EQ(absMm(jaw.right) - c.jaw_half.right, q.right)
            << "inner face on a side, r " << r_mm;
        EXPECT_EQ(jaw.up - c.jaw_half.up, -2 * c.saddle_half.up)
            << "from saddle bottom, r " << r_mm;
        EXPECT_EQ(jaw.up + c.jaw_half.up, 2 * q.up) << "to rail top, r " << r_mm;
        EXPECT_EQ(absMm(jaw.forward) + c.jaw_half.forward, c.saddle_half.forward)
            << "within saddle length, r " << r_mm;
    }
    EXPECT_EQ(c.saddle_offset.up + c.saddle_half.up, 0 * mm) << r_mm;
    EXPECT_EQ(c.hub_offset.up + c.hub_radius, 0 * mm) << r_mm;
    EXPECT_GT(c.saddle_half.right, q.right) << "wider than the rail, r " << r_mm;
    EXPECT_GE(c.saddle_half.right, handGripper(r).hub_radius + c.jaw_half.right)
        << "wider than the hub, r " << r_mm;
    for (FrameOffsetMm const& jaw : c.jaw_offset) {
        EXPECT_LE(absMm(jaw.right) + c.jaw_half.right, c.saddle_half.right)
            << "jaw inside the saddle, r " << r_mm;
    }
}

TEST(RailClawTest, ConsequencesHoldForTheUtilityArmOnTheRail) {
    expectClampEqualities(k_utility_arm_segment_radius, k_weapon_rail_half_section);
    RailClawGeometry const c = railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section);
    EXPECT_GT(c.saddle_half.right, k_weapon_rail_half_section.right);
    EXPECT_GT(c.saddle_half.right, handGripper(k_utility_arm_segment_radius).hub_radius);
    EXPECT_TRUE(
        detail::railClawClampsTheRail(k_utility_arm_segment_radius, k_weapon_rail_half_section));
}

TEST(RailClawTest, EqualitiesHoldForOtherRadiiAndSections) {
    std::vector<FrameOffsetMm> const sections{
        k_weapon_rail_half_section,
        FrameOffsetMm{.right = 10 * mm, .forward = 0 * mm, .up = 7 * mm},
        FrameOffsetMm{.right = 20 * mm, .forward = 0 * mm, .up = 10 * mm},
        FrameOffsetMm{.right = 40 * mm, .forward = 0 * mm, .up = 10 * mm},
        FrameOffsetMm{.right = 61 * mm, .forward = 0 * mm, .up = 15 * mm}};
    for (int const r : {13, 20, 35, 50, 77}) {
        for (FrameOffsetMm const& q : sections) expectClampEqualities(r * mm, q);
    }
}

// The saddle's half width is the larger of the clamp's width over the rail and the hub's width
// plus a jaw; a thin rail takes the hub's, a broad rail the clamp's.
TEST(RailClawTest, SaddleWidthIsTheLargerOfClampAndHubWidths) {
    for (int const r : {13, 20, 35, 50, 77}) {
        MilliMeterI32 const radius = r * mm;
        MilliMeterI32 const hub = handGripper(radius).hub_radius;
        for (int const q_right : {1, 5, 10, 20, 40, 61, 200}) {
            FrameOffsetMm const q{.right = q_right * mm, .forward = 0 * mm, .up = 10 * mm};
            RailClawGeometry const c = railClaw(radius, q);
            MilliMeterI32 const clamp = q.right + (2 * c.jaw_half.right);
            MilliMeterI32 const by_hub = hub + c.jaw_half.right;
            EXPECT_EQ(c.saddle_half.right, clamp > by_hub ? clamp : by_hub)
                << "r " << r << " q.right " << q_right;
        }
        FrameOffsetMm const thin{.right = 1 * mm, .forward = 0 * mm, .up = 10 * mm};
        EXPECT_EQ(railClaw(radius, thin).saddle_half.right,
                  hub + railClaw(radius, thin).jaw_half.right)
            << "a thin rail's saddle is set by the hub, r " << r;
    }
}

// Widening the rail never narrows the saddle; the jaws follow the rail's sides.
TEST(RailClawTest, SaddleNeverNarrowsAsTheRailWidens) {
    MilliMeterI32 previous = 0 * mm;
    for (int q_right = 1; q_right <= 120; ++q_right) {
        FrameOffsetMm const q{.right = q_right * mm, .forward = 0 * mm, .up = 10 * mm};
        RailClawGeometry const c = railClaw(50 * mm, q);
        EXPECT_GE(c.saddle_half.right, previous) << q_right;
        previous = c.saddle_half.right;
    }
}

TEST(RailClawTest, JawsComeInTheDocumentedOrderAndSides) {
    RailClawGeometry const c = railClaw(50 * mm, k_weapon_rail_half_section);
    EXPECT_GT(c.jaw_offset[0].right, 0 * mm);
    EXPECT_GT(c.jaw_offset[0].forward, 0 * mm);
    EXPECT_GT(c.jaw_offset[1].right, 0 * mm);
    EXPECT_LT(c.jaw_offset[1].forward, 0 * mm);
    EXPECT_LT(c.jaw_offset[2].right, 0 * mm);
    EXPECT_GT(c.jaw_offset[2].forward, 0 * mm);
    EXPECT_LT(c.jaw_offset[3].right, 0 * mm);
    EXPECT_LT(c.jaw_offset[3].forward, 0 * mm);
}

TEST(RailClawTest, CentredOnTheRailsCentreLineAndIgnoresQForward) {
    FrameOffsetMm q = k_weapon_rail_half_section;
    RailClawGeometry const c = railClaw(50 * mm, q);
    EXPECT_EQ(c.saddle_offset.right, 0 * mm);
    EXPECT_EQ(c.saddle_offset.forward, 0 * mm);
    EXPECT_EQ(c.hub_offset.right, 0 * mm);
    EXPECT_EQ(c.hub_offset.forward, 0 * mm);
    q.forward = 999 * mm;
    EXPECT_EQ(railClaw(50 * mm, q), c);
}

TEST(RailClawTest, IsConstexpr) {
    constexpr RailClawGeometry k_c = railClaw(50 * mm, k_weapon_rail_half_section);
    static_assert(k_c.hub_radius > 0 * mm);
    SUCCEED();
}

}  // namespace
}  // namespace unbound
