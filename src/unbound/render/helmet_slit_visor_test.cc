#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/helmet_style_test_util.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/surface_hit.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// buildHelmetStyleMeshes, mercStitchRights and helmetStyleOutsideMm for k_slit_visor against their
// Doxygen: relations per suit, no literal geometry.
namespace unbound::render3d {
namespace {

using helmet_test::bodyPoint;
using helmet_test::dist;
using helmet_test::dot;
using helmet_test::expectClosed;
using helmet_test::expectIdentical;
using helmet_test::expectMirrored;
using helmet_test::expectTone;
using helmet_test::expectUnitNormals;
using helmet_test::HelmetStyleTest;
using helmet_test::landmarks;
using helmet_test::mirrored;
using helmet_test::mmOf;
using helmet_test::outside;
using helmet_test::rfu;
using helmet_test::sub;
using helmet_test::V3;
using render::HelmetStyle;

double volume6(EntityMeshData const& m) {
    double total = 0.0;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        auto const at = [&](std::size_t k) {
            auto const& p = m.vertices[m.indices[t + k]].position;
            return V3{p[0], p[1], p[2]};
        };
        V3 const a = at(0);
        V3 const b = at(1);
        V3 const c = at(2);
        total += dot(
            a, {b[1] * c[2] - b[2] * c[1], b[2] * c[0] - b[0] * c[2], b[0] * c[1] - b[1] * c[0]});
    }
    return total;
}

INSTANTIATE_TEST_SUITE_P(EverySuit, HelmetStyleTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

// --- k_slit_visor ---

constexpr HelmetStyle k_slit = HelmetStyle::k_slit_visor;
// A blade is two triangles and three quads, each face with its own corners.
constexpr std::size_t k_blade_vertices = 18;

HelmetMeshes const& slitVisor(suit::SuitType suit) {
    static std::array<HelmetMeshes, 3> const k_meshes{
        buildHelmetStyleMeshes(suit::SuitType::k_light, k_slit),
        buildHelmetStyleMeshes(suit::SuitType::k_medium, k_slit),
        buildHelmetStyleMeshes(suit::SuitType::k_heavy, k_slit)};
    return k_meshes[static_cast<std::size_t>(suit)];
}

// The body-frame vertices of the shell in `[first, last)`.
std::vector<V3> shellPoints(suit::SuitType suit, std::size_t first, std::size_t last) {
    std::vector<V3> points;
    for (std::size_t i = first; i < last; ++i) {
        points.push_back(bodyPoint(slitVisor(suit).shell.vertices[i], suit));
    }
    return points;
}

std::vector<V3> polytopePoints(suit::SuitType suit) {
    return shellPoints(suit, 0, slitVisor(suit).shell.vertices.size() - (2 * k_blade_vertices));
}

// side 0: the right blade, side 1: the left.
std::vector<V3> bladePoints(suit::SuitType suit, std::size_t side) {
    std::size_t const n = slitVisor(suit).shell.vertices.size();
    std::size_t const first = n - ((2 - side) * k_blade_vertices);
    return shellPoints(suit, first, first + k_blade_vertices);
}

double rearmost(std::vector<V3> const& points) {
    double back = std::numeric_limits<double>::max();
    for (V3 const& p : points) back = std::min(back, p[1]);
    return back;
}

// Each triangle's corners share one normal, the direction its winding gives. Slivers below 1 mm^2
// of doubled area are left out of the direction check: theirs is float noise.
void expectFlatNormalsMatchWinding(EntityMeshData const& m) {
    double worst = 1.0;
    int mixed = 0;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        EntityVertex const& a = m.vertices[m.indices[t]];
        EntityVertex const& b = m.vertices[m.indices[t + 1]];
        EntityVertex const& c = m.vertices[m.indices[t + 2]];
        if (a.normal != b.normal || a.normal != c.normal) ++mixed;
        V3 const pa{a.position[0], a.position[1], a.position[2]};
        V3 const u = sub({b.position[0], b.position[1], b.position[2]}, pa);
        V3 const w = sub({c.position[0], c.position[1], c.position[2]}, pa);
        V3 const cross{u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2],
                       u[0] * w[1] - u[1] * w[0]};
        double const twice_area = std::sqrt(dot(cross, cross));
        if (twice_area < 1.0) continue;
        worst = std::min(worst, dot(cross, {a.normal[0], a.normal[1], a.normal[2]}) / twice_area);
    }
    EXPECT_EQ(mixed, 0);
    EXPECT_GT(worst, 0.99);
}

// The facet normals `helmetStyleOutsideMm` documents.
std::vector<V3> facetNormals() {
    std::vector<V3> normals{{0.0, 0.0, 1.0}, {0.0, 0.0, -1.0}};
    for (double const e_deg : {60.0, 30.0, 0.0, -30.0, -60.0}) {
        for (int k = 0; k < k_merc_helmet_azimuths; ++k) {
            double const a = 2.0 * std::numbers::pi * k / k_merc_helmet_azimuths;
            double const e = e_deg * std::numbers::pi / 180.0;
            normals.push_back({std::sin(a) * std::cos(e), std::cos(a) * std::cos(e), std::sin(e)});
        }
    }
    return normals;
}

TEST(MercStitchTest, TheCountGivesTheClass) {
    EXPECT_EQ(mercStitchRights(suit::SuitType::k_light).size(), 1u);
    EXPECT_EQ(mercStitchRights(suit::SuitType::k_medium).size(), 2u);
    EXPECT_EQ(mercStitchRights(suit::SuitType::k_heavy).size(), 4u);
}

TEST(MercStitchTest, TheLightsStitchIsOnTheCentreLine) {
    EXPECT_EQ(mercStitchRights(suit::SuitType::k_light).front(), 0.0);
}

TEST(MercStitchTest, TheMediumsStitchesSitAtTheDocumentedOffset) {
    std::vector<double> const rights = mercStitchRights(suit::SuitType::k_medium);
    ASSERT_EQ(rights.size(), 2u);
    EXPECT_EQ(rights[0], -k_merc_stitch_right_mm);
    EXPECT_EQ(rights[1], k_merc_stitch_right_mm);
}

TEST(MercStitchTest, TheHeavysPairsStraddleTheMediumsPositions) {
    std::vector<double> const medium = mercStitchRights(suit::SuitType::k_medium);
    std::vector<double> const heavy = mercStitchRights(suit::SuitType::k_heavy);
    ASSERT_EQ(heavy.size(), 4u);
    for (std::size_t pair = 0; pair < 2; ++pair) {
        double const low = heavy[2 * pair];
        double const high = heavy[(2 * pair) + 1];
        EXPECT_DOUBLE_EQ((low + high) / 2.0, medium[pair]);
        EXPECT_DOUBLE_EQ((high - low) / 2.0, k_merc_stitch_pair_half_gap_mm);
    }
}

TEST_P(HelmetStyleTest, TheStitchesAscendAndMirrorAboutTheCentreLine) {
    std::vector<double> const rights = mercStitchRights(suit());
    EXPECT_TRUE(std::is_sorted(rights.begin(), rights.end()));
    for (std::size_t i = 0; i < rights.size(); ++i) {
        EXPECT_EQ(rights[i], -rights[rights.size() - 1 - i]);
    }
}

TEST_P(HelmetStyleTest, TheSlitVisorHoldsEveryVertexOfTheCompoundShellAndItsMirror) {
    double worst = -std::numeric_limits<double>::max();
    for (EntityVertex const& v : buildHelmetShellMesh(suit()).vertices) {
        V3 const p = bodyPoint(v, suit());
        worst = std::max({worst, outside(suit(), k_slit, p), outside(suit(), k_slit, mirrored(p))});
    }
    EXPECT_LE(worst, 1e-3);
}

TEST_P(HelmetStyleTest, TheSlitVisorHoldsTheHeadCentreAndNotTheFarOutside) {
    V3 const head = rfu(landmarks(suit()).head_center);
    double const far = mmOf(landmarks(suit()).head_reach) * 4.0;
    EXPECT_LT(outside(suit(), k_slit, head), 0.0);
    EXPECT_GT(outside(suit(), k_slit, {head[0] + far, head[1], head[2]}), 0.0);
    EXPECT_GT(outside(suit(), k_slit, {head[0], head[1] - far, head[2]}), 0.0);
    EXPECT_GT(outside(suit(), k_slit, {head[0], head[1], head[2] + far}), 0.0);
}

TEST_P(HelmetStyleTest, TheSlitVisorDistanceNeverGrowsFasterThanTheDistanceMoved) {
    V3 const c = rfu(landmarks(suit()).head_center);
    double const reach = mmOf(landmarks(suit()).head_reach) * 1.5;
    constexpr int k_steps = 7;
    std::vector<V3> points;
    for (int i = 0; i <= k_steps; ++i) {
        for (int j = 0; j <= k_steps; ++j) {
            for (int k = 0; k <= k_steps; ++k) {
                auto const at = [&](int n) { return reach * ((2.0 * n / k_steps) - 1.0); };
                points.push_back({c[0] + at(i), c[1] + at(j), c[2] + at(k)});
            }
        }
    }
    std::vector<double> values;
    values.reserve(points.size());
    for (V3 const& p : points) values.push_back(outside(suit(), k_slit, p));
    for (std::size_t a = 0; a < points.size(); ++a) {
        for (std::size_t b = a + 1; b < points.size(); ++b) {
            ASSERT_LE(std::fabs(values[a] - values[b]), dist(points[a], points[b]) + 1e-6)
                << a << " " << b;
        }
    }
}

TEST_P(HelmetStyleTest, EverySlitVisorShellVertexLiesInOrOnItsDistance) {
    double worst = -std::numeric_limits<double>::max();
    for (EntityVertex const& v : slitVisor(suit()).shell.vertices) {
        worst = std::max(worst, outside(suit(), k_slit, bodyPoint(v, suit())));
    }
    EXPECT_LE(worst, 1e-3);
}

TEST_P(HelmetStyleTest, TheSlitVisorShellIsClosedOutwardFlatAndPrimary) {
    EntityMeshData const& shell = slitVisor(suit()).shell;
    ASSERT_GT(shell.vertices.size(), 2 * k_blade_vertices);
    expectClosed(shell);
    expectTone(shell, MeshTone::k_primary);
    expectUnitNormals(shell);
    expectFlatNormalsMatchWinding(shell);
    EXPECT_GT(volume6(shell), 0.0);
}

// The mesh frame is `(right, up, forward)`, the normals' `(right, forward, up)`.
TEST_P(HelmetStyleTest, EveryFacetVertexCarriesADocumentedFacetNormal) {
    EntityMeshData const& shell = slitVisor(suit()).shell;
    std::vector<V3> const normals = facetNormals();
    double worst = 1.0;
    for (std::size_t i = 0; i + (2 * k_blade_vertices) < shell.vertices.size(); ++i) {
        auto const& n = shell.vertices[i].normal;
        double best = -1.0;
        for (V3 const& facet : normals) best = std::max(best, dot({n[0], n[2], n[1]}, facet));
        worst = std::min(worst, best);
    }
    EXPECT_GT(worst, 1.0 - 1e-5);
}

TEST_P(HelmetStyleTest, TheSlitVisorShellIsMirrorSymmetric) {
    expectMirrored(slitVisor(suit()).shell, 1e-3);
}

TEST_P(HelmetStyleTest, EachBladeTipLiesBehindTheFacetsOnItsOwnSide) {
    double const back = rearmost(polytopePoints(suit()));
    for (std::size_t side = 0; side < 2; ++side) {
        std::vector<V3> const blade = bladePoints(suit(), side);
        double const tip_forward = rearmost(blade);
        EXPECT_LE(tip_forward, back - 40.0);
        for (V3 const& p : blade) {
            if (p[1] != tip_forward) continue;
            EXPECT_EQ(p[0] > 0.0, side == 0);
        }
    }
}

TEST_P(HelmetStyleTest, EachBladeTipSitsAtTheReachShareOfTheHeadCentre) {
    BodyLandmarks const land = landmarks(suit());
    double const tip_reach = k_merc_blade_reach_share * mmOf(land.head_reach);
    for (std::size_t side = 0; side < 2; ++side) {
        double nearest = std::numeric_limits<double>::max();
        for (V3 const& p : bladePoints(suit(), side)) {
            nearest = std::min(nearest, std::fabs(dist(p, rfu(land.head_center)) - tip_reach));
        }
        EXPECT_LE(nearest, 1e-3);
    }
}

TEST_P(HelmetStyleTest, EveryBladeCornerLiesWithinTheBladesOwnBound) {
    BodyLandmarks const land = landmarks(suit());
    double const bound =
        (k_merc_blade_reach_share * mmOf(land.head_reach)) + k_merc_blade_thickness_mm;
    for (std::size_t side = 0; side < 2; ++side) {
        for (V3 const& p : bladePoints(suit(), side)) {
            EXPECT_LE(dist(p, rfu(land.head_center)), bound);
        }
    }
}

TEST_P(HelmetStyleTest, TheBladeIsPartOfTheDistanceBehindTheFacets) {
    double const back = rearmost(polytopePoints(suit()));
    for (std::size_t side = 0; side < 2; ++side) {
        for (V3 const& p : bladePoints(suit(), side)) {
            EXPECT_LE(outside(suit(), k_slit, p), 1e-3);
            if (p[1] < back) {
                V3 const behind{p[0], p[1] - mmOf(landmarks(suit()).head_reach), p[2]};
                EXPECT_GT(outside(suit(), k_slit, behind), 0.0);
            }
        }
    }
}

TEST_P(HelmetStyleTest, TheSlitVisorOpticsAreClosedOutwardFlatAndEmissive) {
    EntityMeshData const& optics = slitVisor(suit()).optics;
    ASSERT_FALSE(optics.vertices.empty());
    expectClosed(optics);
    expectTone(optics, MeshTone::k_emissive);
    expectUnitNormals(optics);
    expectFlatNormalsMatchWinding(optics);
    EXPECT_GT(volume6(optics), 0.0);
}

TEST_P(HelmetStyleTest, TheSlitVisorOpticsAreMirrorSymmetric) {
    expectMirrored(slitVisor(suit()).optics, 1e-3);
}

TEST_P(HelmetStyleTest, EveryOpticsVertexSeatsWithinTheProudOffsetOfTheFacets) {
    double lowest = std::numeric_limits<double>::max();
    double highest = -std::numeric_limits<double>::max();
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        double const f = outside(suit(), k_slit, bodyPoint(v, suit()));
        lowest = std::min(lowest, f);
        highest = std::max(highest, f);
    }
    EXPECT_GE(lowest, -1e-3);
    EXPECT_LE(highest, k_merc_optics_proud_mm + 1e-3);
}

TEST_P(HelmetStyleTest, EveryOpticsVertexStaysInTheBandAboutTheEyeLine) {
    double const eye = mmOf(suitGeometry(suit()).body_proportions.eye_up);
    double const bound = k_merc_slit_half_height_mm + k_merc_stitch_height_mm + 1e-3;
    double worst = 0.0;
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        worst = std::max(worst, std::fabs(bodyPoint(v, suit())[2] - eye));
    }
    EXPECT_LE(worst, bound);
}

TEST_P(HelmetStyleTest, EachStitchHasAMarkAboveAndBelowTheSlitReachingItsHeight) {
    double const eye = mmOf(suitGeometry(suit()).body_proportions.eye_up);
    double const half = k_merc_stitch_half_width_mm + k_merc_optics_proud_mm + 1e-3;
    for (double const x : mercStitchRights(suit())) {
        double top = eye;
        double bottom = eye;
        for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
            V3 const p = bodyPoint(v, suit());
            if (std::fabs(p[0] - x) > half) continue;
            top = std::max(top, p[2]);
            bottom = std::min(bottom, p[2]);
        }
        double const tip = k_merc_slit_half_height_mm + k_merc_stitch_height_mm;
        EXPECT_NEAR(top, eye + tip, 1e-3);
        EXPECT_NEAR(bottom, eye - tip, 1e-3);
    }
}

TEST_P(HelmetStyleTest, EveryVertexOutsideTheSlitBelongsToAStitch) {
    double const eye = mmOf(suitGeometry(suit()).body_proportions.eye_up);
    double const half = k_merc_stitch_half_width_mm + k_merc_optics_proud_mm + 1e-3;
    std::vector<double> const rights = mercStitchRights(suit());
    int marks = 0;
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        V3 const p = bodyPoint(v, suit());
        if (std::fabs(p[2] - eye) <= k_merc_slit_half_height_mm + 1e-3) continue;
        ++marks;
        double nearest = std::numeric_limits<double>::max();
        for (double const x : rights) nearest = std::min(nearest, std::fabs(p[0] - x));
        EXPECT_LE(nearest, half);
    }
    EXPECT_GT(marks, 0);
}

TEST_P(HelmetStyleTest, TheSlitWrapsToItsHalfAngleOnBothSidesAtBothEdges) {
    BodyProportions const& proportions = suitGeometry(suit()).body_proportions;
    double const eye = mmOf(proportions.eye_up);
    double const center_forward = mmOf(landmarks(suit()).head_center.forward);
    double widest = 0.0;
    double top = eye;
    double bottom = eye;
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        V3 const p = bodyPoint(v, suit());
        if (std::fabs(p[2] - eye) > k_merc_slit_half_height_mm + 1e-3) continue;
        double const azimuth = std::atan2(std::fabs(p[0]), p[1] - center_forward);
        widest = std::max(widest, azimuth * 180.0 / std::numbers::pi);
        top = std::max(top, p[2]);
        bottom = std::min(bottom, p[2]);
    }
    EXPECT_NEAR(widest, k_merc_slit_half_angle_deg, k_merc_cast_step_deg);
    EXPECT_NEAR(top, eye + k_merc_slit_half_height_mm, 1e-3);
    EXPECT_NEAR(bottom, eye - k_merc_slit_half_height_mm, 1e-3);
}

TEST_P(HelmetStyleTest, EverySlitVisorShellVertexAboveTheJawLiesWithinHeadReach) {
    BodyProportions const& p = suitGeometry(suit()).body_proportions;
    double const jaw_top = mmOf(p.chin_up) + 2.0 * mmOf(p.jaw_half.up);
    V3 const c = rfu(landmarks(suit()).head_center);
    double farthest = 0.0;
    for (V3 const& q : polytopePoints(suit())) {
        if (q[2] >= jaw_top) farthest = std::max(farthest, dist(q, c));
    }
    EXPECT_LE(farthest, mmOf(landmarks(suit()).head_reach));
}

TEST_P(HelmetStyleTest, EverySlitVisorOpticsVertexLiesWithinHeadReach) {
    BodyLandmarks const land = landmarks(suit());
    double farthest = 0.0;
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        farthest = std::max(farthest, dist(bodyPoint(v, suit()), rfu(land.head_center)));
    }
    EXPECT_LE(farthest, mmOf(land.head_reach));
}

// Points every at most 4 mm across each triangle of `m`, edges and interior.
std::vector<V3> surfaceSamples(EntityMeshData const& m, suit::SuitType suit) {
    std::vector<V3> points;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        V3 const a = bodyPoint(m.vertices[m.indices[t]], suit);
        V3 const b = bodyPoint(m.vertices[m.indices[t + 1]], suit);
        V3 const c = bodyPoint(m.vertices[m.indices[t + 2]], suit);
        double const longest = std::max({dist(a, b), dist(b, c), dist(c, a)});
        int const steps = std::max(1, static_cast<int>(std::ceil(longest / 4.0)));
        for (int i = 0; i <= steps; ++i) {
            for (int j = 0; i + j <= steps; ++j) {
                double const u = static_cast<double>(i) / steps;
                double const w = static_cast<double>(j) / steps;
                double const v = 1.0 - u - w;
                points.push_back({(u * a[0]) + (w * b[0]) + (v * c[0]),
                                  (u * a[1]) + (w * b[1]) + (v * c[1]),
                                  (u * a[2]) + (w * b[2]) + (v * c[2])});
            }
        }
    }
    return points;
}

TEST_P(HelmetStyleTest, EverySlitVisorSurfacePointOfBothMeshesKeepsTheStowGap) {
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit());
    double const gap = mmOf(k_stow_gap) - 1.0;
    HelmetMeshes const& helmet = slitVisor(suit());
    for (EntityMeshData const* mesh : {&helmet.shell, &helmet.optics}) {
        double nearest = std::numeric_limits<double>::max();
        for (V3 const& p : surfaceSamples(*mesh, suit())) {
            for (ArmLayoutStow const& stow : stows) {
                for (std::size_t k = 0; k < stow.solid_count; ++k) {
                    nearest = std::min(nearest, weaponBoxOutsideMm(stow.solids[k],
                                                                   Vec3<double>{p[0], p[1], p[2]}));
                }
            }
        }
        EXPECT_GE(nearest, gap);
    }
}

TEST_P(HelmetStyleTest, TwoSlitVisorBuildsAreIdentical) {
    HelmetMeshes const again = buildHelmetStyleMeshes(suit(), k_slit);
    expectIdentical(again.shell, slitVisor(suit()).shell);
    expectIdentical(again.optics, slitVisor(suit()).optics);
}

}  // namespace
}  // namespace unbound::render3d
