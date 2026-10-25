#include "unbound/kinematics/rope.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/structure/structure_primitive.hpp"

// kinematics/rope.hpp: ropePivotAxis's documented corner and edge tables, solvePivot's closed
// form (wrap angle, winding, extent, turn accumulation) and ropePath's point list and length.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_pi = std::numbers::pi;
constexpr double k_rope_mm = 15.0;  // an arbitrary rope radius for the axis kernel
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
    auto const axis = ropePivotAxis(s, RopePivotKind::k_edge, feature, V{}, V{}, k_rope_mm);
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
    s.yaw_rad = k_pi / 2;                    // local (x, y) -> (-y, x)
    V const b0{100 + 300, 200 - 400, -200};  // local (-400, -300)
    V const b1{100 + 300, 200 + 400, -200};  // local (+400, -300)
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
    auto const axis =
        ropePivotAxis(s, RopePivotKind::k_round, 0, V{0, 0, 1000}, V{2000, 0, 4000}, k_rope_mm);
    ASSERT_TRUE(axis.has_value());
    expectVecNear(axis->origin_mm, V{500, -500, 0});
    expectVecNear(axis->direction, V{0, 0, 1});
    EXPECT_NEAR(axis->extent_min_mm, 0.0, k_eps);
    EXPECT_NEAR(axis->extent_max_mm, 6000.0, k_eps);
    EXPECT_NEAR(axis->radius_mm, 300.0 + k_rope_mm, k_eps);
}

TEST(RopePivotAxisTest, ConeRadiusIsTakenAtTheNeighboursMeanHeight) {
    StructurePrimitive const s = frustum(0, 0, 3000, 3000, 600, 200);
    // Mean neighbour height 2000 of 6000: r = 600 + (200 - 600) / 3.
    auto const axis =
        ropePivotAxis(s, RopePivotKind::k_round, 0, V{1000, 0, 1000}, V{0, 1000, 3000}, k_rope_mm);
    ASSERT_TRUE(axis.has_value());
    EXPECT_NEAR(axis->radius_mm, 600.0 - 400.0 / 3.0 + k_rope_mm, 1e-6);
}

TEST(RopePivotAxisTest, ConeRadiusClampsToTheTopAndBottom) {
    StructurePrimitive const s = frustum(0, 0, 3000, 3000, 600, 200);
    auto const above =
        ropePivotAxis(s, RopePivotKind::k_round, 0, V{1000, 0, 9000}, V{0, 1000, 9000}, k_rope_mm);
    auto const below = ropePivotAxis(s, RopePivotKind::k_round, 0, V{1000, 0, -9000},
                                     V{0, 1000, -9000}, k_rope_mm);
    ASSERT_TRUE(above.has_value());
    ASSERT_TRUE(below.has_value());
    EXPECT_NEAR(above->radius_mm, 200.0 + k_rope_mm, k_eps);
    EXPECT_NEAR(below->radius_mm, 600.0 + k_rope_mm, k_eps);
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
    auto const axis = ropePivotAxis(s, RopePivotKind::k_round, 0, far, owner, k_rope_mm);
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
            ropePivotAxis(s, RopePivotKind::k_round, 0, dir * 1000.0, dir * 3000.0, k_rope_mm);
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
        return !ropePivotAxis(s, kind, f, far, owner, k_rope_mm).has_value();
    };
    EXPECT_TRUE(none(b, RopePivotKind::k_point, 0));
    EXPECT_TRUE(none(cone, RopePivotKind::k_point, 0));
    EXPECT_TRUE(none(arc, RopePivotKind::k_edge, 0));
    EXPECT_TRUE(none(arc, RopePivotKind::k_round, 0));
    EXPECT_TRUE(none(bend, RopePivotKind::k_edge, 0));
    EXPECT_TRUE(none(bend, RopePivotKind::k_round, 0));
    EXPECT_TRUE(none(b, RopePivotKind::k_edge, 12));
    EXPECT_TRUE(none(wedge, RopePivotKind::k_edge, 9));
    EXPECT_TRUE(none(cone, RopePivotKind::k_round, 1));
    EXPECT_TRUE(none(b, RopePivotKind::k_round, 0));
    EXPECT_TRUE(none(cone, RopePivotKind::k_edge, 0));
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
    pv.feature = 10;  // b2 -> t2, the vertical edge at (+1000, +1000)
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
    double const wq = pv.wrapped_urad * 1e-6;  // the stored, quantized angle
    int const interior =
        static_cast<int>(std::ceil(wq / (2 * k_pi) * k_rope_arc_samples_per_turn)) - 1;
    ASSERT_EQ(path.points_mm.size(), static_cast<std::size_t>(4 + interior));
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
