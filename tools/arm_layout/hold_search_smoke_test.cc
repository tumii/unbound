// The hold search's capped refinement, run once from the shipped light side-arm row. The hold
// rules themselves are hold_search_test's.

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

}  // namespace
}  // namespace unbound::tools
