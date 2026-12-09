/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The carve keys of a structure: parseManifest / serializeManifest, the carve regions bakeMap
// appends, and ground_relative placement on the top surface.
namespace unbound {
namespace {

constexpr double k_eps = 1e-6;
// Layer heights are stored as float metres: a height-derived z matches to this, in mm.
constexpr double k_height_eps = 0.01;

// The highest finite layer sample of the baked map, in mm (the bakeMap Doxygen's z_max base).
double highestSampleMm(GameMap const& map) {
    double top = -1e300;
    for (MapLayer const& layer : map.layers) {
        for (float h : layer.heights_m) {
            if (std::isfinite(h)) top = std::max(top, static_cast<double>(h) * 1000.0);
        }
    }
    return top;
}

// --- fixtures ----------------------------------------------------------------

LayerImage makeImage(std::uint32_t w, std::uint32_t h, std::vector<std::uint16_t> samples) {
    LayerImage image;
    image.width = w;
    image.height = h;
    image.samples = std::move(samples);
    return image;
}

// 21 x 21 samples at 1 m: the map spans [-10 m, 10 m] on both axes.
constexpr std::uint32_t k_grid = 21;

LayerImage flatImage(std::uint16_t value) {
    return makeImage(k_grid, k_grid, std::vector<std::uint16_t>(k_grid * k_grid, value));
}

ManifestSpec specWithLayers(std::size_t count) {
    ManifestSpec spec;
    spec.cell_size_mm = 1000.0;
    for (std::size_t i = 0; i < count; ++i) {
        LayerSource src;
        src.heightmap_path = "layer.png";
        src.z_zero_mm = 0.0;
        src.z_step_mm = 1.0;
        spec.layers.push_back(src);
    }
    return spec;
}

// Floor 0, ceiling 3 m, slab top 4 m: a slab over a cavern.
std::vector<LayerImage> slabImages() { return {flatImage(0), flatImage(3000), flatImage(4000)}; }

StructurePrimitive box(double cx, double cy, double cz, double yaw_rad = 0.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.yaw_rad = yaw_rad;
    s.half_x_mm = 2000.0;
    s.half_y_mm = 1000.0;
    s.half_z_mm = 500.0;
    return s;
}

StructurePrimitive wedge(double cx, double cy, double cz, double yaw_rad) {
    StructurePrimitive s = box(cx, cy, cz, yaw_rad);
    s.kind = StructureKind::k_wedge;
    return s;
}

StructurePrimitive frustum(double cx, double cy, double cz, double yaw_rad = 0.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_frustum;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.yaw_rad = yaw_rad;
    s.radius_mm = 1500.0;
    s.top_radius_mm = 800.0;
    s.half_z_mm = 600.0;
    return s;
}

StructurePrimitive sphere(double cx, double cy, double cz, double yaw_rad = 0.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.yaw_rad = yaw_rad;
    s.radius_mm = 1200.0;
    return s;
}

StructurePlacement carve(double bottom_mm = 0.0, double inset_mm = 0.0) {
    StructurePlacement p;
    p.carve_terrain = true;
    p.carve_bottom_mm = bottom_mm;
    p.carve_inset_mm = inset_mm;
    return p;
}

void addStructure(ManifestSpec* spec, StructurePrimitive const& s, StructurePlacement const& p) {
    spec->structures.push_back(s);
    spec->placements.push_back(p);
}

void addRegion(ManifestSpec* spec, Region const& r, RegionPlacement p = {}) {
    spec->regions.push_back(r);
    spec->region_placements.push_back(p);
}

Region zSpanVoidCircle(double cx, double cy, double radius) {
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = RegionSign::k_void;
    r.extent = RegionExtent::k_z_span;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius;
    r.z_min_mm = -100.0;
    r.z_max_mm = 100.0;
    return r;
}

GameMap bakeQuiet(ManifestSpec const& spec, std::vector<LayerImage> const& images) {
    std::ostringstream warnings;
    return bakeMap(spec, images, std::nullopt, warnings);
}

// The message of the runtime_error `f` throws, or "" when it throws none.
template <typename F>
std::string errorOf(F&& f) {
    try {
        f();
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

// Whether `text` holds `part` (the documented messages may carry a tool prefix).
bool containsText(std::string const& text, std::string const& part) {
    return text.find(part) != std::string::npos;
}

bool isCarveShaped(Region const& r) {
    return r.sign == RegionSign::k_void && r.extent == RegionExtent::k_z_span &&
           r.base_layer == 0 && !r.style.has_value();
}

std::vector<RegionPoint> polygonOf(GameMap const& map, Region const& r) {
    return {map.region_points.begin() + r.first_point,
            map.region_points.begin() + r.first_point + r.point_count};
}

// The bakeMap Doxygen's footprint of a box or wedge: the four yaw-rotated corners.
std::vector<RegionPoint> expectedCorners(double cx, double cy, double yaw, double hx, double hy) {
    std::vector<RegionPoint> out;
    for (auto [lx, ly] : {std::pair{hx, hy}, {-hx, hy}, {-hx, -hy}, {hx, -hy}}) {
        out.push_back({cx + lx * std::cos(yaw) - ly * std::sin(yaw),
                       cy + lx * std::sin(yaw) + ly * std::cos(yaw)});
    }
    return out;
}

// Each expected corner is a vertex of the polygon (as a set; the vertex order is not asserted).
void expectPolygonCorners(GameMap const& map, Region const& r,
                          std::vector<RegionPoint> const& expected, double tol = k_eps) {
    ASSERT_EQ(r.shape, RegionShape::k_polygon);
    std::vector<RegionPoint> const points = polygonOf(map, r);
    ASSERT_EQ(points.size(), expected.size());
    for (RegionPoint const& e : expected) {
        bool found = false;
        for (RegionPoint const& p : points) {
            found = found || (std::abs(p.x_mm - e.x_mm) < tol && std::abs(p.y_mm - e.y_mm) < tol);
        }
        EXPECT_TRUE(found) << "corner (" << e.x_mm << ", " << e.y_mm << ") missing";
    }
}

void expectCircle(Region const& r, double cx, double cy, double radius) {
    ASSERT_EQ(r.shape, RegionShape::k_circle);
    EXPECT_NEAR(r.center_x_mm, cx, k_eps);
    EXPECT_NEAR(r.center_y_mm, cy, k_eps);
    EXPECT_NEAR(r.radius_mm, radius, k_eps);
}

// The plan-view centre of a carve footprint (a circle's centre, a polygon's vertex average).
RegionPoint centreOf(GameMap const& map, Region const& r) {
    return planShapeAnchorMm(planShapeOf(r), map.region_points);
}

// --- parseManifest -----------------------------------------------------------

std::string boxManifest(std::string const& extra) {
    return R"json({ "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [ { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1000, 1000, 500)json" +
           std::string("]") + extra + " } ] }";
}

std::string pipeManifest(std::string const& kind_keys) {
    return R"json({ "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [ { "center_mm": [0, 0, 0], "carve_terrain": true, )json" +
           kind_keys + " } ] }";
}

TEST(MapCompileCarveParse, AbsentKeysTakeTheDefaults) {
    ManifestSpec const spec = parseManifest(boxManifest(""));
    ASSERT_EQ(spec.placements.size(), 1u);
    EXPECT_FALSE(spec.placements[0].carve_terrain);
    EXPECT_EQ(spec.placements[0].carve_bottom_mm, 0.0);
    EXPECT_EQ(spec.placements[0].carve_inset_mm, 0.0);
}

TEST(MapCompileCarveParse, CarveTerrainAloneKeepsZeroBottomAndInset) {
    ManifestSpec const spec = parseManifest(boxManifest(R"(, "carve_terrain": true)"));
    EXPECT_TRUE(spec.placements[0].carve_terrain);
    EXPECT_EQ(spec.placements[0].carve_bottom_mm, 0.0);
    EXPECT_EQ(spec.placements[0].carve_inset_mm, 0.0);
}

TEST(MapCompileCarveParse, CarveTerrainFalseIsStored) {
    ManifestSpec const spec = parseManifest(boxManifest(R"(, "carve_terrain": false)"));
    EXPECT_FALSE(spec.placements[0].carve_terrain);
}

TEST(MapCompileCarveParse, BottomNegativeZeroAndPositiveAreStored) {
    for (double bottom : {-750.0, 0.0, 1250.5}) {
        std::ostringstream extra;
        extra << R"(, "carve_terrain": true, "carve_bottom_mm": )" << bottom;
        ManifestSpec const spec = parseManifest(boxManifest(extra.str()));
        EXPECT_EQ(spec.placements[0].carve_bottom_mm, bottom);
    }
}

TEST(MapCompileCarveParse, InsetZeroAndPositiveAreStored) {
    for (double inset : {0.0, 250.0}) {
        std::ostringstream extra;
        extra << R"(, "carve_terrain": true, "carve_inset_mm": )" << inset;
        ManifestSpec const spec = parseManifest(boxManifest(extra.str()));
        EXPECT_EQ(spec.placements[0].carve_inset_mm, inset);
    }
}

TEST(MapCompileCarveParse, NegativeInsetFails) {
    EXPECT_PRED2(
        containsText, errorOf([] {
            (void)parseManifest(boxManifest(R"(, "carve_terrain": true, "carve_inset_mm": -1)"));
        }),
        "structure.carve_inset_mm must be >= 0");
}

TEST(MapCompileCarveParse, BottomWithoutCarveTerrainFails) {
    for (std::string const flag : {"", R"(, "carve_terrain": false)"}) {
        std::string const msg = errorOf(
            [&] { (void)parseManifest(boxManifest(flag + R"(, "carve_bottom_mm": 100)")); });
        EXPECT_PRED2(containsText, msg, "structure.carve_bottom_mm needs carve_terrain") << flag;
    }
}

TEST(MapCompileCarveParse, InsetWithoutCarveTerrainFails) {
    for (std::string const flag : {"", R"(, "carve_terrain": false)"}) {
        std::string const msg =
            errorOf([&] { (void)parseManifest(boxManifest(flag + R"(, "carve_inset_mm": 100)")); });
        EXPECT_PRED2(containsText, msg, "structure.carve_inset_mm needs carve_terrain") << flag;
    }
}

TEST(MapCompileCarveParse, CarveTerrainOnArcOrBendFails) {
    std::string const arc =
        pipeManifest(R"("kind": "arc", "radius_mm": 1000, "sweep_deg": 180, "length_mm": 5000)");
    std::string const bend = pipeManifest(
        R"("kind": "bend", "radius_mm": 1000, "sweep_deg": 90, "bend_radius_mm": 3000, "bend_deg": 90)");
    EXPECT_PRED2(containsText, errorOf([&] { (void)parseManifest(arc); }),
                 "structure.carve_terrain: not supported for an arc or bend");
    EXPECT_PRED2(containsText, errorOf([&] { (void)parseManifest(bend); }),
                 "structure.carve_terrain: not supported for an arc or bend");
}

TEST(MapCompileCarveParse, NonBoolCarveTerrainFails) {
    for (std::string const value : {"1", "\"true\"", "null"}) {
        std::string const msg =
            errorOf([&] { (void)parseManifest(boxManifest(R"(, "carve_terrain": )" + value)); });
        EXPECT_PRED2(containsText, msg, "structure.carve_terrain: expected a boolean") << value;
    }
}

TEST(MapCompileCarveParse, NonNumberBottomOrInsetFails) {
    EXPECT_PRED2(
        containsText, errorOf([] {
            (void)parseManifest(boxManifest(R"(, "carve_terrain": true, "carve_bottom_mm": "1")"));
        }),
        "structure.carve_bottom_mm: expected a number");
    EXPECT_PRED2(
        containsText, errorOf([] {
            (void)parseManifest(boxManifest(R"(, "carve_terrain": true, "carve_inset_mm": "1")"));
        }),
        "structure.carve_inset_mm: expected a number");
}

// --- serializeManifest -------------------------------------------------------

TEST(MapCompileCarveSerialize, RoundTripKeepsTheThreeKeys) {
    ManifestSpec const spec = parseManifest(boxManifest(
        R"(, "carve_terrain": true, "carve_bottom_mm": -320.5, "carve_inset_mm": 125)"));
    ManifestSpec const again = parseManifest(serializeManifest(spec));
    ASSERT_EQ(again.placements.size(), 1u);
    EXPECT_TRUE(again.placements[0].carve_terrain);
    EXPECT_EQ(again.placements[0].carve_bottom_mm, -320.5);
    EXPECT_EQ(again.placements[0].carve_inset_mm, 125.0);
}

TEST(MapCompileCarveSerialize, DefaultsWriteNoCarveKeys) {
    std::string const text = serializeManifest(parseManifest(boxManifest("")));
    EXPECT_EQ(text.find("carve_"), std::string::npos) << text;
    ManifestSpec const again = parseManifest(text);
    EXPECT_FALSE(again.placements[0].carve_terrain);
}

TEST(MapCompileCarveSerialize, ZeroBottomAndInsetAreNotWritten) {
    std::string const text =
        serializeManifest(parseManifest(boxManifest(R"(, "carve_terrain": true)")));
    EXPECT_NE(text.find("carve_terrain"), std::string::npos) << text;
    EXPECT_EQ(text.find("carve_bottom_mm"), std::string::npos) << text;
    EXPECT_EQ(text.find("carve_inset_mm"), std::string::npos) << text;
    EXPECT_TRUE(parseManifest(text).placements[0].carve_terrain);
}

// --- bakeMap: one carve per kind ---------------------------------------------

TEST(MapCompileCarveBake, StructureWithoutCarveAddsNoRegion) {
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, box(0, 0, 0), {});
    EXPECT_TRUE(bakeQuiet(spec, {flatImage(0)}).regions.empty());
}

TEST(MapCompileCarveBake, BoxCarveIsAVoidZSpanPolygonOfItsCorners) {
    for (double yaw : {0.0, 0.6}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, box(1000, -500, 0, yaw), carve());
        GameMap const map = bakeQuiet(spec, {flatImage(0)});
        ASSERT_EQ(map.regions.size(), 1u);
        Region const& r = map.regions[0];
        EXPECT_TRUE(isCarveShaped(r));
        expectPolygonCorners(map, r, expectedCorners(1000, -500, yaw, 2000, 1000));
    }
}

// Standing on flat terrain at its bottom, a wedge's cross-section at the terrain is its bottom
// rectangle.
TEST(MapCompileCarveBake, WedgeOnTheTerrainCarvesTheRotatedRectangleOfItsHalfExtents) {
    for (double yaw : {0.0, -1.1}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, wedge(-1000, 2000, 500, yaw), carve());
        GameMap const map = bakeQuiet(spec, {flatImage(0)});
        ASSERT_EQ(map.regions.size(), 1u);
        EXPECT_TRUE(isCarveShaped(map.regions[0]));
        expectPolygonCorners(map, map.regions[0], expectedCorners(-1000, 2000, yaw, 2000, 1000));
    }
}

// Standing on flat terrain at its bottom, a tapered box's cross-section under the terrain is its
// bottom rectangle.
TEST(MapCompileCarveBake, TaperedBoxOnTheTerrainCarvesItsBottomRectangle) {
    ManifestSpec spec = specWithLayers(1);
    StructurePrimitive s = box(0, 0, 500, 0.3);
    s.top_inset_neg_x_mm = 400.0;
    s.top_inset_pos_x_mm = 300.0;
    s.top_inset_neg_y_mm = 200.0;
    s.top_inset_pos_y_mm = 100.0;
    addStructure(&spec, s, carve());
    GameMap const map = bakeQuiet(spec, {flatImage(0)});
    ASSERT_EQ(map.regions.size(), 1u);
    EXPECT_TRUE(isCarveShaped(map.regions[0]));
    expectPolygonCorners(map, map.regions[0], expectedCorners(0, 0, 0.3, 2000, 1000));
}

TEST(MapCompileCarveBake, CutBoxEmitsOneCarveForTheHost) {
    ManifestSpec spec = specWithLayers(1);
    StructurePlacement p = carve();
    p.cuts.push_back(BoxCut{{0.0, 0.0, 200.0}, {1500.0, 600.0, 400.0}});
    addStructure(&spec, box(500, 500, 0, 0.0), p);
    GameMap const map = bakeQuiet(spec, {flatImage(0)});
    EXPECT_GT(map.structures.size(), 1u);  // the host was cut into pieces
    ASSERT_EQ(map.regions.size(), 1u);
    EXPECT_TRUE(isCarveShaped(map.regions[0]));
    expectPolygonCorners(map, map.regions[0], expectedCorners(500, 500, 0.0, 2000, 1000));
    EXPECT_NEAR(map.regions[0].z_min_mm, -500.0, k_eps);  // the host's lowest z
}

// Standing on flat terrain at its bottom, a frustum carves the circle of its bottom radius.
TEST(MapCompileCarveBake, FrustumOnTheTerrainCarvesItsBottomRadiusIgnoringYaw) {
    for (double yaw : {0.0, 0.9}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, frustum(2000, 1000, 600, yaw), carve());
        GameMap const map = bakeQuiet(spec, {flatImage(0)});
        ASSERT_EQ(map.regions.size(), 1u);
        EXPECT_TRUE(isCarveShaped(map.regions[0]));
        expectCircle(map.regions[0], 2000, 1000, 1500);
    }
}

TEST(MapCompileCarveBake, SphereCarveIsACircleOfItsRadiusIgnoringYaw) {
    for (double yaw : {0.0, 0.9}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, sphere(-2000, 0, 0, yaw), carve());
        GameMap const map = bakeQuiet(spec, {flatImage(0)});
        ASSERT_EQ(map.regions.size(), 1u);
        EXPECT_TRUE(isCarveShaped(map.regions[0]));
        expectCircle(map.regions[0], -2000, 0, 1200);
    }
}

// --- bakeMap: inset ----------------------------------------------------------

TEST(MapCompileCarveBake, InsetShrinksEveryFootprint) {
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, box(0, 0, 0, 0.4), carve(0.0, 250.0));
    addStructure(&spec, frustum(5000, 5000, 600), carve(0.0, 250.0));  // bottom on the terrain
    addStructure(&spec, sphere(-5000, -5000, 0), carve(0.0, 250.0));
    GameMap const map = bakeQuiet(spec, {flatImage(0)});
    ASSERT_EQ(map.regions.size(), 3u);
    expectPolygonCorners(map, map.regions[0], expectedCorners(0, 0, 0.4, 1750, 750));
    expectCircle(map.regions[1], 5000, 5000, 1250);
    expectCircle(map.regions[2], -5000, -5000, 950);
}

TEST(MapCompileCarveBake, InsetBelowTheSmallerHalfExtentIsAccepted) {
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, box(0, 0, 0), carve(0.0, 999.0));  // half_y 1000 is the smaller
    GameMap const map = bakeQuiet(spec, {flatImage(0)});
    ASSERT_EQ(map.regions.size(), 1u);
    expectPolygonCorners(map, map.regions[0], expectedCorners(0, 0, 0.0, 1001, 1));
}

TEST(MapCompileCarveBake, InsetAtOrAboveTheSmallerHalfExtentFails) {
    for (double inset : {1000.0, 1001.0}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, box(0, 0, 0), carve(0.0, inset));
        EXPECT_PRED2(containsText, errorOf([&] { (void)bakeQuiet(spec, {flatImage(0)}); }),
                     "structure.carve_inset_mm leaves no footprint")
            << inset;
    }
}

TEST(MapCompileCarveBake, InsetAtTheRadiusFailsForFrustumAndSphere) {
    for (StructurePrimitive const& s : {frustum(0, 0, 0), sphere(0, 0, 0)}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, s, carve(0.0, s.radius_mm));
        EXPECT_PRED2(containsText, errorOf([&] { (void)bakeQuiet(spec, {flatImage(0)}); }),
                     "structure.carve_inset_mm leaves no footprint");
    }
}

// --- bakeMap: frustum, tapered box and sphere over sloped terrain ------------
//
// The slope: sample column ix has height 100 * ix mm, so x = -10 m + ix m stands at 0.1 x + 1 m.
// A bottom outline spanning x in [-1.5 m, 1.5 m] touches the cells of columns 8 to 12, whose
// samples run from 800 to 1200 mm: [lo, hi] = [800, 1200] before the clamp.

constexpr double k_slope_eps = 0.05;  // mm; the footprint follows float layer heights

LayerImage slopeImage() {
    std::vector<std::uint16_t> samples(k_grid * k_grid);
    for (std::uint32_t iy = 0; iy < k_grid; ++iy) {
        for (std::uint32_t ix = 0; ix < k_grid; ++ix) {
            samples[iy * k_grid + ix] = static_cast<std::uint16_t>(100 * ix);
        }
    }
    return makeImage(k_grid, k_grid, samples);
}

StructurePrimitive frustumSpan(double bottom_z, double top_z, double r_bottom, double r_top) {
    StructurePrimitive s = frustum(0, 0, 0.5 * (bottom_z + top_z));
    s.half_z_mm = 0.5 * (top_z - bottom_z);
    s.radius_mm = r_bottom;
    s.top_radius_mm = r_top;
    return s;
}

double frustumRadiusAt(double z, double bottom_z, double top_z, double r_bottom, double r_top) {
    return r_bottom + (z - bottom_z) / (top_z - bottom_z) * (r_top - r_bottom);
}

double carveRadius(StructurePrimitive const& s, StructurePlacement const& p, LayerImage image) {
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, s, p);
    GameMap const map = bakeQuiet(spec, {std::move(image)});
    EXPECT_EQ(map.regions.size(), 1u);
    EXPECT_EQ(map.regions.at(0).shape, RegionShape::k_circle);
    EXPECT_NEAR(map.regions.at(0).center_x_mm, s.center_x_mm, k_eps);
    EXPECT_NEAR(map.regions.at(0).center_y_mm, s.center_y_mm, k_eps);
    return map.regions.at(0).radius_mm;
}

TEST(MapCompileCarveSlope, NarrowingFrustumCarvesItsRadiusAtTheHighestTerrain) {
    // Spanning z 700..1900, both terrain extremes inside: r(hi) is the smaller.
    double const expected = frustumRadiusAt(1200, 700, 1900, 1500, 800);
    EXPECT_NEAR(carveRadius(frustumSpan(700, 1900, 1500, 800), carve(), slopeImage()), expected,
                k_slope_eps);
    EXPECT_NEAR(carveRadius(frustumSpan(700, 1900, 1500, 800), carve(0.0, 100.0), slopeImage()),
                expected - 100.0, k_slope_eps);
}

TEST(MapCompileCarveSlope, WideningFrustumCarvesItsRadiusAtTheLowestTerrain) {
    // The bottom circle of radius 800 spans x in [-0.8 m, 0.8 m]: columns 9..11, lo = 900.
    double const expected = frustumRadiusAt(900, 700, 1900, 800, 1500);
    EXPECT_NEAR(carveRadius(frustumSpan(700, 1900, 800, 1500), carve(), slopeImage()), expected,
                k_slope_eps);
}

TEST(MapCompileCarveSlope, TerrainRangeIsClampedToTheFrustumsZRange) {
    // Bottom above lo: lo clamps to the bottom.
    EXPECT_NEAR(carveRadius(frustumSpan(1000, 2200, 1500, 800), carve(), slopeImage()),
                frustumRadiusAt(1200, 1000, 2200, 1500, 800), k_slope_eps);
    // Widening frustum whose bottom is above lo: the clamped lo is the bottom, radius r_bottom.
    EXPECT_NEAR(carveRadius(frustumSpan(1000, 2200, 800, 1500), carve(), slopeImage()), 800.0,
                k_slope_eps);
    // Top below hi: hi clamps to the top, giving the top radius.
    EXPECT_NEAR(carveRadius(frustumSpan(0, 1000, 1500, 800), carve(), slopeImage()), 800.0,
                k_slope_eps);
}

// Only samples of cells the bottom outline's bounding rectangle touches count: a spike at the
// rectangle's corner sample narrows the carve, one a column farther out does not.
TEST(MapCompileCarveSlope, SamplesOfEveryCellTheBoundingRectangleTouchesCount) {
    StructurePrimitive const s = frustumSpan(0, 1200, 1500, 800);  // x, y in [-1.5 m, 1.5 m]
    LayerImage inside = flatImage(0);
    inside.samples[12 * k_grid + 12] = 1000;  // sample (2 m, 2 m): corner of cell (11, 11)
    LayerImage outside = flatImage(0);
    outside.samples[10 * k_grid + 13] = 1000;  // sample (3 m, 0): no touched cell holds it
    EXPECT_NEAR(carveRadius(s, carve(), inside), frustumRadiusAt(1000, 0, 1200, 1500, 800),
                k_slope_eps);
    EXPECT_NEAR(carveRadius(s, carve(), outside), 1500.0, k_slope_eps);
}

TEST(MapCompileCarveSlope, SphereCarvesItsNarrowerCrossSectionOverTheTerrain) {
    // Centre z 900, radius 1200: the bounding rectangle touches columns 8..12 (800..1200 mm);
    // hi is 300 from the centre, lo 100, so hi's cross-section is the smaller.
    StructurePrimitive const s = sphere(0, 0, 900);
    double const expected = std::sqrt(1200.0 * 1200.0 - 300.0 * 300.0);
    EXPECT_NEAR(carveRadius(s, carve(), slopeImage()), expected, k_slope_eps);
    EXPECT_NEAR(carveRadius(s, carve(0.0, 200.0), slopeImage()), expected - 200.0, k_slope_eps);
}

TEST(MapCompileCarveSlope, SphereBuriedUnderTheTerrainLeavesNoFootprint) {
    // Terrain at 1500 is above the sphere's top (1200): both bounds clamp to the top, radius 0.
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, sphere(0, 0, 0), carve());
    EXPECT_PRED2(containsText, errorOf([&] { (void)bakeQuiet(spec, {flatImage(1500)}); }),
                 "structure.carve_inset_mm leaves no footprint");
}

TEST(MapCompileCarveSlope, FrustumInsetAtTheNarrowerRadiusFails) {
    double const r = frustumRadiusAt(1200, 700, 1900, 1500, 800);
    EXPECT_NEAR(
        carveRadius(frustumSpan(700, 1900, 1500, 800), carve(0.0, std::floor(r)), slopeImage()),
        r - std::floor(r), k_slope_eps);
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, frustumSpan(700, 1900, 1500, 800), carve(0.0, std::ceil(r)));
    EXPECT_PRED2(containsText, errorOf([&] { (void)bakeQuiet(spec, {slopeImage()}); }),
                 "structure.carve_inset_mm leaves no footprint");
}

// A tapered box from z 800 to 1800 (half extents 2000 x 1000 x 500, top insets +x 400, -x 300,
// +y 200, -y 100) over terrain 800..1200: t(lo) = 0, t(hi) = 0.4, so each side moves in by
// 0.4 times its top inset.
StructurePrimitive taperedOnSlope() {
    StructurePrimitive s = box(0, 0, 1300);
    s.top_inset_pos_x_mm = 400.0;
    s.top_inset_neg_x_mm = 300.0;
    s.top_inset_pos_y_mm = 200.0;
    s.top_inset_neg_y_mm = 100.0;
    return s;
}

std::vector<RegionPoint> sides(double pos_x, double neg_x, double pos_y, double neg_y) {
    return {{pos_x, pos_y}, {-neg_x, pos_y}, {-neg_x, -neg_y}, {pos_x, -neg_y}};
}

TEST(MapCompileCarveSlope, TaperedBoxCarvesItsCrossSectionAtTheHighestTerrain) {
    for (double inset : {0.0, 50.0}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, taperedOnSlope(), carve(0.0, inset));
        GameMap const map = bakeQuiet(spec, {slopeImage()});
        ASSERT_EQ(map.regions.size(), 1u);
        expectPolygonCorners(
            map, map.regions[0],
            sides(2000 - 160 - inset, 2000 - 120 - inset, 1000 - 80 - inset, 1000 - 40 - inset),
            k_slope_eps);
    }
}

TEST(MapCompileCarveSlope, OverhangingTaperedBoxCarvesItsBottomRectangle) {
    // Negative top insets widen upward: the narrower section is at the bottom (t(lo) = 0).
    StructurePrimitive s = taperedOnSlope();
    s.top_inset_pos_x_mm = -400.0;
    s.top_inset_neg_x_mm = -300.0;
    s.top_inset_pos_y_mm = -200.0;
    s.top_inset_neg_y_mm = -100.0;
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, s, carve());
    GameMap const map = bakeQuiet(spec, {slopeImage()});
    ASSERT_EQ(map.regions.size(), 1u);
    expectPolygonCorners(map, map.regions[0], sides(2000, 2000, 1000, 1000), k_slope_eps);
}

// A wedge (half extents 2000 x 1000 x 500, its top rising along local +x) carves only where its
// top stands above the terrain: the -x side moves in, the other three sides stay.
TEST(MapCompileCarveSlope, WedgeHalfSunkInFlatTerrainCarvesOnlyItsRaisedHalf) {
    for (double yaw : {0.0, 0.8}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, wedge(1000, -2000, 0, yaw), carve());
        GameMap const map = bakeQuiet(spec, {flatImage(0)});
        ASSERT_EQ(map.regions.size(), 1u);
        std::vector<RegionPoint> expected;
        for (RegionPoint const& p : sides(2000, 0, 1000, 1000)) {
            expected.push_back({1000 + p.x_mm * std::cos(yaw) - p.y_mm * std::sin(yaw),
                                -2000 + p.x_mm * std::sin(yaw) + p.y_mm * std::cos(yaw)});
        }
        expectPolygonCorners(map, map.regions[0], expected, k_slope_eps);
    }
}

TEST(MapCompileCarveSlope, WedgeOnASlopeCarvesItsCrossSectionAtTheHighestTerrain) {
    // z 800..1800 over terrain 800..1200: the top meets 1200 at t = 0.4 of its rise, so the -x
    // side moves in by 0.4 times the full length 4000.
    for (double inset : {0.0, 50.0}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, wedge(0, 0, 1300, 0.0), carve(0.0, inset));
        GameMap const map = bakeQuiet(spec, {slopeImage()});
        ASSERT_EQ(map.regions.size(), 1u);
        expectPolygonCorners(map, map.regions[0],
                             sides(2000 - inset, 2000 - 1600 - inset, 1000 - inset, 1000 - inset),
                             k_slope_eps);
    }
}

TEST(MapCompileCarveSlope, WedgeBuriedToItsTopLeavesNoFootprint) {
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, wedge(0, 0, 0, 0.0), carve());
    EXPECT_PRED2(containsText, errorOf([&] { (void)bakeQuiet(spec, {flatImage(600)}); }),
                 "structure.carve_inset_mm leaves no footprint");
}

TEST(MapCompileCarveSlope, TaperedBoxInsetLeavingNoWidthFails) {
    // Along y the sides sit at +920 and -960: an inset of 930 leaves 20 mm, 950 leaves -20 mm.
    ManifestSpec ok = specWithLayers(1);
    addStructure(&ok, taperedOnSlope(), carve(0.0, 930.0));
    EXPECT_EQ(bakeQuiet(ok, {slopeImage()}).regions.size(), 1u);
    ManifestSpec bad = specWithLayers(1);
    addStructure(&bad, taperedOnSlope(), carve(0.0, 950.0));
    EXPECT_PRED2(containsText, errorOf([&] { (void)bakeQuiet(bad, {slopeImage()}); }),
                 "structure.carve_inset_mm leaves no footprint");
}

// --- bakeMap: z range --------------------------------------------------------

TEST(MapCompileCarveBake, ZMinIsTheLowestZPlusTheBottom) {
    for (double bottom : {-300.0, 0.0, 400.0}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, box(0, 0, 100), carve(bottom));         // lowest z -400
        addStructure(&spec, frustum(5000, 0, 200), carve(bottom));  // lowest z -400
        addStructure(&spec, sphere(-5000, 0, 300), carve(bottom));  // lowest z -900
        GameMap const map = bakeQuiet(spec, {flatImage(0)});
        ASSERT_EQ(map.regions.size(), 3u);
        EXPECT_NEAR(map.regions[0].z_min_mm, 100.0 - 500.0 + bottom, k_eps) << bottom;
        EXPECT_NEAR(map.regions[1].z_min_mm, 200.0 - 600.0 + bottom, k_eps) << bottom;
        EXPECT_NEAR(map.regions[2].z_min_mm, 300.0 - 1200.0 + bottom, k_eps) << bottom;
    }
}

TEST(MapCompileCarveBake, ZMinFollowsAGroundRelativeStructure) {
    for (double bottom : {-300.0, 0.0, 400.0}) {
        ManifestSpec spec = specWithLayers(1);
        StructurePlacement p = carve(bottom);
        p.ground_relative = true;
        addStructure(&spec, box(0, 0, 200), p);
        GameMap const map = bakeQuiet(spec, {flatImage(700)});
        ASSERT_EQ(map.regions.size(), 1u);
        ASSERT_EQ(map.structures.size(), 1u);
        EXPECT_NEAR(map.structures[0].center_z_mm, 900.0, k_height_eps);
        EXPECT_NEAR(map.regions[0].z_min_mm, map.structures[0].center_z_mm - 500.0 + bottom, k_eps)
            << bottom;
    }
}

TEST(MapCompileCarveBake, ZMaxIsTheHighestSamplePlusTheSkyMarginOnOneLayer) {
    std::vector<std::uint16_t> samples(k_grid * k_grid, 100);
    samples[37] = 1700;  // the highest sample, far from the structure
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, box(0, 0, 0), carve());
    GameMap const map = bakeQuiet(spec, {makeImage(k_grid, k_grid, samples)});
    ASSERT_EQ(map.regions.size(), 1u);
    EXPECT_NEAR(highestSampleMm(map), 1700.0, k_height_eps);
    EXPECT_NEAR(map.regions[0].z_max_mm, highestSampleMm(map) + k_carve_sky_margin_mm, k_eps);
}

TEST(MapCompileCarveBake, ZMaxIsTheHighestSampleOfAnyLayerPlusTheSkyMargin) {
    std::vector<LayerImage> images = slabImages();
    images[2].samples[100] = 4600;  // the slab's top layer holds the highest sample
    ManifestSpec spec = specWithLayers(3);
    addStructure(&spec, box(0, 0, 0), carve());
    GameMap const map = bakeQuiet(spec, images);
    ASSERT_EQ(map.regions.size(), 1u);
    EXPECT_NEAR(highestSampleMm(map), 4600.0, k_height_eps);
    EXPECT_NEAR(map.regions[0].z_max_mm, highestSampleMm(map) + k_carve_sky_margin_mm, k_eps);
}

TEST(MapCompileCarveBake, StructureWhoseCarveBottomLiesAboveAllTerrainFails) {
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, box(0, 0, 0), {});
    addStructure(&spec, box(0, 0, 500.0 + 1000.0 + k_carve_sky_margin_mm), carve());
    EXPECT_PRED2(containsText, errorOf([&] { (void)bakeQuiet(spec, {flatImage(1000)}); }),
                 "bake: structure 1 carves nothing: its carve bottom lies above the terrain");
}

TEST(MapCompileCarveBake, CarveBottomRaisedAboveTheTopFails) {
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, box(0, 0, 0), carve(2000.0 + k_carve_sky_margin_mm));
    EXPECT_PRED2(containsText, errorOf([&] { (void)bakeQuiet(spec, {flatImage(1000)}); }),
                 "bake: structure 0 carves nothing: its carve bottom lies above the terrain");
}

// --- bakeMap: kinds that cannot carve ----------------------------------------

TEST(MapCompileCarveBake, CarvingArcOrBendFails) {
    StructurePrimitive arc;
    arc.kind = StructureKind::k_arc;
    arc.radius_mm = 1000.0;
    arc.sweep_rad = 3.14159265358979323846;
    arc.length_mm = 4000.0;
    arc.thickness_mm = 300.0;
    StructurePrimitive bend = arc;
    bend.kind = StructureKind::k_bend;
    bend.sweep_rad = 1.5707963267948966;
    bend.bend_radius_mm = 3000.0;
    bend.bend_rad = 1.5707963267948966;
    for (StructurePrimitive const& s : {arc, bend}) {
        ManifestSpec spec = specWithLayers(1);
        addStructure(&spec, s, carve());
        EXPECT_PRED2(containsText, errorOf([&] { (void)bakeQuiet(spec, {flatImage(0)}); }),
                     "structure.carve_terrain: not supported for an arc or bend");
    }
}

// --- bakeMap: order and mirror -----------------------------------------------

TEST(MapCompileCarveBake, CarvesFollowEveryAuthoredRegionAndKeepAuthoredOrder) {
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, box(-5000, 0, 0), carve());
    addRegion(&spec, zSpanVoidCircle(0, 6000, 1000));
    addStructure(&spec, sphere(5000, 0, 0), carve());
    addRegion(&spec, zSpanVoidCircle(0, -6000, 700));
    GameMap const map = bakeQuiet(spec, {flatImage(0)});
    ASSERT_EQ(map.regions.size(), 4u);
    EXPECT_NEAR(map.regions[0].radius_mm, 1000.0, k_eps);
    EXPECT_NEAR(map.regions[1].radius_mm, 700.0, k_eps);
    EXPECT_EQ(map.regions[2].shape, RegionShape::k_polygon);
    EXPECT_NEAR(centreOf(map, map.regions[2]).x_mm, -5000.0, k_eps);
    expectCircle(map.regions[3], 5000, 0, 1200);
}

struct MirrorCase {
    MirrorMode mode;
    std::size_t copies;
};

// With mirror on, the carves come after every authored region and its copies, one per structure
// copy, each footprint centred on one structure copy.
TEST(MapCompileCarveBake, MirrorGivesOneCarvePerStructureCopyAfterTheAuthoredRegions) {
    for (MirrorCase const c : {MirrorCase{MirrorMode::k_e, 2}, MirrorCase{MirrorMode::k_n, 2},
                               MirrorCase{MirrorMode::k_ne, 4}}) {
        ManifestSpec spec = specWithLayers(1);
        spec.mirror = c.mode;
        addRegion(&spec, zSpanVoidCircle(3000, 3000, 700));
        addStructure(&spec, box(6000, 5000, 0, 0.3), carve());
        GameMap const map = bakeQuiet(spec, {flatImage(0)});
        ASSERT_EQ(map.structures.size(), c.copies);
        ASSERT_EQ(map.regions.size(), 2 * c.copies);
        for (std::size_t i = 0; i < c.copies; ++i) {
            EXPECT_EQ(map.regions[i].shape, RegionShape::k_circle) << i;
            EXPECT_NEAR(map.regions[i].radius_mm, 700.0, k_eps) << i;
        }
        std::vector<bool> matched(c.copies, false);
        for (std::size_t i = c.copies; i < map.regions.size(); ++i) {
            Region const& r = map.regions[i];
            EXPECT_TRUE(isCarveShaped(r)) << i;
            RegionPoint const centre = centreOf(map, r);
            bool hit = false;
            for (std::size_t k = 0; k < c.copies; ++k) {
                StructurePrimitive const& s = map.structures[k];
                if (!matched[k] && std::abs(s.center_x_mm - centre.x_mm) < k_eps &&
                    std::abs(s.center_y_mm - centre.y_mm) < k_eps) {
                    matched[k] = hit = true;
                    expectPolygonCorners(
                        map, r,
                        expectedCorners(s.center_x_mm, s.center_y_mm, s.yaw_rad, 2000, 1000));
                    break;
                }
            }
            EXPECT_TRUE(hit) << "carve " << i << " coincides with no structure copy";
        }
    }
}

TEST(MapCompileCarveBake, StructureOptedOutOfMirrorGivesOneCarve) {
    ManifestSpec spec = specWithLayers(1);
    spec.mirror = MirrorMode::k_ne;
    addRegion(&spec, zSpanVoidCircle(3000, 3000, 700));
    StructurePlacement p = carve();
    p.mirror = false;
    addStructure(&spec, box(6000, 5000, 0), p);
    GameMap const map = bakeQuiet(spec, {flatImage(0)});
    ASSERT_EQ(map.structures.size(), 1u);
    ASSERT_EQ(map.regions.size(), 5u);  // four region copies, one carve
    EXPECT_TRUE(isCarveShaped(map.regions[4]));
    expectPolygonCorners(map, map.regions[4], expectedCorners(6000, 5000, 0.0, 2000, 1000));
}

// --- bakeMap: orientation ----------------------------------------------------

struct Orientation {
    bool flip_x;
    int turns;
};

TEST(MapCompileCarveBake, CarveFootprintFollowsItsStructureThroughFlipAndQuarterTurns) {
    for (Orientation const o : {Orientation{true, 0}, Orientation{false, 1}, Orientation{false, 2},
                                Orientation{false, 3}, Orientation{true, 1}}) {
        ManifestSpec spec = specWithLayers(1);
        spec.flip_x = o.flip_x;
        spec.rotate_quarter_turns = o.turns;
        addStructure(&spec, box(3000, 1000, 0, 0.5), carve(0.0, 100.0));
        addStructure(&spec, wedge(-4000, -3000, 500, -0.7), carve());
        addStructure(&spec, sphere(-3000, 5000, 0), carve());
        GameMap const map = bakeQuiet(spec, {flatImage(0)});
        ASSERT_EQ(map.structures.size(), 3u);
        ASSERT_EQ(map.regions.size(), 3u);
        for (std::size_t i = 0; i < 2; ++i) {
            StructurePrimitive const& s = map.structures[i];
            double const inset = i == 0 ? 100.0 : 0.0;
            expectPolygonCorners(map, map.regions[i],
                                 expectedCorners(s.center_x_mm, s.center_y_mm, s.yaw_rad,
                                                 2000 - inset, 1000 - inset));
        }
        expectCircle(map.regions[2], map.structures[2].center_x_mm, map.structures[2].center_y_mm,
                     1200);
    }
}

// --- bakeMap: ground_relative ------------------------------------------------

TEST(MapCompileCarveGroundRelative, OneLayerWithoutRegionsStandsOnLayerZero) {
    ManifestSpec spec = specWithLayers(1);
    StructurePlacement p;
    p.ground_relative = true;
    addStructure(&spec, box(0, 0, 500), p);
    GameMap const map = bakeQuiet(spec, {flatImage(1200)});
    EXPECT_NEAR(map.structures[0].center_z_mm, 1700.0, k_height_eps);
}

TEST(MapCompileCarveGroundRelative, StructureOverASlabStandsOnTheSlabsTop) {
    ManifestSpec spec = specWithLayers(3);
    StructurePlacement p;
    p.ground_relative = true;
    addStructure(&spec, box(0, 0, 500), p);
    GameMap const map = bakeQuiet(spec, slabImages());
    EXPECT_NEAR(map.structures[0].center_z_mm, 4000.0 + 500.0, k_height_eps);
}

TEST(MapCompileCarveGroundRelative, StructureInAVoidShaftStandsOnTheSurfaceUnderIt) {
    ManifestSpec spec = specWithLayers(3);
    Region shaft;
    shaft.shape = RegionShape::k_circle;
    shaft.sign = RegionSign::k_void;
    shaft.extent = RegionExtent::k_layer_gap;
    shaft.base_layer = 1;
    shaft.radius_mm = 3000.0;
    addRegion(&spec, shaft);
    StructurePlacement p;
    p.ground_relative = true;
    addStructure(&spec, box(0, 0, 500), p);
    GameMap const map = bakeQuiet(spec, slabImages());
    EXPECT_NEAR(map.structures[0].center_z_mm, 0.0 + 500.0, k_height_eps);
}

TEST(MapCompileCarveGroundRelative, CarvingStructureStandsOnTheUncutSurface) {
    ManifestSpec spec = specWithLayers(1);
    StructurePlacement p = carve();
    p.ground_relative = true;
    addStructure(&spec, box(0, 0, 200), p);  // lowest z 300 below the 1000 terrain
    GameMap const map = bakeQuiet(spec, {flatImage(1000)});
    ASSERT_EQ(map.regions.size(), 1u);
    EXPECT_NEAR(map.structures[0].center_z_mm, 1200.0, k_height_eps);
    EXPECT_NEAR(map.regions[0].z_min_mm, 700.0, k_height_eps);
}

TEST(MapCompileCarveGroundRelative, ObjectiveInsideACarveStandsOnItsFloor) {
    ManifestSpec spec = specWithLayers(1);
    addStructure(&spec, box(0, 0, 0), carve(200.0));  // floor at -500 + 200
    MapObjective o;
    o.x_mm = 0.0;
    o.y_mm = 0.0;
    o.z_mm = 0.0;
    spec.objectives.push_back(o);
    spec.objective_placements.push_back(ObjectivePlacement{.ground_relative = true});
    GameMap const map = bakeQuiet(spec, {flatImage(1000)});
    ASSERT_EQ(map.regions.size(), 1u);
    ASSERT_EQ(map.objectives.size(), 1u);
    EXPECT_NEAR(map.objectives[0].z_mm, map.regions[0].z_min_mm, k_eps);
    EXPECT_LT(map.objectives[0].z_mm, 1000.0);
}

}  // namespace
}  // namespace unbound
