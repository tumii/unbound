// The hold search's bounded refinement, run once from the shipped light side-arm row. The hold
// rules themselves are hold_search_test's.

#include <gtest/gtest.h>

#include <array>
#include <chrono>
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
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/suit/hold_table.hpp"

namespace unbound::tools {
namespace {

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

// Smoke: a bounded refinement from the shipped row. Each of the seven keys overruns its share by
// at most one candidate evaluation besides its seed's, and the final report runs outside the
// budget: the seconds are at most the budget, two evaluations per key and one report. One
// evaluation is bounded by measuring every representative gun at every check pitch on one thread
// (a superset of any key's samples).
TEST(HoldSearchSmokeTest, ARefinementStaysWithinItsBudgetAndReportsItsOwnResult) {
    suit::SuitType const suit = suit::SuitType::k_light;
    HoldClass const cls = HoldClass::k_side_arm;
    JointLimitTable const& table = bakedTable(suit);
    double const budget_s = 0.7;
    HoldSearchResult const r = searchHold(table, suit, cls, holdCurve(suit, cls),
                                          k_hold_curves[static_cast<std::size_t>(suit)], budget_s);
    auto const start = std::chrono::steady_clock::now();
    std::vector<HoldSampleReport> const report = holdReport(table, suit, cls, r.curve);
    double const report_s =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::size_t failures = 0;
    for (HoldSampleReport const& s : report) {
        failures += holdHardFailure(cls, s.pitch_deg, s.measure) ? 1 : 0;
    }
    EXPECT_EQ(r.hard_failures, failures);
    auto const eval_start = std::chrono::steady_clock::now();
    for (weapon::WeaponType const w : holdRepresentatives(holdGunSet(suit, cls))) {
        for (double const p : holdCheckPitches()) {
            static_cast<void>(measureHold(table, holdCase(suit, cls, w, p), r.curve));
        }
    }
    double const eval_s =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - eval_start).count();
    EXPECT_GT(r.seconds, 0.0);
    EXPECT_LE(r.seconds, (budget_s + (2.0 * k_hold_key_count * eval_s) + report_s) * 1.1);
}

// A short refinement of the light side-arm row keeps every key at or right of the body axis and
// ends without an unyielding failure.
TEST(HoldSearchSmokeTest, TheLightSideArmRefinementKeepsTheGripRightFloorAndTheHardRules) {
    suit::SuitType const suit = suit::SuitType::k_light;
    HoldClass const cls = HoldClass::k_side_arm;
    HoldSearchResult const r = searchHold(bakedTable(suit), suit, cls, holdCurve(suit, cls),
                                          k_hold_curves[static_cast<std::size_t>(suit)], 0.7);
    for (HoldKey const& key : r.curve) {
        EXPECT_GE(key.grip.right, k_hold_side_arm_grip_right_min);
    }
    EXPECT_EQ(r.hard_failures, 0U);
}

}  // namespace
}  // namespace unbound::tools
