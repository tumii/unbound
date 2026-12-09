/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

std::size_t expectedVertices(ShellPlateShape const& s) {
    std::size_t const cells = static_cast<std::size_t>((s.rows - 1) * (s.cols - 1));
    std::size_t const layers = s.double_layer ? 2 : 1;
    return (36 * cells * layers) + (s.standoff > 0.0f ? 144 : 0);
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
            for (bool const bevel : {false, true}) {
                ShellPlateShape s = flatShape();
                s.double_layer = dbl;
                s.standoff = standoff;
                s.lip_tone = MeshTone::k_emissive;
                if (bevel) s.lip_edge_thickness = 0.5f;
                EntityMeshData const m = buildShellPlate(s);
                SCOPED_TRACE(testing::Message() << dbl << " " << standoff << " " << bevel);
                EXPECT_EQ(m.vertices.size(), expectedVertices(s));
                EXPECT_EQ(m.indices.size(), m.vertices.size());
            }
        }
    }
}

TEST(BuildShellPlateTest, ExactlyTheRowZeroEdgeFacesCarryTheLipToneWithoutABevel) {
    ShellPlateShape s = flatShape();
    s.lip_tone = MeshTone::k_emissive;
    EntityMeshData const m = buildShellPlate(s);
    std::size_t lip = 0;
    for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
        if (paletteToneOf(m.vertices[m.indices[3 * t]].tone) != MeshTone::k_emissive) continue;
        for (int k = 0; k < 3; ++k) {
            ++lip;
            EXPECT_NEAR(m.vertices[m.indices[3 * t + k]].position[1], 0.0, k_eps);
        }
    }
    EXPECT_EQ(lip, 6u * (k_cols - 1));
}

TEST(BuildShellPlateTest, AViolatedSizeThicknessStandoffHalfOrLipEdgeGivesAnEmptyMesh) {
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
    s.lip_edge_thickness = 0.0f;
    bad.push_back(s);
    s = flatShape();
    s.lip_edge_thickness = -0.5f;
    bad.push_back(s);
    s = flatShape();
    s.lip_edge_thickness = s.thickness + 1.0f;
    bad.push_back(s);
    for (std::size_t k = 0; k < bad.size(); ++k) {
        EntityMeshData const m = buildShellPlate(bad[k]);
        EXPECT_TRUE(m.vertices.empty()) << k;
        EXPECT_TRUE(m.indices.empty()) << k;
    }
}

TEST(BuildShellPlateTest, EveryPieceIsClosedWithPositiveVolumeAndUnitNormals) {
    ShellPlateShape const s = flatShape();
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

// A flat plate with a bevel, its lip lit.
ShellPlateShape bevelledShape() {
    ShellPlateShape s = flatShape();
    s.lip_tone = MeshTone::k_emissive;
    s.lip_edge_thickness = 0.5f;
    return s;
}

// A grid on a cylinder about the y axis of radius 100 mm: every column has its own normal.
ShellPlateShape curvedShape() {
    ShellPlateShape s = bevelledShape();
    s.inner.clear();
    s.normal.clear();
    for (int i = 0; i < k_rows; ++i) {
        for (int j = 0; j < k_cols; ++j) {
            float const a = 0.2f * static_cast<float>(j - 1);
            float const nx = std::sin(a);
            float const nz = std::cos(a);
            s.inner.push_back({100.0f * nx, k_dy * static_cast<float>(i), 100.0f * nz});
            s.normal.push_back({nx, 0.0f, nz});
        }
    }
    return s;
}

std::size_t countTone(EntityMeshData const& m, MeshTone tone) {
    return static_cast<std::size_t>(
        std::count_if(m.vertices.begin(), m.vertices.end(),
                      [&](EntityVertex const& v) { return paletteToneOf(v.tone) == tone; }));
}

bool hasCorner(EntityMeshData const& m, std::size_t count, V3 const& corner) {
    for (std::size_t i = 0; i < count; ++i) {
        if (len(sub(v3(m.vertices[i].position), corner)) < k_eps) return true;
    }
    return false;
}

TEST(BuildShellPlateTest, WithALipOfTheBodyToneEveryPlateVertexHasTheTone) {
    for (bool const bevel : {false, true}) {
        ShellPlateShape s = flatShape();
        if (bevel) s.lip_edge_thickness = 0.5f;
        EntityMeshData const m = buildShellPlate(s);
        EXPECT_EQ(countTone(m, s.tone), m.vertices.size() - 144) << bevel;
        EXPECT_EQ(countTone(m, s.standoff_tone), 144u) << bevel;
    }
}

TEST(BuildShellPlateTest, ABevelLightsExactlyTheRowZeroOuterFaceOfEveryCell) {
    for (bool const dbl : {true, false}) {
        ShellPlateShape s = bevelledShape();
        s.double_layer = dbl;
        EntityMeshData const m = buildShellPlate(s);
        SCOPED_TRACE(dbl);
        EXPECT_EQ(countTone(m, MeshTone::k_emissive), 6u * (k_cols - 1));
        for (std::size_t cell = 0; cell < k_cols - 1; ++cell) {
            SCOPED_TRACE(cell);
            std::size_t edge = 0;
            std::size_t outer = 0;
            for (std::size_t t = 12 * cell; t < 12 * (cell + 1); ++t) {
                std::uint32_t const i = m.indices[3 * t];
                if (paletteToneOf(m.vertices[i].tone) != MeshTone::k_emissive) continue;
                V3 const n = v3(m.vertices[i].normal);
                if (n[2] > 0.5) {
                    ++outer;
                } else {
                    ++edge;
                }
            }
            EXPECT_EQ(edge, 0u) << "the edge face keeps the tone";
            EXPECT_EQ(outer, 2u) << "triangles";
        }
        for (std::size_t i = 36 * (k_cols - 1); i < m.vertices.size(); ++i) {
            EXPECT_NE(paletteToneOf(m.vertices[i].tone), MeshTone::k_emissive)
                << "past row 0's cells " << i;
        }
    }
}

TEST(BuildShellPlateTest, EveryLitVertexLiesBetweenRowsZeroAndOneAlongTheGrid) {
    EntityMeshData const m = buildShellPlate(bevelledShape());
    for (EntityVertex const& v : m.vertices) {
        if (paletteToneOf(v.tone) != MeshTone::k_emissive) continue;
        EXPECT_GE(v.position[1], -k_eps);
        EXPECT_LE(v.position[1], k_dy + k_eps);
    }
}

TEST(BuildShellPlateTest, ARowZeroOuterCornerStandsTheLipEdgeOutAndEveryOtherTheThickness) {
    ShellPlateShape const s = curvedShape();
    EntityMeshData const m = buildShellPlate(s);
    std::size_t const inner_n = 36 * (k_rows - 1) * (k_cols - 1);
    float const edge = *s.lip_edge_thickness;
    for (int i = 0; i < k_rows; ++i) {
        for (int j = 0; j < k_cols; ++j) {
            SCOPED_TRACE(testing::Message() << i << " " << j);
            auto const at = static_cast<std::size_t>((i * k_cols) + j);
            V3 const p = v3(s.inner[at]);
            V3 const n = v3(s.normal[at]);
            double const stands = i == 0 ? edge : s.thickness;
            V3 const corner{p[0] + stands * n[0], p[1] + stands * n[1], p[2] + stands * n[2]};
            EXPECT_TRUE(hasCorner(m, inner_n, corner));
            if (i == 0) {
                V3 const full{p[0] + s.thickness * n[0], p[1] + s.thickness * n[1],
                              p[2] + s.thickness * n[2]};
                EXPECT_FALSE(hasCorner(m, inner_n, full)) << "the taper replaces the corner";
            }
        }
    }
}

TEST(BuildShellPlateTest, ABevelMovesOnlyTheRowZeroCellsOfTheInnerLayer) {
    ShellPlateShape const s = curvedShape();
    ShellPlateShape square = s;
    square.lip_edge_thickness.reset();
    EntityMeshData const a = buildShellPlate(s);
    EntityMeshData const b = buildShellPlate(square);
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 36 * (k_cols - 1); i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
}

TEST(BuildShellPlateTest, ALipEdgeEqualToTheThicknessGivesTheGeometryOfTheUnsetCase) {
    ShellPlateShape s = curvedShape();
    s.lip_edge_thickness = s.thickness;
    ShellPlateShape square = s;
    square.lip_edge_thickness.reset();
    EntityMeshData const a = buildShellPlate(s);
    EntityMeshData const b = buildShellPlate(square);
    ASSERT_FALSE(a.vertices.empty()) << "the upper boundary is valid";
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
    }
    EXPECT_EQ(countTone(a, MeshTone::k_emissive), 6u * (k_cols - 1)) << "set, the slant is lit";
    EXPECT_EQ(countTone(b, MeshTone::k_emissive), 6u * (k_cols - 1));
}

TEST(BuildShellPlateTest, EveryBevelledPieceIsClosedOutwardAndHasNoDegenerateTriangle) {
    for (float const edge : {0.5f, 1e-2f, 2.0f}) {
        for (ShellPlateShape s : {bevelledShape(), curvedShape()}) {
            s.lip_edge_thickness = edge;
            EntityMeshData const m = buildShellPlate(s);
            SCOPED_TRACE(edge);
            ASSERT_EQ(m.vertices.size(), expectedVertices(s));
            for (std::size_t first = 0; first < m.vertices.size(); first += 36) {
                SCOPED_TRACE(first / 36);
                expectClosedByPosition(m, first, 36);
                EXPECT_GT(signedVolume6(m, first, 36), 0.0);
            }
            for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
                V3 const p0 = v3(m.vertices[m.indices[3 * t]].position);
                V3 const p1 = v3(m.vertices[m.indices[3 * t + 1]].position);
                V3 const p2 = v3(m.vertices[m.indices[3 * t + 2]].position);
                EXPECT_GT(len(cross(sub(p1, p0), sub(p2, p0))), 0.0) << t;
            }
            for (EntityVertex const& v : m.vertices) EXPECT_NEAR(len(v3(v.normal)), 1.0, 1e-5);
        }
    }
}

TEST(BuildShellPlateTest, ABevelledSingleLayerStaysInsideItsThicknessBand) {
    ShellPlateShape s = bevelledShape();
    s.double_layer = false;
    s.standoff = 0.0f;
    EntityMeshData const m = buildShellPlate(s);
    for (EntityVertex const& v : m.vertices) {
        EXPECT_GE(v.position[2], -k_eps);
        EXPECT_LE(v.position[2], s.thickness + k_eps);
    }
}

TEST(BuildShellPlateTest, IsDeterministic) {
    ShellPlateShape s = flatShape();
    s.lip_tone = MeshTone::k_emissive;
    s.lip_edge_thickness = 0.5f;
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

// --- the underside ---

void expectSameMesh(EntityMeshData const& a, EntityMeshData const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
}

TEST(BuildShellPlateUndersideTest, ExactlyTheInnerFacesOfTheInnerLayerCarryTheTone) {
    for (bool const dbl : {true, false}) {
        ShellPlateShape s = flatShape();
        s.double_layer = dbl;
        s.underside_tone = MeshTone::k_emissive;
        EntityMeshData const m = buildShellPlate(s);
        SCOPED_TRACE(dbl);
        ASSERT_EQ(m.vertices.size(), expectedVertices(s)) << "the count is unchanged";
        EXPECT_EQ(countTone(m, MeshTone::k_emissive), 6u * (k_rows - 1) * (k_cols - 1));
        std::size_t const inner_n = 36 * (k_rows - 1) * (k_cols - 1);
        for (std::size_t i = 0; i < m.vertices.size(); ++i) {
            if (paletteToneOf(m.vertices[i].tone) != MeshTone::k_emissive) continue;
            EXPECT_LT(i, inner_n) << "the inner layer alone";
            EXPECT_LT(m.vertices[i].normal[2], -0.99f) << "facing the body";
            EXPECT_NEAR(m.vertices[i].position[2], 0.0, k_eps);
        }
    }
}

TEST(BuildShellPlateUndersideTest, TheToneChangesNoGeometryAndTheOtherPiecesKeepTheirs) {
    ShellPlateShape const plain = bevelledShape();
    ShellPlateShape lit = plain;
    lit.underside_tone = MeshTone::k_secondary;
    EntityMeshData const a = buildShellPlate(lit);
    EntityMeshData const b = buildShellPlate(plain);
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    std::size_t const inner_n = 36 * (k_rows - 1) * (k_cols - 1);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        if (i >= inner_n) EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
    EXPECT_EQ(countTone(a, MeshTone::k_emissive), 6u * (k_cols - 1)) << "the lip stays lit";
}

TEST(BuildShellPlateUndersideTest, UnsetGivesNoUndersideTone) {
    ShellPlateShape const s = flatShape();
    EXPECT_FALSE(s.underside_tone.has_value());
    EntityMeshData const m = buildShellPlate(s);
    EXPECT_EQ(countTone(m, s.tone), m.vertices.size() - 144);
}

// --- the rim ---

constexpr std::size_t k_rim_rows = k_rows + 2;
constexpr std::size_t k_rim_cols = k_cols + 2;
constexpr std::size_t k_rim_inner = 36 * (k_rim_rows - 1) * (k_rim_cols - 1);
constexpr float k_band = 2.0f;

// `s` with a rim of the test's band, its lip lit.
ShellPlateShape rimmed(ShellPlateShape s) {
    s.lip_tone = MeshTone::k_emissive;
    s.lip_edge_thickness = 0.5f;
    s.rim_band_mm = k_band;
    return s;
}

std::size_t cellOf(std::size_t r, std::size_t c) { return 36 * ((r * (k_rim_cols - 1)) + c); }

TEST(BuildShellPlateRimTest, TheVertexCountFollowsTheRefinedGrid) {
    for (bool const dbl : {true, false}) {
        for (float const standoff : {0.0f, 3.0f}) {
            ShellPlateShape s = rimmed(flatShape());
            s.double_layer = dbl;
            s.standoff = standoff;
            EntityMeshData const m = buildShellPlate(s);
            SCOPED_TRACE(testing::Message() << dbl << " " << standoff);
            std::size_t const outer = dbl ? 36u * (k_rows - 1) * (k_cols - 1) : 0u;
            EXPECT_EQ(m.vertices.size(), k_rim_inner + outer + (standoff > 0.0f ? 144u : 0u));
            EXPECT_EQ(m.indices.size(), m.vertices.size());
        }
    }
}

TEST(BuildShellPlateRimTest, TheRefinedLinesLieTheBandFromEachEdgeOfAFlatGrid) {
    EntityMeshData const m = buildShellPlate(rimmed(flatShape()));
    ASSERT_FALSE(m.vertices.empty());
    double const b = k_band;
    std::vector<double> const xs{0.0, b, k_dx, 2.0 * k_dx, k_width - b, k_width};
    std::vector<double> const ys{0.0, b, k_dy, k_height - b, k_height};
    for (std::size_t r = 0; r + 1 < k_rim_rows; ++r) {
        for (std::size_t c = 0; c + 1 < k_rim_cols; ++c) {
            SCOPED_TRACE(testing::Message() << r << " " << c);
            double lo_x = 1e9, hi_x = -1e9, lo_y = 1e9, hi_y = -1e9;
            for (std::size_t i = cellOf(r, c); i < cellOf(r, c) + 36; ++i) {
                lo_x = std::min(lo_x, static_cast<double>(m.vertices[i].position[0]));
                hi_x = std::max(hi_x, static_cast<double>(m.vertices[i].position[0]));
                lo_y = std::min(lo_y, static_cast<double>(m.vertices[i].position[1]));
                hi_y = std::max(hi_y, static_cast<double>(m.vertices[i].position[1]));
            }
            EXPECT_NEAR(lo_x, xs[c], k_eps);
            EXPECT_NEAR(hi_x, xs[c + 1], k_eps);
            EXPECT_NEAR(lo_y, ys[r], k_eps);
            EXPECT_NEAR(hi_y, ys[r + 1], k_eps);
        }
    }
}

TEST(BuildShellPlateRimTest, ExactlyTheRingsOuterFacesAndOutwardSideFacesCarryTheLipTone) {
    EntityMeshData const m = buildShellPlate(rimmed(flatShape()));
    ASSERT_FALSE(m.vertices.empty());
    std::size_t lit = 0;
    for (std::size_t r = 0; r + 1 < k_rim_rows; ++r) {
        for (std::size_t c = 0; c + 1 < k_rim_cols; ++c) {
            SCOPED_TRACE(testing::Message() << r << " " << c);
            bool const top = r == 0;
            bool const bottom = r + 2 == k_rim_rows;
            bool const left = c == 0;
            bool const right = c + 2 == k_rim_cols;
            std::size_t outer = 0, low_y = 0, high_y = 0, low_x = 0, high_x = 0;
            for (std::size_t i = cellOf(r, c); i < cellOf(r, c) + 36; ++i) {
                EntityVertex const& v = m.vertices[i];
                if (paletteToneOf(v.tone) != MeshTone::k_emissive) continue;
                ++lit;
                EXPECT_GT(v.normal[2], -0.5f) << "the inner face stays unlit";
                if (v.normal[2] > 0.1f) {
                    ++outer;
                    continue;
                }
                low_y += v.normal[1] < -0.5f ? 1u : 0u;
                high_y += v.normal[1] > 0.5f ? 1u : 0u;
                low_x += v.normal[0] < -0.5f ? 1u : 0u;
                high_x += v.normal[0] > 0.5f ? 1u : 0u;
            }
            EXPECT_EQ(outer, top || bottom || left || right ? 6u : 0u);
            EXPECT_EQ(low_y, top ? 6u : 0u) << "the row-0 edge is lit too, unlike a chevron's";
            EXPECT_EQ(high_y, bottom ? 6u : 0u);
            EXPECT_EQ(low_x, left ? 6u : 0u);
            EXPECT_EQ(high_x, right ? 6u : 0u);
        }
    }
    EXPECT_EQ(lit, countTone(m, MeshTone::k_emissive)) << "nothing past the inner layer's cells";
}

TEST(BuildShellPlateRimTest, EveryLitVertexLiesWithinTheBandOfAnEdgeSeenFromTheFront) {
    EntityMeshData const m = buildShellPlate(rimmed(flatShape()));
    ASSERT_FALSE(m.vertices.empty());
    for (EntityVertex const& v : m.vertices) {
        if (paletteToneOf(v.tone) != MeshTone::k_emissive) continue;
        double const x = v.position[0];
        double const y = v.position[1];
        EXPECT_LE(std::min({x, k_width - x, y, k_height - y}), k_band + k_eps);
    }
}

TEST(BuildShellPlateRimTest, ABoundaryCornerStandsTheLipEdgeOutAndAnInnerOneTheThickness) {
    ShellPlateShape const s = rimmed(flatShape());
    EntityMeshData const m = buildShellPlate(s);
    ASSERT_FALSE(m.vertices.empty());
    double const half = k_band / 2.0;
    for (std::size_t i = 0; i < k_rim_inner; ++i) {
        V3 const p = v3(m.vertices[i].position);
        if (p[2] < k_eps) continue;  // an inner corner
        bool const boundary = std::min({p[0], k_width - p[0], p[1], k_height - p[1]}) < half;
        EXPECT_NEAR(p[2], boundary ? *s.lip_edge_thickness : s.thickness, k_eps) << i;
    }
}

TEST(BuildShellPlateRimTest, ARefinedPointAndItsNormalFollowTheChordsOnACurvedGrid) {
    ShellPlateShape const s = rimmed(curvedShape());
    EntityMeshData const m = buildShellPlate(s);
    ASSERT_FALSE(m.vertices.empty());
    V3 const p0 = v3(s.inner[0]);
    V3 const p1 = v3(s.inner[1]);
    V3 const n0 = v3(s.normal[0]);
    V3 const n1 = v3(s.normal[1]);
    double const f = k_band / len(sub(p1, p0));
    V3 const p{p0[0] + f * (p1[0] - p0[0]), p0[1], p0[2] + f * (p1[2] - p0[2])};
    V3 const raw{n0[0] + f * (n1[0] - n0[0]), n0[1], n0[2] + f * (n1[2] - n0[2])};
    double const e = *s.lip_edge_thickness / len(raw);
    EXPECT_TRUE(hasCorner(m, k_rim_inner, p));
    EXPECT_TRUE(
        hasCorner(m, k_rim_inner, {p[0] + e * raw[0], p[1] + e * raw[1], p[2] + e * raw[2]}));
}

TEST(BuildShellPlateRimTest, EveryPieceIsClosedOutwardAndHasNoDegenerateTriangle) {
    for (ShellPlateShape const& base : {flatShape(), curvedShape()}) {
        for (float const edge : {0.5f, 2.0f}) {
            ShellPlateShape s = rimmed(base);
            s.lip_edge_thickness = edge;
            s.underside_tone = MeshTone::k_emissive;
            EntityMeshData const m = buildShellPlate(s);
            ASSERT_FALSE(m.vertices.empty());
            for (std::size_t first = 0; first < m.vertices.size(); first += 36) {
                SCOPED_TRACE(first / 36);
                expectClosedByPosition(m, first, 36);
                EXPECT_GT(signedVolume6(m, first, 36), 0.0);
            }
            for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
                V3 const p0 = v3(m.vertices[m.indices[3 * t]].position);
                V3 const p1 = v3(m.vertices[m.indices[3 * t + 1]].position);
                V3 const p2 = v3(m.vertices[m.indices[3 * t + 2]].position);
                EXPECT_GT(len(cross(sub(p1, p0), sub(p2, p0))), 0.0) << t;
            }
            for (EntityVertex const& v : m.vertices) EXPECT_NEAR(len(v3(v.normal)), 1.0, 1e-5);
        }
    }
}

TEST(BuildShellPlateRimTest, TheOuterLayerAndStandoffsStayOnTheUnrefinedParameters) {
    ShellPlateShape const s = rimmed(curvedShape());
    ShellPlateShape plain = s;
    plain.rim_band_mm = 0.0f;
    EntityMeshData const a = buildShellPlate(s);
    EntityMeshData const b = buildShellPlate(plain);
    std::size_t const unrefined = 36 * (k_rows - 1) * (k_cols - 1);
    ASSERT_EQ(a.vertices.size() - k_rim_inner, b.vertices.size() - unrefined);
    for (std::size_t i = 0; i < b.vertices.size() - unrefined; ++i) {
        EntityVertex const& x = a.vertices[k_rim_inner + i];
        EntityVertex const& y = b.vertices[unrefined + i];
        EXPECT_EQ(x.position, y.position) << i;
        EXPECT_EQ(x.normal, y.normal) << i;
        EXPECT_EQ(x.tone, y.tone) << i;
    }
}

TEST(BuildShellPlateRimTest, TheUndersideAndTheRimToneTheirOwnFaces) {
    ShellPlateShape s = rimmed(flatShape());
    s.lip_tone = MeshTone::k_secondary;
    s.underside_tone = MeshTone::k_emissive;
    EntityMeshData const m = buildShellPlate(s);
    std::size_t const r = k_rim_rows - 1;
    std::size_t const c = k_rim_cols - 1;
    std::size_t const ring = (2 * (r + c)) - 4;
    EXPECT_EQ(countTone(m, MeshTone::k_emissive), 6u * ((r * c) - ring))
        << "the underside's tone holds inside the ring";
    EXPECT_EQ(countTone(m, MeshTone::k_secondary), 6u * ((2 * ring) + (2 * (r + c))))
        << "the rim turns over the edge";
}

TEST(BuildShellPlateRimTest, TheEmberFillsTheInteriorAndTheLipToneTheRingOnTheBodySide) {
    ShellPlateShape s = rimmed(flatShape());
    s.underside_tone = MeshTone::k_ember;
    EntityMeshData const m = buildShellPlate(s);
    ASSERT_FALSE(m.vertices.empty());
    auto const ember = static_cast<std::uint32_t>(MeshTone::k_ember);
    auto const lip = static_cast<std::uint32_t>(MeshTone::k_emissive);
    for (std::size_t r = 0; r + 1 < k_rim_rows; ++r) {
        for (std::size_t c = 0; c + 1 < k_rim_cols; ++c) {
            SCOPED_TRACE(testing::Message() << r << " " << c);
            bool const ring = r == 0 || c == 0 || r + 2 == k_rim_rows || c + 2 == k_rim_cols;
            std::size_t inner_face = 0;
            for (std::size_t i = cellOf(r, c); i < cellOf(r, c) + 36; ++i) {
                EntityVertex const& v = m.vertices[i];
                if (v.normal[2] < -0.5f) {
                    ++inner_face;
                    EXPECT_EQ(v.tone, ring ? lip : ember) << i;
                } else {
                    EXPECT_NE(v.tone, ember) << "only the inner face is an ember " << i;
                }
            }
            EXPECT_EQ(inner_face, 6u);
        }
    }
    for (std::size_t i = k_rim_inner; i < m.vertices.size(); ++i) {
        EXPECT_NE(m.vertices[i].tone, ember) << "the outer layer and the posts keep theirs " << i;
    }
}

// A rimmed grid twisted the opposite way in neighbouring quadrants, so its cells are non-planar
// and fold on both diagonals; its normals stay +z, so a cell's corners share `x, y` across layers.
ShellPlateShape saddled() {
    ShellPlateShape s = rimmed(flatShape());
    for (std::array<float, 3>& p : s.inner) {
        p[2] = 0.02f * (p[0] - static_cast<float>(k_width / 2.0)) *
               (p[1] - static_cast<float>(k_height / 2.0));
    }
    return s;
}

struct Fold {
    std::array<V3, 2> split;  // the shared diagonal
    std::array<V3, 2> other;
};

// The fold of the two triangles of the cell at `first` that face `side` (+1 outer, -1 inner).
Fold foldOf(EntityMeshData const& m, std::size_t first, float side) {
    std::vector<std::array<V3, 3>> tris;
    for (std::size_t i = first; i < first + 36; i += 3) {
        if (m.vertices[m.indices[i]].normal[2] * side < 0.5f) continue;
        tris.push_back({v3(m.vertices[m.indices[i]].position),
                        v3(m.vertices[m.indices[i + 1]].position),
                        v3(m.vertices[m.indices[i + 2]].position)});
    }
    EXPECT_EQ(tris.size(), 2u);
    if (tris.size() != 2u) return {};
    auto const in_other = [&](V3 const& p, std::size_t t) {
        return std::any_of(tris[t].begin(), tris[t].end(),
                           [&](V3 const& q) { return len(sub(p, q)) < k_eps; });
    };
    std::vector<V3> split;
    std::vector<V3> other;
    for (V3 const& p : tris[0]) (in_other(p, 1) ? split : other).push_back(p);
    for (V3 const& p : tris[1]) {
        if (!in_other(p, 0)) other.push_back(p);
    }
    EXPECT_EQ(split.size(), 2u);
    EXPECT_EQ(other.size(), 2u);
    if (split.size() != 2u || other.size() != 2u) return {};
    return {{split[0], split[1]}, {other[0], other[1]}};
}

// The diagonal of a fold in `x, y` (scaled and rounded, `x` times `sign`), either way round.
using FoldKey = std::pair<std::array<long, 2>, std::array<long, 2>>;
FoldKey keyOf(std::array<V3, 2> const& d, double sign) {
    std::array<long, 2> const a{std::lround(100.0 * sign * d[0][0]), std::lround(100.0 * d[0][1])};
    std::array<long, 2> const b{std::lround(100.0 * sign * d[1][0]), std::lround(100.0 * d[1][1])};
    return a < b ? FoldKey{a, b} : FoldKey{b, a};
}

std::map<FoldKey, int> outerFolds(EntityMeshData const& m, double sign) {
    std::map<FoldKey, int> folds;
    for (std::size_t r = 0; r + 1 < k_rim_rows; ++r) {
        for (std::size_t c = 0; c + 1 < k_rim_cols; ++c) {
            ++folds[keyOf(foldOf(m, cellOf(r, c), 1.0f).split, sign)];
        }
    }
    return folds;
}

TEST(BuildShellPlateRimTest, EveryNonPlanarOuterFaceFoldsToARidge) {
    EntityMeshData const m = buildShellPlate(saddled());
    ASSERT_FALSE(m.vertices.empty());
    std::size_t bent = 0;
    for (std::size_t r = 0; r + 1 < k_rim_rows; ++r) {
        for (std::size_t c = 0; c + 1 < k_rim_cols; ++c) {
            SCOPED_TRACE(testing::Message() << r << " " << c);
            Fold const f = foldOf(m, cellOf(r, c), 1.0f);
            double const rise = (f.split[0][2] + f.split[1][2] - f.other[0][2] - f.other[1][2]) / 2;
            EXPECT_GE(rise, -k_eps) << "the split runs along the high diagonal";
            bent += rise > 0.01 ? 1u : 0u;
        }
    }
    EXPECT_GT(bent, 0u);
}

TEST(BuildShellPlateRimTest, ACellsInnerAndOuterFacesSplitOnTheSameDiagonal) {
    EntityMeshData const m = buildShellPlate(saddled());
    ASSERT_FALSE(m.vertices.empty());
    std::map<bool, int> directions;
    for (std::size_t r = 0; r + 1 < k_rim_rows; ++r) {
        for (std::size_t c = 0; c + 1 < k_rim_cols; ++c) {
            SCOPED_TRACE(testing::Message() << r << " " << c);
            Fold const outer = foldOf(m, cellOf(r, c), 1.0f);
            EXPECT_EQ(keyOf(outer.split, 1.0), keyOf(foldOf(m, cellOf(r, c), -1.0f).split, 1.0));
            V3 const d = sub(outer.split[1], outer.split[0]);
            ++directions[d[0] * d[1] > 0.0];
        }
    }
    EXPECT_EQ(directions.size(), 2u) << "the saddle folds on both diagonals, or this proves little";
}

TEST(BuildShellPlateRimTest, AGridAndItsMirrorImageFoldAlike) {
    ShellPlateShape const s = saddled();
    ShellPlateShape same_order = s;
    for (std::array<float, 3>& p : same_order.inner) p[0] = -p[0];
    ShellPlateShape reversed = same_order;  // the columns run the other way, as a mirrored wing's
    for (int i = 0; i < k_rows; ++i) {
        for (int j = 0; j < k_cols; ++j) {
            reversed.inner[static_cast<std::size_t>((i * k_cols) + j)] =
                same_order.inner[static_cast<std::size_t>((i * k_cols) + k_cols - 1 - j)];
        }
    }
    std::map<FoldKey, int> const folds = outerFolds(buildShellPlate(s), 1.0);
    EXPECT_EQ(outerFolds(buildShellPlate(same_order), -1.0), folds);
    EXPECT_EQ(outerFolds(buildShellPlate(reversed), -1.0), folds);
}

TEST(BuildShellPlateRimTest, AZeroBandGivesTheUnrefinedMesh) {
    ShellPlateShape s = rimmed(curvedShape());
    s.rim_band_mm = 0.0f;
    expectSameMesh(buildShellPlate(s), buildShellPlate(curvedShape()));
    s.lip_edge_thickness.reset();
    EXPECT_FALSE(buildShellPlate(s).vertices.empty()) << "a zero band asks for no lip edge";
}

TEST(BuildShellPlateRimTest, ANegativeBandOrOneAtHalfAChordOrNoLipEdgeGivesAnEmptyMesh) {
    std::vector<ShellPlateShape> bad;
    ShellPlateShape s = rimmed(flatShape());
    s.rim_band_mm = -0.5f;
    bad.push_back(s);
    s = rimmed(flatShape());
    s.rim_band_mm = k_dx / 2.0f;  // half the shortest chord
    bad.push_back(s);
    s = rimmed(flatShape());
    s.rim_band_mm = k_dy;
    bad.push_back(s);
    s = rimmed(flatShape());
    s.lip_edge_thickness.reset();
    bad.push_back(s);
    s = rimmed(flatShape());  // one short chord anywhere is enough
    for (int i = 0; i < k_rows; ++i) s.inner[static_cast<std::size_t>((i * k_cols) + 2)][0] = 12.0f;
    s.rim_band_mm = 1.0f;
    bad.push_back(s);
    for (std::size_t k = 0; k < bad.size(); ++k) {
        EntityMeshData const m = buildShellPlate(bad[k]);
        EXPECT_TRUE(m.vertices.empty()) << k;
        EXPECT_TRUE(m.indices.empty()) << k;
    }
}

TEST(BuildShellPlateRimTest, ABandJustBelowHalfTheShortestChordBuilds) {
    ShellPlateShape s = rimmed(flatShape());
    s.rim_band_mm = (k_dx / 2.0f) - 0.01f;
    EXPECT_FALSE(buildShellPlate(s).vertices.empty());
}

// --- the side band ---

constexpr float k_side_band = 6.0f;  // above half of k_dx, below k_dx

// `rimmed(flatShape())` with the side band on its first and last column.
ShellPlateShape sideBanded() {
    ShellPlateShape s = rimmed(flatShape());
    s.rim_side_band_mm = k_side_band;
    return s;
}

// A flat grid of k_rows rows and two columns k_dx apart.
ShellPlateShape twoColumnShape() {
    ShellPlateShape s = rimmed(flatShape());
    s.cols = 2;
    s.inner.clear();
    s.normal.clear();
    for (int i = 0; i < k_rows; ++i) {
        for (int j = 0; j < 2; ++j) {
            s.inner.push_back({k_dx * static_cast<float>(j), k_dy * static_cast<float>(i), 0.0f});
            s.normal.push_back({0.0f, 0.0f, 1.0f});
        }
    }
    return s;
}

TEST(BuildShellPlateSideBandTest, TheRefinedColumnsLieTheSideBandFromTheSidesAndRowsTheBand) {
    EntityMeshData const m = buildShellPlate(sideBanded());
    ASSERT_EQ(m.vertices.size(), k_rim_inner + (36u * (k_rows - 1) * (k_cols - 1)) + 144u);
    double const b = k_band;
    double const w = k_side_band;
    std::vector<double> const xs{0.0, w, k_dx, 2.0 * k_dx, k_width - w, k_width};
    std::vector<double> const ys{0.0, b, k_dy, k_height - b, k_height};
    for (std::size_t r = 0; r + 1 < k_rim_rows; ++r) {
        for (std::size_t c = 0; c + 1 < k_rim_cols; ++c) {
            SCOPED_TRACE(testing::Message() << r << " " << c);
            double lo_x = 1e9, hi_x = -1e9, lo_y = 1e9, hi_y = -1e9;
            for (std::size_t i = cellOf(r, c); i < cellOf(r, c) + 36; ++i) {
                lo_x = std::min(lo_x, static_cast<double>(m.vertices[i].position[0]));
                hi_x = std::max(hi_x, static_cast<double>(m.vertices[i].position[0]));
                lo_y = std::min(lo_y, static_cast<double>(m.vertices[i].position[1]));
                hi_y = std::max(hi_y, static_cast<double>(m.vertices[i].position[1]));
            }
            EXPECT_NEAR(lo_x, xs[c], k_eps);
            EXPECT_NEAR(hi_x, xs[c + 1], k_eps);
            EXPECT_NEAR(lo_y, ys[r], k_eps);
            EXPECT_NEAR(hi_y, ys[r + 1], k_eps);
        }
    }
}

TEST(BuildShellPlateSideBandTest, EveryLitVertexLiesWithinTheSideBandOfASideOrTheBandOfAnEnd) {
    EntityMeshData const m = buildShellPlate(sideBanded());
    ASSERT_FALSE(m.vertices.empty());
    std::size_t wide = 0;
    for (EntityVertex const& v : m.vertices) {
        if (paletteToneOf(v.tone) != MeshTone::k_emissive) continue;
        double const x = v.position[0];
        double const y = v.position[1];
        double const side = std::min(x, k_width - x);
        double const end = std::min(y, k_height - y);
        EXPECT_TRUE(side <= k_side_band + k_eps || end <= k_band + k_eps) << x << " " << y;
        wide += side > k_band + k_eps && side <= k_side_band + k_eps && end > k_band + k_eps;
    }
    EXPECT_GT(wide, 0u) << "the sides are lit wider than the ends";
}

TEST(BuildShellPlateSideBandTest, WithMoreThanTwoColumnsItNeedsOnlyLieBelowTheColumnChord) {
    ShellPlateShape s = sideBanded();
    s.rim_side_band_mm = k_dx - 0.01f;
    EXPECT_FALSE(buildShellPlate(s).vertices.empty());
    s.rim_side_band_mm = k_dx;
    EXPECT_TRUE(buildShellPlate(s).vertices.empty());
}

TEST(BuildShellPlateSideBandTest, WithTwoColumnsItMustLieBelowHalfTheColumnChord) {
    ShellPlateShape s = twoColumnShape();
    s.rim_side_band_mm = (k_dx / 2.0f) - 0.01f;
    EntityMeshData const m = buildShellPlate(s);
    ASSERT_FALSE(m.vertices.empty());
    double lo = 1e9;
    double hi = -1e9;
    for (std::size_t i = 0; i < 36u * (k_rim_rows - 1) * 3u; ++i) {
        double const x = m.vertices[i].position[0];
        if (x > k_eps && x < k_dx - k_eps) {
            lo = std::min(lo, x);
            hi = std::max(hi, x);
        }
    }
    EXPECT_NEAR(lo, s.rim_side_band_mm, k_eps);
    EXPECT_NEAR(hi, k_dx - s.rim_side_band_mm, k_eps);
    s.rim_side_band_mm = k_dx / 2.0f;
    EXPECT_TRUE(buildShellPlate(s).vertices.empty());
    s.rim_side_band_mm = k_side_band;
    EXPECT_TRUE(buildShellPlate(s).vertices.empty());
}

// The chords between columns are measured on the rows the band adds too: a 2 x 2 grid whose own
// chords are all above twice the band, but whose band row's two points lie closer than that.
TEST(BuildShellPlateSideBandTest, AShortChordOnABandRowGivesAnEmptyMesh) {
    ShellPlateShape s = twoColumnShape();
    s.rows = 2;
    s.inner = {{0.0f, 0.0f, 0.0f}, {5.0f, 0.0f, 0.0f}, {4.0f, 40.0f, 0.0f}, {1.0f, 3.0f, 0.0f}};
    s.normal.assign(4, {0.0f, 0.0f, 1.0f});
    s.rim_band_mm = 2.0f;  // band-row chord about 3.3 mm, every grid chord at least 5 mm
    EXPECT_TRUE(buildShellPlate(s).vertices.empty());
    s.rim_band_mm = 1.5f;  // band-row chord about 3.7 mm, above twice the band
    EXPECT_FALSE(buildShellPlate(s).vertices.empty());
}

TEST(BuildShellPlateRimTest, IsDeterministic) {
    ShellPlateShape const s = rimmed(curvedShape());
    expectSameMesh(buildShellPlate(s), buildShellPlate(s));
}

}  // namespace
}  // namespace unbound::render3d
