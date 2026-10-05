#include "tools/thruster_layout/layout_search.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::tools {
namespace {

constexpr std::array<suit::SuitType, 3> k_suit_types = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

BodyProportions rowBody(suit::SuitType t) {
    return k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
}

I64 mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

// BodyProportions has no operator==; it is a plain aggregate of integer millimetre fields.
bool sameBody(BodyProportions const& a, BodyProportions const& b) {
    return std::memcmp(&a, &b, sizeof(BodyProportions)) == 0;
}

// The documented horizontal poke term of one twin centre.
I64 pokeTerm(suit::SuitType t, ThrusterLayout const& layout, FrameOffsetMm const& c) {
    double const h =
        std::hypot(static_cast<double>(mmOf(c.right)), static_cast<double>(mmOf(c.forward)));
    I64 const out =
        static_cast<I64>(std::ceil(h)) + mmOf(layout.pod_radius) - mmOf(suit::describe(t).radius);
    return out > 0 ? 4 * out : 0;
}

// --- firstPassThrusterLayout ---

TEST(FirstPassThrusterLayoutTest, KeepsTheRelationsWithTheRowBody) {
    for (suit::SuitType const t : k_suit_types) {
        ThrusterLayout const first = firstPassThrusterLayout(t);
        EXPECT_TRUE(
            thrusterPlacementRelationsHold(t, packFollowingInnerMains(rowBody(t), first), first))
            << suit::name(t);
    }
}

// --- layoutScore ---

TEST(LayoutScoreTest, TheFirstPassScoresOnlyItsPokeTerms) {
    for (suit::SuitType const t : k_suit_types) {
        ThrusterLayout const first = firstPassThrusterLayout(t);
        I64 poke = 0;
        for (std::size_t q = 0; q < first.pair_count; ++q) {
            poke += pokeTerm(t, first, first.right[q].center);
        }
        EXPECT_EQ(layoutScore(t, first), poke) << suit::name(t);
    }
    EXPECT_EQ(
        layoutScore(suit::SuitType::k_medium, firstPassThrusterLayout(suit::SuitType::k_medium)),
        0);
    EXPECT_EQ(
        layoutScore(suit::SuitType::k_heavy, firstPassThrusterLayout(suit::SuitType::k_heavy)), 0);
}

TEST(LayoutScoreTest, MovingATwinBackCostsTwiceItsDistanceAndEveryOtherWayOnce) {
    suit::SuitType const t = suit::SuitType::k_medium;
    ThrusterLayout const first = firstPassThrusterLayout(t);
    I64 const base = layoutScore(t, first);
    auto moved = [&](auto change) {
        ThrusterLayout layout = first;
        change(layout.right[0].center);
        // The move must keep the twin inside the capsule for the documented step costs.
        EXPECT_EQ(pokeTerm(t, layout, layout.right[0].center), 0);
        return layoutScore(t, layout) - base;
    };
    EXPECT_EQ(moved([](FrameOffsetMm& c) { c.forward -= 10 * mm; }), 20);
    EXPECT_EQ(moved([](FrameOffsetMm& c) { c.forward += 10 * mm; }), 10);
    EXPECT_EQ(moved([](FrameOffsetMm& c) { c.up += 10 * mm; }), 10);
    EXPECT_EQ(moved([](FrameOffsetMm& c) { c.up -= 10 * mm; }), 10);
    EXPECT_EQ(moved([](FrameOffsetMm& c) { c.right += 10 * mm; }), 10);
}

TEST(LayoutScoreTest, ATwinPushedOutsideTheCapsuleAddsFourTimesItsPoke) {
    suit::SuitType const t = suit::SuitType::k_medium;
    ThrusterLayout const first = firstPassThrusterLayout(t);
    ThrusterLayout layout = first;
    FrameOffsetMm& c = layout.right[0].center;
    MilliMeterI32 const e = 25 * mm;
    // The ball's horizontal edge `e` past the capsule, straight out along right.
    c.forward = 0 * mm;
    c.right = suit::describe(t).radius - layout.pod_radius + e;
    FrameOffsetMm const& was = first.right[0].center;
    I64 const travel = std::llabs(mmOf(c.right - was.right)) +
                       std::llabs(mmOf(was.forward)) * (mmOf(was.forward) > 0 ? 2 : 1);
    EXPECT_EQ(layoutScore(t, layout) - layoutScore(t, first), travel + (4 * mmOf(e)));
}

// --- packFollowingInnerMains ---

TEST(PackFollowingInnerMainsTest, SeatsThePackOnTheInnerMainsAndKeepsEveryOtherField) {
    suit::SuitType const t = suit::SuitType::k_heavy;
    ThrusterLayout layout = firstPassThrusterLayout(t);
    layout.right[0].center.up += 30 * mm;
    layout.right[0].center.right += 7 * mm;
    BodyProportions const body = rowBody(t);
    BodyProportions const packed = packFollowingInnerMains(body, layout);
    EXPECT_EQ(packed.backpack_bottom_up, layout.right[0].center.up + layout.pod_radius);
    EXPECT_EQ(packed.backpack_bottom_half_right, layout.right[0].center.right + layout.pod_radius);
    BodyProportions rest = packed;
    rest.backpack_bottom_up = body.backpack_bottom_up;
    rest.backpack_bottom_half_right = body.backpack_bottom_half_right;
    EXPECT_TRUE(sameBody(rest, body));
}

// --- searchThrusterLayout ---

class SearchTest : public ::testing::Test {
   protected:
    static void SetUpTestSuite() {
        for (suit::SuitType const t : k_suit_types) {
            results[toUnderlying(t)] = searchThrusterLayout(t);
        }
    }
    static SearchResult const& of(suit::SuitType t) { return results[toUnderlying(t)]; }
    static std::array<SearchResult, 3> results;
};

std::array<SearchResult, 3> SearchTest::results{};

TEST_F(SearchTest, LightFindsAZeroViolationLayout) {
    EXPECT_EQ(of(suit::SuitType::k_light).violations, 0U);
}

TEST_F(SearchTest, EveryResultKeepsTheRelations) {
    for (suit::SuitType const t : k_suit_types) {
        EXPECT_TRUE(thrusterPlacementRelationsHold(t, of(t).body, of(t).layout)) << suit::name(t);
    }
}

TEST_F(SearchTest, ReportsTheRecountedViolationsAndItsOwnScore) {
    for (suit::SuitType const t : k_suit_types) {
        EXPECT_EQ(of(t).violations, layoutViolationCount(of(t).body, of(t).layout))
            << suit::name(t);
        EXPECT_EQ(of(t).score, layoutScore(t, of(t).layout)) << suit::name(t);
    }
}

TEST_F(SearchTest, HasNoMoreViolationsThanTheFirstPass) {
    for (suit::SuitType const t : k_suit_types) {
        ThrusterLayout const first = firstPassThrusterLayout(t);
        EXPECT_LE(of(t).violations,
                  layoutViolationCount(packFollowingInnerMains(rowBody(t), first), first))
            << suit::name(t);
    }
}

TEST_F(SearchTest, ChangesTheRowBodyOnlyInTheTwoPackFields) {
    for (suit::SuitType const t : k_suit_types) {
        EXPECT_TRUE(sameBody(packFollowingInnerMains(rowBody(t), of(t).layout), of(t).body))
            << suit::name(t);
    }
}

TEST_F(SearchTest, IsDeterministic) {
    for (suit::SuitType const t : k_suit_types) {
        SearchResult const again = searchThrusterLayout(t);
        EXPECT_EQ(again.violations, of(t).violations) << suit::name(t);
        EXPECT_EQ(again.score, of(t).score) << suit::name(t);
        EXPECT_EQ(again.layout.pod_radius, of(t).layout.pod_radius) << suit::name(t);
        EXPECT_EQ(again.layout.pair_count, of(t).layout.pair_count) << suit::name(t);
        EXPECT_EQ(again.layout.right, of(t).layout.right) << suit::name(t);
        EXPECT_TRUE(sameBody(again.body, of(t).body)) << suit::name(t);
    }
}

}  // namespace
}  // namespace unbound::tools
