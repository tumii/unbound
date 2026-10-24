#include "src/unbound/render/plate_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"

// buildShellPlate against plate_mesh.hpp's documented relations, on a flat grid (every normal
// +z) so the layers' heights and the inset rectangle are closed forms.
namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

constexpr int k_rows = 3;
constexpr int k_cols = 4;
constexpr float k_dx = 10.0f;  // along the columns (x)
constexpr float k_dy = 20.0f;  // along the rows (y)
constexpr double k_width = k_dx * (k_cols - 1);
constexpr double k_height = k_dy * (k_rows - 1);
constexpr double k_eps = 1e-3;

V3 v3(std::array<float, 3> const& a) { return {a[0], a[1], a[2]}; }
V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
double dot(V3 const& a, V3 const& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V3 cross(V3 const& a, V3 const& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double len(V3 const& a) { return std::sqrt(dot(a, a)); }

ShellPlateShape flatShape() {
    ShellPlateShape s;
    s.rows = k_rows;
    s.cols = k_cols;
    for (int i = 0; i < k_rows; ++i) {
        for (int j = 0; j < k_cols; ++j) {
            s.inner.push_back({k_dx * static_cast<float>(j), k_dy * static_cast<float>(i), 0.0f});
            s.normal.push_back({0.0f, 0.0f, 1.0f});
        }
    }
    s.thickness = 2.0f;
    s.layer_gap = 1.5f;
    s.standoff = 3.0f;
    s.standoff_half = 0.8f;
    s.tone = MeshTone::k_primary;
    s.standoff_tone = MeshTone::k_undersuit;
    s.lip_tone = MeshTone::k_primary;
    return s;
}

std::size_t expectedVertices(ShellPlateShape const& s, bool split) {
    std::size_t const cells = static_cast<std::size_t>((s.rows - 1) * (s.cols - 1));
    std::size_t const layers = s.double_layer ? 2 : 1;
    return (36 * cells * layers) + (split ? 6 * static_cast<std::size_t>(s.cols - 1) : 0) +
           (s.standoff > 0.0f ? 144 : 0);
}

double signedVolume6(EntityMeshData const& m, std::size_t first, std::size_t count) {
    double v = 0.0;
    for (std::size_t t = first / 3; t < (first + count) / 3; ++t) {
        V3 const p0 = v3(m.vertices[m.indices[3 * t]].position);
        V3 const p1 = v3(m.vertices[m.indices[3 * t + 1]].position);
        V3 const p2 = v3(m.vertices[m.indices[3 * t + 2]].position);
        v += dot(p0, cross(p1, p2));
    }
    return v;
}

// Every directed edge (positions rounded to 1e-3 mm) of the triangles in [first, first + count)
// is matched by its reverse.
void expectClosedByPosition(EntityMeshData const& m, std::size_t first, std::size_t count) {
    using Key = std::tuple<long long, long long, long long>;
    auto const key = [&](std::uint32_t i) {
        V3 const p = v3(m.vertices[i].position);
        return Key{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                   std::llround(p[2] * 1000.0)};
    };
    std::map<std::pair<Key, Key>, int> edges;
    for (std::size_t t = first / 3; t < (first + count) / 3; ++t) {
        for (int k = 0; k < 3; ++k) {
            ++edges[{key(m.indices[3 * t + k]), key(m.indices[3 * t + (k + 1) % 3])}];
        }
    }
    for (auto const& [edge, n] : edges) {
        auto const reverse = edges.find({edge.second, edge.first});
        ASSERT_TRUE(reverse != edges.end()) << "an open edge";
        EXPECT_EQ(reverse->second, n);
    }
}

TEST(BuildShellPlateTest, TheVertexCountFollowsTheDocumentedFormula) {
    for (bool const dbl : {true, false}) {
        for (float const standoff : {0.0f, 3.0f}) {
            for (bool const split : {false, true}) {
                ShellPlateShape s = flatShape();
                s.double_layer = dbl;
                s.standoff = standoff;
                if (split) {
                    s.lip_tone = MeshTone::k_emissive;
                    s.lip_share = 0.4f;
                }
                EntityMeshData const m = buildShellPlate(s);
                SCOPED_TRACE(testing::Message() << dbl << " " << standoff << " " << split);
                EXPECT_EQ(m.vertices.size(), expectedVertices(s, split));
                EXPECT_EQ(m.indices.size(), m.vertices.size());
            }
        }
    }
}

TEST(BuildShellPlateTest, AWholeLipFaceOrALipOfTheBodyToneIsNotSplit) {
    ShellPlateShape whole = flatShape();
    whole.lip_tone = MeshTone::k_emissive;
    whole.lip_share = 1.0f;
    EXPECT_EQ(buildShellPlate(whole).vertices.size(), expectedVertices(whole, false));
    ShellPlateShape same = flatShape();
    same.lip_share = 0.4f;
    EXPECT_EQ(buildShellPlate(same).vertices.size(), expectedVertices(same, false));
}

TEST(BuildShellPlateTest, ExactlyTheInnerLipShareOfTheRowZeroEdgeFacesCarriesTheLipTone) {
    for (float const share : {0.4f, 1.0f}) {
        SCOPED_TRACE(share);
        ShellPlateShape s = flatShape();
        s.lip_tone = MeshTone::k_emissive;
        s.lip_share = share;
        EntityMeshData const m = buildShellPlate(s);
        std::size_t lip = 0;
        double area = 0.0;
        for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
            std::uint32_t const tone = m.vertices[m.indices[3 * t]].tone;
            if (paletteToneOf(tone) != MeshTone::k_emissive) continue;
            for (int k = 0; k < 3; ++k) {
                ++lip;
                V3 const p = v3(m.vertices[m.indices[3 * t + k]].position);
                EXPECT_NEAR(p[1], 0.0, k_eps) << "on the row-0 edge";
                EXPECT_GE(p[2], -k_eps);
                EXPECT_LE(p[2], (share * s.thickness) + k_eps) << "within the inner lip share";
            }
            V3 const p0 = v3(m.vertices[m.indices[3 * t]].position);
            area += 0.5 * len(cross(sub(v3(m.vertices[m.indices[3 * t + 1]].position), p0),
                                    sub(v3(m.vertices[m.indices[3 * t + 2]].position), p0)));
        }
        EXPECT_EQ(lip, 6u * (k_cols - 1));
        EXPECT_NEAR(area, k_width * share * s.thickness, 1e-2) << "the whole strip";
    }
}

TEST(BuildShellPlateTest, ALipOuterFaceTonesRowZerosOuterFacesWithoutChangingTheCount) {
    for (float const share : {0.4f, 1.0f}) {
        SCOPED_TRACE(share);
        ShellPlateShape s = flatShape();
        s.lip_tone = MeshTone::k_emissive;
        s.lip_share = share;
        s.lip_outer_face = true;
        EntityMeshData const m = buildShellPlate(s);
        EXPECT_EQ(m.vertices.size(), expectedVertices(s, share < 1.0f));
        std::size_t edge = 0;
        std::size_t outer = 0;
        for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
            if (paletteToneOf(m.vertices[m.indices[3 * t]].tone) != MeshTone::k_emissive) continue;
            bool on_edge = true;
            bool on_outer = true;
            for (int k = 0; k < 3; ++k) {
                V3 const p = v3(m.vertices[m.indices[3 * t + k]].position);
                on_edge = on_edge && std::abs(p[1]) < k_eps;
                on_outer = on_outer && std::abs(p[2] - s.thickness) < k_eps && p[1] > -k_eps &&
                           p[1] < k_dy + k_eps;
            }
            EXPECT_TRUE(on_edge || on_outer) << "a lip triangle off row 0's edge and outer face";
            if (on_edge) {
                edge += 3;
            } else if (on_outer) {
                outer += 3;
            }
        }
        EXPECT_EQ(edge, 6u * (k_cols - 1));
        EXPECT_EQ(outer, 6u * (k_cols - 1));
    }
}

TEST(BuildShellPlateTest, ALipOuterFaceOfTheBodyToneAddsNoLipTone) {
    ShellPlateShape s = flatShape();
    s.tone = MeshTone::k_secondary;
    s.lip_tone = MeshTone::k_secondary;
    s.lip_outer_face = true;
    EntityMeshData const m = buildShellPlate(s);
    EXPECT_EQ(m.vertices.size(), expectedVertices(s, false));
    for (EntityVertex const& v : m.vertices) {
        MeshTone const t = paletteToneOf(v.tone);
        EXPECT_TRUE(t == MeshTone::k_secondary || t == MeshTone::k_undersuit);
    }
}

TEST(BuildShellPlateTest, AViolatedSizeThicknessStandoffHalfOrLipShareGivesAnEmptyMesh) {
    std::vector<ShellPlateShape> bad;
    ShellPlateShape s = flatShape();
    s.rows = 1;
    bad.push_back(s);
    s = flatShape();
    s.cols = 1;
    bad.push_back(s);
    s = flatShape();
    s.inner.pop_back();
    bad.push_back(s);
    s = flatShape();
    s.normal.pop_back();
    bad.push_back(s);
    s = flatShape();
    s.thickness = 0.0f;
    bad.push_back(s);
    s = flatShape();
    s.standoff_half = 0.0f;
    bad.push_back(s);
    s = flatShape();
    s.lip_share = 0.0f;
    bad.push_back(s);
    s = flatShape();
    s.lip_share = 1.5f;
    bad.push_back(s);
    for (std::size_t k = 0; k < bad.size(); ++k) {
        EntityMeshData const m = buildShellPlate(bad[k]);
        EXPECT_TRUE(m.vertices.empty()) << k;
        EXPECT_TRUE(m.indices.empty()) << k;
    }
}

TEST(BuildShellPlateTest, EveryPieceIsClosedWithPositiveVolumeAndUnitNormals) {
    ShellPlateShape const s = flatShape();  // unsplit: every piece is 36 vertices in order
    EntityMeshData const m = buildShellPlate(s);
    ASSERT_EQ(m.vertices.size() % 36, 0u);
    for (std::size_t first = 0; first < m.vertices.size(); first += 36) {
        SCOPED_TRACE(first / 36);
        expectClosedByPosition(m, first, 36);
        EXPECT_GT(signedVolume6(m, first, 36), 0.0);
    }
    for (EntityVertex const& v : m.vertices) EXPECT_NEAR(len(v3(v.normal)), 1.0, 1e-5);
    for (std::uint32_t const i : m.indices) ASSERT_LT(i, m.vertices.size());
}

TEST(BuildShellPlateTest, OnAFlatGridTheLayersSitAtTheirDocumentedHeights) {
    ShellPlateShape const s = flatShape();
    EntityMeshData const m = buildShellPlate(s);
    std::size_t const inner_n = 36 * (k_rows - 1) * (k_cols - 1);
    double const outer_low = s.thickness + s.layer_gap;
    double const outer_high = (2.0 * s.thickness) + s.layer_gap;
    double inner_min = 1e9, inner_max = -1e9, outer_min = 1e9, outer_max = -1e9;
    for (std::size_t i = 0; i < 2 * inner_n; ++i) {
        V3 const p = v3(m.vertices[i].position);
        if (i < inner_n) {
            inner_min = std::min(inner_min, p[2]);
            inner_max = std::max(inner_max, p[2]);
        } else {
            outer_min = std::min(outer_min, p[2]);
            outer_max = std::max(outer_max, p[2]);
            EXPECT_GE(p[0], (s.inset * k_width) - k_eps) << "within the inset rectangle";
            EXPECT_LE(p[0], ((1.0 - s.inset) * k_width) + k_eps);
            EXPECT_GE(p[1], (s.inset * k_height) - k_eps);
            EXPECT_LE(p[1], ((1.0 - s.inset) * k_height) + k_eps);
        }
    }
    EXPECT_NEAR(inner_min, 0.0, k_eps) << "the inner faces on the grid plane";
    EXPECT_NEAR(inner_max, s.thickness, k_eps);
    EXPECT_NEAR(outer_min, outer_low, k_eps);
    EXPECT_NEAR(outer_max, outer_high, k_eps);
}

TEST(BuildShellPlateTest, TheStandoffsEndStandoffInsideAtTheInsetCorners) {
    ShellPlateShape const s = flatShape();
    EntityMeshData const m = buildShellPlate(s);
    std::size_t const first = m.vertices.size() - 144;
    std::array<std::array<double, 2>, 4> const corners{{{s.inset, s.inset},
                                                        {s.inset, 1.0 - s.inset},
                                                        {1.0 - s.inset, s.inset},
                                                        {1.0 - s.inset, 1.0 - s.inset}}};
    for (std::size_t b = 0; b < 4; ++b) {
        SCOPED_TRACE(b);
        double lo = 1e9, hi = -1e9;
        double const cx = corners[b][1] * k_width;   // v along the columns
        double const cy = corners[b][0] * k_height;  // u along the rows
        for (std::size_t i = first + (36 * b); i < first + (36 * (b + 1)); ++i) {
            V3 const p = v3(m.vertices[i].position);
            lo = std::min(lo, p[2]);
            hi = std::max(hi, p[2]);
            EXPECT_NEAR(std::abs(p[0] - cx), s.standoff_half, k_eps);
            EXPECT_NEAR(std::abs(p[1] - cy), s.standoff_half, k_eps);
            EXPECT_EQ(paletteToneOf(m.vertices[i].tone), s.standoff_tone);
        }
        EXPECT_NEAR(lo, -s.standoff, k_eps);
        EXPECT_NEAR(hi, 0.0, k_eps);
    }
}

TEST(BuildShellPlateTest, TheLayersCarryTheToneAndEveryVertexStaysInItsBand) {
    for (bool const dbl : {true, false}) {
        ShellPlateShape s = flatShape();
        s.double_layer = dbl;
        s.tone = MeshTone::k_secondary;
        s.lip_tone = MeshTone::k_secondary;
        EntityMeshData const m = buildShellPlate(s);
        std::size_t const plates = m.vertices.size() - 144;
        double const out = dbl ? (2.0 * s.thickness) + s.layer_gap : s.thickness;
        for (std::size_t i = 0; i < m.vertices.size(); ++i) {
            if (i < plates) EXPECT_EQ(paletteToneOf(m.vertices[i].tone), MeshTone::k_secondary);
            double const z = m.vertices[i].position[2];
            EXPECT_GE(z, -(s.standoff + s.standoff_half) - k_eps);
            EXPECT_LE(z, out + k_eps);
        }
    }
}

TEST(BuildShellPlateTest, IsDeterministic) {
    ShellPlateShape s = flatShape();
    s.lip_tone = MeshTone::k_emissive;
    s.lip_share = 0.3f;
    EntityMeshData const a = buildShellPlate(s);
    EntityMeshData const b = buildShellPlate(s);
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position);
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal);
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone);
    }
}

}  // namespace
}  // namespace unbound::render3d
