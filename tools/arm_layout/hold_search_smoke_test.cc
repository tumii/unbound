/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hold search's capped refinement: from the shipped rows of every suit and class, from a
// failing medium side-arm seed, and repeated on medium medium. The hold rules themselves are
// hold_search_test's.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/joint_limits.hpp"
#include "tools/arm_layout/hold_search.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/hold_table.hpp"

namespace unbound::tools {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::array<HoldClass, 5> k_classes = {HoldClass::k_side_arm, HoldClass::k_small,
                                                HoldClass::k_medium, HoldClass::k_large,
                                                HoldClass::k_arm};

JointLimitTable const& bakedTable(suit::SuitType suit) {
    static std::array<std::optional<JointLimitTable>, 3> tables;
    auto& slot = tables[static_cast<std::size_t>(suit)];
    if (!slot) {
        std::string const path = std::string("src/unbound/animation/joint_limits_") +
                                 std::string(suit::name(suit)) + ".jlt";
        std::ifstream in(path, std::ios::binary);
        EXPECT_TRUE(in.good()) << path;
        std::vector<char> chars((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
        std::vector<std::byte> bytes(chars.size());
        std::memcpy(bytes.data(), chars.data(), chars.size());
        slot = parseJointLimitTable(std::span<std::byte const>(bytes));
        EXPECT_TRUE(slot.has_value()) << path;
    }
    return *slot;
}

SuitHoldCurves const& shippedCurves(suit::SuitType suit) {
    return k_hold_curves[static_cast<std::size_t>(suit)];
}

// The unyielding failures and the yield entries of `curve`'s report.
struct ReportCounts {
    std::size_t hard_failures = 0;
    std::size_t yields = 0;
};

ReportCounts reportCounts(suit::SuitType suit, HoldClass cls, HoldCurve const& curve) {
    ReportCounts c;
    for (HoldSampleReport const& s : holdReport(bakedTable(suit), suit, cls, curve)) {
        c.hard_failures += holdUnyieldingFailure(cls, s.pitch_deg, s.measure) ? 1 : 0;
        c.yields += holdYieldKinds(cls, s.pitch_deg, s.measure).size();
    }
    return c;
}

std::string label(suit::SuitType suit, HoldClass cls) {
    return std::string(suit::name(suit)) + " class " + std::to_string(static_cast<int>(cls));
}

// Smoke: a capped refinement from the shipped row uses at most its cap per key and reports the
// unyielding failures of its own result's report.
TEST(HoldSearchSmokeTest, ARefinementStaysWithinItsCapAndReportsItsOwnResult) {
    suit::SuitType const suit = suit::SuitType::k_light;
    HoldClass const cls = HoldClass::k_side_arm;
    JointLimitTable const& table = bakedTable(suit);
    std::size_t const cap = 3;
    HoldSearchResult const r = searchHold(table, suit, cls, holdCurve(suit, cls),
                                          k_hold_curves[static_cast<std::size_t>(suit)], cap);
    std::size_t failures = 0;
    for (HoldSampleReport const& s : holdReport(table, suit, cls, r.curve)) {
        failures += holdUnyieldingFailure(cls, s.pitch_deg, s.measure) ? 1 : 0;
    }
    EXPECT_EQ(r.hard_failures, failures);
    for (std::size_t k = 0; k < k_hold_key_count; ++k) {
        EXPECT_LE(r.evaluations[k], cap) << k;
    }
}

// A short refinement of the light side-arm row keeps every key at or right of the body axis (no
// cap promises hard_failures == 0, `searchHold`).
TEST(HoldSearchSmokeTest, TheLightSideArmRefinementKeepsTheGripRightFloor) {
    suit::SuitType const suit = suit::SuitType::k_light;
    HoldClass const cls = HoldClass::k_side_arm;
    HoldSearchResult const r = searchHold(bakedTable(suit), suit, cls, holdCurve(suit, cls),
                                          k_hold_curves[static_cast<std::size_t>(suit)], 3);
    for (HoldKey const& key : r.curve) {
        EXPECT_GE(key.grip.right, k_hold_side_arm_grip_right_min);
    }
}

// With a cap of one evaluation per key the result is the seed, every key used its one
// evaluation and the cap stopped it.
TEST(HoldSearchTest, ACapOfOneReturnsTheSeedForEverySuitAndClass) {
    for (suit::SuitType const suit : k_suits) {
        for (HoldClass const cls : k_classes) {
            if (holdGunSet(suit, cls).empty()) continue;
            SCOPED_TRACE(label(suit, cls));
            HoldCurve const seed = holdCurve(suit, cls);
            HoldSearchResult const r =
                searchHold(bakedTable(suit), suit, cls, seed, shippedCurves(suit), 1);
            EXPECT_EQ(r.curve, seed);
            for (std::size_t k = 0; k < k_hold_key_count; ++k) {
                EXPECT_EQ(r.evaluations[k], 1U) << k;
                EXPECT_TRUE(r.capped[k]) << k;
            }
        }
    }
}

// A small cap on medium medium: within the cap, capped only at the cap, and the counts are its
// own result's report.
TEST(HoldSearchTest, ASmallCapBoundsEveryKeyAndTheCountsAreTheResultsReport) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    HoldClass const cls = HoldClass::k_medium;
    std::size_t const cap = 4;
    HoldSearchResult const r =
        searchHold(bakedTable(suit), suit, cls, holdCurve(suit, cls), shippedCurves(suit), cap);
    for (std::size_t k = 0; k < k_hold_key_count; ++k) {
        EXPECT_LE(r.evaluations[k], cap) << k;
        if (r.capped[k]) EXPECT_EQ(r.evaluations[k], cap) << k;
    }
    ReportCounts const c = reportCounts(suit, cls, r.curve);
    EXPECT_EQ(r.hard_failures, c.hard_failures);
    EXPECT_EQ(r.yields, c.yields);
}

// From the shipped row, a short refinement of every class with a carrier ends without an
// unyielding failure and with no more yields than the shipped row reports.
TEST(HoldSearchTest, FromTheShippedRowASmallCapIsNeverWorse) {
    std::size_t const cap = 2;
    for (suit::SuitType const suit : k_suits) {
        for (HoldClass const cls : k_classes) {
            if (holdGunSet(suit, cls).empty()) continue;
            SCOPED_TRACE(label(suit, cls));
            HoldCurve const seed = holdCurve(suit, cls);
            ReportCounts const shipped = reportCounts(suit, cls, seed);
            HoldSearchResult const r =
                searchHold(bakedTable(suit), suit, cls, seed, shippedCurves(suit), cap);
            EXPECT_EQ(r.hard_failures, 0U);
            EXPECT_LE(r.yields, shipped.yields);
        }
    }
}

// A side-arm seed whose level key is pulled 300 mm back fails unyieldingly but keeps the
// grip-right floor; a short refinement ends with at most its failures and keeps the floor.
TEST(HoldSearchTest, FromAFailingSeedASmallCapIsNeverWorse) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    HoldClass const cls = HoldClass::k_side_arm;
    HoldCurve seed = holdCurve(suit, cls);
    seed[3].grip.forward = seed[3].grip.forward - (300 * mm);
    for (HoldKey const& key : seed) ASSERT_GE(key.grip.right, k_hold_side_arm_grip_right_min);
    ReportCounts const before = reportCounts(suit, cls, seed);
    ASSERT_GE(before.hard_failures, 1U);
    HoldSearchResult const r =
        searchHold(bakedTable(suit), suit, cls, seed, shippedCurves(suit), 3);
    EXPECT_LE(r.hard_failures, before.hard_failures);
    for (HoldKey const& key : r.curve) EXPECT_GE(key.grip.right, k_hold_side_arm_grip_right_min);
}

// Smoke: medium medium from the shipped row with cap 3 ends without an unyielding failure,
// reports its own result and equals a second identical call.
TEST(HoldSearchSmokeTest, TheMediumMediumRefinementIsCleanSelfConsistentAndDeterministic) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    HoldClass const cls = HoldClass::k_medium;
    JointLimitTable const& table = bakedTable(suit);
    HoldSearchResult const a =
        searchHold(table, suit, cls, holdCurve(suit, cls), shippedCurves(suit), 3);
    HoldSearchResult const b =
        searchHold(table, suit, cls, holdCurve(suit, cls), shippedCurves(suit), 3);
    EXPECT_EQ(a.hard_failures, 0U);
    EXPECT_EQ(a.hard_failures, reportCounts(suit, cls, a.curve).hard_failures);
    EXPECT_EQ(a.curve, b.curve);
    EXPECT_EQ(a.hard_failures, b.hard_failures);
    EXPECT_EQ(a.yields, b.yields);
    EXPECT_EQ(a.evaluations, b.evaluations);
    EXPECT_EQ(a.capped, b.capped);
}

}  // namespace
}  // namespace unbound::tools
