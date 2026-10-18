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

// Smoke: a bounded refinement from the shipped row. `searchHold` spends at most its budget refining
// and then reports outside it, so the seconds it returns are at most the budget plus one report;
// its `hard_failures` is the count of that report.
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
    EXPECT_GT(r.seconds, 0.0);
    // One report's time twice over for scheduling noise, and the budget's last coordinate move.
    EXPECT_LE(r.seconds, budget_s + (2.0 * report_s) + 0.5);
}

}  // namespace
}  // namespace unbound::tools
