/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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
// The brow lens is 24 triangles, each with its own corners.
constexpr std::size_t k_lens_vertices = 72;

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
    return shellPoints(suit, 0, slitVisor(suit).shell.vertices.size() - k_lens_vertices);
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
    for (double const e_deg : k_merc_helmet_elevations_deg) {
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
    ASSERT_GT(shell.vertices.size(), k_lens_vertices);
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
    for (std::size_t i = 0; i + k_lens_vertices < shell.vertices.size(); ++i) {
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
    double const bound =
        k_merc_slit_half_height_mm + k_merc_stitch_height_mm + k_merc_optics_proud_mm + 1e-3;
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
        EXPECT_GE(top, eye + tip - 1e-3);
        EXPECT_LE(top, eye + tip + k_merc_optics_proud_mm + 1e-3);
        EXPECT_LE(bottom, eye - tip + 1e-3);
        EXPECT_GE(bottom, eye - tip - k_merc_optics_proud_mm - 1e-3);
    }
}

TEST_P(HelmetStyleTest, EveryVertexOutsideTheSlitBelongsToAStitch) {
    double const eye = mmOf(suitGeometry(suit()).body_proportions.eye_up);
    double const half = k_merc_stitch_half_width_mm + k_merc_optics_proud_mm + 1e-3;
    std::vector<double> const rights = mercStitchRights(suit());
    int marks = 0;
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        V3 const p = bodyPoint(v, suit());
        if (std::fabs(p[2] - eye) <= k_merc_slit_half_height_mm + k_merc_optics_proud_mm + 1e-3) {
            continue;
        }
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

TEST_P(HelmetStyleTest, EverySlitVisorOpticsVertexLiesWithinHeadReachPlusTenMm) {
    BodyLandmarks const land = landmarks(suit());
    double farthest = 0.0;
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        farthest = std::max(farthest, dist(bodyPoint(v, suit()), rfu(land.head_center)));
    }
    EXPECT_LE(farthest, mmOf(land.head_reach) + 10.0);
}

TEST_P(HelmetStyleTest,
       EverySlitVisorShellVertexAboveTheJawWithTheLensLiesWithinHeadReachPlusTenMm) {
    BodyProportions const& p = suitGeometry(suit()).body_proportions;
    double const jaw_top = mmOf(p.chin_up) + 2.0 * mmOf(p.jaw_half.up);
    V3 const c = rfu(landmarks(suit()).head_center);
    double farthest = 0.0;
    for (V3 const& q : shellPoints(suit(), 0, slitVisor(suit()).shell.vertices.size())) {
        if (q[2] >= jaw_top) farthest = std::max(farthest, dist(q, c));
    }
    EXPECT_LE(farthest, mmOf(landmarks(suit()).head_reach) + 10.0);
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

// --- mercBrowLens ---

constexpr std::size_t k_front = 0;
constexpr std::size_t k_right_ear = 5;
constexpr std::size_t k_rear = 6;
constexpr std::size_t k_left_ear = 7;

double radians(double deg) { return deg * std::numbers::pi / 180.0; }

// The horizontal direction `d(a)` the header documents.
V3 azimuthDirection(double deg) { return {std::sin(radians(deg)), std::cos(radians(deg)), 0.0}; }

bool isBrowPoint(std::size_t k) { return k != k_right_ear && k != k_rear && k != k_left_ear; }

// The brow point's documented azimuth, signed: positive on the right.
double browAzimuthDeg(std::size_t k) {
    return k <= 4 ? k_merc_brow_step_deg * static_cast<double>(k)
                  : -k_merc_brow_step_deg * static_cast<double>(12 - k);
}

V3 cross(V3 const& a, V3 const& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

// The 24 face planes as (unit normal, offset), each pointing away from the lens's centroid.
std::vector<std::pair<V3, double>> lensPlanes(MercBrowLens const& lens) {
    V3 centroid{};
    for (V3 const& p : lens.rim) {
        for (std::size_t i = 0; i < 3; ++i) centroid[i] += p[i] / 14.0;
    }
    for (std::size_t i = 0; i < 3; ++i) centroid[i] += (lens.apex_up[i] + lens.apex_down[i]) / 14.0;
    std::vector<std::pair<V3, double>> planes;
    for (std::size_t k = 0; k < 12; ++k) {
        V3 const& a = lens.rim[k];
        V3 const& b = lens.rim[(k + 1) % 12];
        for (V3 const& apex : {lens.apex_up, lens.apex_down}) {
            V3 n = cross(sub(b, a), sub(apex, a));
            double const len = std::sqrt(dot(n, n));
            for (double& x : n) x /= len;
            double offset = dot(n, a);
            if (dot(n, centroid) > offset) {
                for (double& x : n) x = -x;
                offset = -offset;
            }
            planes.emplace_back(n, offset);
        }
    }
    return planes;
}

TEST_P(HelmetStyleTest, TheLensRimMirrorsInRightWithBothEndsOnTheCentrePlane) {
    MercBrowLens const lens = mercBrowLens(suit());
    EXPECT_NEAR(lens.rim[k_front][0], 0.0, 1e-9);
    EXPECT_NEAR(lens.rim[k_rear][0], 0.0, 1e-9);
    for (std::size_t k = 1; k <= 5; ++k) {
        V3 const m = mirrored(lens.rim[12 - k]);
        for (std::size_t i = 0; i < 3; ++i)
            EXPECT_NEAR(lens.rim[k][i], m[i], 1e-9) << k << " " << i;
    }
}

TEST_P(HelmetStyleTest, TheLensRimRunsFrontRightEarRearLeftEarInOrder) {
    MercBrowLens const lens = mercBrowLens(suit());
    double const centre = mmOf(landmarks(suit()).head_center.forward);
    for (std::size_t k = 1; k <= 5; ++k) EXPECT_GT(lens.rim[k][0], 0.0) << k;
    for (std::size_t k = 7; k <= 11; ++k) EXPECT_LT(lens.rim[k][0], 0.0) << k;
    EXPECT_GT(lens.rim[k_front][1], centre);
    EXPECT_LT(lens.rim[k_rear][1], centre);
}

TEST_P(HelmetStyleTest, TheLensRimLiesOnTheDocumentedTiltedPlane) {
    MercBrowLens const lens = mercBrowLens(suit());
    double const eye = mmOf(suitGeometry(suit()).body_proportions.eye_up);
    double const slope = std::tan(radians(k_merc_brow_tilt_deg));
    double const front = lens.rim[k_front][1];
    for (std::size_t k = 0; k < 12; ++k) {
        double const expected = eye + k_merc_brow_rise_mm + (slope * (front - lens.rim[k][1]));
        EXPECT_NEAR(lens.rim[k][2], expected, 1e-6) << k;
    }
}

TEST_P(HelmetStyleTest, TheLensRimIsHighestAtTheRearAndLowestAtTheFront) {
    MercBrowLens const lens = mercBrowLens(suit());
    for (std::size_t k = 0; k < 12; ++k) {
        if (k != k_rear) EXPECT_GT(lens.rim[k_rear][2], lens.rim[k][2]) << k;
        if (k != k_front) EXPECT_LT(lens.rim[k_front][2], lens.rim[k][2]) << k;
    }
}

TEST_P(HelmetStyleTest, TheLensApexesSitOnTheCentrePlaneAboveAndBelowTheRimPlane) {
    MercBrowLens const lens = mercBrowLens(suit());
    double const slope = std::tan(radians(k_merc_brow_tilt_deg));
    auto const plane_up = [&](V3 const& q) {
        return lens.rim[k_front][2] + (slope * (lens.rim[k_front][1] - q[1]));
    };
    EXPECT_NEAR(lens.apex_up[0], 0.0, 1e-9);
    EXPECT_NEAR(lens.apex_down[0], 0.0, 1e-9);
    EXPECT_GT(lens.apex_up[2], plane_up(lens.apex_up));
    EXPECT_LT(lens.apex_down[2], plane_up(lens.apex_down));
}

// In plan `(right, forward)` a clockwise turn seen from above has a negative cross product.
TEST_P(HelmetStyleTest, TheLensRimIsStrictlyConvexAndClockwiseInPlan) {
    MercBrowLens const lens = mercBrowLens(suit());
    int positive = 0;
    int negative = 0;
    for (std::size_t k = 0; k < 12; ++k) {
        V3 const& a = lens.rim[(k + 11) % 12];
        V3 const& b = lens.rim[k];
        V3 const& c = lens.rim[(k + 1) % 12];
        double const turn = ((b[0] - a[0]) * (c[1] - b[1])) - ((b[1] - a[1]) * (c[0] - b[0]));
        if (turn > 0.0) ++positive;
        if (turn < 0.0) ++negative;
    }
    EXPECT_EQ(negative, 12);
    EXPECT_EQ(positive, 0);
}

TEST_P(HelmetStyleTest, EveryLensCornerLiesBehindEveryFacePlane) {
    MercBrowLens const lens = mercBrowLens(suit());
    std::vector<V3> corners(lens.rim.begin(), lens.rim.end());
    corners.push_back(lens.apex_up);
    corners.push_back(lens.apex_down);
    double worst = -std::numeric_limits<double>::max();
    for (auto const& [n, offset] : lensPlanes(lens)) {
        for (V3 const& q : corners) worst = std::max(worst, dot(n, q) - offset);
    }
    EXPECT_LE(worst, 1e-6);
}

TEST_P(HelmetStyleTest, TheBrowPointsAndEarTipsLieOnTheHelmetSurface) {
    MercBrowLens const lens = mercBrowLens(suit());
    for (std::size_t k = 0; k < 12; ++k) {
        if (k == k_rear) continue;
        EXPECT_NEAR(outside(suit(), k_slit, lens.rim[k]), 0.0, 1e-6) << k;
    }
}

TEST_P(HelmetStyleTest, TheRearPointAndBothApexesLieInsideTheHelmet) {
    MercBrowLens const lens = mercBrowLens(suit());
    EXPECT_LT(outside(suit(), k_slit, lens.rim[k_rear]), 0.0);
    EXPECT_LT(outside(suit(), k_slit, lens.apex_up), 0.0);
    EXPECT_LT(outside(suit(), k_slit, lens.apex_down), 0.0);
}

TEST_P(HelmetStyleTest, AMillimetreBeyondABrowPointAlongItsAzimuthIsOutside) {
    MercBrowLens const lens = mercBrowLens(suit());
    for (std::size_t k = 0; k < 12; ++k) {
        if (!isBrowPoint(k)) continue;
        V3 const d = azimuthDirection(browAzimuthDeg(k));
        V3 const q{lens.rim[k][0] + d[0], lens.rim[k][1] + d[1], lens.rim[k][2]};
        EXPECT_GT(outside(suit(), k_slit, q), 0.0) << k;
    }
}

TEST_P(HelmetStyleTest, AMillimetreBeyondAnEarTipAlongItsAzimuthIsOutside) {
    MercBrowLens const lens = mercBrowLens(suit());
    for (auto const& [k, sign] : {std::pair{k_right_ear, 1.0}, std::pair{k_left_ear, -1.0}}) {
        V3 const d = azimuthDirection(sign * k_merc_ear_azimuth_deg);
        V3 const q{lens.rim[k][0] + d[0], lens.rim[k][1] + d[1], lens.rim[k][2]};
        EXPECT_GT(outside(suit(), k_slit, q), 0.0) << k;
    }
}

TEST_P(HelmetStyleTest, EveryLensRimPointLiesWithinHeadReachPlusTenMm) {
    MercBrowLens const lens = mercBrowLens(suit());
    BodyLandmarks const land = landmarks(suit());
    for (std::size_t k = 0; k < 12; ++k) {
        EXPECT_LE(dist(lens.rim[k], rfu(land.head_center)), mmOf(land.head_reach) + 10.0) << k;
    }
}

// The centre line is the vertical through `(0, head_center.forward)`, the line the rim is cast
// from.
TEST_P(HelmetStyleTest, TheEarTipsAreTheRimPointsFarthestFromTheCentreLineAndAboveTheBrow) {
    MercBrowLens const lens = mercBrowLens(suit());
    double const centre = mmOf(landmarks(suit()).head_center.forward);
    auto const off_line = [&](V3 const& q) { return std::hypot(q[0], q[1] - centre); };
    for (std::size_t k = 0; k < 12; ++k) {
        if (k == k_right_ear || k == k_left_ear) continue;
        EXPECT_GT(off_line(lens.rim[k_right_ear]), off_line(lens.rim[k])) << k;
        EXPECT_GT(off_line(lens.rim[k_left_ear]), off_line(lens.rim[k])) << k;
        EXPECT_GE(std::fabs(lens.rim[k_right_ear][0]), std::fabs(lens.rim[k][0])) << k;
        EXPECT_GE(std::fabs(lens.rim[k_left_ear][0]), std::fabs(lens.rim[k][0])) << k;
        if (isBrowPoint(k)) {
            EXPECT_GT(lens.rim[k_right_ear][2], lens.rim[k][2]) << k;
            EXPECT_GT(lens.rim[k_left_ear][2], lens.rim[k][2]) << k;
        }
    }
}

// `apex_up` lies `k_merc_brow_apex_inset_mm` under `T`, where the ray from `M` along the rim
// plane's normal `n` leaves the dome: at `T` the helmet's surface, just beyond it outside.
TEST_P(HelmetStyleTest, TheUpperApexLiesTheInsetUnderTheDomeAlongTheRimNormal) {
    MercBrowLens const lens = mercBrowLens(suit());
    double const tilt = radians(k_merc_brow_tilt_deg);
    V3 const n{0.0, std::sin(tilt), std::cos(tilt)};
    double const centre = mmOf(landmarks(suit()).head_center.forward);
    V3 const m{0.0, centre,
               lens.rim[k_front][2] + (std::tan(tilt) * (lens.rim[k_front][1] - centre))};
    V3 const along = sub(lens.apex_up, m);
    V3 const off_axis = cross(along, n);
    EXPECT_LE(std::sqrt(dot(off_axis, off_axis)), 1e-6);
    EXPECT_GT(dot(along, n), 0.0);
    V3 t{};
    V3 beyond{};
    for (std::size_t i = 0; i < 3; ++i) {
        t[i] = lens.apex_up[i] + (k_merc_brow_apex_inset_mm * n[i]);
        beyond[i] = t[i] + n[i];
    }
    EXPECT_NEAR(outside(suit(), k_slit, t), 0.0, 1e-3);
    EXPECT_GT(outside(suit(), k_slit, beyond), 0.0);
}

TEST_P(HelmetStyleTest, TwoBrowLensCallsAgree) {
    MercBrowLens const a = mercBrowLens(suit());
    MercBrowLens const b = mercBrowLens(suit());
    EXPECT_EQ(a.rim, b.rim);
    EXPECT_EQ(a.apex_up, b.apex_up);
    EXPECT_EQ(a.apex_down, b.apex_down);
}

// --- the slit visor solid and meshes, continued ---

TEST_P(HelmetStyleTest, TheSlitVisorDistanceIsMirrorSymmetric) {
    V3 const c = rfu(landmarks(suit()).head_center);
    double const reach = mmOf(landmarks(suit()).head_reach) * 1.3;
    constexpr int k_steps = 9;
    for (int i = 0; i <= k_steps; ++i) {
        for (int j = 0; j <= k_steps; ++j) {
            for (int k = 0; k <= k_steps; ++k) {
                auto const at = [&](int n) { return reach * ((2.0 * n / k_steps) - 1.0); };
                V3 const p{c[0] + at(i) + 0.37, c[1] + at(j), c[2] + at(k)};
                EXPECT_NEAR(outside(suit(), k_slit, p), outside(suit(), k_slit, mirrored(p)), 1e-9);
            }
        }
    }
}

TEST_P(HelmetStyleTest, TheSlitVisorDistanceNeverExceedsTheDistanceToTheNearestShellVertex) {
    V3 const c = rfu(landmarks(suit()).head_center);
    double const reach = mmOf(landmarks(suit()).head_reach) * 1.5;
    std::vector<V3> const shell = shellPoints(suit(), 0, slitVisor(suit()).shell.vertices.size());
    constexpr int k_steps = 6;
    int checked = 0;
    for (int i = 0; i <= k_steps; ++i) {
        for (int j = 0; j <= k_steps; ++j) {
            for (int k = 0; k <= k_steps; ++k) {
                auto const at = [&](int n) { return reach * ((2.0 * n / k_steps) - 1.0); };
                V3 const p{c[0] + at(i), c[1] + at(j), c[2] + at(k)};
                double const value = outside(suit(), k_slit, p);
                if (value <= 0.0) continue;
                ++checked;
                double nearest = std::numeric_limits<double>::max();
                for (V3 const& q : shell) nearest = std::min(nearest, dist(p, q));
                EXPECT_LE(value, nearest + 1e-6);
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST_P(HelmetStyleTest, TheSlitVisorIsTheSameAtUltraQuality) {
    HelmetMeshes const ultra = buildHelmetStyleMeshes(suit(), k_slit, render::MeshQuality::k_ultra);
    expectIdentical(ultra.shell, slitVisor(suit()).shell);
    expectIdentical(ultra.optics, slitVisor(suit()).optics);
}

TEST_P(HelmetStyleTest, AStitchSpansMoreHeightThanTheSlit) {
    double const half = k_merc_stitch_half_width_mm + k_merc_optics_proud_mm + 1e-3;
    std::vector<double> const rights = mercStitchRights(suit());
    double slit_top = -std::numeric_limits<double>::max();
    double slit_bottom = std::numeric_limits<double>::max();
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        V3 const p = bodyPoint(v, suit());
        bool near_stitch = false;
        for (double const x : rights) near_stitch = near_stitch || std::fabs(p[0] - x) <= half;
        if (near_stitch) continue;
        slit_top = std::max(slit_top, p[2]);
        slit_bottom = std::min(slit_bottom, p[2]);
    }
    ASSERT_LT(slit_bottom, slit_top);
    for (double const x : rights) {
        double top = -std::numeric_limits<double>::max();
        double bottom = std::numeric_limits<double>::max();
        for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
            V3 const p = bodyPoint(v, suit());
            if (std::fabs(p[0] - x) > half) continue;
            top = std::max(top, p[2]);
            bottom = std::min(bottom, p[2]);
        }
        EXPECT_GT(top - bottom, slit_top - slit_bottom) << x;
    }
}

// How deep the deepest of `points` lies inside the core `k_chest` or `k_yoke` parts grown by
// `inflation`; 0 when none enters.
double chestDepth(suit::SuitType suit, std::vector<V3> const& points) {
    double const inflation = mmOf(suitGeometry(suit).body_proportions.inflation);
    double deepest = 0.0;
    for (BodyPart const& part : suitCoreBody(suit)) {
        if (part.kind != BodyPartKind::k_chest && part.kind != BodyPartKind::k_yoke) continue;
        for (V3 const& p : points) {
            deepest = std::max(deepest, inflation - bodyPartOutsideMm(part, p[0], p[1], p[2]));
        }
    }
    return deepest;
}

TEST_P(HelmetStyleTest, TheSlitVisorChinEntersTheGrownChestOrYoke) {
    EXPECT_GT(chestDepth(suit(), polytopePoints(suit())), 0.0);
}

TEST_P(HelmetStyleTest, TheSlitVisorChinIsLessThanFiveMmDeeperThanTheCompoundShell) {
    std::vector<V3> compound;
    for (EntityVertex const& v : buildHelmetShellMesh(suit()).vertices) {
        compound.push_back(bodyPoint(v, suit()));
    }
    std::vector<V3> const slit = shellPoints(suit(), 0, slitVisor(suit()).shell.vertices.size());
    EXPECT_LT(chestDepth(suit(), slit), chestDepth(suit(), compound) + 5.0);
}

}  // namespace
}  // namespace unbound::render3d
