/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/rope.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/structure/structure_primitive.hpp"

// kinematics/rope.hpp: ropePivotAxis's documented corner and edge tables, solvePivot's closed
// form (wrap angle, winding, extent, turn accumulation, cones), wrappedLength, ropePath's point
// list and length and ropeOwnerEnd.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_pi = std::numbers::pi;
constexpr double k_rope_mm = 15.0;
constexpr double k_eps = 1e-6;

using V = Vec3<double>;

void expectVecNear(V const& actual, V const& expected, double tol = k_eps) {
    EXPECT_NEAR(actual.x, expected.x, tol);
    EXPECT_NEAR(actual.y, expected.y, tol);
    EXPECT_NEAR(actual.z, expected.z, tol);
}

double dist(V const& a, V const& b) { return magnitude(a - b); }

StructurePrimitive box(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

StructurePrimitive frustum(double cx, double cy, double cz, double hz, double r_bottom,
                           double r_top) {
    StructurePrimitive s;
    s.kind = StructureKind::k_frustum;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_z_mm = hz;
    s.radius_mm = r_bottom;
    s.top_radius_mm = r_top;
    return s;
}

// Checks an edge axis: origin at `start`, unit direction to `end`, extent [0, |end - start|],
// radius the rope radius.
void expectEdge(StructurePrimitive const& s, std::uint8_t feature, V const& start, V const& end) {
    auto const axis = ropePivotAxis(s, RopePivotKind::k_edge, feature, V{}, V{}, V{}, k_rope_mm);
    ASSERT_TRUE(axis.has_value()) << "feature " << int{feature};
    expectVecNear(axis->origin_mm, start);
    expectVecNear(axis->direction, normalized(end - start));
    EXPECT_NEAR(axis->extent_min_mm, 0.0, k_eps);
    EXPECT_NEAR(axis->extent_max_mm, dist(end, start), k_eps);
    EXPECT_NEAR(axis->radius_mm, k_rope_mm, k_eps);
}

Vec3Point<ExactLength> exactPoint(V const& v) {
    return {exactLengthFromMm(std::llround(v.x)), exactLengthFromMm(std::llround(v.y)),
            exactLengthFromMm(std::llround(v.z))};
}

V toMm(Vec3Point<ExactLength> const& p) {
    return {p.x.numerical_value_in(mm) * 1.0, p.y.numerical_value_in(mm) * 1.0,
            p.z.numerical_value_in(mm) * 1.0};
}

double ropeRadiusMm() {
    return extension<weapon::Grapple>(weapon::WeaponType::k_grapple)
        ->rope_radius.numerical_value_in(mm);
}

// A vertical axis through the origin; a wide extent unless given.
RopeAxis zAxis(double radius, double lo = -1e6, double hi = 1e6) {
    return RopeAxis{.origin_mm = V{},
                    .direction = V{0, 0, 1},
                    .radius_mm = radius,
                    .extent_min_mm = lo,
                    .extent_max_mm = hi};
}

}  // namespace

// --- ropePivotAxis ---

TEST(RopePivotAxisTest, PlainBoxEdgesRunBetweenTheDocumentedCorners) {
    StructurePrimitive const s = box(1000, 2000, 500, 400, 300, 200);
    V const b0{600, 1700, 300}, b1{1400, 1700, 300}, b2{1400, 2300, 300}, b3{600, 2300, 300};
    V const t0{600, 1700, 700}, t1{1400, 1700, 700}, t2{1400, 2300, 700}, t3{600, 2300, 700};
    expectEdge(s, 0, b0, b1);
    expectEdge(s, 1, b1, b2);
    expectEdge(s, 2, b2, b3);
    expectEdge(s, 3, b3, b0);
    expectEdge(s, 4, t0, t1);
    expectEdge(s, 5, t1, t2);
    expectEdge(s, 6, t2, t3);
    expectEdge(s, 7, t3, t0);
    expectEdge(s, 8, b0, t0);
    expectEdge(s, 9, b1, t1);
    expectEdge(s, 10, b2, t2);
    expectEdge(s, 11, b3, t3);
}

TEST(RopePivotAxisTest, TaperedBoxTopCornersApplyTheInsets) {
    StructurePrimitive s = box(0, 0, 0, 400, 300, 200);
    s.top_inset_neg_x_mm = 50;
    s.top_inset_pos_x_mm = 60;
    s.top_inset_neg_y_mm = 70;
    s.top_inset_pos_y_mm = 80;
    V const b0{-400, -300, -200}, b2{400, 300, -200};
    V const t0{-350, -230, 200}, t1{340, -230, 200}, t2{340, 220, 200}, t3{-350, 220, 200};
    expectEdge(s, 4, t0, t1);
    expectEdge(s, 6, t2, t3);
    expectEdge(s, 8, b0, t0);
    expectEdge(s, 10, b2, t2);
}

TEST(RopePivotAxisTest, YawedBoxCornersAreRotatedAboutTheCentre) {
    StructurePrimitive s = box(100, 200, 0, 400, 300, 200);
    s.yaw_rad = k_pi / 2;
    V const b0{100 + 300, 200 - 400, -200};
    V const b1{100 + 300, 200 + 400, -200};
    V const t1{100 + 300, 200 + 400, 200};
    expectEdge(s, 0, b0, b1);
    expectEdge(s, 9, b1, t1);
}

TEST(RopePivotAxisTest, WedgeEdgesFollowTheRidgeTable) {
    StructurePrimitive s = box(0, 0, 0, 400, 300, 200);
    s.kind = StructureKind::k_wedge;
    V const b0{-400, -300, -200}, b1{400, -300, -200}, b2{400, 300, -200}, b3{-400, 300, -200};
    V const r1{400, -300, 200}, r2{400, 300, 200};
    expectEdge(s, 0, b0, b1);
    expectEdge(s, 3, b3, b0);
    expectEdge(s, 4, r1, r2);
    expectEdge(s, 5, b1, r1);
    expectEdge(s, 6, b2, r2);
    expectEdge(s, 7, b0, r1);
    expectEdge(s, 8, b3, r2);
}

TEST(RopePivotAxisTest, CylinderSideIsTheVerticalAxisAtRadiusPlusRope) {
    StructurePrimitive const s = frustum(500, -500, 3000, 3000, 300, 300);
    auto const axis = ropePivotAxis(s, RopePivotKind::k_round, 0, V{0, 0, 1000}, V{2000, 0, 4000},
                                    V{}, k_rope_mm);
    ASSERT_TRUE(axis.has_value());
    expectVecNear(axis->origin_mm, V{500, -500, 0});
    expectVecNear(axis->direction, V{0, 0, 1});
    EXPECT_NEAR(axis->extent_min_mm, 0.0, k_eps);
    EXPECT_NEAR(axis->extent_max_mm, 6000.0, k_eps);
    EXPECT_NEAR(axis->radius_mm, 300.0 + k_rope_mm, k_eps);
}

// The cone a rope radius off the surface: at both ends its radius exceeds the surface's by the rope
// radius over the cosine of the slant, whatever the neighbours are.
TEST(RopePivotAxisTest, ConeAxisIsTheConeARopeRadiusOffTheSurface) {
    StructurePrimitive const s = frustum(0, 0, 3000, 3000, 600, 200);
    double const taper = (200.0 - 600.0) / 6000.0;
    double const off = k_rope_mm * std::sqrt(1.0 + taper * taper);
    for (V const neighbour : {V{1000, 0, 1000}, V{0, 1000, 9000}, V{1000, 0, -9000}}) {
        auto const axis = ropePivotAxis(s, RopePivotKind::k_round, 0, neighbour, V{0, 1000, 3000},
                                        V{}, k_rope_mm);
        ASSERT_TRUE(axis.has_value());
        expectVecNear(axis->origin_mm, V{0, 0, 0});
        EXPECT_NEAR(axis->taper, taper, 1e-12);
        EXPECT_NEAR(axis->radius_mm, 600.0 + off, k_eps);
        EXPECT_NEAR(axis->radius_mm + axis->taper * axis->extent_max_mm, 200.0 + off, k_eps);
    }
}

TEST(RopePivotAxisTest, SphereAxisIsPerpendicularToBothNeighbours) {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_x_mm = 100;
    s.center_y_mm = 200;
    s.center_z_mm = 300;
    s.radius_mm = 500;
    V const c{100, 200, 300};
    V const far = c + V{1000, 0, 400};
    V const owner = c + V{-200, 1000, 100};
    auto const axis = ropePivotAxis(s, RopePivotKind::k_round, 0, far, owner, V{}, k_rope_mm);
    ASSERT_TRUE(axis.has_value());
    expectVecNear(axis->origin_mm, c);
    EXPECT_NEAR(magnitude(axis->direction), 1.0, k_eps);
    EXPECT_NEAR(dot(axis->direction, far - c), 0.0, 1e-6);
    EXPECT_NEAR(dot(axis->direction, owner - c), 0.0, 1e-6);
    EXPECT_NEAR(axis->radius_mm, 500.0 + k_rope_mm, k_eps);
}

TEST(RopePivotAxisTest, SphereWithCollinearNeighboursStillGivesAUnitAxis) {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.radius_mm = 500;
    for (V const dir : {V{1, 0, 0}, V{0, 0, 1}}) {
        auto const axis =
            ropePivotAxis(s, RopePivotKind::k_round, 0, dir * 1000.0, dir * 3000.0, V{}, k_rope_mm);
        ASSERT_TRUE(axis.has_value());
        EXPECT_NEAR(magnitude(axis->direction), 1.0, k_eps);
        EXPECT_NEAR(dot(axis->direction, dir), 0.0, k_eps);
        EXPECT_FALSE(std::isnan(axis->direction.x));
    }
}

TEST(RopePivotAxisTest, UnsupportedCombinationsAreNullopt) {
    StructurePrimitive const b = box(0, 0, 0, 400, 300, 200);
    StructurePrimitive wedge = b;
    wedge.kind = StructureKind::k_wedge;
    StructurePrimitive arc = b;
    arc.kind = StructureKind::k_arc;
    arc.radius_mm = 1000;
    arc.sweep_rad = k_pi;
    arc.length_mm = 2000;
    StructurePrimitive bend = arc;
    bend.kind = StructureKind::k_bend;
    bend.bend_rad = k_pi;
    bend.bend_radius_mm = 2000;
    StructurePrimitive const cone = frustum(0, 0, 0, 1000, 300, 300);
    V const far{2000, 0, 0}, owner{0, 2000, 0};
    auto const none = [&](StructurePrimitive const& s, RopePivotKind kind, std::uint8_t f) {
        return !ropePivotAxis(s, kind, f, far, owner, V{}, k_rope_mm).has_value();
    };
    EXPECT_TRUE(none(b, RopePivotKind::k_point, 0));
    EXPECT_TRUE(none(cone, RopePivotKind::k_point, 0));
    EXPECT_TRUE(none(arc, RopePivotKind::k_point, 0));
    EXPECT_TRUE(none(arc, RopePivotKind::k_edge, 8));
    EXPECT_TRUE(none(arc, RopePivotKind::k_round, 1));
    EXPECT_TRUE(none(bend, RopePivotKind::k_point, 0));
    EXPECT_TRUE(none(bend, RopePivotKind::k_edge, 8));
    EXPECT_TRUE(none(bend, RopePivotKind::k_round, 1));
    EXPECT_TRUE(none(b, RopePivotKind::k_edge, 12));
    EXPECT_TRUE(none(wedge, RopePivotKind::k_edge, 9));
    EXPECT_TRUE(none(cone, RopePivotKind::k_round, 1));
    EXPECT_TRUE(none(b, RopePivotKind::k_round, 0));
    EXPECT_TRUE(none(cone, RopePivotKind::k_edge, 0));
}

// --- ropeOwnerEnd ---

TEST(RopeOwnerEndTest, IsHalfTheSuitsHeightAboveTheFeetWhateverTheView) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState agent;
        agent.spawn.suit_type = suit;
        agent.live.body.position = exactPoint(V{1234, -567, 890});
        double const half_height = suit::describe(suit).height.numerical_value_in(mm) / 2.0;
        for (int const yaw : {0, 9000, 32768, 60000}) {
            for (int const pitch : {-12000, 0, 12000}) {
                agent.live.look.view_yaw = static_cast<std::uint16_t>(yaw);
                agent.live.look.view_pitch = static_cast<std::int16_t>(pitch);
                agent.live.look.aim_target = exactPoint(V{5000.0 - yaw, 3000, 100.0 * pitch});
                Vec3<Length> const end = ropeOwnerEnd(agent);
                expectVecNear(V{end.x.numerical_value_in(mm), end.y.numerical_value_in(mm),
                                end.z.numerical_value_in(mm)},
                              V{1234, -567, 890 + half_height});
            }
        }
    }
}

// --- ropePivotAxis on pipes ---

namespace {

constexpr double k_inf = std::numeric_limits<double>::infinity();

// A half pipe, open upward: shells at 1000 and 1300 mm, 4 m long, yawed.
StructurePrimitive halfPipe() {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_x_mm = 500;
    s.center_y_mm = -700;
    s.center_z_mm = 3000;
    s.yaw_rad = 0.4;
    s.radius_mm = 1000;
    s.thickness_mm = 300;
    s.arc_concave = true;
    s.sweep_start_rad = -k_pi / 2;
    s.sweep_rad = k_pi;
    s.length_mm = 4000;
    return s;
}

// The same section revolved a quarter turn at 5 m.
StructurePrimitive halfPipeBend() {
    StructurePrimitive s = halfPipe();
    s.kind = StructureKind::k_bend;
    s.length_mm = 0;
    s.bend_radius_mm = 5000;
    s.bend_rad = k_pi / 2;
    return s;
}

double innerShell(StructurePrimitive const& s) {
    return s.arc_concave ? s.radius_mm : s.radius_mm - s.thickness_mm;
}
double outerShell(StructurePrimitive const& s) {
    return s.arc_concave ? s.radius_mm + s.thickness_mm : s.radius_mm;
}
double shellRadius(StructurePrimitive const& s, int shell) {
    return shell == 0 ? innerShell(s) : outerShell(s);
}

// The place `along` a pipe (an arc's local y, a bend's phi) at `radius` and `angle` of the section,
// from the shapes in structure_primitive.hpp.
V pipePoint(StructurePrimitive const& s, double along, double radius, double angle) {
    V const centre{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    double const out = radius * std::sin(angle);
    double const up = -radius * std::cos(angle);
    if (s.kind == StructureKind::k_bend) {
        double const heading = s.yaw_rad + along;
        double const from_axis = s.bend_radius_mm + out;
        return centre + V{from_axis * std::cos(heading), from_axis * std::sin(heading), up};
    }
    double const c = std::cos(s.yaw_rad);
    double const n = std::sin(s.yaw_rad);
    return centre + V{out * c - along * n, out * n + along * c, up + s.slope * along};
}

std::optional<RopeAxis> rimAxis(StructurePrimitive const& s, int feature,
                                V const& far = V{9000, 0, 9000}, V const& owner = V{-9000, 0, 9000},
                                V const& near = V{0, 0, 5000}) {
    return ropePivotAxis(s, RopePivotKind::k_edge, static_cast<std::uint8_t>(feature), far, owner,
                         near, k_rope_mm);
}

// The axis is the straight line from `start` to `end` wrapped at `radius`.
void expectLine(std::optional<RopeAxis> const& axis, V const& start, V const& end, double radius) {
    ASSERT_TRUE(axis.has_value());
    expectVecNear(axis->origin_mm, start);
    EXPECT_NEAR(axis->extent_min_mm, 0.0, k_eps);
    expectVecNear(axis->origin_mm + axis->direction * axis->extent_max_mm, end);
    EXPECT_NEAR(magnitude(axis->direction), 1.0, k_eps);
    EXPECT_NEAR(axis->radius_mm, radius, k_eps);
    EXPECT_EQ(axis->taper, 0.0);
}

// The axis touches the circle `at` at `angle` and runs along it toward increasing angle.
template <typename At>
void expectTangentAt(RopeAxis const& axis, At const& at, double angle, double tol_mm) {
    expectVecNear(axis.origin_mm, at(angle), tol_mm);
    double const h = 1e-4;
    V const ahead = normalized(at(angle + h) - at(angle - h));
    EXPECT_GT(dot(axis.direction, ahead), 1.0 - 1e-6);
}

}  // namespace

TEST(PipeOuterRadiusTest, AConcaveRideAddsItsWallAndAConvexRideIsTheOuterShell) {
    for (StructurePrimitive pipe : {halfPipe(), halfPipeBend()}) {
        SCOPED_TRACE(static_cast<int>(pipe.kind));
        for (double const thickness : {300.0, 0.0, -200.0}) {
            pipe.thickness_mm = thickness;
            pipe.arc_concave = true;
            EXPECT_DOUBLE_EQ(pipeOuterRadius(pipe), pipe.radius_mm + std::max(thickness, 0.0));
            pipe.arc_concave = false;
            EXPECT_DOUBLE_EQ(pipeOuterRadius(pipe), pipe.radius_mm);
        }
    }
}

TEST(RopePivotAxisPipeTest, FlatSweepEndsOfAnArcAreTheStraightEdgesOfBothShells) {
    for (double const slope : {0.0, 0.3}) {
        for (bool const concave : {true, false}) {
            SCOPED_TRACE(::testing::Message() << "slope " << slope << " concave " << concave);
            StructurePrimitive s = halfPipe();
            s.slope = slope;
            s.arc_concave = concave;
            for (int const end : {0, 1}) {
                for (int const shell : {0, 1}) {
                    double const angle = s.sweep_start_rad + end * s.sweep_rad;
                    double const r = shellRadius(s, shell);
                    expectLine(rimAxis(s, 2 * end + shell), pipePoint(s, -2000, r, angle),
                               pipePoint(s, 2000, r, angle), k_rope_mm);
                }
            }
        }
    }
}

TEST(RopePivotAxisPipeTest, ARoundedLipIsOneEdgeInTheMiddleOfTheWallWithHalfTheWallAsItsRadius) {
    StructurePrimitive s = halfPipe();
    s.arc_edge = ArcEdge::k_rounded;
    double const mid = (innerShell(s) + outerShell(s)) / 2;
    double const lip = (outerShell(s) - innerShell(s)) / 2 + k_rope_mm;
    for (int const end : {0, 1}) {
        double const angle = s.sweep_start_rad + end * s.sweep_rad;
        expectLine(rimAxis(s, 2 * end), pipePoint(s, -2000, mid, angle),
                   pipePoint(s, 2000, mid, angle), lip);
        EXPECT_FALSE(rimAxis(s, 2 * end + 1).has_value());
    }
    for (int const open_end : {4, 5, 6, 7}) EXPECT_TRUE(rimAxis(s, open_end).has_value());

    StructurePrimitive bend = halfPipeBend();
    bend.arc_edge = ArcEdge::k_rounded;
    for (int const end : {0, 1}) {
        std::optional<RopeAxis> const axis = rimAxis(bend, 2 * end);
        ASSERT_TRUE(axis.has_value());
        EXPECT_NEAR(axis->radius_mm, lip, k_eps);
        EXPECT_FALSE(rimAxis(bend, 2 * end + 1).has_value());
    }
}

TEST(RopePivotAxisPipeTest, AFullRingHasOnlyItsOpenEndsAndAJoinedEndHasNoRim) {
    for (StructurePrimitive s : {halfPipe(), halfPipeBend()}) {
        SCOPED_TRACE(static_cast<int>(s.kind));
        auto const rims = [&s] {
            std::vector<int> found;
            for (int f = 0; f < 8; ++f) {
                if (rimAxis(s, f).has_value()) found.push_back(f);
            }
            return found;
        };
        EXPECT_EQ(rims(), (std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7}));
        s.start_joined = true;
        EXPECT_EQ(rims(), (std::vector<int>{0, 1, 2, 3, 6, 7}));
        s.end_joined = true;
        EXPECT_EQ(rims(), (std::vector<int>{0, 1, 2, 3}));
        s.start_joined = false;
        EXPECT_EQ(rims(), (std::vector<int>{0, 1, 2, 3, 4, 5}));
        s.end_joined = false;
        s.sweep_rad = 2 * k_pi;
        EXPECT_EQ(rims(), (std::vector<int>{4, 5, 6, 7}));
    }
}

TEST(RopePivotAxisPipeTest, ABendTurnedAllTheWayRoundHasNoOpenEnds) {
    StructurePrimitive s = halfPipeBend();
    s.bend_rad = 2 * k_pi;
    for (int f = 0; f < 4; ++f) EXPECT_TRUE(rimAxis(s, f).has_value()) << f;
    for (int f = 4; f < 8; ++f) EXPECT_FALSE(rimAxis(s, f).has_value()) << f;
}

TEST(RopePivotAxisPipeTest, AnOpenEndIsATangentOfItsShellsCircleNearTheGivenPoint) {
    for (StructurePrimitive s : {halfPipe(), halfPipeBend()}) {
        for (double const slope : {0.0, 0.3}) {
            s.slope = slope;
            bool const is_bend = s.kind == StructureKind::k_bend;
            for (int const end : {0, 1}) {
                for (int const shell : {0, 1}) {
                    SCOPED_TRACE(::testing::Message() << "bend " << is_bend << " slope " << slope
                                                      << " end " << end << " shell " << shell);
                    double const along = is_bend ? end * s.bend_rad : (end == 0 ? -2000.0 : 2000.0);
                    double const r = shellRadius(s, shell);
                    auto const rim = [&](double a) { return pipePoint(s, along, r, a); };
                    V const centre = pipePoint(s, along, 0, 0);
                    // Both neighbours stand straight out from the place, on one side of the circle
                    // and then on the other.
                    for (double const angle : {-0.8, 0.7}) {
                        V const near = pipePoint(s, along, r + 40, angle);
                        V const out = centre + (rim(angle) - centre) * 3.0;
                        std::optional<RopeAxis> const axis =
                            rimAxis(s, 4 + 2 * end + shell, out, out, near);
                        ASSERT_TRUE(axis.has_value());
                        expectTangentAt(*axis, rim, angle, 0.1);
                        EXPECT_NEAR(axis->radius_mm, k_rope_mm, k_eps);
                        EXPECT_EQ(axis->extent_min_mm, -k_inf);
                        EXPECT_EQ(axis->extent_max_mm, k_inf);
                    }
                }
            }
        }
    }
}

TEST(RopePivotAxisPipeTest, ABendsSweepEndsAreTangentsOfHorizontalCirclesNearTheGivenPoint) {
    StructurePrimitive const s = halfPipeBend();
    for (int const end : {0, 1}) {
        for (int const shell : {0, 1}) {
            double const angle = s.sweep_start_rad + end * s.sweep_rad;
            double const r = shellRadius(s, shell);
            auto const rim = [&](double phi) { return pipePoint(s, phi, r, angle); };
            for (double const phi : {0.35, 1.2}) {
                SCOPED_TRACE(::testing::Message()
                             << "end " << end << " shell " << shell << " phi " << phi);
                V const over = rim(phi) + V{0, 0, 2000};
                std::optional<RopeAxis> const axis =
                    rimAxis(s, 2 * end + shell, over, over, rim(phi));
                ASSERT_TRUE(axis.has_value());
                expectTangentAt(*axis, rim, phi, 0.1);
                EXPECT_NEAR(axis->direction.z, 0.0, k_eps);
                EXPECT_NEAR(axis->radius_mm, k_rope_mm, k_eps);
            }
        }
    }
}

TEST(RopePivotAxisPipeTest, ACirclesTangentTouchesWhereTheRopeIsShortestNearTheGivenPoint) {
    StructurePrimitive const s = halfPipeBend();
    double const r = outerShell(s);
    auto const rim = [&](double phi) { return pipePoint(s, phi, r, k_pi / 2); };
    double const near_phi = 0.8;
    V const far = rim(0.75) + V{-2500, 1000, 1500};
    V const owner = rim(0.85) + V{1500, 700, -2500};
    std::optional<RopeAxis> const axis = rimAxis(s, 3, far, owner, rim(near_phi));
    ASSERT_TRUE(axis.has_value());
    double const length = dist(axis->origin_mm, far) + dist(axis->origin_mm, owner);
    for (double phi = near_phi - 0.3; phi <= near_phi + 0.3; phi += 0.001) {
        EXPECT_LE(length, dist(rim(phi), far) + dist(rim(phi), owner) + 1e-3) << phi;
    }
    V const from_axis = axis->origin_mm - V{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    EXPECT_NEAR(std::hypot(from_axis.x, from_axis.y), s.bend_radius_mm + r, 1e-3);
    EXPECT_NEAR(from_axis.z, 0.0, 1e-3);
}

TEST(RopePivotAxisPipeTest, ATangentStopsWhereItsCirclesRangeEnds) {
    StructurePrimitive const s = halfPipeBend();
    double const r = outerShell(s);
    auto const rim = [&](double phi) { return pipePoint(s, phi, r, k_pi / 2); };
    V const before = rim(-0.25);
    std::optional<RopeAxis> const start = rimAxis(s, 3, before, before, rim(0.02));
    ASSERT_TRUE(start.has_value());
    expectVecNear(start->origin_mm, rim(0.0), 0.1);
    EXPECT_EQ(start->extent_min_mm, 0.0);
    EXPECT_EQ(start->extent_max_mm, k_inf);

    V const beyond = rim(s.bend_rad + 0.25);
    std::optional<RopeAxis> const end = rimAxis(s, 3, beyond, beyond, rim(s.bend_rad - 0.02));
    ASSERT_TRUE(end.has_value());
    expectVecNear(end->origin_mm, rim(s.bend_rad), 0.1);
    EXPECT_EQ(end->extent_min_mm, -k_inf);
    EXPECT_EQ(end->extent_max_mm, 0.0);
}

TEST(RopePivotAxisPipeTest, ACircleOfRadiusZeroHasNoAxis) {
    StructurePrimitive s = halfPipe();
    s.arc_concave = false;
    s.thickness_mm = s.radius_mm;
    ASSERT_EQ(innerShell(s), 0.0);
    EXPECT_FALSE(rimAxis(s, 4).has_value());
    EXPECT_FALSE(rimAxis(s, 6).has_value());
    EXPECT_TRUE(rimAxis(s, 5).has_value());
}

TEST(RopePivotAxisPipeTest, TheShellOfAnArcIsItsOwnAxisAtTheOuterRadius) {
    for (double const slope : {0.0, 0.3}) {
        for (bool const concave : {true, false}) {
            StructurePrimitive s = halfPipe();
            s.slope = slope;
            s.arc_concave = concave;
            expectLine(ropePivotAxis(s, RopePivotKind::k_round, 0, V{9000, 0, 0}, V{-9000, 0, 0},
                                     V{}, k_rope_mm),
                       pipePoint(s, -2000, 0, 0), pipePoint(s, 2000, 0, 0),
                       outerShell(s) + k_rope_mm);
        }
    }
}

TEST(RopePivotAxisPipeTest, TheShellOfABendIsATangentOfItsCentrelineAtTheOuterRadius) {
    StructurePrimitive const s = halfPipeBend();
    auto const centreline = [&](double phi) { return pipePoint(s, phi, 0, 0); };
    for (double const phi : {0.35, 1.2}) {
        V const under = centreline(phi) + V{0, 0, -3000};
        std::optional<RopeAxis> const axis =
            ropePivotAxis(s, RopePivotKind::k_round, 0, under, under,
                          pipePoint(s, phi, outerShell(s) + k_rope_mm, 0), k_rope_mm);
        ASSERT_TRUE(axis.has_value()) << phi;
        expectTangentAt(*axis, centreline, phi, 0.1);
        EXPECT_NEAR(axis->radius_mm, outerShell(s) + k_rope_mm, k_eps);
    }
}

// --- solvePivot ---

// A rope from A above the top face (y > 0) of a corner at the origin to P beside its side face
// (x > 0) runs clockwise seen from +z: winding -1 bends it by a quarter turn.
TEST(SolvePivotTest, StraightTangentRopeHasNoWrapAndDoesNotHold) {
    double const r = 15.0;
    PivotSolution const s = solvePivot(zAxis(r), -1, 0.0, V{-1000, r, 0}, V{1000, r, 0}, false);
    EXPECT_NEAR(s.wrapped_rad, 0.0, 1e-6);
    EXPECT_FALSE(s.holds);
}

TEST(SolvePivotTest, QuarterBendOverAnEdgeWrapsHalfPiWithTheLegsPlusArcLength) {
    double const r = 15.0;
    V const a{-1000, r, 0}, p{r, -1000, 0};
    PivotSolution const s = solvePivot(zAxis(r), -1, 0.0, a, p, true);
    EXPECT_TRUE(s.holds);
    EXPECT_NEAR(s.wrapped_rad, k_pi / 2, 1e-6);
    expectVecNear(s.far_point_mm, V{0, r, 0}, 1e-6);
    expectVecNear(s.owner_point_mm, V{r, 0, 0}, 1e-6);
    EXPECT_NEAR(s.arc_length_mm, r * k_pi / 2, 1e-6);
    EXPECT_NEAR(s.path_length_mm,
                dist(a, s.far_point_mm) + s.arc_length_mm + dist(s.owner_point_mm, p), 1e-6);
    EXPECT_NEAR(s.path_length_mm, 2000.0 + r * k_pi / 2, 1e-6);
}

TEST(SolvePivotTest, UnclampedPathEqualsTheUnrolledStraightLine) {
    double const r = 15.0;
    V const a{-1000, r, 0}, p{r, -1000, 500};
    PivotSolution const s = solvePivot(zAxis(r), -1, 0.0, a, p, false);
    ASSERT_TRUE(s.holds);
    double const unrolled = 1000.0 + r * s.wrapped_rad + 1000.0;
    EXPECT_NEAR(s.path_length_mm, std::sqrt(unrolled * unrolled + 500.0 * 500.0), 1e-6);
    EXPECT_NEAR(s.path_length_mm,
                dist(a, s.far_point_mm) + s.arc_length_mm + dist(s.owner_point_mm, p), 1e-6);
}

TEST(SolvePivotTest, CylinderKeepsWholeTurnsAndGrowsByTheCircumferencePerTurn) {
    double const r = 315.0;
    V const a{-3000, r, 0}, p{r, -3000, 0};
    PivotSolution const base = solvePivot(zAxis(r), -1, 0.0, a, p, false);
    PivotSolution const wound = solvePivot(zAxis(r), -1, 4 * k_pi + k_pi / 2, a, p, false);
    ASSERT_TRUE(wound.holds);
    EXPECT_NEAR(wound.wrapped_rad - base.wrapped_rad, 4 * k_pi, 1e-6);
    EXPECT_NEAR(wound.path_length_mm - base.path_length_mm, 2 * (2 * k_pi * r), 1e-6);
}

TEST(SolvePivotTest, HelixArcLengthCombinesTheTurnAndTheAxialRise) {
    double const r = 315.0;
    V const a{-3000, r, 0}, p{r, -3000, 2000};
    PivotSolution const s = solvePivot(zAxis(r), -1, 2 * k_pi + k_pi / 2, a, p, false);
    ASSERT_TRUE(s.holds);
    double const rise = s.owner_point_mm.z - s.far_point_mm.z;
    EXPECT_GT(rise, 0.0);
    EXPECT_NEAR(s.arc_length_mm, std::sqrt(std::pow(r * s.wrapped_rad, 2) + rise * rise), 1e-6);
    EXPECT_GT(s.arc_length_mm, r * s.wrapped_rad);
}

TEST(SolvePivotTest, WrongWindingDoesNotHoldAtInsertion) {
    double const r = 15.0;
    PivotSolution const s = solvePivot(zAxis(r), +1, 0.0, V{-1000, r, 0}, V{r, -1000, 0}, true);
    EXPECT_FALSE(s.holds);
    EXPECT_LT(s.wrapped_rad, 0.0);
}

TEST(SolvePivotTest, RoundContactOffThePoleTopReleases) {
    double const r = 315.0;
    PivotSolution const s =
        solvePivot(zAxis(r, 0.0, 1000.0), -1, 0.0, V{-3000, r, 2000}, V{r, -3000, 2000}, false);
    EXPECT_FALSE(s.holds);
}

TEST(SolvePivotTest, EdgeContactBeyondTheVertexClampsToItAndHolds) {
    double const r = 15.0;
    PivotSolution const s =
        solvePivot(zAxis(r, 0.0, 1000.0), -1, 0.0, V{-1000, r, 2000}, V{r, -1000, 2000}, true);
    EXPECT_TRUE(s.holds);
    EXPECT_NEAR(s.far_point_mm.z, 1000.0, 1e-6);
    EXPECT_NEAR(s.owner_point_mm.z, 1000.0, 1e-6);
}

TEST(SolvePivotTest, AnEndInsideTheRadiusIsClampedWithoutNaN) {
    double const r = 315.0;
    PivotSolution const s = solvePivot(zAxis(r), -1, 0.0, V{-5, 10, 0}, V{r, -3000, 0}, false);
    for (double const v : {s.far_point_mm.x, s.far_point_mm.y, s.far_point_mm.z, s.owner_point_mm.x,
                           s.owner_point_mm.y, s.owner_point_mm.z, s.wrapped_rad, s.arc_length_mm,
                           s.path_length_mm}) {
        EXPECT_FALSE(std::isnan(v));
    }
}

TEST(SolvePivotTest, AnEdgeSolutionIsClampedExactlyWhenAFreeContactLiesPastAnEnd) {
    double const r = 15.0;
    RopeAxis const edge = zAxis(r, 0.0, 1000.0);
    auto const solved = [&](double far_z, double owner_z, bool clamp) {
        return solvePivot(edge, -1, 0.0, V{-1000, r, far_z}, V{r, -1000, owner_z}, clamp);
    };
    EXPECT_FALSE(solved(500, 500, true).clamped) << "between the ends";
    EXPECT_FALSE(solved(-600, 1600, true).clamped) << "the ends beyond, the contacts between";
    EXPECT_TRUE(solved(2000, 2000, true).clamped) << "past the upper end";
    EXPECT_TRUE(solved(-500, -500, true).clamped) << "past the lower end";
    EXPECT_FALSE(solved(2000, 2000, false).clamped) << "a round pivot is never clamped";
}

// --- solvePivot and wrappedLength on a cone ---

namespace {

// The tapered axis of a frustum's side about the z axis through the origin.
RopeAxis coneAxis(double bottom_radius, double top_radius, double height) {
    return *ropePivotAxis(frustum(0, 0, height / 2, height / 2, bottom_radius, top_radius),
                          RopePivotKind::k_round, 0, V{}, V{}, V{}, k_rope_mm);
}

double radiusAt(RopeAxis const& axis, double z) { return axis.radius_mm + axis.taper * z; }

V conePoint(RopeAxis const& axis, double z, double angle) {
    double const r = radiusAt(axis, z);
    return {r * std::cos(angle), r * std::sin(angle), z};
}

// How far `p` stands off the cone `axis` describes, negative inside.
double offCone(RopeAxis const& axis, V const& p) {
    return (std::hypot(p.x, p.y) - radiusAt(axis, p.z)) / std::hypot(1.0, axis.taper);
}

// The length of a curve on the cone from (z_a, angle_a) to (z_b, angle_b) whose height leaves the
// even climb by `bow` in its middle.
double sampledCurve(RopeAxis const& axis, double z_a, double angle_a, double z_b, double angle_b,
                    double bow) {
    constexpr int k_steps = 200;
    double length = 0.0;
    V previous = conePoint(axis, z_a, angle_a);
    for (int i = 1; i <= k_steps; ++i) {
        double const f = static_cast<double>(i) / k_steps;
        V const next = conePoint(axis, z_a + f * (z_b - z_a) + bow * std::sin(k_pi * f),
                                 angle_a + f * (angle_b - angle_a));
        length += dist(previous, next);
        previous = next;
    }
    return length;
}

struct ConeRope {
    double bottom_radius;
    double top_radius;
    V far;
    V owner;
};

// Ropes round towers of 6 m that narrow and widen, climbing and level.
std::vector<ConeRope> coneRopes() {
    return {{1000, 600, V{2500, 0, 800}, V{-2400, -900, 4500}},
            {600, 1000, V{2500, 0, 800}, V{-2400, -900, 4500}},
            {1500, 300, V{2600, -400, 3000}, V{-2600, 300, 3000}},
            {1000, 990, V{1400, 0, 1000}, V{-1300, 600, 5000}}};
}

}  // namespace

TEST(SolvePivotConeTest, TheContactsLieOnTheConeAndTheLegsLeaveItClear) {
    for (ConeRope const& rope : coneRopes()) {
        SCOPED_TRACE(::testing::Message() << rope.bottom_radius << " to " << rope.top_radius);
        RopeAxis const axis = coneAxis(rope.bottom_radius, rope.top_radius, 6000);
        PivotSolution const s = solvePivot(axis, +1, 0.0, rope.far, rope.owner, false);
        ASSERT_TRUE(s.holds);
        EXPECT_NEAR(offCone(axis, s.far_point_mm), 0.0, 1e-3);
        EXPECT_NEAR(offCone(axis, s.owner_point_mm), 0.0, 1e-3);
        for (int i = 0; i <= 100; ++i) {
            double const f = i / 100.0;
            EXPECT_GE(offCone(axis, rope.far + (s.far_point_mm - rope.far) * f), -1e-3) << f;
            EXPECT_GE(offCone(axis, rope.owner + (s.owner_point_mm - rope.owner) * f), -1e-3) << f;
        }
        EXPECT_NEAR(
            s.path_length_mm,
            dist(rope.far, s.far_point_mm) + s.arc_length_mm + dist(s.owner_point_mm, rope.owner),
            1e-6);
    }
}

TEST(SolvePivotConeTest, NoSampledPathOverTheConeIsShorterAndOneIsAsShort) {
    for (ConeRope const& rope : coneRopes()) {
        SCOPED_TRACE(::testing::Message() << rope.bottom_radius << " to " << rope.top_radius);
        RopeAxis const axis = coneAxis(rope.bottom_radius, rope.top_radius, 6000);
        PivotSolution const s = solvePivot(axis, +1, 0.0, rope.far, rope.owner, false);
        ASSERT_TRUE(s.holds);
        double const far_angle = std::atan2(s.far_point_mm.y, s.far_point_mm.x);
        double const owner_angle = far_angle + s.wrapped_rad;
        // A contact whose tangent plane hides the rope's end is skipped: its leg would cut through
        // the cone.
        auto const sees = [&](V const& end, V const& contact, double angle) {
            V const normal{std::cos(angle), std::sin(angle), -axis.taper};
            return dot(end - contact, normal) >= -1e-6;
        };
        double shortest = k_inf;
        for (int ia = 0; ia < 13 * 21 * 13 * 21; ++ia) {
            double const z_a = s.far_point_mm.z + (ia % 13 - 6) * 50.0;
            double const angle_a = far_angle + (ia / 13 % 21 - 10) * 0.03;
            double const z_b = s.owner_point_mm.z + (ia / (13 * 21) % 13 - 6) * 50.0;
            double const angle_b = owner_angle + (ia / (13 * 21 * 13) - 10) * 0.03;
            V const a = conePoint(axis, z_a, angle_a);
            V const b = conePoint(axis, z_b, angle_b);
            if (angle_b < angle_a || !sees(rope.far, a, angle_a) || !sees(rope.owner, b, angle_b)) {
                continue;
            }
            double const legs = dist(rope.far, a) + dist(b, rope.owner);
            if (legs + dist(a, b) > shortest) continue;
            for (double const bow : {-200.0, -100.0, -50.0, 0.0, 50.0, 100.0, 200.0}) {
                shortest =
                    std::min(shortest, legs + sampledCurve(axis, z_a, angle_a, z_b, angle_b, bow));
            }
        }
        EXPECT_GE(shortest, s.path_length_mm - 0.5);
        EXPECT_LE(shortest, s.path_length_mm * 1.005);
    }
}

TEST(SolvePivotConeTest, AVanishingTaperIsTheCylinder) {
    V const far{-3000, 315, 0}, owner{315, -3000, 2000};
    RopeAxis const cylinder = zAxis(315.0);
    for (double const taper : {1e-9, -1e-9, 2e-6, -2e-6}) {
        RopeAxis cone = cylinder;
        cone.taper = taper;
        PivotSolution const a = solvePivot(cylinder, -1, 0.0, far, owner, false);
        PivotSolution const b = solvePivot(cone, -1, 0.0, far, owner, false);
        ASSERT_TRUE(a.holds);
        ASSERT_TRUE(b.holds) << taper;
        EXPECT_NEAR(b.wrapped_rad, a.wrapped_rad, 1e-4) << taper;
        EXPECT_NEAR(b.path_length_mm, a.path_length_mm, 0.1) << taper;
        expectVecNear(b.far_point_mm, a.far_point_mm, 0.1);
        expectVecNear(b.owner_point_mm, a.owner_point_mm, 0.1);
        EXPECT_NEAR(wrappedLength(cone, 2.0, 100, 900), wrappedLength(cylinder, 2.0, 100, 900), 0.1)
            << taper;
    }
}

// Two turns about a flat cone unroll to far more than half a turn.
TEST(SolvePivotConeTest, ARopeWhoseShortWayLeadsOverTheApexDoesNotHold) {
    RopeAxis const axis = coneAxis(3000, 100, 2900);
    PivotSolution const s = solvePivot(axis, +1, 4 * k_pi, V{4000, 0, 500}, V{0, 4000, 500}, false);
    EXPECT_FALSE(s.holds);
    EXPECT_EQ(s.wrapped_rad, 0.0);
    EXPECT_EQ(s.path_length_mm, 0.0);
}

TEST(WrappedLengthTest, OnACylinderItIsTheHelix) {
    RopeAxis const axis = zAxis(400.0);
    EXPECT_NEAR(wrappedLength(axis, 0.0, 100, 700), 600.0, k_eps);
    EXPECT_NEAR(wrappedLength(axis, 3.0, 500, 500), 1200.0, k_eps);
    EXPECT_NEAR(wrappedLength(axis, 5 * k_pi, 100, 700), std::hypot(400.0 * 5 * k_pi, 600.0),
                k_eps);
}

TEST(WrappedLengthTest, OnAConeItIsTheShortestCurveBetweenItsEnds) {
    for (double const top_radius : {400.0, 1600.0}) {
        RopeAxis const axis = coneAxis(1000, top_radius, 6000);
        EXPECT_NEAR(wrappedLength(axis, 0.0, 1000, 4000), 3000.0 * std::hypot(1.0, axis.taper),
                    1e-6)
            << "no turn: straight up the side";
        for (double const turn : {0.5, 2.0, 4.0}) {
            for (double const z_owner : {1000.0, 4000.0}) {
                SCOPED_TRACE(::testing::Message()
                             << "top " << top_radius << " turn " << turn << " to " << z_owner);
                double const length = wrappedLength(axis, turn, 1000, z_owner);
                double shortest = k_inf;
                for (double bow = -2000; bow <= 2000; bow += 20) {
                    shortest = std::min(shortest, sampledCurve(axis, 1000, 0, z_owner, turn, bow));
                }
                EXPECT_GE(shortest, length - 0.5);
                EXPECT_LE(shortest, length * 1.01);
                EXPECT_NEAR(wrappedLength(axis, turn, z_owner, 1000), length, 1e-6)
                    << "the same from either end";
            }
        }
    }
}

// --- ropePath ---

TEST(RopePathTest, NoPivotsIsTheTwoEndsAndTheirDistance) {
    AgentGrapple g;
    V const owner{0, 0, 1000}, far{3000, 4000, 1000};
    RopePath const path = ropePath(g, owner, far, {});
    ASSERT_EQ(path.points_mm.size(), 2U);
    expectVecNear(path.points_mm[0], owner);
    expectVecNear(path.points_mm[1], far);
    EXPECT_NEAR(path.length_mm, 5000.0, 1e-6);
}

TEST(RopePathTest, OneEdgePivotListsItsContactsAndAddsItsArc) {
    std::vector<StructurePrimitive> const structures{box(0, 0, 1000, 1000, 1000, 1000)};
    double const rr = ropeRadiusMm();
    AgentGrapple g;
    g.phase = GrapplePhase::k_attached;
    g.pivot_count = 1;
    RopePivot& pv = g.pivots[0];
    pv.kind = RopePivotKind::k_edge;
    pv.structure = 0;
    pv.feature = 10;
    pv.winding = 1;
    pv.wrapped_urad = static_cast<std::int32_t>(std::lround(k_pi / 2 * 1e6));
    V const owner_pt{1000 + rr, 1000, 800}, far_pt{1000, 1000 + rr, 900};
    pv.owner_point = exactPoint(owner_pt);
    pv.far_point = exactPoint(far_pt);
    V const owner{1000 + rr, -2000, 500}, far{-2000, 1000 + rr, 1200};

    RopePath const path = ropePath(g, owner, far, structures);
    ASSERT_EQ(path.points_mm.size(), 4U);
    expectVecNear(path.points_mm[0], owner);
    expectVecNear(path.points_mm[1], toMm(pv.owner_point));
    expectVecNear(path.points_mm[2], toMm(pv.far_point));
    expectVecNear(path.points_mm[3], far);
    double const w = pv.wrapped_urad * 1e-6;
    double const dz = toMm(pv.owner_point).z - toMm(pv.far_point).z;
    double const arc = std::sqrt(std::pow(rr * w, 2) + dz * dz);
    EXPECT_NEAR(path.length_mm,
                dist(owner, toMm(pv.owner_point)) + arc + dist(toMm(pv.far_point), far), 1e-6);
}

TEST(RopePathTest, TwoTurnsOnAPoleEmitInteriorArcPointsAtTheAxisRadius) {
    std::vector<StructurePrimitive> const structures{frustum(0, 0, 3000, 3000, 300, 300)};
    double const big_r = 300.0 + ropeRadiusMm();
    AgentGrapple g;
    g.phase = GrapplePhase::k_attached;
    g.pivot_count = 1;
    RopePivot& pv = g.pivots[0];
    pv.kind = RopePivotKind::k_round;
    pv.structure = 0;
    pv.feature = 0;
    pv.winding = 1;
    double const w = 4 * k_pi;
    pv.wrapped_urad = static_cast<std::int32_t>(std::lround(w * 1e6));
    pv.owner_point = exactPoint(V{big_r, 0, 1000});
    pv.far_point = exactPoint(V{big_r, 0, 2000});
    V const owner{big_r, -5000, 1000}, far{big_r, 5000, 2000};

    RopePath const path = ropePath(g, owner, far, structures);
    double const wq = pv.wrapped_urad * 1e-6;
    ASSERT_GT(path.points_mm.size(), 4U);
    double const step = wq / static_cast<double>(path.points_mm.size() - 3);
    EXPECT_LE(step, 2 * k_pi / k_rope_arc_samples_per_turn);
    EXPECT_LE(big_r * (1.0 - std::cos(step / 2)), k_rope_arc_sagitta_mm);
    expectVecNear(path.points_mm[1], toMm(pv.owner_point));
    expectVecNear(path.points_mm[path.points_mm.size() - 2], toMm(pv.far_point));
    for (std::size_t i = 2; i + 2 < path.points_mm.size(); ++i) {
        V const pt = path.points_mm[i];
        EXPECT_NEAR(std::hypot(pt.x, pt.y), big_r, 1.0) << i;
        EXPECT_GE(pt.z, 1000.0 - 1.0);
        EXPECT_LE(pt.z, 2000.0 + 1.0);
    }
    double const arc = std::sqrt(std::pow(big_r * wq, 2) + 1000.0 * 1000.0);
    EXPECT_NEAR(path.length_mm, 5000.0 + arc + 5000.0, 1e-3);
}

namespace {

// A rope with one pivot of feature 0 on `structure`: `wrapped` round its axis from the far contact
// at the axial coordinate `z_far` to the owner contact at `z_owner`.
struct WoundRope {
    StructurePrimitive structure;
    RopeAxis axis;
    V e1;
    V e2;
    AgentGrapple grapple;
    V owner;
    V far;

    WoundRope(StructurePrimitive const& s, RopePivotKind kind, double wrapped, double z_far,
              double z_owner)
        : structure(s),
          axis(*ropePivotAxis(s, kind, 0, V{1e5, 0, 0}, V{0, 1e5, 0}, V{}, ropeRadiusMm())),
          e1(std::abs(axis.direction.z) > 0.5 ? V{1, 0, 0} : V{0, 0, 1}),
          e2(cross(axis.direction, e1)) {
        grapple.phase = GrapplePhase::k_attached;
        grapple.pivot_count = 1;
        RopePivot& pv = grapple.pivots[0];
        pv.kind = kind;
        pv.winding = 1;
        pv.wrapped_urad = static_cast<std::int32_t>(std::lround(wrapped * 1e6));
        pv.far_point = exactPoint(onAxis(z_far, 0.0));
        pv.owner_point = exactPoint(onAxis(z_owner, wrapped));
        far = toMm(pv.far_point) - e2 * 3000.0;
        owner = toMm(pv.owner_point) + axis.direction * 2000.0;
    }

    V onAxis(double z, double angle) const {
        return axis.origin_mm + axis.direction * z +
               (e1 * std::cos(angle) + e2 * std::sin(angle)) * radiusAt(axis, z);
    }
    double axial(V const& p) const { return dot(p - axis.origin_mm, axis.direction); }
    double wrapped() const { return grapple.pivots[0].wrapped_urad * 1e-6; }
    // How far `p` lies inside the surface the rope lies on.
    double depth(V const& p) const {
        double const z = axial(p);
        double const from_axis = magnitude(p - axis.origin_mm - axis.direction * z);
        return (radiusAt(axis, z) - from_axis) / std::hypot(1.0, axis.taper);
    }
    RopePath path() const {
        return ropePath(grapple, owner, far, std::vector<StructurePrimitive>{structure});
    }
};

// Radii of 15 mm, 1 m and 4.5 m, a narrowing and a widening cone, and a pipe's rounded lip.
std::vector<WoundRope> woundRopes() {
    StructurePrimitive lip = halfPipe();
    lip.arc_edge = ArcEdge::k_rounded;
    return {{frustum(0, 0, 3000, 3000, 0, 0), RopePivotKind::k_round, 5.0, 1000, 1100},
            {frustum(0, 0, 3000, 3000, 1000, 1000), RopePivotKind::k_round, 5.0, 1000, 2500},
            {frustum(0, 0, 3000, 3000, 4500, 4500), RopePivotKind::k_round, 5.0, 1000, 2500},
            {frustum(0, 0, 3000, 3000, 2000, 800), RopePivotKind::k_round, 5.0, 1000, 5000},
            {frustum(0, 0, 3000, 3000, 800, 2000), RopePivotKind::k_round, 5.0, 1000, 5000},
            {lip, RopePivotKind::k_edge, 2.0, 1000, 1200}};
}

}  // namespace

// The contacts are stored in whole mm, so the first and last chord may start up to 1 mm off.
TEST(RopePathTest, NoChordOfAnArcLeavesItByMoreThanTheSagitta) {
    for (WoundRope const& rope : woundRopes()) {
        SCOPED_TRACE(::testing::Message()
                     << "radius " << rope.axis.radius_mm << " taper " << rope.axis.taper);
        std::vector<V> const points = rope.path().points_mm;
        ASSERT_GT(points.size(), 4U);
        for (std::size_t i = 1; i + 2 < points.size(); ++i) {
            bool const from_a_stored_end = i == 1 || i + 3 == points.size();
            EXPECT_LE(rope.depth((points[i] + points[i + 1]) * 0.5),
                      k_rope_arc_sagitta_mm + (from_a_stored_end ? 1.0 : 1e-6))
                << i;
            if (i > 1) {
                EXPECT_NEAR(rope.depth(points[i]), 0.0, 1e-3) << i;
            }
        }
    }
}

TEST(RopePathTest, AnArcHasAtLeastTheDocumentedSamplesPerTurn) {
    for (WoundRope const& rope : woundRopes()) {
        double const steps = static_cast<double>(rope.path().points_mm.size()) - 3.0;
        EXPECT_GE(steps, rope.wrapped() / (2 * k_pi) * k_rope_arc_samples_per_turn)
            << "radius " << rope.axis.radius_mm;
    }
}

TEST(RopePathTest, AnArcOfManyTurnsStopsAtTheCapWithItsPointsStillOnTheSurface) {
    WoundRope const rope(frustum(0, 0, 3000, 3000, 4500, 4500), RopePivotKind::k_round, 20 * k_pi,
                         500, 5500);
    std::vector<V> const points = rope.path().points_mm;
    ASSERT_EQ(points.size(), 256U - 1U + 4U) << "the interior points, the contacts and the ends";
    for (std::size_t i = 2; i + 2 < points.size(); ++i) {
        EXPECT_NEAR(rope.depth(points[i]), 0.0, 1e-3) << i;
    }
}

TEST(RopePathTest, TheLengthIsTheLegsPlusTheWrappedLength) {
    for (WoundRope const& rope : woundRopes()) {
        SCOPED_TRACE(::testing::Message()
                     << "radius " << rope.axis.radius_mm << " taper " << rope.axis.taper);
        V const far_contact = toMm(rope.grapple.pivots[0].far_point);
        V const owner_contact = toMm(rope.grapple.pivots[0].owner_point);
        double const arc = wrappedLength(rope.axis, rope.wrapped(), rope.axial(far_contact),
                                         rope.axial(owner_contact));
        RopePath const path = rope.path();
        EXPECT_NEAR(path.length_mm,
                    dist(rope.owner, owner_contact) + arc + dist(far_contact, rope.far), 1e-6);
        double drawn = 0.0;
        for (std::size_t i = 1; i < path.points_mm.size(); ++i) {
            drawn += dist(path.points_mm[i - 1], path.points_mm[i]);
        }
        EXPECT_NEAR(drawn, path.length_mm, 0.01 * path.length_mm)
            << "the drawn curve is the one that is measured";
    }
}

TEST(RopePathTest, OutOfRangeStructureContributesItsPointsWithoutAnArc) {
    AgentGrapple g;
    g.phase = GrapplePhase::k_attached;
    g.pivot_count = 1;
    RopePivot& pv = g.pivots[0];
    pv.kind = RopePivotKind::k_round;
    pv.structure = 5;
    pv.winding = 1;
    pv.wrapped_urad = 3'000'000;
    pv.owner_point = exactPoint(V{0, 0, 0});
    pv.far_point = exactPoint(V{0, 300, 0});
    V const owner{-1000, 0, 0}, far{0, 300, 1000};
    RopePath const path = ropePath(g, owner, far, {});
    ASSERT_EQ(path.points_mm.size(), 4U);
    EXPECT_NEAR(path.length_mm, 1000.0 + 300.0 + 1000.0, 1e-6);
}

}  // namespace unbound
