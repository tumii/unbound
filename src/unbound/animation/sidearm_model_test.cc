// The side-arm promise model from its header (animation/sidearm_model.hpp) on the baked joint-limit
// tables: which kinds count toward the promise, the order and determinism of sidearmViolations, and
// two hand-made broken harness rows it must catch. The shipped rows' clearance is measured, not
// asserted here. One suit only: every sidearmViolations call takes seconds.
#include "src/unbound/animation/sidearm_model.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "src/unbound/animation/joint_limits.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/sidearm_harness.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_suit = suit::SuitType::k_light;

JointLimitTable const& baked() {
    static std::optional<JointLimitTable> const k_table = [] {
        std::string const path =
            "src/unbound/animation/joint_limits_" + std::string(suit::name(k_suit)) + ".jlt";
        std::ifstream in(path, std::ios::binary);
        EXPECT_TRUE(in.good()) << path;
        std::vector<char> chars((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
        std::vector<std::byte> bytes(chars.size());
        std::memcpy(bytes.data(), chars.data(), chars.size());
        return parseJointLimitTable(std::span<std::byte const>(bytes));
    }();
    EXPECT_TRUE(k_table.has_value());
    return *k_table;
}

auto key(SidearmViolation const& v) {
    return std::tuple{v.case_kind, v.partner, v.sidearm, v.pitch_deg, v.progress, v.kind};
}

auto group(SidearmViolation const& v) {
    return std::tuple{v.case_kind, v.partner, v.sidearm, v.pitch_deg, v.kind};
}

SidearmViolation ofKind(SidearmViolationKind kind) {
    return SidearmViolation{.case_kind = SidearmCaseKind::k_rest,
                            .partner = weapon::WeaponType::k_none,
                            .sidearm = weapon::WeaponType::k_none,
                            .pitch_deg = 0,
                            .progress = 0.0,
                            .kind = kind,
                            .depth = 1.0};
}

TEST(SidearmViolationAssertedTest, IsFalseExactlyForTheHandOverAndTheTubeKinds) {
    for (SidearmViolationKind const k :
         {SidearmViolationKind::k_gun_body, SidearmViolationKind::k_gun_arm,
          SidearmViolationKind::k_gun_hand, SidearmViolationKind::k_gun_gun,
          SidearmViolationKind::k_strap, SidearmViolationKind::k_limits,
          SidearmViolationKind::k_limb, SidearmViolationKind::k_reach,
          SidearmViolationKind::k_uneven, SidearmViolationKind::k_long}) {
        EXPECT_TRUE(sidearmViolationAsserted(ofKind(k))) << static_cast<int>(k);
    }
    EXPECT_FALSE(sidearmViolationAsserted(ofKind(SidearmViolationKind::k_handover)));
    EXPECT_FALSE(sidearmViolationAsserted(ofKind(SidearmViolationKind::k_gun_tube)));
}

TEST(SidearmViolationsTest, AreSortedOnePerGroupAndDeterministic) {
    std::vector<SidearmViolation> const a =
        sidearmViolations(baked(), sidearmHarness(k_suit), k_suit);
    std::vector<SidearmViolation> const b =
        sidearmViolations(baked(), sidearmHarness(k_suit), k_suit);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(key(a[i]), key(b[i])) << i;
        EXPECT_EQ(a[i].depth, b[i].depth) << i;
    }
    EXPECT_TRUE(std::is_sorted(a.begin(), a.end(),
                               [](auto const& x, auto const& y) { return key(x) < key(y); }));
    for (std::size_t i = 1; i < a.size(); ++i) {
        EXPECT_NE(group(a[i - 1]), group(a[i])) << i;
    }
    for (SidearmViolation const& v : a) {
        if (v.kind == SidearmViolationKind::k_handover) {
            EXPECT_EQ(v.case_kind, SidearmCaseKind::k_draw);
            EXPECT_EQ(v.partner, weapon::WeaponType::k_none);
            EXPECT_EQ(v.progress, 1.0);
        }
    }
}

bool has(std::vector<SidearmViolation> const& vs, SidearmCaseKind c, weapon::WeaponType partner,
         std::initializer_list<SidearmViolationKind> kinds) {
    return std::any_of(vs.begin(), vs.end(), [&](SidearmViolation const& v) {
        return v.case_kind == c && v.partner == partner &&
               std::find(kinds.begin(), kinds.end(), v.kind) != kinds.end();
    });
}

// Folded only 120 degrees with the hinge on the wrist line, the gun stays inside the forearm.
TEST(SidearmViolationsTest, AShallowRestOnTheWristLineLeavesTheGunInsideTheForearm) {
    SidearmHarness h = sidearmHarness(k_suit);
    h.pivot_up = 0 * mm;
    h.rest_angle = 120 * deg;
    ASSERT_TRUE(sidearmHarnessAdmissible(h));
    std::vector<SidearmViolation> const vs = sidearmViolations(baked(), h, k_suit);
    EXPECT_TRUE(std::any_of(vs.begin(), vs.end(), [](SidearmViolation const& v) {
        return v.kind == SidearmViolationKind::k_gun_arm;
    }));
}

// A hinge far forward with the deepest rest swings the gun into the chest at the ready pose.
TEST(SidearmViolationsTest, AForwardHingeWithTheDeepestRestPutsTheGunIntoTheBodyAtTheReadyPose) {
    SidearmHarness h = sidearmHarness(k_suit);
    h.pivot_forward = 40 * mm;
    h.rest_angle = 230 * deg;
    ASSERT_TRUE(sidearmHarnessAdmissible(h));
    std::vector<SidearmViolation> const vs = sidearmViolations(baked(), h, k_suit);
    EXPECT_TRUE(has(vs, SidearmCaseKind::k_rest, weapon::WeaponType::k_none,
                    {SidearmViolationKind::k_gun_body, SidearmViolationKind::k_gun_arm}));
}

}  // namespace
}  // namespace unbound
