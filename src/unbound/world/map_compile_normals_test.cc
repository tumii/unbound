/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_primitive.hpp"

// bakeMap's normal rule ("Normals" in its Doxygen): the plain slope rule everywhere, and on a map
// with a bounded pair no slope taken across a footprint's border.
namespace unbound {
namespace {

// --- fixtures ----------------------------------------------------------------

constexpr std::uint32_t k_n = 21;
constexpr double k_cell_mm = 1000.0;

using Heights = std::function<double(std::uint32_t, std::uint32_t)>;  // (ix, iy) -> mm

LayerImage imageOf(Heights const& h, std::uint32_t n = k_n) {
    LayerImage image;
    image.width = n;
    image.height = n;
    image.samples.resize(static_cast<std::size_t>(n) * n);
    for (std::uint32_t iy = 0; iy < n; ++iy) {
        for (std::uint32_t ix = 0; ix < n; ++ix) {
            image.samples[static_cast<std::size_t>(iy) * n + ix] =
                static_cast<std::uint16_t>(h(ix, iy));
        }
    }
    return image;
}

ManifestSpec specWithLayers(std::size_t count) {
    ManifestSpec spec;
    spec.cell_size_mm = k_cell_mm;
    for (std::size_t i = 0; i < count; ++i) {
        LayerSource src;
        src.heightmap_path = "layer.png";
        spec.layers.push_back(src);
    }
    spec.spawn_layer = 0;
    spec.overview_layer = static_cast<std::uint32_t>(count - 1);
    return spec;
}

void addRegion(ManifestSpec* spec, Region const& r) {
    spec->regions.push_back(r);
    spec->region_placements.push_back(RegionPlacement{});
}

Region footprintBase(std::uint32_t base_layer) {
    Region r;
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = base_layer;
    return r;
}

// An axis-aligned rectangle polygon footprint, corners in mm.
void addRectangle(ManifestSpec* spec, double x0, double y0, double x1, double y1,
                  std::uint32_t base_layer = 1) {
    Region r = footprintBase(base_layer);
    r.shape = RegionShape::k_polygon;
    r.first_point = static_cast<std::uint32_t>(spec->region_points.size());
    r.point_count = 4;
    spec->region_points.push_back({x0, y0});
    spec->region_points.push_back({x1, y0});
    spec->region_points.push_back({x1, y1});
    spec->region_points.push_back({x0, y1});
    addRegion(spec, r);
}

void addCircle(ManifestSpec* spec, double cx, double cy, double radius,
               std::uint32_t base_layer = 1) {
    Region r = footprintBase(base_layer);
    r.shape = RegionShape::k_circle;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius;
    addRegion(spec, r);
}

void addWall(ManifestSpec* spec, double ax, double ay, double bx, double by, double half_width,
             std::uint32_t base_layer = 1) {
    Region r = footprintBase(base_layer);
    r.shape = RegionShape::k_wall;
    r.ax_mm = ax;
    r.ay_mm = ay;
    r.bx_mm = bx;
    r.by_mm = by;
    r.half_width_mm = half_width;
    addRegion(spec, r);
}

// Uneven heights (mm) so every one-sided slope differs from the central one.
double bumpy(std::uint32_t ix, std::uint32_t iy, double base, int a, int b) {
    return base + 90.0 * ix + 40.0 * iy + 23.0 * ((ix * a + iy * b) % 7);
}

double sampleXmm(GameMap const& map, std::uint32_t ix) {
    MapLayer const& l = map.layers[0];
    return ix * map.cell_size_m * 1000.0 - (l.grid_width - 1) * map.cell_size_m * 1000.0 / 2.0;
}
double sampleYmm(GameMap const& map, std::uint32_t iy) {
    MapLayer const& l = map.layers[0];
    return iy * map.cell_size_m * 1000.0 - (l.grid_height - 1) * map.cell_size_m * 1000.0 / 2.0;
}

// The lattice index of a coordinate in mm on the k_n grid.
std::uint32_t idx(double mm) {
    return static_cast<std::uint32_t>(std::lround(mm / k_cell_mm + (k_n - 1) / 2.0));
}

// --- the rule, computed from the baked heights ---------------------------------

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 1.0;
};

Vec3 normalFromSlopes(double sx, double sy) {
    double const len = std::sqrt(sx * sx + sy * sy + 1.0);
    return {-sx / len, -sy / len, 1.0 / len};
}

double slope(std::optional<double> lo, double h, std::optional<double> hi, double cell) {
    if (lo && hi) {
        return (*hi - *lo) / (2.0 * cell);
    }
    if (hi) {
        return (*hi - h) / cell;
    }
    if (lo) {
        return (h - *lo) / cell;
    }
    return 0.0;
}

double heightMm(GameMap const& map, std::size_t layer, std::uint32_t ix, std::uint32_t iy) {
    MapLayer const& l = map.layers[layer];
    return static_cast<double>(l.heights_m[static_cast<std::size_t>(iy) * l.grid_width + ix]) *
           1000.0;
}

Vec3 bakedNormal(GameMap const& map, std::size_t layer, std::uint32_t ix, std::uint32_t iy) {
    MapLayer const& l = map.layers[layer];
    std::size_t const i = (static_cast<std::size_t>(iy) * l.grid_width + ix) * 3;
    return {l.normals_xyz_m[i], l.normals_xyz_m[i + 1], l.normals_xyz_m[i + 2]};
}

// The ceiling layer of the bounded pair `layer` belongs to, or -1.
int pairCeiling(GameMap const& map, std::size_t layer) {
    if (layer % 2 == 1 && map.layers[layer].pair_bounded) {
        return static_cast<int>(layer);
    }
    if (layer > 0 && layer % 2 == 0 && map.layers[layer - 1].pair_bounded) {
        return static_cast<int>(layer - 1);
    }
    return -1;
}

bool hasBoundedPair(GameMap const& map) {
    for (MapLayer const& l : map.layers) {
        if (l.pair_bounded) {
            return true;
        }
    }
    return false;
}

bool isVoidZSpan(Region const& r) {
    return r.sign == RegionSign::k_void && r.extent == RegionExtent::k_z_span;
}

// The span-cut rule: the half-cell point (x, y) at the mean height lies in or on a void k_z_span
// region's plan shape, strictly above its bottom plus the slack and strictly below its top.
bool spanCuts(GameMap const& map, double x, double y, double height) {
    for (Region const& r : map.regions) {
        if (!isVoidZSpan(r) || !pointInOrOnPlanShape(map, planShapeOf(r), x, y)) {
            continue;
        }
        if (r.z_min_mm + k_span_cut_slack_mm < height && height < r.z_max_mm) {
            return true;
        }
    }
    return false;
}

// bakeMap's Doxygen, rule by rule. `plain_only` forces the first paragraph alone.
// `all_footprints` makes a pair layer test every bounded pair's footprints (the wrong reading).
// The span-cut rule applies to every sample unless `plain_only`; a sample its pair does not use
// takes it over all its on-grid neighbours.
Vec3 expectedNormal(GameMap const& map, std::size_t layer, std::uint32_t ix, std::uint32_t iy,
                    bool plain_only = false, bool all_footprints = false) {
    MapLayer const& l = map.layers[layer];
    double const cell = map.cell_size_m * 1000.0;
    double const h = heightMm(map, layer, ix, iy);
    if (std::isnan(h)) {
        return {0.0, 0.0, 1.0};
    }
    int const ceiling = pairCeiling(map, layer);
    bool extra = !plain_only && hasBoundedPair(map);
    if (extra && ceiling >= 0 && !pairSampleInUse(map, static_cast<std::size_t>(ceiling), ix, iy)) {
        extra = false;
    }
    auto const at = [&](std::int64_t jx, std::int64_t jy) -> std::optional<double> {
        if (jx < 0 || jy < 0 || jx >= l.grid_width || jy >= l.grid_height) {
            return std::nullopt;
        }
        auto const ux = static_cast<std::uint32_t>(jx);
        auto const uy = static_cast<std::uint32_t>(jy);
        double const v = heightMm(map, layer, ux, uy);
        if (std::isnan(v)) {
            return std::nullopt;
        }
        if (extra && ceiling >= 0 &&
            !pairSampleInUse(map, static_cast<std::size_t>(ceiling), ux, uy)) {
            return std::nullopt;
        }
        return v;
    };
    auto const inside = [&](double x, double y) {
        for (Region const& r : map.regions) {
            if (!isBoundedPairFootprint(map, r)) {
                continue;
            }
            if (!all_footprints && ceiling >= 0 &&
                r.base_layer != static_cast<std::uint32_t>(ceiling)) {
                continue;
            }
            if (pointInOrOnPlanShape(map, planShapeOf(r), x, y)) {
                return true;
            }
        }
        return false;
    };
    double const x = sampleXmm(map, ix);
    double const y = sampleYmm(map, iy);
    std::array<double, 2> s{};
    for (int axis = 0; axis < 2; ++axis) {
        std::int64_t const dx = axis == 0 ? 1 : 0;
        std::int64_t const dy = axis == 0 ? 0 : 1;
        std::optional<double> lo = at(ix - dx, iy - dy);
        std::optional<double> hi = at(ix + dx, iy + dy);
        if (extra) {
            bool const in_lo = inside(x - dx * cell / 2.0, y - dy * cell / 2.0);
            bool const in_hi = inside(x + dx * cell / 2.0, y + dy * cell / 2.0);
            if (in_lo != in_hi) {
                bool const drop_lo = ceiling >= 0 ? !in_lo : in_lo;
                (drop_lo ? lo : hi) = std::nullopt;
            }
        }
        if (!plain_only) {
            if (lo && spanCuts(map, x - dx * cell / 2.0, y - dy * cell / 2.0, (h + *lo) / 2.0)) {
                lo = std::nullopt;
            }
            if (hi && spanCuts(map, x + dx * cell / 2.0, y + dy * cell / 2.0, (h + *hi) / 2.0)) {
                hi = std::nullopt;
            }
        }
        s[axis] = slope(lo, h, hi, cell);
    }
    return normalFromSlopes(s[0], s[1]);
}

constexpr double k_tol = 2e-5;

void expectNormal(Vec3 got, Vec3 want, std::string const& where) {
    EXPECT_NEAR(got.x, want.x, k_tol) << where;
    EXPECT_NEAR(got.y, want.y, k_tol) << where;
    EXPECT_NEAR(got.z, want.z, k_tol) << where;
}

std::string at(std::size_t layer, std::uint32_t ix, std::uint32_t iy) {
    std::ostringstream os;
    os << "layer " << layer << " at (" << ix << ", " << iy << ")";
    return os.str();
}

// Every sample of every layer equals the rule; returns how many samples the bounded-pair rules
// move away from the plain rule (so a caller can check its fixture exercises them).
int expectEveryNormalFollowsTheRule(GameMap const& map) {
    int moved = 0;
    for (std::size_t layer = 0; layer < map.layers.size(); ++layer) {
        MapLayer const& l = map.layers[layer];
        for (std::uint32_t iy = 0; iy < l.grid_height; ++iy) {
            for (std::uint32_t ix = 0; ix < l.grid_width; ++ix) {
                Vec3 const want = expectedNormal(map, layer, ix, iy);
                expectNormal(bakedNormal(map, layer, ix, iy), want, at(layer, ix, iy));
                Vec3 const plain = expectedNormal(map, layer, ix, iy, true);
                if (std::abs(plain.x - want.x) + std::abs(plain.y - want.y) > 1e-3) {
                    ++moved;
                }
            }
        }
    }
    return moved;
}

// --- the tunnel fixture: rectangle on lattice lines, ground drops one cell inside --------

// Rectangle x in [-4, 4] m, y in [-3, 5] m: lattice lines on a 1 m grid.
constexpr double k_x0 = -4000.0;
constexpr double k_x1 = 4000.0;
constexpr double k_y0 = -3000.0;
constexpr double k_y1 = 5000.0;
constexpr double k_drop_mm = 4000.0;

bool strictlyInsideRect(std::uint32_t ix, std::uint32_t iy) {
    return ix > idx(k_x0) && ix < idx(k_x1) && iy > idx(k_y0) && iy < idx(k_y1);
}

double groundOutside(std::uint32_t ix, std::uint32_t iy) { return bumpy(ix, iy, 6000.0, 5, 3); }

std::vector<LayerImage> tunnelImages() {
    return {
        imageOf([](std::uint32_t ix, std::uint32_t iy) {
            return groundOutside(ix, iy) - (strictlyInsideRect(ix, iy) ? k_drop_mm : 0.0);
        }),
        imageOf([](std::uint32_t ix, std::uint32_t iy) { return bumpy(ix, iy, 12000.0, 2, 5); }),
        imageOf([](std::uint32_t ix, std::uint32_t iy) { return bumpy(ix, iy, 20000.0, 3, 1); })};
}

ManifestSpec tunnelSpec(bool bounded = true) {
    ManifestSpec spec = specWithLayers(3);
    spec.layers[1].bounded = bounded;
    addRectangle(&spec, k_x0, k_y0, k_x1, k_y1);
    return spec;
}

std::vector<LayerImage> genericImages(std::size_t count) {
    std::vector<LayerImage> images;
    for (std::size_t i = 0; i < count; ++i) {
        double const base = 3000.0 + 7000.0 * static_cast<double>(i);
        int const a = static_cast<int>(i) + 2;
        images.push_back(imageOf(
            [base, a](std::uint32_t ix, std::uint32_t iy) { return bumpy(ix, iy, base, a, 3); }));
    }
    return images;
}

// --- maps without a bounded pair -------------------------------------------------

TEST(MapCompileNormals, WithoutTheBoundedFlagEveryNormalIsThePlainRule) {
    GameMap const map = bakeMap(tunnelSpec(false), tunnelImages());
    for (std::size_t layer = 0; layer < 3; ++layer) {
        for (std::uint32_t iy = 0; iy < k_n; ++iy) {
            for (std::uint32_t ix = 0; ix < k_n; ++ix) {
                expectNormal(bakedNormal(map, layer, ix, iy),
                             expectedNormal(map, layer, ix, iy, true), at(layer, ix, iy));
            }
        }
    }
}

TEST(MapCompileNormals, SingleLayerIsThePlainRule) {
    GameMap const map = bakeMap(
        specWithLayers(1),
        {imageOf([](std::uint32_t ix, std::uint32_t iy) { return bumpy(ix, iy, 3000.0, 4, 1); })});
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            expectNormal(bakedNormal(map, 0, ix, iy), expectedNormal(map, 0, ix, iy, true),
                         at(0, ix, iy));
        }
    }
    // A grid-edge sample takes the one-sided slope inwards.
    double const sx = (heightMm(map, 0, 1, 7) - heightMm(map, 0, 0, 7)) / k_cell_mm;
    double const sy = (heightMm(map, 0, 0, 8) - heightMm(map, 0, 0, 6)) / (2.0 * k_cell_mm);
    expectNormal(bakedNormal(map, 0, 0, 7), normalFromSlopes(sx, sy), "west edge");
}

// --- bounded pair over a ground that drops inside a lattice-aligned rectangle ----

TEST(MapCompileNormals, TunnelEverySampleOfEveryLayerFollowsTheRule) {
    GameMap const map = bakeMap(tunnelSpec(), tunnelImages());
    EXPECT_GT(expectEveryNormalFollowsTheRule(map), 0);
}

// Ground layer on each border: across it the outside one-sided slope, along it the central one.
TEST(MapCompileNormals, TunnelGroundBorderTakesTheOutsideSlopeAcrossAndCentralAlong) {
    GameMap const map = bakeMap(tunnelSpec(), tunnelImages());
    auto const h = [&](std::uint32_t ix, std::uint32_t iy) { return heightMm(map, 0, ix, iy); };
    std::uint32_t const xw = idx(k_x0);
    std::uint32_t const xe = idx(k_x1);
    std::uint32_t const ys = idx(k_y0);
    std::uint32_t const yn = idx(k_y1);
    std::uint32_t const ym = idx(1000.0);
    std::uint32_t const xm = idx(0.0);
    double const c = k_cell_mm;
    double const central_y_w = (h(xw, ym + 1) - h(xw, ym - 1)) / (2 * c);
    expectNormal(bakedNormal(map, 0, xw, ym),
                 normalFromSlopes((h(xw, ym) - h(xw - 1, ym)) / c, central_y_w), "west border");
    double const central_y_e = (h(xe, ym + 1) - h(xe, ym - 1)) / (2 * c);
    expectNormal(bakedNormal(map, 0, xe, ym),
                 normalFromSlopes((h(xe + 1, ym) - h(xe, ym)) / c, central_y_e), "east border");
    double const central_x_s = (h(xm + 1, ys) - h(xm - 1, ys)) / (2 * c);
    expectNormal(bakedNormal(map, 0, xm, ys),
                 normalFromSlopes(central_x_s, (h(xm, ys) - h(xm, ys - 1)) / c), "south border");
    double const central_x_n = (h(xm + 1, yn) - h(xm - 1, yn)) / (2 * c);
    expectNormal(bakedNormal(map, 0, xm, yn),
                 normalFromSlopes(central_x_n, (h(xm, yn + 1) - h(xm, yn)) / c), "north border");
}

// The border vertex of the ground layer leans like the terrain outside, not into the drop.
TEST(MapCompileNormals, TunnelGroundBorderNormalMatchesTheOutsideSlopeNotTheDrop) {
    GameMap const map = bakeMap(tunnelSpec(), tunnelImages());
    std::uint32_t const xw = idx(k_x0);
    std::uint32_t const ym = idx(1000.0);
    Vec3 const n = bakedNormal(map, 0, xw, ym);
    // Outside the ground rises with x (bumpy's +90 mm per cell, plus noise); the drop inside would
    // tilt the normal towards +x by far more than the outside slope does.
    double const outside_sx = (heightMm(map, 0, xw, ym) - heightMm(map, 0, xw - 1, ym)) / k_cell_mm;
    EXPECT_LT(std::abs(outside_sx), 0.2);
    EXPECT_LT(std::abs(n.x), 0.2);
    EXPECT_GT(n.z, 0.95);
}

TEST(MapCompileNormals, TunnelGroundOneCellOutsideInsideAndFarAwayIsThePlainRule) {
    GameMap const map = bakeMap(tunnelSpec(), tunnelImages());
    std::uint32_t const ym = idx(1000.0);
    std::uint32_t const xm = idx(0.0);
    struct P {
        std::uint32_t ix, iy;
        char const* what;
    };
    for (P const p :
         {P{idx(k_x0) - 1, ym, "one cell west"}, P{idx(k_x1) + 1, ym, "one cell east"},
          P{xm, idx(k_y0) - 1, "one cell south"}, P{xm, idx(k_y1) + 1, "one cell north"},
          P{0, 0, "far corner"}, P{k_n - 1, 2, "far east"}, P{xm, ym, "centre"}}) {
        expectNormal(bakedNormal(map, 0, p.ix, p.iy), expectedNormal(map, 0, p.ix, p.iy, true),
                     p.what);
    }
}

// One cell inside: the sample's own neighbours are all inside, but the half-cell point towards
// the border lies on it, so the ground layer drops the border neighbour (inside one) -- as the rule
// states; asserted through the rule, plus that it does not reach across the drop.
TEST(MapCompileNormals, TunnelGroundOneCellInsideFollowsTheRule) {
    GameMap const map = bakeMap(tunnelSpec(), tunnelImages());
    std::uint32_t const ym = idx(1000.0);
    std::uint32_t const xm = idx(0.0);
    for (auto const [ix, iy] : {std::array<std::uint32_t, 2>{idx(k_x0) + 1, ym},
                                {idx(k_x1) - 1, ym},
                                {xm, idx(k_y0) + 1},
                                {xm, idx(k_y1) - 1}}) {
        expectNormal(bakedNormal(map, 0, ix, iy), expectedNormal(map, 0, ix, iy), at(0, ix, iy));
    }
}

TEST(MapCompileNormals, TunnelPairLayersTakeTheInsideSlopeAcrossTheBorder) {
    GameMap const map = bakeMap(tunnelSpec(), tunnelImages());
    std::uint32_t const xw = idx(k_x0);
    std::uint32_t const xe = idx(k_x1);
    std::uint32_t const ys = idx(k_y0);
    std::uint32_t const yn = idx(k_y1);
    std::uint32_t const ym = idx(1000.0);
    std::uint32_t const xm = idx(0.0);
    double const c = k_cell_mm;
    for (std::size_t layer : {1u, 2u}) {
        auto const h = [&](std::uint32_t ix, std::uint32_t iy) {
            return heightMm(map, layer, ix, iy);
        };
        expectNormal(bakedNormal(map, layer, xw, ym),
                     normalFromSlopes((h(xw + 1, ym) - h(xw, ym)) / c,
                                      (h(xw, ym + 1) - h(xw, ym - 1)) / (2 * c)),
                     at(layer, xw, ym));
        expectNormal(bakedNormal(map, layer, xe, ym),
                     normalFromSlopes((h(xe, ym) - h(xe - 1, ym)) / c,
                                      (h(xe, ym + 1) - h(xe, ym - 1)) / (2 * c)),
                     at(layer, xe, ym));
        expectNormal(bakedNormal(map, layer, xm, ys),
                     normalFromSlopes((h(xm + 1, ys) - h(xm - 1, ys)) / (2 * c),
                                      (h(xm, ys + 1) - h(xm, ys)) / c),
                     at(layer, xm, ys));
        expectNormal(bakedNormal(map, layer, xm, yn),
                     normalFromSlopes((h(xm + 1, yn) - h(xm - 1, yn)) / (2 * c),
                                      (h(xm, yn) - h(xm, yn - 1)) / c),
                     at(layer, xm, yn));
    }
}

TEST(MapCompileNormals, TunnelPairLayersOneCellOutsideAndUnusedSamplesFollowTheRule) {
    GameMap const map = bakeMap(tunnelSpec(), tunnelImages());
    std::uint32_t const ym = idx(1000.0);
    int unused = 0;
    for (std::size_t layer : {1u, 2u}) {
        // One cell outside the west border: in use (corner of a touched cell's neighbour).
        ASSERT_TRUE(pairSampleInUse(map, 1, idx(k_x0) - 1, ym));
        expectNormal(bakedNormal(map, layer, idx(k_x0) - 1, ym),
                     expectedNormal(map, layer, idx(k_x0) - 1, ym), "one cell outside");
        for (std::uint32_t iy = 0; iy < k_n; ++iy) {
            for (std::uint32_t ix = 0; ix < k_n; ++ix) {
                if (pairSampleInUse(map, 1, ix, iy)) {
                    continue;
                }
                ++unused;
                expectNormal(bakedNormal(map, layer, ix, iy),
                             expectedNormal(map, layer, ix, iy, true), at(layer, ix, iy));
            }
        }
    }
    EXPECT_GT(unused, 0);
}

TEST(MapCompileNormals, TunnelCornerSamplesAreOneSidedOnBothAxes) {
    GameMap const map = bakeMap(tunnelSpec(), tunnelImages());
    double const c = k_cell_mm;
    for (auto const [ix, iy] : {std::array<std::uint32_t, 2>{idx(k_x0), idx(k_y0)},
                                {idx(k_x1), idx(k_y0)},
                                {idx(k_x0), idx(k_y1)},
                                {idx(k_x1), idx(k_y1)}}) {
        int const out_x = ix == idx(k_x0) ? -1 : 1;  // the outward step along x
        int const out_y = iy == idx(k_y0) ? -1 : 1;
        for (std::size_t layer : {0u, 1u, 2u}) {
            auto const h = [&](int dx, int dy) { return heightMm(map, layer, ix + dx, iy + dy); };
            // Ground: the outside neighbour on each axis; pair layers: the inside one.
            int const sx_step = layer == 0 ? out_x : -out_x;
            int const sy_step = layer == 0 ? out_y : -out_y;
            double const sx = (h(sx_step, 0) - h(0, 0)) / (sx_step * c);
            double const sy = (h(0, sy_step) - h(0, 0)) / (sy_step * c);
            expectNormal(bakedNormal(map, layer, ix, iy), normalFromSlopes(sx, sy),
                         at(layer, ix, iy));
        }
    }
}

// --- other footprint shapes --------------------------------------------------------

TEST(MapCompileNormals, CircleFootprintEverySampleFollowsTheRule) {
    ManifestSpec spec = specWithLayers(3);
    spec.layers[1].bounded = true;
    addCircle(&spec, 500.0, -1500.0, 3700.0);
    EXPECT_GT(expectEveryNormalFollowsTheRule(bakeMap(spec, genericImages(3))), 0);
}

TEST(MapCompileNormals, WallFootprintEverySampleFollowsTheRule) {
    ManifestSpec spec = specWithLayers(3);
    spec.layers[1].bounded = true;
    addWall(&spec, -5000.0, -2000.0, 4000.0, 3000.0, 1300.0);
    EXPECT_GT(expectEveryNormalFollowsTheRule(bakeMap(spec, genericImages(3))), 0);
}

TEST(MapCompileNormals, PolygonBorderThroughCellsEverySampleFollowsTheRule) {
    ManifestSpec spec = specWithLayers(3);
    spec.layers[1].bounded = true;
    Region r = footprintBase(1);
    r.shape = RegionShape::k_polygon;
    r.first_point = 0;
    r.point_count = 5;
    spec.region_points = {{-4300.0, -3600.0},
                          {3400.0, -2700.0},
                          {4600.0, 2300.0},
                          {200.0, 5400.0},
                          {-3800.0, 1700.0}};
    addRegion(&spec, r);
    EXPECT_GT(expectEveryNormalFollowsTheRule(bakeMap(spec, genericImages(3))), 0);
}

// An off-lattice rectangle: the rule still holds on every layer, though the ground's drop is
// left to slope across the cell the border cuts.
TEST(MapCompileNormals, OffLatticeRectangleOverADropFollowsTheRule) {
    ManifestSpec spec = specWithLayers(3);
    spec.layers[1].bounded = true;
    addRectangle(&spec, -3500.0, -2500.0, 3500.0, 4500.0);
    std::vector<LayerImage> images = tunnelImages();
    images[0] = imageOf([](std::uint32_t ix, std::uint32_t iy) {
        bool const in =
            ix >= idx(-3000.0) && ix <= idx(3000.0) && iy >= idx(-2000.0) && iy <= idx(4000.0);
        return groundOutside(ix, iy) - (in ? k_drop_mm : 0.0);
    });
    EXPECT_GT(expectEveryNormalFollowsTheRule(bakeMap(spec, images)), 0);
}

// --- two stacked bounded pairs ------------------------------------------------------

Vec3 normalDiff(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
bool differs(Vec3 a, Vec3 b) {
    Vec3 const d = normalDiff(a, b);
    return std::abs(d.x) + std::abs(d.y) + std::abs(d.z) > 1e-3;
}

// Pair 1: the tunnel rectangle (east border x = 4 m). Pair 3: a circle of 1 m at (6 m, 1 m), its
// west edge at x = 5 m, so the two footprints lie side by side one cell apart.
ManifestSpec twoPairSpec() {
    ManifestSpec spec = specWithLayers(5);
    spec.layers[1].bounded = true;
    spec.layers[3].bounded = true;
    addRectangle(&spec, k_x0, k_y0, k_x1, k_y1, 1);
    addCircle(&spec, 6000.0, 1000.0, 1000.0, 3);
    return spec;
}

TEST(MapCompileNormals, TwoStackedPairsEverySampleFollowsTheRule) {
    EXPECT_GT(expectEveryNormalFollowsTheRule(bakeMap(twoPairSpec(), genericImages(5))), 0);
}

// At (5 m, 1 m) the +x half-cell point lies in pair 3's circle and outside pair 1's rectangle.
TEST(MapCompileNormals, TwoStackedPairsPairOneIgnoresPairThreesFootprintTheGroundDoesNot) {
    GameMap const map = bakeMap(twoPairSpec(), genericImages(5));
    std::uint32_t const ix = idx(5000.0);
    std::uint32_t const iy = idx(1000.0);
    ASSERT_TRUE(pairSampleInUse(map, 1, ix, iy));
    double const c = k_cell_mm;
    for (std::size_t layer : {1u, 2u}) {
        // Own footprints only: no border along x here (neighbours the pair leaves unused aside).
        Vec3 const want = expectedNormal(map, layer, ix, iy);
        expectNormal(bakedNormal(map, layer, ix, iy), want, at(layer, ix, iy));
        EXPECT_TRUE(differs(want, expectedNormal(map, layer, ix, iy, false, true)))
            << "fixture does not separate own from all footprints, " << at(layer, ix, iy);
    }
    // The ground counts pair 3's circle: the inside (+x) neighbour is dropped.
    auto const g = [&](std::uint32_t jx) { return heightMm(map, 0, jx, iy); };
    Vec3 const ground =
        normalFromSlopes((g(ix) - g(ix - 1)) / c,
                         (heightMm(map, 0, ix, iy + 1) - heightMm(map, 0, ix, iy - 1)) / (2 * c));
    expectNormal(bakedNormal(map, 0, ix, iy), ground, "ground");
    EXPECT_TRUE(differs(ground, expectedNormal(map, 0, ix, iy, true)));
}

// At (4 m, 1 m), on pair 1's east border, the -x half-cell point lies in pair 1's rectangle and
// outside pair 3's circle.
TEST(MapCompileNormals, TwoStackedPairsPairThreeIgnoresPairOnesFootprint) {
    GameMap const map = bakeMap(twoPairSpec(), genericImages(5));
    std::uint32_t const ix = idx(4000.0);
    std::uint32_t const iy = idx(1000.0);
    ASSERT_TRUE(pairSampleInUse(map, 3, ix, iy));
    for (std::size_t layer : {3u, 4u}) {
        // Own footprints only: no border along x here (neighbours the pair leaves unused aside).
        Vec3 const want = expectedNormal(map, layer, ix, iy);
        expectNormal(bakedNormal(map, layer, ix, iy), want, at(layer, ix, iy));
        EXPECT_TRUE(differs(want, expectedNormal(map, layer, ix, iy, false, true)))
            << "fixture does not separate own from all footprints, " << at(layer, ix, iy);
    }
}

// --- unused samples -------------------------------------------------------------------

TEST(MapCompileNormals, UnusedPairSamplesDoNotChangeUsedNormals) {
    ManifestSpec const spec = tunnelSpec();
    std::vector<LayerImage> const base_images = tunnelImages();
    GameMap const base = bakeMap(spec, base_images);

    std::vector<LayerImage> changed = base_images;
    int unused = 0;
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            if (pairSampleInUse(base, 1, ix, iy)) {
                continue;
            }
            ++unused;
            std::size_t const i = static_cast<std::size_t>(iy) * k_n + ix;
            changed[1].samples[i] =
                static_cast<std::uint16_t>(changed[1].samples[i] + 777 * (ix % 3));
            changed[2].samples[i] =
                static_cast<std::uint16_t>(changed[2].samples[i] + 1555 * (iy % 4));
        }
    }
    ASSERT_GT(unused, 0);

    GameMap const other = bakeMap(spec, changed);
    for (std::size_t layer : {1u, 2u}) {
        for (std::uint32_t iy = 0; iy < k_n; ++iy) {
            for (std::uint32_t ix = 0; ix < k_n; ++ix) {
                if (!pairSampleInUse(base, 1, ix, iy)) {
                    continue;
                }
                std::size_t const i = (static_cast<std::size_t>(iy) * k_n + ix) * 3;
                for (std::size_t c = 0; c < 3; ++c) {
                    EXPECT_EQ(other.layers[layer].normals_xyz_m[i + c],
                              base.layers[layer].normals_xyz_m[i + c])
                        << "values " << at(layer, ix, iy);
                }
            }
        }
    }
}

// --- mirror, flip and quarter turns --------------------------------------------------

TEST(MapCompileNormals, MirroredMapFollowsTheRuleInTheBakedFrame) {
    for (MirrorMode mode : {MirrorMode::k_e, MirrorMode::k_n, MirrorMode::k_ne}) {
        ManifestSpec spec = specWithLayers(3);
        spec.layers[1].bounded = true;
        spec.mirror = mode;
        addRectangle(&spec, -2000.0, -3000.0, 4000.0, 2000.0);
        GameMap const map = bakeMap(spec, genericImages(3));
        EXPECT_GT(expectEveryNormalFollowsTheRule(map), 0) << static_cast<int>(mode);
    }
}

TEST(MapCompileNormals, FlipAndQuarterTurnsCarryTheRuledNormalsRigidly) {
    GameMap const upright = bakeMap(tunnelSpec(), tunnelImages());
    for (bool flip : {false, true}) {
        for (int turns = 0; turns < 4; ++turns) {
            ManifestSpec spec = tunnelSpec();
            spec.flip_x = flip;
            spec.rotate_quarter_turns = turns;
            GameMap const turned = bakeMap(spec, tunnelImages());
            GameMap const want = transformMapOrientation(upright, flip, turns);
            for (std::size_t layer = 0; layer < 3; ++layer) {
                ASSERT_EQ(turned.layers[layer].normals_xyz_m.size(),
                          want.layers[layer].normals_xyz_m.size());
                for (std::size_t i = 0; i < want.layers[layer].normals_xyz_m.size(); ++i) {
                    EXPECT_NEAR(turned.layers[layer].normals_xyz_m[i],
                                want.layers[layer].normals_xyz_m[i], k_tol)
                        << "flip " << flip << " turns " << turns << " layer " << layer << " i "
                        << i;
                }
            }
        }
    }
}

// --- the simulation's ground normal beside the border ---------------------------------

double angleDeg(Vec3 a, Vec3 b) {
    double const d = a.x * b.x + a.y * b.y + a.z * b.z;
    double const la = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
    double const lb = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z);
    return std::acos(std::clamp(d / (la * lb), -1.0, 1.0)) * 180.0 / std::numbers::pi;
}

TEST(MapCompileNormals, SampleGroundOnAndBesideTheBorderLeansLikeTheOutsidePlane) {
    constexpr double k_sx = 0.25;  // the outside plane rises 250 mm per metre along x
    constexpr double k_sy = -0.1;
    std::vector<LayerImage> images = tunnelImages();
    images[0] = imageOf([](std::uint32_t ix, std::uint32_t iy) {
        double const plane = 6000.0 + 250.0 * ix - 100.0 * iy;
        return plane - (strictlyInsideRect(ix, iy) ? k_drop_mm : 0.0);
    });
    GameMap const map = bakeMap(tunnelSpec(), images);
    Vec3 const plane = normalFromSlopes(k_sx, k_sy);
    double const y = 1000.0;
    for (double x : {k_x0, k_x0 - k_cell_mm / 2.0, k_x1, k_x1 + k_cell_mm / 2.0}) {
        GroundSample const g = sampleGround(map, x * mm, y * mm);
        EXPECT_LT(angleDeg({g.normal_x, g.normal_y, g.normal_z}, plane), 3.0) << x;
    }
    // The plain rule alone leans far from the plane there: the fixture exercises the border.
    std::uint32_t const iy = idx(y);
    for (auto const [border, outer] :
         {std::array<std::uint32_t, 2>{idx(k_x0), idx(k_x0) - 1}, {idx(k_x1), idx(k_x1) + 1}}) {
        Vec3 const on = expectedNormal(map, 0, border, iy, true);
        Vec3 const out = expectedNormal(map, 0, outer, iy, true);
        EXPECT_GT(angleDeg(on, plane), 10.0) << "on " << border;
        Vec3 const half{(on.x + out.x) / 2, (on.y + out.y) / 2, (on.z + out.z) / 2};
        EXPECT_GT(angleDeg(half, plane), 3.0) << "half a cell out of " << border;
    }
}

// --- span cuts: void k_z_span regions -------------------------------------------------

// A void k_z_span rectangle, corners in mm.
void addSpanCut(ManifestSpec* spec, double x0, double y0, double x1, double y1, double z_min,
                double z_max) {
    Region r;
    r.sign = RegionSign::k_void;
    r.extent = RegionExtent::k_z_span;
    r.shape = RegionShape::k_polygon;
    r.z_min_mm = z_min;
    r.z_max_mm = z_max;
    r.first_point = static_cast<std::uint32_t>(spec->region_points.size());
    r.point_count = 4;
    spec->region_points.push_back({x0, y0});
    spec->region_points.push_back({x1, y0});
    spec->region_points.push_back({x1, y1});
    spec->region_points.push_back({x0, y1});
    addRegion(spec, r);
}

// One layer: flat at k_cut_floor_mm up to x = 0 (ix 10), rising k_cut_rise_mm per cell east of it.
// The cut covers x >= 0 from the flat floor up, so it removes the rise.
constexpr double k_cut_floor_mm = 1000.0;
constexpr double k_cut_rise_mm = 500.0;
double floorThenRise(std::uint32_t ix, std::uint32_t) {
    return k_cut_floor_mm + (ix > idx(0.0) ? k_cut_rise_mm * (ix - idx(0.0)) : 0.0);
}

ManifestSpec risingCutSpec(double z_min, double z_max) {
    ManifestSpec spec = specWithLayers(1);
    addSpanCut(&spec, 0.0, -10'000.0, 10'000.0, 10'000.0, z_min, z_max);
    return spec;
}

TEST(MapCompileNormalsSpanCut, EverySampleOfARisingFloorCutAwayFollowsTheRule) {
    GameMap const map = bakeMap(risingCutSpec(k_cut_floor_mm, 100'000.0), {imageOf(floorThenRise)});
    EXPECT_GT(expectEveryNormalFollowsTheRule(map), 0);
}

// The flat floor at the cut's west edge drops the cut-away rise and is level; the plain rule
// would lean it away from the rise.
TEST(MapCompileNormalsSpanCut, AFlatFloorBesideACutAwayRiseIsLevel) {
    GameMap const map = bakeMap(risingCutSpec(k_cut_floor_mm, 100'000.0), {imageOf(floorThenRise)});
    std::uint32_t const ix = idx(0.0);
    for (std::uint32_t iy : {1u, idx(0.0), k_n - 2}) {
        expectNormal(bakedNormal(map, 0, ix, iy), {0.0, 0.0, 1.0}, at(0, ix, iy));
        EXPECT_TRUE(differs(bakedNormal(map, 0, ix, iy), expectedNormal(map, 0, ix, iy, true)))
            << "fixture does not exercise the cut, " << at(0, ix, iy);
    }
}

// A sample on the rise where the cut begins takes its slope from the side still there: the
// neighbour below the cut's bottom is kept, the one inside the cut is absent.
TEST(MapCompileNormalsSpanCut, ASampleBesideACutTakesItsSlopeFromTheSideStillThere) {
    // A cut whose bottom is the rise's third sample: below it the rise stays, above it is cut.
    std::uint32_t const x0 = idx(0.0);
    double const z_min = floorThenRise(x0 + 3, 0);
    GameMap const map = bakeMap(risingCutSpec(z_min, 100'000.0), {imageOf(floorThenRise)});
    std::uint32_t const iy = idx(0.0);
    // At x0 + 3 the west mean (rise below the cut's bottom) is kept, the east one is cut.
    std::uint32_t const ix = x0 + 3;
    ASSERT_GT((heightMm(map, 0, ix, iy) + heightMm(map, 0, ix + 1, iy)) / 2.0,
              z_min + k_span_cut_slack_mm);
    ASSERT_LE((heightMm(map, 0, ix, iy) + heightMm(map, 0, ix - 1, iy)) / 2.0,
              z_min + k_span_cut_slack_mm);
    double const west_slope = (heightMm(map, 0, ix, iy) - heightMm(map, 0, ix - 1, iy)) / k_cell_mm;
    expectNormal(bakedNormal(map, 0, ix, iy), normalFromSlopes(west_slope, 0.0), at(0, ix, iy));
    EXPECT_GT(expectEveryNormalFollowsTheRule(map), 0);
}

// The span is open at both ends: a mean height at the bottom plus the slack, or at the top, is not
// cut; just inside either end it is.
TEST(MapCompileNormalsSpanCut, TheSpanBoundsAreExclusiveWithTheSlackAtTheBottom) {
    std::uint32_t const ix = idx(0.0);
    std::uint32_t const iy = idx(0.0);
    double const mean = k_cut_floor_mm + k_cut_rise_mm / 2.0;  // between ix and ix + 1
    double const plain_sx = (k_cut_rise_mm) / (2.0 * k_cell_mm);
    double const cut_sx = 0.0;
    struct Case {
        double z_min, z_max, sx;
        char const* what;
    };
    for (Case const c : {Case{mean - k_span_cut_slack_mm, 100'000.0, plain_sx, "at bottom+slack"},
                         Case{mean - k_span_cut_slack_mm - 1.0, 100'000.0, cut_sx, "above it"},
                         Case{0.0, mean, plain_sx, "at the top"},
                         Case{0.0, mean + 1.0, cut_sx, "below the top"}}) {
        GameMap const map = bakeMap(risingCutSpec(c.z_min, c.z_max), {imageOf(floorThenRise)});
        expectNormal(bakedNormal(map, 0, ix, iy), normalFromSlopes(c.sx, 0.0), c.what);
    }
}

// Applies to every layer of a stack, and the half-cell point on the region's edge counts.
TEST(MapCompileNormalsSpanCut, EveryLayerOfAStackFollowsTheRule) {
    ManifestSpec spec = specWithLayers(3);
    addSpanCut(&spec, -3000.0, -2000.0, 4000.0, 5000.0, 6000.0, 15'000.0);
    EXPECT_GT(expectEveryNormalFollowsTheRule(bakeMap(spec, genericImages(3))), 0);
}

// A carve_terrain structure's baked span region cuts like an authored one.
TEST(MapCompileNormalsSpanCut, ACarveTerrainStructuresRegionCutsLikeAnAuthoredOne) {
    ManifestSpec spec = specWithLayers(1);
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 3000.0;
    box.center_y_mm = 0.0;
    box.center_z_mm = 1500.0;
    box.half_x_mm = 3000.0;
    box.half_y_mm = 4000.0;
    box.half_z_mm = 500.0;
    StructurePlacement place;
    place.carve_terrain = true;
    spec.structures.push_back(box);
    spec.placements.push_back(place);
    GameMap const map = bakeMap(spec, {imageOf(floorThenRise)});
    ASSERT_TRUE(std::any_of(map.regions.begin(), map.regions.end(), isVoidZSpan));
    EXPECT_GT(expectEveryNormalFollowsTheRule(map), 0);
}

// Without a void k_z_span region the span-cut rule changes nothing: the same rise bakes the plain
// rule.
TEST(MapCompileNormalsSpanCut, AMapWithoutASpanRegionBakesThePlainRule) {
    ManifestSpec spec = specWithLayers(1);
    GameMap const map = bakeMap(spec, {imageOf(floorThenRise)});
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            expectNormal(bakedNormal(map, 0, ix, iy), expectedNormal(map, 0, ix, iy, true),
                         at(0, ix, iy));
        }
    }
}

// A sample a bounded pair does not use, beside a span cut, drops the cut neighbour too.
TEST(MapCompileNormalsSpanCut, AnUnusedPairSampleBesideACutDropsTheCutNeighbour) {
    ManifestSpec spec = tunnelSpec();
    // East of the tunnel, where the pair is unused: the cut takes the ground and the ceiling layer
    // (layer 1, about 12-14 m) but not the top (20 m and up).
    constexpr double k_cut_x0 = 7500.0;
    addSpanCut(&spec, k_cut_x0, -10'000.0, 10'000.0, 10'000.0, 0.0, 17'000.0);
    GameMap const map = bakeMap(spec, tunnelImages());
    std::uint32_t const ix = idx(k_cut_x0 - k_cell_mm / 2.0);  // the half point east is on the edge
    auto const h = [&](std::uint32_t jx, std::uint32_t jy) { return heightMm(map, 1, jx, jy); };
    int moved = 0;
    for (std::uint32_t iy = 1; iy <= 4; ++iy) {  // well south of the tunnel
        ASSERT_FALSE(pairSampleInUse(map, 1, ix, iy)) << iy;
        ASSERT_FALSE(pairSampleInUse(map, 1, ix - 1, iy)) << iy;
        Vec3 const want = normalFromSlopes((h(ix, iy) - h(ix - 1, iy)) / k_cell_mm,
                                           (h(ix, iy + 1) - h(ix, iy - 1)) / (2.0 * k_cell_mm));
        expectNormal(bakedNormal(map, 1, ix, iy), want, at(1, ix, iy));
        moved += differs(want, expectedNormal(map, 1, ix, iy, true)) ? 1 : 0;
    }
    EXPECT_GT(moved, 0) << "fixture does not separate the cut from the plain rule";
    EXPECT_GT(expectEveryNormalFollowsTheRule(map), 0);
}

// --- smoke: a tutorial-shaped tunnel through parseManifest and bakeMap -------------------

TEST(MapCompileNormalsSmoke, TunnelGroundBorderNormalFollowsTheHillAlongBothLongBorders) {
    constexpr char const* k_text =
        R"json({ "cell_size_mm": 1000, "spawn_layer": 0, "overview_layer": 2, "layers": [
        { "heightmap": "ground.png", "z_zero_mm": 0, "z_step_mm": 1 },
        { "heightmap": "ceiling.png", "z_zero_mm": 0, "z_step_mm": 1, "bounded": true },
        { "heightmap": "hill.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "regions": [ { "shape": "polygon", "sign": "solid", "extent": "layer_gap", "base_layer": 1,
                     "points_mm": [[-2000, -8000], [2000, -8000], [2000, 8000], [-2000, 8000]] } ]
    })json";
    ManifestSpec const spec = parseManifest(k_text);
    // A hill rising to the north-east; the ground follows it outside and drops 2.5 m to a floor
    // strictly inside the rectangle; the ceiling sits between floor and hill.
    auto const hill = [](std::uint32_t ix, std::uint32_t iy) {
        return 10000.0 + 300.0 * ix + 150.0 * iy + 20.0 * ((ix * 3 + iy) % 5);
    };
    auto const in = [](std::uint32_t ix, std::uint32_t iy) {
        return ix > idx(-2000.0) && ix < idx(2000.0) && iy > idx(-8000.0) && iy < idx(8000.0);
    };
    std::vector<LayerImage> const images = {
        imageOf([&](std::uint32_t ix, std::uint32_t iy) {
            return hill(ix, iy) - (in(ix, iy) ? 2500.0 : 0.0);
        }),
        imageOf([&](std::uint32_t ix, std::uint32_t iy) { return hill(ix, iy) + 600.0; }),
        imageOf([&](std::uint32_t ix, std::uint32_t iy) { return hill(ix, iy) + 1200.0; })};
    GameMap const map = bakeMap(spec, images);
    for (std::uint32_t iy = idx(-8000.0); iy <= idx(8000.0); ++iy) {
        for (std::uint32_t ix : {idx(-2000.0), idx(2000.0)}) {
            EXPECT_LT(angleDeg(bakedNormal(map, 0, ix, iy), bakedNormal(map, 2, ix, iy)), 10.0)
                << at(0, ix, iy);
        }
    }
}

}  // namespace
}  // namespace unbound
