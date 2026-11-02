#include "src/unbound/render/dome_shell_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"

// buildDomeShell against dome_shell_mesh.hpp's documented relations, on a flat disc and a spherical
// cap, the grid's points turning either way about the centre.
namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

constexpr double k_eps = 1e-3;
constexpr float k_disc_radius = 50.0f;
constexpr float k_sphere_radius = 100.0f;
constexpr float k_cap_polar = 1.0f;  // radians, pole to rim

enum class Grid : std::uint8_t { k_disc, k_cap };

V3 v3(std::array<float, 3> const& a) { return {a[0], a[1], a[2]}; }
V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 add(V3 const& a, V3 const& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V3 scale(V3 const& a, double k) { return {a[0] * k, a[1] * k, a[2] * k}; }
double dot(V3 const& a, V3 const& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V3 cross(V3 const& a, V3 const& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double len(V3 const& a) { return std::sqrt(dot(a, a)); }

// A point of the polar grid at radial share `rho`, angle `theta`, with its unit normal.
std::pair<std::array<float, 3>, std::array<float, 3>> gridPoint(Grid grid, float rho, float theta) {
    if (grid == Grid::k_disc) {
        float const r = k_disc_radius * rho;
        return {{r * std::cos(theta), r * std::sin(theta), 0.0f}, {0.0f, 0.0f, 1.0f}};
    }
    float const polar = k_cap_polar * rho;
    std::array<float, 3> const n{std::sin(polar) * std::cos(theta),
                                 std::sin(polar) * std::sin(theta), std::cos(polar)};
    return {{k_sphere_radius * n[0], k_sphere_radius * n[1], k_sphere_radius * n[2]}, n};
}

DomeShellShape shapeOf(Grid grid, int rings, int segments, bool clockwise) {
    DomeShellShape s;
    s.rings = rings;
    s.segments = segments;
    s.thickness = 3.0f;
    s.tone = MeshTone::k_primary;
    s.rim_tone = MeshTone::k_emissive;
    auto const push = [&](float rho, float theta) {
        auto const [point, normal] = gridPoint(grid, rho, theta);
        s.inner.push_back(point);
        s.normal.push_back(normal);
    };
    push(0.0f, 0.0f);
    float const turn = (clockwise ? -2.0f : 2.0f) * std::numbers::pi_v<float>;
    for (int k = 1; k <= rings; ++k) {
        for (int j = 0; j < segments; ++j) {
            push(static_cast<float>(k) / static_cast<float>(rings),
                 turn * static_cast<float>(j) / static_cast<float>(segments));
        }
    }
    return s;
}

std::size_t gridPoints(DomeShellShape const& s) {
    return 1 + (static_cast<std::size_t>(s.rings) * static_cast<std::size_t>(s.segments));
}

std::size_t rimStart(DomeShellShape const& s) { return 2 * gridPoints(s); }

V3 pos(EntityMeshData const& m, std::uint32_t i) { return v3(m.vertices[i].position); }

V3 triangleNormal(EntityMeshData const& m, std::size_t t) {
    V3 const a = pos(m, m.indices[3 * t]);
    return cross(sub(pos(m, m.indices[(3 * t) + 1]), a), sub(pos(m, m.indices[(3 * t) + 2]), a));
}

using Key = std::tuple<long long, long long, long long>;

Key keyOf(V3 const& p) {
    return {std::llround(p[0] * 100.0), std::llround(p[1] * 100.0), std::llround(p[2] * 100.0)};
}

double signedVolume6(EntityMeshData const& m) {
    double sum = 0.0;
    for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
        sum += dot(pos(m, m.indices[3 * t]),
                   cross(pos(m, m.indices[(3 * t) + 1]), pos(m, m.indices[(3 * t) + 2])));
    }
    return sum;
}

void expectIdentical(EntityMeshData const& a, EntityMeshData const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
}

using Param = std::tuple<Grid, int, int, bool>;

class BuildDomeShellTest : public ::testing::TestWithParam<Param> {
   protected:
    static DomeShellShape shape() {
        auto const [grid, rings, segments, clockwise] = GetParam();
        return shapeOf(grid, rings, segments, clockwise);
    }
};

INSTANTIATE_TEST_SUITE_P(FlatAndCapped, BuildDomeShellTest,
                         ::testing::Combine(::testing::Values(Grid::k_disc, Grid::k_cap),
                                            ::testing::Values(1, 4), ::testing::Values(3, 24),
                                            ::testing::Bool()),
                         [](::testing::TestParamInfo<Param> const& info) {
                             return std::string(std::get<0>(info.param) == Grid::k_disc ? "Disc"
                                                                                        : "Cap") +
                                    std::to_string(std::get<1>(info.param)) + "x" +
                                    std::to_string(std::get<2>(info.param)) +
                                    (std::get<3>(info.param) ? "Clockwise" : "Counterclockwise");
                         });

TEST_P(BuildDomeShellTest, OneVertexPerGridPointPerFacePlusFourPerRimSegment) {
    DomeShellShape const s = shape();
    EntityMeshData const m = buildDomeShell(s);
    EXPECT_EQ(m.vertices.size(), (2 * gridPoints(s)) + (4 * static_cast<std::size_t>(s.segments)));
    EXPECT_EQ(m.indices.size() % 3, 0u);
    for (std::uint32_t const index : m.indices) EXPECT_LT(index, m.vertices.size());
}

TEST_P(BuildDomeShellTest, EveryGeometricEdgeJoinsExactlyTwoFacesInOppositeDirections) {
    EntityMeshData const m = buildDomeShell(shape());
    std::map<std::pair<Key, Key>, int> edges;
    for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
        for (std::size_t k = 0; k < 3; ++k) {
            ++edges[{keyOf(pos(m, m.indices[(3 * t) + k])),
                     keyOf(pos(m, m.indices[(3 * t) + ((k + 1) % 3)]))}];
        }
    }
    ASSERT_FALSE(edges.empty());
    for (auto const& [edge, count] : edges) {
        EXPECT_EQ(count, 1);
        auto const reverse = edges.find({edge.second, edge.first});
        ASSERT_TRUE(reverse != edges.end()) << "an open edge";
        EXPECT_EQ(reverse->second, 1);
    }
}

TEST_P(BuildDomeShellTest, TheClosedShellEnclosesAPositiveVolume) {
    EXPECT_GT(signedVolume6(buildDomeShell(shape())), 0.0);
}

TEST_P(BuildDomeShellTest, TheInnerFaceIsTheGridFacingAgainstItsNormals) {
    DomeShellShape const s = shape();
    EntityMeshData const m = buildDomeShell(s);
    ASSERT_GE(m.vertices.size(), gridPoints(s));
    for (std::size_t i = 0; i < gridPoints(s); ++i) {
        EXPECT_NEAR(len(sub(v3(m.vertices[i].position), v3(s.inner[i]))), 0.0, k_eps) << i;
        EXPECT_NEAR(len(add(v3(m.vertices[i].normal), v3(s.normal[i]))), 0.0, k_eps) << i;
    }
}

TEST_P(BuildDomeShellTest, EveryOuterVertexIsThicknessFromItsInnerPointAlongItsNormal) {
    DomeShellShape const s = shape();
    EntityMeshData const m = buildDomeShell(s);
    std::size_t const n = gridPoints(s);
    ASSERT_GE(m.vertices.size(), 2 * n);
    for (std::size_t i = 0; i < n; ++i) {
        V3 const want = add(v3(s.inner[i]), scale(v3(s.normal[i]), s.thickness));
        EXPECT_NEAR(len(sub(v3(m.vertices[n + i].position), want)), 0.0, k_eps) << i;
        EXPECT_NEAR(len(sub(v3(m.vertices[n + i].normal), v3(s.normal[i]))), 0.0, k_eps) << i;
    }
}

// Seen from outside: each triangle's winding agrees with the smooth normals of its own vertices.
TEST_P(BuildDomeShellTest, EveryFaceTriangleWindsCounterClockwiseSeenFromOutside) {
    DomeShellShape const s = shape();
    EntityMeshData const m = buildDomeShell(s);
    int faces = 0;
    for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
        if (m.indices[3 * t] >= rimStart(s)) continue;
        ++faces;
        EXPECT_GT(dot(triangleNormal(m, t), v3(m.vertices[m.indices[3 * t]].normal)), 0.0) << t;
    }
    EXPECT_GT(faces, 0);
}

TEST_P(BuildDomeShellTest, ExactlyTheRimsVerticesHaveTheRimTone) {
    DomeShellShape const s = shape();
    EntityMeshData const m = buildDomeShell(s);
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        EXPECT_EQ(paletteToneOf(m.vertices[i].tone), i < rimStart(s) ? s.tone : s.rim_tone) << i;
    }
}

TEST_P(BuildDomeShellTest, WithARimToneEqualToTheToneEveryVertexHasIt) {
    DomeShellShape s = shape();
    s.rim_tone = s.tone;
    EntityMeshData const m = buildDomeShell(s);
    ASSERT_FALSE(m.vertices.empty());
    for (EntityVertex const& v : m.vertices) EXPECT_EQ(paletteToneOf(v.tone), s.tone);
}

// Each outer ring point starts or ends two rim quads, on its inner and its outer face alike.
TEST_P(BuildDomeShellTest, TheRimHasItsOwnVerticesOnTheOuterRingOfBothFaces) {
    DomeShellShape const s = shape();
    EntityMeshData const m = buildDomeShell(s);
    std::map<Key, int> want;
    std::size_t const ring = gridPoints(s) - static_cast<std::size_t>(s.segments);
    for (std::size_t i = ring; i < gridPoints(s); ++i) {
        want[keyOf(v3(s.inner[i]))] += 2;
        want[keyOf(add(v3(s.inner[i]), scale(v3(s.normal[i]), s.thickness)))] += 2;
    }
    std::map<Key, int> got;
    ASSERT_GT(m.vertices.size(), rimStart(s));
    for (std::size_t i = rimStart(s); i < m.vertices.size(); ++i) {
        ++got[keyOf(v3(m.vertices[i].position))];
    }
    EXPECT_EQ(got, want);
}

TEST_P(BuildDomeShellTest, EachRimTriangleIsFlatAndFacesAwayFromTheCentre) {
    DomeShellShape const s = shape();
    EntityMeshData const m = buildDomeShell(s);
    V3 const centre = v3(s.inner[0]);
    int rim = 0;
    for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
        if (m.indices[3 * t] < rimStart(s)) continue;
        ++rim;
        V3 const wound = triangleNormal(m, t);
        ASSERT_GT(len(wound), 0.0);
        for (std::size_t k = 0; k < 3; ++k) {
            EntityVertex const& v = m.vertices[m.indices[(3 * t) + k]];
            EXPECT_NEAR(len(v3(v.normal)), 1.0, k_eps);
            EXPECT_GT(dot(v3(v.normal), wound) / len(wound), 1.0 - k_eps);
            EXPECT_GT(dot(v3(v.normal), sub(v3(v.position), centre)), 0.0);
        }
    }
    EXPECT_EQ(rim, 2 * s.segments);
}

TEST_P(BuildDomeShellTest, TwoCallsGiveIdenticalMeshes) {
    DomeShellShape const s = shape();
    expectIdentical(buildDomeShell(s), buildDomeShell(s));
}

constexpr float k_band_width = 4.0f;
constexpr float k_band_lift = 1.0f;

double nearestVertexMm(EntityMeshData const& m, V3 const& p) {
    double best = std::numeric_limits<double>::max();
    for (EntityVertex const& v : m.vertices) {
        best = std::min(best, len(sub(v3(v.position), p)));
    }
    return best;
}

TEST_P(BuildDomeShellTest, TheBandHasAVertexPairPerFacePerSpokeAllInTheRimTone) {
    constexpr std::size_t k_faces = 4;
    DomeShellShape const s = shape();
    EntityMeshData const m = buildDomeRimBand(s, k_band_width, k_band_lift);
    EXPECT_EQ(m.vertices.size(), k_faces * 2 * static_cast<std::size_t>(s.segments));
    for (EntityVertex const& v : m.vertices) EXPECT_EQ(paletteToneOf(v.tone), s.rim_tone);
    for (std::uint32_t const index : m.indices) EXPECT_LT(index, m.vertices.size());
}

TEST_P(BuildDomeShellTest, TheBandIsClosedAndEnclosesAPositiveVolumeEitherTurn) {
    EntityMeshData const m = buildDomeRimBand(shape(), k_band_width, k_band_lift);
    std::map<std::pair<Key, Key>, int> edges;
    for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
        for (std::size_t k = 0; k < 3; ++k) {
            ++edges[{keyOf(pos(m, m.indices[(3 * t) + k])),
                     keyOf(pos(m, m.indices[(3 * t) + ((k + 1) % 3)]))}];
        }
    }
    ASSERT_FALSE(edges.empty());
    for (auto const& [edge, count] : edges) {
        auto const reverse = edges.find({edge.second, edge.first});
        ASSERT_TRUE(reverse != edges.end()) << "an open edge";
        EXPECT_EQ(reverse->second, count);
    }
    EXPECT_GT(signedVolume6(m), 0.0);
}

V3 unitOf(V3 const& a) { return scale(a, 1.0 / len(a)); }

struct BandWalk {
    V3 point{};
    V3 normal{};
};

// `W_j` and `m_j`: `width` from the outer ring toward the centre along spoke `j`'s outer polyline.
BandWalk walkInward(DomeShellShape const& s, std::size_t j, double width) {
    auto const seg = static_cast<std::size_t>(s.segments);
    auto const grid_index = [&](std::size_t ring) {
        return ring == 0 ? std::size_t{0} : 1 + ((ring - 1) * seg) + j;
    };
    auto const outer = [&](std::size_t i) {
        return add(v3(s.inner[i]), scale(v3(s.normal[i]), s.thickness));
    };
    double left = width;
    for (auto ring = static_cast<std::size_t>(s.rings); ring > 0; --ring) {
        std::size_t const a = grid_index(ring);
        std::size_t const b = grid_index(ring - 1);
        V3 const step = sub(outer(b), outer(a));
        if (len(step) >= left || ring == 1) {
            double const t = std::min(left / len(step), 1.0);
            return {add(outer(a), scale(step, t)),
                    unitOf(add(scale(v3(s.normal[a]), 1.0 - t), scale(v3(s.normal[b]), t)))};
        }
        left -= len(step);
    }
    return {};
}

TEST_P(BuildDomeShellTest, TheBandsFourSectionPointsAreTheClosedForm) {
    constexpr double k_section_eps = 5e-3;
    DomeShellShape const s = shape();
    EntityMeshData const m = buildDomeRimBand(s, k_band_width, k_band_lift);
    ASSERT_FALSE(m.vertices.empty());
    double const lift = k_band_lift;
    auto const seg = static_cast<std::size_t>(s.segments);
    for (std::size_t j = 0; j < seg; ++j) {
        SCOPED_TRACE(j);
        std::size_t const i = gridPoints(s) - seg + j;
        V3 const in = v3(s.inner[i]);
        V3 const n = v3(s.normal[i]);
        V3 const e = add(in, scale(n, s.thickness));
        BandWalk const w = walkInward(s, j, k_band_width);
        V3 const o = unitOf(sub(e, w.point));
        EXPECT_LT(nearestVertexMm(m, add(add(e, scale(n, lift)), scale(o, lift))), k_section_eps);
        EXPECT_LT(nearestVertexMm(m, add(w.point, scale(w.normal, lift))), k_section_eps);
        EXPECT_LT(nearestVertexMm(m, add(w.point, scale(w.normal, -s.thickness / 2.0))),
                  k_section_eps);
        EXPECT_LT(nearestVertexMm(m, add(in, scale(o, lift))), k_section_eps);
    }
}

TEST_P(BuildDomeShellTest, NoBandFaceSharesAPlaneWithAShellFace) {
    DomeShellShape const s = shape();
    EntityMeshData const shell = buildDomeShell(s);
    EntityMeshData const band = buildDomeRimBand(s, k_band_width, k_band_lift);
    ASSERT_FALSE(band.vertices.empty());
    for (std::size_t a = 0; a < band.indices.size() / 3; ++a) {
        V3 const na = unitOf(triangleNormal(band, a));
        V3 const pa = pos(band, band.indices[3 * a]);
        for (std::size_t b = 0; b < shell.indices.size() / 3; ++b) {
            V3 const nb = unitOf(triangleNormal(shell, b));
            bool const parallel = std::abs(dot(na, nb)) > 1.0 - 1e-6;
            bool const same_offset =
                std::abs(dot(nb, sub(pa, pos(shell, shell.indices[3 * b])))) < k_eps;
            EXPECT_FALSE(parallel && same_offset) << a << " " << b;
        }
    }
}

TEST(BuildDomeRimBandTest, OnADiscTheBandsInnerEdgeLiesWidthInsideTheRim) {
    DomeShellShape const s = shapeOf(Grid::k_disc, 4, 24, false);
    EntityMeshData const m = buildDomeRimBand(s, k_band_width, k_band_lift);
    double const r = static_cast<double>(k_disc_radius) - k_band_width;
    for (std::size_t j = 0; j < 24; ++j) {
        V3 const edge = v3(s.inner[gridPoints(s) - 24 + j]);
        V3 const w = scale(edge, r / static_cast<double>(k_disc_radius));
        EXPECT_LT(nearestVertexMm(m, {w[0], w[1], s.thickness + k_band_lift}), 2 * k_eps) << j;
        EXPECT_LT(nearestVertexMm(m, {w[0], w[1], s.thickness / 2.0f}), 2 * k_eps) << j;
    }
}

TEST(BuildDomeRimBandTest, AWidthPastTheCentreStopsAtTheCentre) {
    DomeShellShape const s = shapeOf(Grid::k_disc, 4, 24, false);
    EntityMeshData const m = buildDomeRimBand(s, 4.0f * k_disc_radius, k_band_lift);
    ASSERT_FALSE(m.vertices.empty());
    for (EntityVertex const& v : m.vertices) {
        EXPECT_LE(std::hypot(v.position[0], v.position[1]), k_disc_radius + k_band_lift + k_eps);
    }
    EXPECT_LT(nearestVertexMm(m, {0.0, 0.0, s.thickness + k_band_lift}), 2 * k_eps);
}

TEST(BuildDomeRimBandTest, TwoCallsGiveIdenticalMeshes) {
    DomeShellShape const s = shapeOf(Grid::k_cap, 4, 24, true);
    expectIdentical(buildDomeRimBand(s, k_band_width, k_band_lift),
                    buildDomeRimBand(s, k_band_width, k_band_lift));
}

TEST(BuildDomeRimBandTest, EachViolatedPreconditionGivesAnEmptyMesh) {
    DomeShellShape const good = shapeOf(Grid::k_cap, 2, 6, false);
    EXPECT_FALSE(buildDomeRimBand(good, k_band_width, k_band_lift).vertices.empty());
    EXPECT_TRUE(buildDomeRimBand(good, 0.0f, k_band_lift).vertices.empty());
    EXPECT_TRUE(buildDomeRimBand(good, -1.0f, k_band_lift).vertices.empty());
    EXPECT_TRUE(buildDomeRimBand(good, k_band_width, 0.0f).vertices.empty());
    EXPECT_TRUE(buildDomeRimBand(good, k_band_width, -1.0f).vertices.empty());
    EXPECT_TRUE(buildDomeRimBand(DomeShellShape{}, k_band_width, k_band_lift).vertices.empty());
    DomeShellShape short_grid = good;
    short_grid.inner.pop_back();
    EXPECT_TRUE(buildDomeRimBand(short_grid, k_band_width, k_band_lift).vertices.empty());
    DomeShellShape thin = good;
    thin.thickness = 0.0f;
    EXPECT_TRUE(buildDomeRimBand(thin, k_band_width, k_band_lift).vertices.empty());
}

TEST(BuildDomeShellPreconditionTest, TheDefaultShapeGivesAnEmptyMesh) {
    EntityMeshData const m = buildDomeShell(DomeShellShape{});
    EXPECT_TRUE(m.vertices.empty());
    EXPECT_TRUE(m.indices.empty());
}

TEST(BuildDomeShellPreconditionTest, EachViolatedCountOrSizeOrThicknessGivesAnEmptyMesh) {
    std::vector<DomeShellShape> violations;
    auto const violate = [&](auto const& change) {
        DomeShellShape s = shapeOf(Grid::k_cap, 2, 6, false);
        change(s);
        violations.push_back(s);
    };
    violate([](DomeShellShape& s) { s.rings = 0; });
    violate([](DomeShellShape& s) { s.rings = -1; });
    violate([](DomeShellShape& s) { s.rings = 3; });
    violate([](DomeShellShape& s) { s.segments = 2; });
    violate([](DomeShellShape& s) { s.inner.pop_back(); });
    violate([](DomeShellShape& s) { s.normal.pop_back(); });
    violate([](DomeShellShape& s) { s.inner.push_back({}); });
    violate([](DomeShellShape& s) { s.normal.push_back({0.0f, 0.0f, 1.0f}); });
    violate([](DomeShellShape& s) { s.thickness = 0.0f; });
    violate([](DomeShellShape& s) { s.thickness = -1.0f; });
    violate([](DomeShellShape& s) { s.thickness = std::numeric_limits<float>::quiet_NaN(); });
    for (std::size_t i = 0; i < violations.size(); ++i) {
        SCOPED_TRACE(i);
        EntityMeshData const m = buildDomeShell(violations[i]);
        EXPECT_TRUE(m.vertices.empty());
        EXPECT_TRUE(m.indices.empty());
    }
}

}  // namespace
}  // namespace unbound::render3d
