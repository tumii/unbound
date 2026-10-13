// layout_search.hpp's carrier-pair search on the light suit and its baked joint-limit table:
// deterministic, its counts and score the recounts on its result, and its layout admissible (the
// key's ranges, the pair clauses of k_suit_geometries, the absent medium pair all zero). Never pins
// a searched value.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/carrier_layout.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/core/units.hpp"
#include "tools/arm_layout/layout_search.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::tools {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_light = suit::SuitType::k_light;

JointLimitTable const& bakedLight() {
    static std::optional<JointLimitTable> const k_table = [] {
        std::ifstream in("src/unbound/animation/joint_limits_light.jlt", std::ios::binary);
        EXPECT_TRUE(in.good());
        std::vector<char> chars((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
        std::vector<std::byte> bytes(chars.size());
        std::memcpy(bytes.data(), chars.data(), chars.size());
        return parseJointLimitTable(std::span<std::byte const>(bytes));
    }();
    EXPECT_TRUE(k_table.has_value());
    return *k_table;
}

I64 mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

/// \brief The light carrier-pair search, run once for the whole suite.
class LightCarrierSearchTest : public ::testing::Test {
   protected:
    static CarrierSearchResult const& result() {
        static CarrierSearchResult const k_searched = searchCarrierPairs(k_light, bakedLight());
        return k_searched;
    }
};

TEST_F(LightCarrierSearchTest, IsDeterministic) {
    CarrierSearchResult const again = searchCarrierPairs(k_light, bakedLight());
    CarrierSearchResult const& r = result();
    EXPECT_EQ(again.layout, r.layout);
    EXPECT_EQ(again.key_violations, r.key_violations);
    EXPECT_EQ(again.pair_violations, r.pair_violations);
    EXPECT_EQ(again.score, r.score);
}

TEST_F(LightCarrierSearchTest, CountsAndScoreAreTheRecountsOnTheResult) {
    CarrierSearchResult const& r = result();
    EXPECT_EQ(r.key_violations, keyViolations(bakedLight(), r.layout.key, k_light).size());
    EXPECT_EQ(r.pair_violations, carrierPairViolations(bakedLight(), r.layout, k_light).size());
    EXPECT_LE(r.key_violations, r.pair_violations);
    // The key's distance from {50, 0} plus the small pair's free length and twice its root's L1
    // move from the input row (the light has no medium pair).
    CarrierPairLayout const& start = suitCarrierLayout(k_light).small;
    CarrierPairLayout const& p = r.layout.small;
    I64 const want = std::llabs(mmOf(r.layout.key.lead) - 50) +
                     std::llabs(mmOf(r.layout.key.rise)) +
                     ((static_cast<I64>(p.segment_count) - 1) * mmOf(p.segment_length)) +
                     (2 * (std::llabs(mmOf(p.root_up - start.root_up)) +
                           std::llabs(mmOf(p.root_forward - start.root_forward))));
    EXPECT_EQ(r.score, want);
}

TEST_F(LightCarrierSearchTest, ResultIsAdmissible) {
    CarrierSearchResult const& r = result();
    I64 const lead = mmOf(r.layout.key.lead);
    I64 const rise = mmOf(r.layout.key.rise);
    EXPECT_GE(lead, 0);
    EXPECT_LE(lead, 200);
    EXPECT_GE(rise, -100);
    EXPECT_LE(rise, 200);
    EXPECT_EQ(lead % 10, 0);
    EXPECT_EQ(rise % 10, 0);
    EXPECT_EQ(r.layout.medium, CarrierPairLayout{});
    BodyProportions const& body = suitGeometry(k_light).body_proportions;
    EXPECT_TRUE(detail::pairHolds(
        body, derivedCarrierPair(body, 1, r.layout.small, k_small_pair_link), k_small_pair_link));
    EXPECT_TRUE(pairFoldWithinPack(body, r.layout.small.root_up, r.layout.small.segment_length));
}

// With `fixed_key` engaged Stage K is skipped: the result carries exactly that key (an edge of
// the documented ranges, away from Stage K's start), its counts are the recounts and its pair
// admissible.
TEST(FixedKeyCarrierSearchTest, UsesTheGivenKey) {
    HandoverKey const fixed{.lead = 200 * mm, .rise = -100 * mm};
    CarrierSearchResult const r = searchCarrierPairs(k_light, bakedLight(), fixed);
    EXPECT_EQ(r.layout.key, fixed);
    EXPECT_EQ(r.key_violations, keyViolations(bakedLight(), fixed, k_light).size());
    EXPECT_EQ(r.pair_violations, carrierPairViolations(bakedLight(), r.layout, k_light).size());
    EXPECT_EQ(r.layout.medium, CarrierPairLayout{});
    BodyProportions const& body = suitGeometry(k_light).body_proportions;
    EXPECT_TRUE(detail::pairHolds(
        body, derivedCarrierPair(body, 1, r.layout.small, k_small_pair_link), k_small_pair_link));
}

}  // namespace
}  // namespace unbound::tools
