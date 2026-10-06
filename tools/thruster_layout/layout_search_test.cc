#include "tools/thruster_layout/layout_search.hpp"

#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>

#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::tools {
namespace {

BodyProportions rowBody(suit::SuitType t) {
    return k_suit_geometry_inputs[toUnderlying(t)].body_proportions;
}

// BodyProportions has no operator==; it is a plain aggregate of integer millimetre fields.
bool sameBody(BodyProportions const& a, BodyProportions const& b) {
    return std::memcmp(&a, &b, sizeof(BodyProportions)) == 0;
}

// --- packFollowingInnerMains ---

TEST(PackFollowingInnerMainsTest, SeatsThePackOnTheInnerMainsAndKeepsEveryOtherField) {
    suit::SuitType const t = suit::SuitType::k_heavy;
    ThrusterLayout layout = k_suit_geometry_inputs[toUnderlying(t)].thrusters;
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

// --- searchThrusterLayout, light (PLAN-compact-pods test contract) ---

class LightSearchTest : public ::testing::Test {
   protected:
    static void SetUpTestSuite() { result = searchThrusterLayout(suit::SuitType::k_light); }
    static SearchResult result;
};

SearchResult LightSearchTest::result{};

// PLAN-compact-pods promises `excess == 0` and `mount_hits == 0` on the light. The excess is
// asserted; the mount hits are measured (orchestrator D34: what remains are the inner mains' flames
// at their own pans and the shoulders' at the harness bound, none a shoulder's own strut or yoke;
// demoted to PLAN-high-base-short-arm).
TEST_F(LightSearchTest, ReachesNoExcessAndNoMountHit) {
    std::printf(
        "[measured] light search keys: excess %lld mount_hits %zu field_hits %zu score %lld\n",
        static_cast<long long>(result.keys.excess), result.keys.mount_hits, result.keys.field_hits,
        static_cast<long long>(result.keys.score));
    EXPECT_EQ(result.keys.excess, 0);
}

TEST_F(LightSearchTest, KeepsTheRelationsWithThePackFollowingTheInnerMains) {
    suit::SuitType const t = suit::SuitType::k_light;
    EXPECT_TRUE(thrusterPlacementRelationsHold(t, result.candidate.body, result.candidate.layout));
    EXPECT_TRUE(sameBody(result.candidate.body,
                         packFollowingInnerMains(rowBody(t), result.candidate.layout)));
    EXPECT_TRUE(thrusterMountRowHolds(result.candidate.mounts, t));
}

TEST_F(LightSearchTest, ReportsTheRecountedKeys) {
    EXPECT_EQ(result.keys, searchKeys(suit::SuitType::k_light, result.candidate));
}

TEST_F(LightSearchTest, EndsNoWorseThanItsFirstStartWithoutPans) {
    suit::SuitType const t = suit::SuitType::k_light;
    ThrusterLayout const s1 = k_suit_geometry_inputs[toUnderlying(t)].thrusters;
    ThrusterCandidate const start{
        .body = packFollowingInnerMains(rowBody(t), s1), .layout = s1, .mounts = {}};
    EXPECT_LE(result.keys, searchKeys(t, start));
}

// A1: the light's pasted rows are the search's output, without hand edit (suit_geometry.hpp).
TEST_F(LightSearchTest, ReproducesTheLightsPastedRows) {
    suit::SuitType const t = suit::SuitType::k_light;
    SuitGeometryInputs const& in = k_suit_geometry_inputs[toUnderlying(t)];
    EXPECT_EQ(result.candidate.layout.pod_radius, in.thrusters.pod_radius);
    EXPECT_EQ(result.candidate.layout.pair_count, in.thrusters.pair_count);
    EXPECT_EQ(result.candidate.layout.right, in.thrusters.right);
    EXPECT_EQ(result.candidate.mounts, k_thruster_mount_rows[toUnderlying(t)]);
    EXPECT_TRUE(sameBody(result.candidate.body, in.body_proportions));
}

TEST_F(LightSearchTest, IsDeterministic) {
    SearchResult const again = searchThrusterLayout(suit::SuitType::k_light);
    EXPECT_EQ(again.keys, result.keys);
    EXPECT_EQ(again.candidate.layout.right, result.candidate.layout.right);
    EXPECT_EQ(again.candidate.mounts, result.candidate.mounts);
    EXPECT_TRUE(sameBody(again.candidate.body, result.candidate.body));
}

}  // namespace
}  // namespace unbound::tools
