/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/feature_mesh.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <tuple>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/glow.hpp"
#include "src/unbound/render/local_light.hpp"
#include "src/unbound/render/local_lights.hpp"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"

namespace unbound::render3d {
namespace {

// --- shapes ------------------------------------------------------------------------------------

StructurePrimitive box(double cx, double cy, double cz, double hx, double hy, double hz,
                       double yaw = 0.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    s.yaw_rad = yaw;
    return s;
}

StructurePrimitive capsule(double cx, double cy, double cz, double r, double half_z,
                           double pitch = 0.0, double yaw = 0.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_capsule;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.radius_mm = r;
    s.half_z_mm = half_z;
    s.pitch_rad = pitch;
    s.yaw_rad = yaw;
    return s;
}

StructurePrimitive tiltedBox() {
    StructurePrimitive s = box(100.0, -200.0, 500.0, 1000.0, 600.0, 400.0, 0.5);
    s.pitch_rad = 0.4;
    s.roll_rad = 0.3;
    return s;
}

StructurePrimitive taperedBox() {
    StructurePrimitive s = box(0.0, 0.0, 800.0, 1200.0, 900.0, 800.0, 0.3);
    s.top_inset_neg_x_mm = 300.0;
    s.top_inset_pos_x_mm = 100.0;
    s.top_inset_neg_y_mm = 200.0;
    s.top_inset_pos_y_mm = 50.0;
    return s;
}

StructurePrimitive wedge() {
    StructurePrimitive s = box(-300.0, 400.0, 600.0, 1500.0, 800.0, 600.0, 0.7);
    s.kind = StructureKind::k_wedge;
    return s;
}

StructurePrimitive frustum(double r, double top_r) {
    StructurePrimitive s;
    s.kind = StructureKind::k_frustum;
    s.center_x_mm = 50.0;
    s.center_y_mm = -80.0;
    s.center_z_mm = 800.0;
    s.radius_mm = r;
    s.top_radius_mm = top_r;
    s.half_z_mm = 800.0;
    return s;
}

StructurePrimitive sphere() {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_x_mm = 200.0;
    s.center_y_mm = 300.0;
    s.center_z_mm = 900.0;
    s.radius_mm = 900.0;
    return s;
}

struct NamedBlock {
    std::string name;
    StructurePrimitive block;
};

std::vector<NamedBlock> everyKind() {
    return {
        {"tilted box", tiltedBox()},
        {"tapered box", taperedBox()},
        {"wedge", wedge()},
        {"cone frustum", frustum(1000.0, 0.0)},
        {"cylinder frustum", frustum(700.0, 700.0)},
        {"sphere", sphere()},
        {"upright capsule", capsule(0.0, 0.0, 1500.0, 500.0, 1000.0)},
        {"tilted capsule", capsule(100.0, 200.0, 1500.0, 600.0, 1200.0, 0.8, 1.1)},
    };
}

Vec3d toD(Vec3<double> const& v) { return {v.x, v.y, v.z}; }
Vec3<double> toV(Vec3d const& v) { return {v.x, v.y, v.z}; }
Vec3d toD(std::array<float, 3> const& v) { return {v[0], v[1], v[2]}; }
double length(Vec3d const& v) { return std::sqrt((v.x * v.x) + (v.y * v.y) + (v.z * v.z)); }
Vec3d scale(Vec3d const& v, double k) { return {v.x * k, v.y * k, v.z * k}; }
Vec3d cross(Vec3d const& a, Vec3d const& b) {
    return {(a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x)};
}

// A point uniformly in the box twice the block's bounds, about the bounds' centre.
struct SampleBox {
    Vec3d lo;
    Vec3d hi;
};

SampleBox doubledBounds(StructurePrimitive const& s) {
    StructureBounds const b = structureBounds(s);
    Vec3d const c{(b.min_mm.x + b.max_mm.x) / 2, (b.min_mm.y + b.max_mm.y) / 2,
                  (b.min_mm.z + b.max_mm.z) / 2};
    Vec3d const h{b.max_mm.x - c.x, b.max_mm.y - c.y, b.max_mm.z - c.z};
    return {c - scale(h, 2.0), c + scale(h, 2.0)};
}

Vec3d sample(std::mt19937& rng, SampleBox const& box) {
    std::uniform_real_distribution<double> u(0.0, 1.0);
    return {box.lo.x + (u(rng) * (box.hi.x - box.lo.x)),
            box.lo.y + (u(rng) * (box.hi.y - box.lo.y)),
            box.lo.z + (u(rng) * (box.hi.z - box.lo.z))};
}

// --- featureBlockDistanceMm --------------------------------------------------------------------

TEST(FeatureBlockDistanceTest, SignAgreesWithStructureContainsPointForEveryKind) {
    for (NamedBlock const& nb : everyKind()) {
        std::mt19937 rng(7);
        SampleBox const box = doubledBounds(nb.block);
        int inside = 0;
        for (int i = 0; i < 20000; ++i) {
            Vec3d const p = sample(rng, box);
            double const f = featureBlockDistanceMm(nb.block, p);
            if (std::abs(f) <= 1e-6) {
                continue;
            }
            bool const contains = structureContainsPoint(nb.block, toV(p));
            inside += contains ? 1 : 0;
            ASSERT_EQ(f < 0.0, contains)
                << nb.name << " at " << p.x << ", " << p.y << ", " << p.z << " value " << f;
        }
        EXPECT_GT(inside, 0) << nb.name;
    }
}

TEST(FeatureBlockDistanceTest, IsOneLipschitzForEveryKind) {
    for (NamedBlock const& nb : everyKind()) {
        std::mt19937 rng(11);
        SampleBox const box = doubledBounds(nb.block);
        for (int i = 0; i < 20000; ++i) {
            Vec3d const p = sample(rng, box);
            // Half the pairs near each other, where a slope violation shows best.
            Vec3d const q = (i % 2 == 0)
                                ? sample(rng, box)
                                : p + Vec3d{std::sin(i * 1.0) * 50.0, std::cos(i * 1.3) * 50.0,
                                            std::sin(i * 0.7) * 50.0};
            double const df =
                std::abs(featureBlockDistanceMm(nb.block, p) - featureBlockDistanceMm(nb.block, q));
            ASSERT_LE(df, length(p - q) + 1e-9) << nb.name;
        }
    }
}

TEST(FeatureBlockDistanceTest, SphereIsTheExactDistanceOutside) {
    StructurePrimitive const s = sphere();
    Vec3d const c{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    for (Vec3d u : {Vec3d{1, 0, 0}, Vec3d{0, -1, 0}, Vec3d{0, 0, 1}, Vec3d{0.6, 0.0, -0.8}}) {
        for (double const d : {1.0, 250.0, 5000.0}) {
            double const f = featureBlockDistanceMm(s, c + scale(u, s.radius_mm + d));
            EXPECT_NEAR(f, d, d * 1e-9) << d;
        }
    }
}

TEST(FeatureBlockDistanceTest, CapsuleIsTheExactDistanceOutside) {
    for (StructurePrimitive const& s : {capsule(0.0, 0.0, 1500.0, 500.0, 1000.0),
                                        capsule(100.0, 200.0, 1500.0, 600.0, 1200.0, 0.8, 1.1)}) {
        StructureAxes const ax = structureAxes(s);
        Vec3d const c{s.center_x_mm, s.center_y_mm, s.center_z_mm};
        Vec3d const axis = toD(ax.z);
        for (double const d : {1.0, 300.0, 4000.0}) {
            // Off the side of the segment, along local x and y.
            for (double const t : {-0.9, 0.0, 0.5}) {
                Vec3d const on_axis = c + scale(axis, t * s.half_z_mm);
                EXPECT_NEAR(featureBlockDistanceMm(s, on_axis + scale(toD(ax.x), s.radius_mm + d)),
                            d, d * 1e-9);
                EXPECT_NEAR(featureBlockDistanceMm(s, on_axis - scale(toD(ax.y), s.radius_mm + d)),
                            d, d * 1e-9);
            }
            // Beyond each end cap, along the axis.
            EXPECT_NEAR(featureBlockDistanceMm(s, c + scale(axis, s.half_z_mm + s.radius_mm + d)),
                        d, d * 1e-9);
            EXPECT_NEAR(featureBlockDistanceMm(s, c - scale(axis, s.half_z_mm + s.radius_mm + d)),
                        d, d * 1e-9);
        }
    }
}

// --- maps of features --------------------------------------------------------------------------

StructureStyle stoneStyle(float r = 0.5f, float g = 0.48f, float b = 0.45f) {
    StructureStyle style;
    style.fill_color = LayerRgba{r, g, b, 1.0f};
    style.grid_color = LayerRgba{0.3f, 0.3f, 0.3f, 0.9f};
    style.outline_color = LayerRgba{0.1f, 0.1f, 0.1f, 0.8f};
    return style;
}

// Appends `blocks` to `map` as one feature of `look` and `seed`.
void addFeature(GameMap* map, FeatureLook look, std::vector<StructurePrimitive> blocks,
                std::uint32_t seed = 1, StructureStyle const& style = stoneStyle()) {
    MapFeature f;
    f.look = look;
    f.first_structure = static_cast<std::uint32_t>(map->structures.size());
    f.structure_count = static_cast<std::uint32_t>(blocks.size());
    f.seed = seed;
    for (StructurePrimitive b : blocks) {
        b.surface = StructureSurface::k_unstructured;
        b.style = style;
        map->structures.push_back(b);
    }
    map->features.push_back(f);
}

std::vector<StructurePrimitive> capsuleRock() {
    return {capsule(0.0, 0.0, 2000.0, 1500.0, 1000.0)};
}

std::vector<StructurePrimitive> tiltedCapsuleRock() {
    return {capsule(0.0, 0.0, 800.0, 1000.0, 2500.0, std::numbers::pi / 2, 0.5)};
}

std::vector<StructurePrimitive> trilithon() {
    return {box(1300.0, 0.0, 1600.0, 500.0, 350.0, 1600.0),
            box(-1300.0, 0.0, 1600.0, 500.0, 350.0, 1600.0),
            box(0.0, 0.0, 3500.0, 1900.0, 400.0, 300.0)};
}

// A cliff along four points: one yawed box per segment, overlapping at the joints.
std::vector<StructurePrimitive> fourPointCliff() {
    std::array<std::array<double, 2>, 4> const pts{
        {{0, 0}, {4000, 3000}, {6000, 7000}, {10000, 9000}}};
    std::vector<StructurePrimitive> blocks;
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        double const dx = pts[i + 1][0] - pts[i][0];
        double const dy = pts[i + 1][1] - pts[i][1];
        double const half_len = std::hypot(dx, dy) / 2 + 800.0;
        blocks.push_back(box((pts[i][0] + pts[i + 1][0]) / 2, (pts[i][1] + pts[i + 1][1]) / 2,
                             2000.0, half_len, 1200.0, 2000.0, std::atan2(dy, dx)));
    }
    return blocks;
}

struct NamedFeature {
    std::string name;
    FeatureLook look;
    std::vector<StructurePrimitive> blocks;
};

std::vector<NamedFeature> rockGardenShapes() {
    return {{"capsule rock", FeatureLook::k_rock, capsuleRock()},
            {"tilted capsule rock", FeatureLook::k_rock, tiltedCapsuleRock()},
            {"trilithon", FeatureLook::k_rock, trilithon()},
            {"four-point cliff", FeatureLook::k_cliff, fourPointCliff()},
            {"dome", FeatureLook::k_rock, {capsule(0.0, 0.0, -2500.0, 4000.0, 0.0)}}};
}

GameMap singleFeatureMap(FeatureLook look, std::vector<StructurePrimitive> const& blocks,
                         std::uint32_t seed = 1) {
    GameMap map;
    addFeature(&map, look, blocks, seed);
    return map;
}

// The vertex indices a batch draws, each once.
std::vector<std::uint32_t> batchVertices(StructureMesh const& mesh, StructureBatch const& b) {
    std::map<std::uint32_t, bool> seen;
    for (std::uint32_t i = b.first_index; i < b.first_index + b.index_count; ++i) {
        seen[mesh.indices[i]] = true;
    }
    std::vector<std::uint32_t> out;
    for (auto const& [v, unused] : seen) {
        out.push_back(v);
    }
    return out;
}

using Key = std::tuple<float, float, float>;
Key key(StructureVertex const& v) { return {v.position[0], v.position[1], v.position[2]}; }

// Edges (by position) used by other than exactly two of the batch's triangles.
int openEdges(StructureMesh const& mesh, StructureBatch const& b, int* total_edges) {
    std::map<std::pair<Key, Key>, int> uses;
    for (std::uint32_t t = b.first_index; t < b.first_index + b.index_count; t += 3) {
        for (int e = 0; e < 3; ++e) {
            Key a = key(mesh.vertices[mesh.indices[t + e]]);
            Key c = key(mesh.vertices[mesh.indices[t + ((e + 1) % 3)]]);
            if (c < a) {
                std::swap(a, c);
            }
            ++uses[{a, c}];
        }
    }
    int open = 0;
    for (auto const& [edge, n] : uses) {
        open += (n == 2) ? 0 : 1;
    }
    *total_edges = static_cast<int>(uses.size());
    return open;
}

// Bound slack for a vertex stored as float at map coordinates.
constexpr double k_float_slack_mm = 1e-2;

void expectWeatheredSolid(GameMap const& map, StructureMesh const& mesh, std::size_t feature,
                          StructureBatch const& b, std::string const& name) {
    MapFeature const& f = map.features[feature];
    ASSERT_GT(b.index_count, 0u) << name;
    EXPECT_EQ(b.index_count % 3, 0u) << name;
    for (std::uint32_t const vi : batchVertices(mesh, b)) {
        StructureVertex const& v = mesh.vertices[vi];
        double const d = featureCollisionDistanceMm(map, f, toD(v.position));
        ASSERT_LE(std::abs(d), featureMeshBoundMm(featureCellMm(map, f)) + k_float_slack_mm)
            << name;
        ASSERT_NEAR(length(toD(v.normal)), 1.0, 1e-4) << name;
        for (int i = 0; i < 3; ++i) {
            ASSERT_EQ(v.local_position[i], v.position[i]) << name;
        }
    }
    int edges = 0;
    int const open = openEdges(mesh, b, &edges);
    // ISSUE 26-11-02-16: ambiguous surface-nets faces can open a mesh; counted and printed, and
    // held to a small share of the edges.
    std::printf("%s: %d of %d edges not in exactly two triangles\n", name.c_str(), open, edges);
    EXPECT_LE(open * 100, edges) << name;
}

// --- featureCollisionDistanceMm ----------------------------------------------------------------

TEST(FeatureCollisionDistanceTest, IsTheMinimumOverTheBlocks) {
    GameMap const map = singleFeatureMap(FeatureLook::k_rock, trilithon());
    MapFeature const& f = map.features[0];
    std::mt19937 rng(3);
    SampleBox const box{{-5000, -3000, -1000}, {5000, 3000, 5000}};
    for (int i = 0; i < 2000; ++i) {
        Vec3d const p = sample(rng, box);
        double expected = featureBlockDistanceMm(map.structures[0], p);
        for (std::size_t s = 1; s < map.structures.size(); ++s) {
            expected = std::min(expected, featureBlockDistanceMm(map.structures[s], p));
        }
        ASSERT_EQ(featureCollisionDistanceMm(map, f, p), expected);
    }
}

TEST(FeatureCollisionDistanceTest, APointInsideOneBlockOfTwoIsNegative) {
    GameMap map;
    addFeature(&map, FeatureLook::k_rock,
               {box(0, 0, 500, 500, 500, 500), box(5000, 0, 500, 500, 500, 500)});
    EXPECT_LT(featureCollisionDistanceMm(map, map.features[0], Vec3d{5100, 50, 400}), 0.0);
    EXPECT_LT(featureCollisionDistanceMm(map, map.features[0], Vec3d{-100, 50, 400}), 0.0);
    EXPECT_GT(featureCollisionDistanceMm(map, map.features[0], Vec3d{2500, 0, 500}), 0.0);
}

TEST(FeatureCollisionDistanceTest, IsOneLipschitzOverARocksGridBox) {
    GameMap const map = singleFeatureMap(FeatureLook::k_rock, trilithon());
    double const grow =
        (2 * featureCellMm(map, map.features[0])) + k_feature_relief_mm + k_feature_blend_mm;
    Vec3d lo{1e18, 1e18, 1e18};
    Vec3d hi{-1e18, -1e18, -1e18};
    for (StructurePrimitive const& s : map.structures) {
        StructureBounds const b = structureBounds(s);
        lo = {std::min(lo.x, b.min_mm.x), std::min(lo.y, b.min_mm.y), std::min(lo.z, b.min_mm.z)};
        hi = {std::max(hi.x, b.max_mm.x), std::max(hi.y, b.max_mm.y), std::max(hi.z, b.max_mm.z)};
    }
    SampleBox const box{lo - Vec3d{grow, grow, grow}, hi + Vec3d{grow, grow, grow}};
    std::mt19937 rng(5);
    for (int i = 0; i < 20000; ++i) {
        Vec3d const p = sample(rng, box);
        Vec3d const q = (i % 2 == 0) ? sample(rng, box) : p + Vec3d{30.0, -20.0, 45.0};
        double const df = std::abs(featureCollisionDistanceMm(map, map.features[0], p) -
                                   featureCollisionDistanceMm(map, map.features[0], q));
        ASSERT_LE(df, length(p - q) + 1e-9);
    }
}

// --- appendFeatureMeshes: rocks and cliffs -----------------------------------------------------

TEST(AppendFeatureMeshesTest, RockGardenShapesAreBoundedClosedSolids) {
    for (NamedFeature const& nf : rockGardenShapes()) {
        GameMap const map = singleFeatureMap(nf.look, nf.blocks);
        StructureMesh mesh;
        appendFeatureMeshes(map, &mesh);
        ASSERT_EQ(mesh.batches.size(), 1u) << nf.name;
        expectWeatheredSolid(map, mesh, 0, mesh.batches[0], nf.name);
    }
}

TEST(AppendFeatureMeshesTest, ChangingTheSeedChangesTheVerticesAndKeepsTheBound) {
    GameMap const a = singleFeatureMap(FeatureLook::k_rock, capsuleRock(), 1);
    GameMap const b = singleFeatureMap(FeatureLook::k_rock, capsuleRock(), 2);
    StructureMesh ma;
    StructureMesh mb;
    appendFeatureMeshes(a, &ma);
    appendFeatureMeshes(b, &mb);
    ASSERT_EQ(mb.batches.size(), 1u);
    expectWeatheredSolid(b, mb, 0, mb.batches[0], "reseeded rock");
    bool differ = ma.vertices.size() != mb.vertices.size();
    for (std::size_t i = 0; !differ && i < ma.vertices.size(); ++i) {
        differ = ma.vertices[i].position != mb.vertices[i].position;
    }
    EXPECT_TRUE(differ);
}

TEST(AppendFeatureMeshesTest, AMapWithoutFeaturesAppendsNothing) {
    GameMap map;
    map.structures.push_back(box(0, 0, 500, 500, 500, 500));
    StructureMesh mesh = buildStructureMesh(map);
    std::size_t const v = mesh.vertices.size();
    std::size_t const i = mesh.indices.size();
    std::size_t const b = mesh.batches.size();
    appendFeatureMeshes(map, &mesh);
    EXPECT_EQ(mesh.vertices.size(), v);
    EXPECT_EQ(mesh.indices.size(), i);
    EXPECT_EQ(mesh.batches.size(), b);
}

// --- appendFeatureMeshes: batches --------------------------------------------------------------

TEST(AppendFeatureMeshesTest, AppendsOneBatchPerFeatureInOrderAfterTheExistingOnes) {
    GameMap map;
    map.structures.push_back(box(-20000, 0, 500, 500, 500, 500));
    map.structures.back().style = stoneStyle(0.9f, 0.1f, 0.1f);
    addFeature(&map, FeatureLook::k_rock, capsuleRock(), 1, stoneStyle(0.5f, 0.5f, 0.4f));
    addFeature(&map, FeatureLook::k_cliff, {box(10000, 0, 1000, 1500, 800, 1000)}, 2,
               stoneStyle(0.4f, 0.3f, 0.2f));
    addFeature(&map, FeatureLook::k_crystal, {capsule(-9000, 5000, 1500, 400, 1500, 0.6)}, 3,
               stoneStyle(0.3f, 0.8f, 1.0f));

    StructureMesh mesh = buildStructureMesh(map);
    std::vector<StructureBatch> const before = mesh.batches;
    std::vector<std::uint32_t> const indices_before = mesh.indices;
    std::size_t const vertices_before = mesh.vertices.size();
    appendFeatureMeshes(map, &mesh);

    ASSERT_EQ(mesh.batches.size(), before.size() + map.features.size());
    for (std::size_t i = 0; i < before.size(); ++i) {
        EXPECT_EQ(mesh.batches[i].first_index, before[i].first_index);
        EXPECT_EQ(mesh.batches[i].index_count, before[i].index_count);
        EXPECT_EQ(mesh.batches[i].style, before[i].style);
        EXPECT_EQ(mesh.batches[i].feature, before[i].feature);
    }
    for (std::size_t i = 0; i < indices_before.size(); ++i) {
        ASSERT_EQ(mesh.indices[i], indices_before[i]);
    }
    std::uint32_t next = static_cast<std::uint32_t>(indices_before.size());
    for (std::size_t k = 0; k < map.features.size(); ++k) {
        StructureBatch const& b = mesh.batches[before.size() + k];
        MapFeature const& f = map.features[k];
        EXPECT_EQ(b.first_index, next) << k;
        next = b.first_index + b.index_count;
        EXPECT_TRUE(b.feature) << k;
        EXPECT_EQ(b.look, static_cast<std::uint8_t>(f.look)) << k;
        float const emissive =
            f.look == FeatureLook::k_crystal ? render::glowPeak(render::GlowLevel::k_bright) : 0.0f;
        EXPECT_EQ(b.emissive, emissive) << k;
        StructureStyle expected = map.structures[f.first_structure].style;
        expected.grid_color.a = 0.0f;
        expected.outline_color.a = 0.0f;
        EXPECT_EQ(b.style, expected) << k;
        for (std::uint32_t i = b.first_index; i < b.first_index + b.index_count; ++i) {
            ASSERT_GE(mesh.indices[i], vertices_before) << k;
            ASSERT_LT(mesh.indices[i], mesh.vertices.size()) << k;
        }
    }
    EXPECT_EQ(next, mesh.indices.size());
}

// --- appendFeatureMeshes: crystals -------------------------------------------------------------

TEST(AppendFeatureMeshesTest, ACapsuleCrystalIsAFacetedPrismInsideItsCapsule) {
    for (StructurePrimitive const& c : {capsule(0, 0, 1500, 400, 1500),
                                        capsule(34214.85, 4721.49, 6750, 400, 1500, 1.05, -3.04)}) {
        GameMap const map = singleFeatureMap(FeatureLook::k_crystal, {c}, 77);
        StructureMesh mesh;
        appendFeatureMeshes(map, &mesh);
        ASSERT_EQ(mesh.batches.size(), 1u);
        StructureBatch const& b = mesh.batches[0];
        EXPECT_EQ(b.index_count, (6u * 6u) + (12u * 3u));

        StructureAxes const ax = structureAxes(c);
        Vec3d const centre{c.center_x_mm, c.center_y_mm, c.center_z_mm};
        Vec3d const axis = toD(ax.z);
        for (std::uint32_t const vi : batchVertices(mesh, b)) {
            StructureVertex const& v = mesh.vertices[vi];
            EXPECT_LE(featureCollisionDistanceMm(map, map.features[0], toD(v.position)), 0.0);
        }
        int sides = 0;
        int tips = 0;
        for (std::uint32_t t = b.first_index; t < b.first_index + b.index_count; t += 3) {
            StructureVertex const& v0 = mesh.vertices[mesh.indices[t]];
            StructureVertex const& v1 = mesh.vertices[mesh.indices[t + 1]];
            StructureVertex const& v2 = mesh.vertices[mesh.indices[t + 2]];
            Vec3d const p0 = toD(v0.position);
            Vec3d const p1 = toD(v1.position);
            Vec3d const p2 = toD(v2.position);
            Vec3d const n = toD(v0.normal);
            EXPECT_NEAR(length(n), 1.0, 1e-4);
            // Flat: one normal on the face's vertices; counter-clockwise from outside.
            EXPECT_EQ(v0.normal, v1.normal);
            EXPECT_EQ(v0.normal, v2.normal);
            EXPECT_GT(dot(cross(p1 - p0, p2 - p0), n), 0.0);
            Vec3d const mid = scale(p0 + p1 + p2, 1.0 / 3.0) - centre;
            double const along = dot(mid, axis);
            if (std::abs(along) < c.half_z_mm - 1.0) {
                ++sides;
                Vec3d const radial = mid - scale(axis, along);
                EXPECT_GT(dot(n, radial), 0.0);
                EXPECT_NEAR(dot(n, axis), 0.0, 1e-4);
            } else {
                ++tips;
                EXPECT_GT(dot(n, axis) * along, 0.0);
            }
        }
        EXPECT_EQ(sides, 12);
        EXPECT_EQ(tips, 12);
    }
}

// --- buildStructureMesh with a feature ---------------------------------------------------------

TEST(BuildStructureMeshFeatureTest, FeatureBlocksEmitNoGeometryAndLeaveTheStructureAlone) {
    GameMap plain;
    plain.structures.push_back(box(0, 0, 500, 1000, 800, 500, 0.2));
    GameMap with = plain;
    addFeature(&with, FeatureLook::k_rock, trilithon());
    for (StructurePrimitive& s : with.structures) {
        if (s.surface == StructureSurface::k_unstructured) {
            s.center_x_mm += 20000.0;
        }
    }

    StructureMesh const a = buildStructureMesh(plain);
    StructureMesh const b = buildStructureMesh(with);
    ASSERT_EQ(b.batches.size(), with.structures.size());
    for (std::size_t i = 1; i < b.batches.size(); ++i) {
        EXPECT_EQ(b.batches[i].index_count, 0u) << i;
    }
    ASSERT_EQ(a.batches.size(), 1u);
    EXPECT_EQ(b.batches[0].first_index, a.batches[0].first_index);
    ASSERT_EQ(b.batches[0].index_count, a.batches[0].index_count);
    EXPECT_EQ(b.batches[0].style, a.batches[0].style);
    for (std::uint32_t i = 0; i < a.batches[0].index_count; ++i) {
        StructureVertex const& va = a.vertices[a.indices[a.batches[0].first_index + i]];
        StructureVertex const& vb = b.vertices[b.indices[b.batches[0].first_index + i]];
        ASSERT_EQ(va.position, vb.position) << i;
        ASSERT_EQ(va.normal, vb.normal) << i;
    }
}

// --- appendFeatureMeshes: seated blocks --------------------------------------------------------

// Mean and extremes of (vertex z - bottom_z) over the batch's vertices inside a footprint
// rectangle |x - cx| < hx, |y| < hy and below z_max.
struct BottomStats {
    int count = 0;
    double min = 1e18;
    double max = -1e18;
    double mean = 0.0;
};

BottomStats bottomStats(StructureMesh const& mesh, StructureBatch const& b, double cx, double hx,
                        double hy, double bottom_z, double z_max) {
    BottomStats s;
    double sum = 0.0;
    for (std::uint32_t const vi : batchVertices(mesh, b)) {
        auto const& p = mesh.vertices[vi].position;
        if (std::abs(p[0] - cx) < hx && std::abs(p[1]) < hy && p[2] < z_max) {
            double const dz = p[2] - bottom_z;
            ++s.count;
            sum += dz;
            s.min = std::min(s.min, dz);
            s.max = std::max(s.max, dz);
        }
    }
    s.mean = s.count > 0 ? sum / s.count : 0.0;
    return s;
}

TEST(AppendFeatureMeshesTest, ASeatedBlocksBottomIsFlatBelowTheGroundAndARaisedOneIsNot) {
    // Trilithon: two upright posts with their bottoms at the feature's lowest point (seated) and
    // a lintel resting on them (raised).
    GameMap const map = singleFeatureMap(FeatureLook::k_rock, trilithon());
    StructureMesh mesh;
    appendFeatureMeshes(map, &mesh);
    ASSERT_EQ(mesh.batches.size(), 1u);
    StructureBatch const& b = mesh.batches[0];
    double const cell = featureCellMm(map, map.features[0]);
    double const seat_depth = featureSeatDepthMm(cell);
    double const inset = cell;
    double const slack = cell / 2;
    for (StructurePrimitive const& post : {map.structures[0], map.structures[1]}) {
        double const bottom = post.center_z_mm - post.half_z_mm;
        BottomStats const s = bottomStats(mesh, b, post.center_x_mm, post.half_x_mm - inset,
                                          post.half_y_mm - inset, bottom, post.center_z_mm);
        ASSERT_GT(s.count, 0);
        // Drawn flat featureSeatDepthMm(cell) under the collision bottom, unmoved by relief: the
        // vertices sit within half a cell of that plane, all below the collision bottom.
        EXPECT_GE(s.min, -seat_depth - slack) << post.center_x_mm;
        EXPECT_LE(s.max, -seat_depth + slack) << post.center_x_mm;
        EXPECT_LT(s.max, 0.0) << post.center_x_mm;
    }
    StructurePrimitive const& lintel = map.structures[2];
    double const lintel_bottom = lintel.center_z_mm - lintel.half_z_mm;
    // Between the posts, away from the blends.
    double const gap_half = map.structures[0].center_x_mm - map.structures[0].half_x_mm;
    BottomStats const s = bottomStats(mesh, b, 0.0, gap_half - inset, lintel.half_y_mm - inset,
                                      lintel_bottom, lintel.center_z_mm);
    ASSERT_GT(s.count, 0);
    // Not seated: no seat-depth drop, only the rounded, relieved surface near the bottom.
    EXPECT_GT(s.mean, -seat_depth / 2);
    EXPECT_GE(s.min, -featureMeshBoundMm(cell) - k_float_slack_mm);
}

TEST(AppendFeatureMeshesTest, AFlyingBlockHigherThanACellAboveTheLowestIsNotSeated) {
    // Two boxes; the second's bottom is far above the first's, so only the first is seated.
    GameMap map;
    addFeature(&map, FeatureLook::k_rock,
               {box(0, 0, 1000, 1000, 1000, 1000), box(5000, 0, 3000, 1000, 1000, 1000)});
    StructureMesh mesh;
    appendFeatureMeshes(map, &mesh);
    ASSERT_EQ(mesh.batches.size(), 1u);
    double const cell = featureCellMm(map, map.features[0]);
    double const seat_depth = featureSeatDepthMm(cell);
    double const inset = 2 * cell;
    BottomStats const low =
        bottomStats(mesh, mesh.batches[0], 0.0, 1000 - inset, 1000 - inset, 0.0, 1000.0);
    BottomStats const high =
        bottomStats(mesh, mesh.batches[0], 5000.0, 1000 - inset, 1000 - inset, 2000.0, 3000.0);
    ASSERT_GT(low.count, 0);
    ASSERT_GT(high.count, 0);
    EXPECT_LT(low.max, 0.0);
    EXPECT_LT(low.mean, -seat_depth / 2);
    EXPECT_GT(high.mean, -seat_depth / 2);
}

// One large rock: a box 120 x 80 x 60 m standing on its lowest face, far above the cell budget.
GameMap largeRockMap() {
    return singleFeatureMap(FeatureLook::k_rock, {box(0, 0, 30000, 60000, 40000, 30000)});
}

TEST(AppendFeatureMeshesTest, ALargeRockStaysWithinTheTriangleBudgetAndItsCellsBound) {
    GameMap const map = largeRockMap();
    double const cell = featureCellMm(map, map.features[0]);
    ASSERT_GT(cell, k_feature_cell_mm);
    StructureMesh mesh;
    appendFeatureMeshes(map, &mesh);
    ASSERT_EQ(mesh.batches.size(), 1u);
    StructureBatch const& b = mesh.batches[0];
    EXPECT_LE(b.index_count / 3, 2 * k_feature_cell_budget);
    expectWeatheredSolid(map, mesh, 0, b, "large rock");
}

TEST(AppendFeatureMeshesTest, ALargeSeatedRocksBottomLiesTheSeatDepthOfItsCellBelow) {
    GameMap const map = largeRockMap();
    StructurePrimitive const& rock = map.structures[0];
    double const cell = featureCellMm(map, map.features[0]);
    double const seat_depth = featureSeatDepthMm(cell);
    StructureMesh mesh;
    appendFeatureMeshes(map, &mesh);
    ASSERT_EQ(mesh.batches.size(), 1u);
    double const bottom = rock.center_z_mm - rock.half_z_mm;
    BottomStats const s =
        bottomStats(mesh, mesh.batches[0], rock.center_x_mm, rock.half_x_mm - cell,
                    rock.half_y_mm - cell, bottom, rock.center_z_mm);
    ASSERT_GT(s.count, 0);
    EXPECT_GE(s.min, -seat_depth - (cell / 2));
    EXPECT_LE(s.max, -seat_depth + (cell / 2));
    EXPECT_LT(s.max, 0.0);
}

// --- featureCellMm -----------------------------------------------------------------------------

// The A_f of featureCellMm's Doxygen: the summed surface area of the blocks' structureBounds.
double boundsAreaMm2(std::vector<StructurePrimitive> const& blocks) {
    double area = 0.0;
    for (StructurePrimitive const& s : blocks) {
        StructureBounds const b = structureBounds(s);
        double const dx = b.max_mm.x - b.min_mm.x;
        double const dy = b.max_mm.y - b.min_mm.y;
        double const dz = b.max_mm.z - b.min_mm.z;
        area += 2 * ((dx * dy) + (dy * dz) + (dx * dz));
    }
    return area;
}

StructurePrimitive cube(double side_mm) {
    double const h = side_mm / 2;
    return box(0, 0, h, h, h, h);
}

double cubeCellMm(double side_mm) {
    GameMap const map = singleFeatureMap(FeatureLook::k_rock, {cube(side_mm)});
    return featureCellMm(map, map.features[0]);
}

TEST(FeatureCellTest, ACubeUnderTheBudgetGetsTheFinestCell) {
    ASSERT_LT(boundsAreaMm2({cube(8600.0)}),
              k_feature_cell_budget * k_feature_cell_mm * k_feature_cell_mm);
    EXPECT_EQ(cubeCellMm(8600.0), k_feature_cell_mm);
}

TEST(FeatureCellTest, ACubeJustOverTheBudgetGetsACoarserCell) {
    double const area = boundsAreaMm2({cube(8700.0)});
    ASSERT_GT(area, k_feature_cell_budget * k_feature_cell_mm * k_feature_cell_mm);
    double const cell = cubeCellMm(8700.0);
    EXPECT_GT(cell, k_feature_cell_mm);
    EXPECT_NEAR(cell, std::sqrt(area / k_feature_cell_budget), 1e-6 * cell);
}

TEST(FeatureCellTest, AHundredMetreCubeGetsTheSquareRootOfItsAreaOverTheBudget) {
    double const expected = std::sqrt(boundsAreaMm2({cube(100000.0)}) / k_feature_cell_budget);
    EXPECT_NEAR(cubeCellMm(100000.0), expected, 1e-6 * expected);
}

TEST(FeatureCellTest, AddingABlockNeverLowersIt) {
    std::vector<StructurePrimitive> blocks;
    double previous = 0.0;
    for (StructurePrimitive const& s :
         {box(0, 0, 500, 500, 500, 500), box(0, 0, 4000, 4000, 4000, 4000),
          box(20000, 0, 2000, 2000, 2000, 2000), box(0, 30000, 10000, 10000, 10000, 10000),
          sphere()}) {
        blocks.push_back(s);
        GameMap const map = singleFeatureMap(FeatureLook::k_rock, blocks);
        double const cell = featureCellMm(map, map.features[0]);
        EXPECT_GE(cell, previous) << blocks.size();
        EXPECT_GE(cell, k_feature_cell_mm) << blocks.size();
        previous = cell;
    }
    EXPECT_GT(previous, k_feature_cell_mm);
}

TEST(FeatureCellTest, ATiltedBoxGetsTheAreaOfItsBoundsAtLeastTheUntiltedOnes) {
    StructurePrimitive const flat = box(0, 0, 10000, 12000, 8000, 10000);
    StructurePrimitive tilted = flat;
    tilted.yaw_rad = 0.5;
    tilted.pitch_rad = 0.4;
    tilted.roll_rad = 0.3;
    GameMap const flat_map = singleFeatureMap(FeatureLook::k_rock, {flat});
    GameMap const tilted_map = singleFeatureMap(FeatureLook::k_rock, {tilted});
    double const flat_cell = featureCellMm(flat_map, flat_map.features[0]);
    double const tilted_cell = featureCellMm(tilted_map, tilted_map.features[0]);
    ASSERT_GT(flat_cell, k_feature_cell_mm);
    EXPECT_GT(tilted_cell, flat_cell);
    double const expected = std::sqrt(boundsAreaMm2({tilted}) / k_feature_cell_budget);
    EXPECT_NEAR(tilted_cell, expected, 1e-6 * expected);
}

TEST(FeatureCellTest, EveryBlockKindCountsItsBoundsArea) {
    std::vector<StructurePrimitive> blocks;
    for (NamedBlock const& nb : everyKind()) {
        StructurePrimitive s = nb.block;
        // Scaled up so the run is over the budget.
        s.half_x_mm *= 10;
        s.half_y_mm *= 10;
        s.half_z_mm *= 10;
        s.radius_mm *= 10;
        s.top_radius_mm *= 10;
        s.top_inset_neg_x_mm *= 10;
        s.top_inset_pos_x_mm *= 10;
        s.top_inset_neg_y_mm *= 10;
        s.top_inset_pos_y_mm *= 10;
        blocks.push_back(s);
    }
    GameMap const map = singleFeatureMap(FeatureLook::k_crystal, blocks);
    double const expected = std::sqrt(boundsAreaMm2(blocks) / k_feature_cell_budget);
    ASSERT_GT(expected, k_feature_cell_mm);
    EXPECT_NEAR(featureCellMm(map, map.features[0]), expected, 1e-6 * expected);
}

TEST(FeatureCellTest, IsDeterministic) {
    GameMap const map = singleFeatureMap(FeatureLook::k_cliff, fourPointCliff());
    EXPECT_EQ(featureCellMm(map, map.features[0]), featureCellMm(map, map.features[0]));
}

// --- featureSeatDepthMm and featureMeshBoundMm -------------------------------------------------

TEST(FeatureSeatDepthTest, AtTheFinestCellItIsTheSeatDepthConstant) {
    EXPECT_EQ(featureSeatDepthMm(k_feature_cell_mm), k_feature_seat_depth_mm);
    EXPECT_EQ(featureSeatDepthMm(150.0), 80.0);
}

TEST(FeatureMeshBoundTest, AtTheFinestCellItIsTheBoundConstant) {
    EXPECT_EQ(featureMeshBoundMm(k_feature_cell_mm), k_feature_mesh_bound_mm);
    EXPECT_EQ(featureMeshBoundMm(150.0), 162.5);
}

TEST(FeatureSeatDepthTest, IsMoreThanHalfACellAndLeavesTheBlendInsideTheBound) {
    for (double const c : {150.0, 151.0, 500.0, 3000.0}) {
        EXPECT_GT(featureSeatDepthMm(c), c / 2) << c;
        EXPECT_NEAR(featureSeatDepthMm(c), (c / 2) + 5.0, 1e-9) << c;
        EXPECT_GT(featureMeshBoundMm(c) - featureSeatDepthMm(c), (25.0 / 64.0) * k_feature_blend_mm)
            << c;
    }
}

TEST(FeatureMeshBoundTest, IsTheCellPlusTwelveAndAHalf) {
    for (double const c : {150.0, 151.0, 500.0, 3000.0}) {
        EXPECT_NEAR(featureMeshBoundMm(c), c + 12.5, 1e-9) << c;
    }
    EXPECT_NEAR(featureMeshBoundMm(500.0), 512.5, 1e-9);
    EXPECT_NEAR(featureMeshBoundMm(3000.0), 3012.5, 1e-9);
}

TEST(FeatureMeshBoundTest, CoversHalfACellBeyondASeatedBottom) {
    for (double const c : {150.0, 151.0, 500.0, 3000.0}) {
        EXPECT_GE(featureMeshBoundMm(c), featureSeatDepthMm(c) + (c / 2)) << c;
    }
}

// --- featureLights -----------------------------------------------------------------------------

TEST(FeatureLightsTest, IntensityIsAboveOne) { EXPECT_GT(k_crystal_light_intensity, 1.0f); }

TEST(FeatureLightsTest, OneLightPerCrystalWithAHueAtTheMeanOfItsBlocks) {
    GameMap map;
    addFeature(&map, FeatureLook::k_rock, capsuleRock(), 1, stoneStyle(0.9f, 0.2f, 0.2f));
    addFeature(&map, FeatureLook::k_cliff, fourPointCliff(), 1, stoneStyle(0.2f, 0.9f, 0.2f));
    StructurePrimitive const tip = capsule(1000, 2000, 1500, 400, 1500, 0.4);
    StructurePrimitive const base = sphere();
    addFeature(&map, FeatureLook::k_crystal, {tip, base}, 5, stoneStyle(0.35f, 0.85f, 0.5f));
    addFeature(&map, FeatureLook::k_crystal, {capsule(-8000, 0, 1500, 400, 1500)}, 6,
               stoneStyle(0.0f, 0.0f, 0.0f));

    std::vector<render::LocalLight> const lights = featureLights(map);
    ASSERT_EQ(lights.size(), 1u);
    render::LocalLight const& l = lights[0];
    EXPECT_NEAR(l.position_mm.x, (tip.center_x_mm + base.center_x_mm) / 2, 1e-9);
    EXPECT_NEAR(l.position_mm.y, (tip.center_y_mm + base.center_y_mm) / 2, 1e-9);
    EXPECT_NEAR(l.position_mm.z, (tip.center_z_mm + base.center_z_mm) / 2, 1e-9);
    EXPECT_EQ(l.radius_mm, k_crystal_light_radius_mm);
    std::optional<std::array<float, 3>> const hue = render::lightHue({0.35f, 0.85f, 0.5f});
    ASSERT_TRUE(hue.has_value());
    for (int i = 0; i < 3; ++i) {
        EXPECT_FLOAT_EQ(l.color[i], (*hue)[i] * k_crystal_light_intensity) << i;
    }
    // Channel ratios of the fill are kept.
    EXPECT_NEAR(l.color[0] / l.color[1], 0.35f / 0.85f, 1e-5);
    EXPECT_NEAR(l.color[2] / l.color[1], 0.5f / 0.85f, 1e-5);
}

TEST(FeatureLightsTest, RocksCliffsAndNoFeaturesGiveNone) {
    GameMap map;
    EXPECT_TRUE(featureLights(map).empty());
    addFeature(&map, FeatureLook::k_rock, capsuleRock());
    addFeature(&map, FeatureLook::k_cliff, fourPointCliff());
    EXPECT_TRUE(featureLights(map).empty());
}

TEST(FeatureMeshTest, FeatureVerticesCarryTheFlatNormalAsTheirSmoothNormal) {
    StructureMesh mesh;
    appendFeatureMeshes(singleFeatureMap(FeatureLook::k_rock, trilithon()), &mesh);
    ASSERT_FALSE(mesh.vertices.empty());
    for (StructureVertex const& v : mesh.vertices) {
        EXPECT_EQ(v.smooth_normal, v.normal);
    }
}

}  // namespace
}  // namespace unbound::render3d
