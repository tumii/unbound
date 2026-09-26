#include "src/unbound/physics/thruster_layout.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>

#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/suit.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound {
namespace {

int sumFlames(std::span<ThrusterSpec const> layout) {
    int total = 0;
    for (ThrusterSpec const& spec : layout) total += spec.flames;
    return total;
}

// -- thrusterLayout ---------------------------------------------------------

TEST(ThrusterLayoutTest, CountsMatchTheDocumentedTable) {
    EXPECT_EQ(thrusterLayout(suit::SuitType::k_light).size(), 3u);
    EXPECT_EQ(thrusterLayout(suit::SuitType::k_medium).size(), 5u);
    EXPECT_EQ(thrusterLayout(suit::SuitType::k_heavy).size(), 5u);
}

// thrusterLayout's tables are constexpr over inline constexpr std::array data -- a compile-time
// check that the move to physics/ (header-only, PLAN-visual-fidelity-weapons-arm) kept the table
// usable in a constant expression, not just at runtime.
static_assert(thrusterLayout(suit::SuitType::k_heavy).size() == 5, "TablesAreConstexpr");

// "The sum of flames over the returned span is 2 * thrusterCount() of that
// suit's own CSV thruster count."
TEST(ThrusterLayoutTest, FlameSumIsTwiceEachSuitsOwnThrusterCount) {
    EXPECT_EQ(sumFlames(thrusterLayout(suit::SuitType::k_light)),
              2 * suit::describe(suit::SuitType::k_light).thruster_count);
    EXPECT_EQ(sumFlames(thrusterLayout(suit::SuitType::k_medium)),
              2 * suit::describe(suit::SuitType::k_medium).thruster_count);
    EXPECT_EQ(sumFlames(thrusterLayout(suit::SuitType::k_heavy)),
              2 * suit::describe(suit::SuitType::k_heavy).thruster_count);
}

TEST(ThrusterLayoutTest, FirstEntryIsAlwaysTheBackThruster) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<ThrusterSpec const> const layout = thrusterLayout(suit);
        ASSERT_FALSE(layout.empty());
        EXPECT_EQ(layout.front().side, ThrusterSide::k_none);
    }
}

// -- thrusterFires ------------------------------------------------------------

TEST(ThrusterFiresTest, NoneAlwaysFiresRegardlessOfThrustDirection) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_none, Vec3<double>{-1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_none, Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_none, Vec3<double>{0.0, 0.0, 1.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_none, Vec3<double>{0.0, 0.0, -1.0}, right));
}

// dot(-right, t) > 0 turns k_left off: thrusting toward -right (the
// left-mounted thruster's own travel side) turns it off; thrusting toward
// +right or straight up leaves it on.
TEST(ThrusterFiresTest, LeftIsOffWhenThrustingTowardMinusRightOnlyOtherwise) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterFires(ThrusterSide::k_left, Vec3<double>{-1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_left, Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_left, Vec3<double>{0.0, 0.0, 1.0}, right));
}

// The mirror image of k_left: off exactly when dot(right, t) > 0.
TEST(ThrusterFiresTest, RightIsOffWhenThrustingTowardPlusRightOnlyOtherwise) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterFires(ThrusterSide::k_right, Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_right, Vec3<double>{-1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_right, Vec3<double>{0.0, 0.0, 1.0}, right));
}

// k_down is off exactly when t.z < 0 -- t.z == 0 (e.g. purely horizontal
// thrust) still fires per the documented "t.z >= 0" boundary.
TEST(ThrusterFiresTest, DownIsOffOnlyWhenThrustingStrictlyDownward) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterFires(ThrusterSide::k_down, Vec3<double>{0.0, 0.0, -1.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_down, Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_down, Vec3<double>{0.0, 0.0, 1.0}, right));
}

}  // namespace
}  // namespace unbound
