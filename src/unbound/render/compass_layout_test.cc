/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/compass_layout.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <numbers>
#include <string_view>
#include <vector>

// compassMarks' own Doxygen contract: heading-tick placement (x_frac = 0.5 - delta/fov, the
// inclusive [view_yaw - fov/2, view_yaw + fov/2] window), the fixed label -> bearing table, target
// in-view/out-of-view placement, and yaw wraparound. Pure math -- no ImGui, no SDL.
namespace unbound::render {
namespace {

constexpr double k_pi = std::numbers::pi;

CompassMark const* findLabel(std::vector<CompassMark> const& marks, std::string_view label) {
    for (CompassMark const& m : marks) {
        if (m.kind == CompassMarkKind::k_major && label == std::string_view(m.label)) return &m;
    }
    return nullptr;
}

std::vector<CompassMark const*> findTargets(std::vector<CompassMark> const& marks) {
    std::vector<CompassMark const*> out;
    for (CompassMark const& m : marks) {
        if (m.kind == CompassMarkKind::k_target) out.push_back(&m);
    }
    return out;
}

// -- looking exactly north, a 90 degree FOV: NE/NW sit exactly on the inclusive edges -----------

TEST(CompassMarksTest, LookingNorthWithNinetyDegreeFovCentresNAndKeepsNEAndNWOnTheInclusiveEdges) {
    std::vector<CompassMark> const marks = compassMarks(k_pi / 2, k_pi / 2, {});
    EXPECT_EQ(marks.size(), 7u);  // N, NE, NW, and 4 minors between them

    CompassMark const* n = findLabel(marks, "N");
    ASSERT_NE(n, nullptr);
    EXPECT_NEAR(n->x_frac, 0.5, 1e-9);

    // NE (bearing pi/4) is exactly fov/2 to the RIGHT of centre in view space (a bearing right of
    // the view draws right of centre) -- x_frac 1.0, the bar's right edge.
    CompassMark const* ne = findLabel(marks, "NE");
    ASSERT_NE(ne, nullptr);
    EXPECT_NEAR(ne->x_frac, 1.0, 1e-9);

    // NW (bearing 3pi/4) is exactly fov/2 to the LEFT -- x_frac 0.0, the bar's left edge.
    CompassMark const* nw = findLabel(marks, "NW");
    ASSERT_NE(nw, nullptr);
    EXPECT_NEAR(nw->x_frac, 0.0, 1e-9);

    // E (bearing 0) and W (bearing pi) are fov/2 + fov/2 away from centre -- out of the fov/2
    // window entirely, so they are absent.
    EXPECT_EQ(findLabel(marks, "E"), nullptr);
    EXPECT_EQ(findLabel(marks, "W"), nullptr);
}

TEST(CompassMarksTest, LookingSlightlyLeftOfNorthDriftsNRightOfCentre) {
    std::vector<CompassMark> const marks = compassMarks(k_pi / 2 + 0.1, k_pi / 2, {});
    CompassMark const* n = findLabel(marks, "N");
    ASSERT_NE(n, nullptr);
    EXPECT_GT(n->x_frac, 0.5);
}

// -- targets: in view, and out of view toward the nearer edge ------------------------------------

TEST(CompassMarksTest, TargetJustOutsideTheRightEdgeOfTheFovGetsSideMinusOne) {
    double const view_yaw = 0.0;
    double const fov = k_pi / 2;
    std::vector<CompassTarget> const targets{CompassTarget{view_yaw + fov / 2 + 0.1, 2}};
    std::vector<CompassMark> const marks = compassMarks(view_yaw, fov, targets);
    std::vector<CompassMark const*> const found = findTargets(marks);
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0]->side, -1);
    EXPECT_EQ(found[0]->team_id, 2);
}

TEST(CompassMarksTest, TargetJustOutsideTheLeftEdgeOfTheFovGetsSidePlusOne) {
    double const view_yaw = 0.0;
    double const fov = k_pi / 2;
    std::vector<CompassTarget> const targets{CompassTarget{view_yaw - fov / 2 - 0.1, 1}};
    std::vector<CompassMark> const marks = compassMarks(view_yaw, fov, targets);
    std::vector<CompassMark const*> const found = findTargets(marks);
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0]->side, 1);
}

TEST(CompassMarksTest, TargetExactlyAheadIsCentredAndInView) {
    double const view_yaw = 0.3;
    double const fov = k_pi / 2;
    std::vector<CompassTarget> const targets{CompassTarget{view_yaw, 3}};
    std::vector<CompassMark> const marks = compassMarks(view_yaw, fov, targets);
    std::vector<CompassMark const*> const found = findTargets(marks);
    ASSERT_EQ(found.size(), 1u);
    EXPECT_NEAR(found[0]->x_frac, 0.5, 1e-9);
    EXPECT_EQ(found[0]->side, 0);
    EXPECT_EQ(found[0]->team_id, 3);
}

// -- yaw wraparound --------------------------------------------------------------------------

// A fov not aligned to the 15 degree tick grid, so no tick sits exactly on the [view_yaw -
// fov/2, view_yaw + fov/2] boundary -- the wraparound equivalence this test checks is about
// view_yaw, not about the inclusive-edge boundary case already covered above, and a boundary
// tick would make the comparison sensitive to the last-bit rounding difference between
// "5*pi - bearing" and "pi - bearing" instead of testing what this test is for.
TEST(CompassMarksTest, ViewYawFivePiBehavesAsPi) {
    double const fov = 1.0;
    std::vector<CompassMark> const wrapped = compassMarks(5 * k_pi, fov, {});
    std::vector<CompassMark> const plain = compassMarks(k_pi, fov, {});
    ASSERT_EQ(wrapped.size(), plain.size());
    for (std::size_t i = 0; i < wrapped.size(); ++i) {
        EXPECT_EQ(wrapped[i].kind, plain[i].kind) << i;
        EXPECT_NEAR(wrapped[i].x_frac, plain[i].x_frac, 1e-9) << i;
    }
}

TEST(CompassMarksTest, BearingsAtPlusAndMinusPiProduceTheSameMark) {
    double const fov = 2 * k_pi;  // full circle so both bearings are in view
    std::vector<CompassTarget> const at_plus_pi{CompassTarget{k_pi, 1}};
    std::vector<CompassTarget> const at_minus_pi{CompassTarget{-k_pi, 1}};
    std::vector<CompassMark const*> const plus_marks =
        findTargets(compassMarks(0.0, fov, at_plus_pi));
    std::vector<CompassMark const*> const minus_marks =
        findTargets(compassMarks(0.0, fov, at_minus_pi));
    ASSERT_EQ(plus_marks.size(), 1u);
    ASSERT_EQ(minus_marks.size(), 1u);
    EXPECT_NEAR(plus_marks[0]->x_frac, minus_marks[0]->x_frac, 1e-9);
    EXPECT_EQ(plus_marks[0]->side, minus_marks[0]->side);
}

// -- full circle: every heading tick, eight of them labelled -------------------------------------

TEST(CompassMarksTest, FullCircleFovShowsAllTwentyFourHeadingTicksEightLabelled) {
    std::vector<CompassMark> const marks = compassMarks(0.0, 2 * k_pi, {});
    EXPECT_EQ(marks.size(), 24u);
    int labelled = 0;
    for (CompassMark const& m : marks) {
        if (m.kind == CompassMarkKind::k_major) {
            EXPECT_STRNE(m.label, "");
            ++labelled;
        } else {
            EXPECT_EQ(m.kind, CompassMarkKind::k_minor);
            EXPECT_STREQ(m.label, "");
        }
    }
    EXPECT_EQ(labelled, 8);
}

// The label -> bearing table itself, per the header's own doc ("N is bearing pi/2, E is 0"):
// checked indirectly through the documented x_frac formula rather than any private angle getter.
// view_yaw is a tiny nonzero offset (not 0.0) so W's own bearing (pi) never lands exactly on the
// wrap discontinuity at view_yaw +/- pi -- that exact boundary is already the dedicated subject of
// BearingsAtPlusAndMinusPiProduceTheSameMark above, and is deliberately not re-tested here.
TEST(CompassMarksTest, MajorLabelsSitAtTheirDocumentedBearings) {
    struct Expected {
        char const* label;
        double bearing_rad;
    };
    std::vector<Expected> const expected = {
        {"N", k_pi / 2},  {"NE", k_pi / 4},      {"E", 0.0},  {"SE", -k_pi / 4},
        {"S", -k_pi / 2}, {"SW", -3 * k_pi / 4}, {"W", k_pi}, {"NW", 3 * k_pi / 4},
    };
    double const view_yaw = 0.001;
    double const fov = 2 * k_pi;
    std::vector<CompassMark> const marks = compassMarks(view_yaw, fov, {});
    for (Expected const& e : expected) {
        CompassMark const* m = findLabel(marks, e.label);
        ASSERT_NE(m, nullptr) << e.label;
        double const expected_x_frac = 0.5 - (e.bearing_rad - view_yaw) / fov;
        // A looser tolerance than the other tests here: wrapToPi's own internal reduction (e.g.
        // fmod-based) loses a couple of ULPs relative to this plain subtraction, which this test
        // must not mistake for a wrong tick.
        EXPECT_NEAR(m->x_frac, expected_x_frac, 1e-6) << e.label;
    }
}

// -- ordering: ticks by increasing x_frac, then targets in input order --------------------------

TEST(CompassMarksTest, TicksComeFirstInIncreasingXFracOrderThenTargetsInInputOrder) {
    double const fov = k_pi / 2;
    std::vector<CompassTarget> const targets{CompassTarget{0.0, 1}, CompassTarget{0.05, 2}};
    std::vector<CompassMark> const marks = compassMarks(0.0, fov, targets);

    std::vector<CompassMark const*> ticks;
    std::vector<CompassMark const*> target_marks;
    for (CompassMark const& m : marks) {
        if (m.kind == CompassMarkKind::k_target) {
            target_marks.push_back(&m);
        } else {
            ticks.push_back(&m);
        }
    }
    for (std::size_t i = 1; i < ticks.size(); ++i) {
        EXPECT_LE(ticks[i - 1]->x_frac, ticks[i]->x_frac) << i;
    }
    ASSERT_EQ(target_marks.size(), 2u);
    EXPECT_EQ(target_marks[0]->team_id, 1);
    EXPECT_EQ(target_marks[1]->team_id, 2);
}

TEST(CompassMarksTest, EmptyTargetsProduceNoTargetMarks) {
    std::vector<CompassMark> const marks = compassMarks(0.0, k_pi / 2, {});
    EXPECT_TRUE(findTargets(marks).empty());
}

}  // namespace
}  // namespace unbound::render
