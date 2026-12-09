/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Terrain paints through the map pipeline: manifest parse, bake validation, orientation,
// serializeManifest/exportMap and the .map.ubd round trip.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/paint_outline.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/terrain_paint.hpp"
#include "unbound/structure/layer_style.hpp"

namespace unbound {
namespace {

constexpr double k_pi = 3.14159265358979323846;

std::string tempDir() {
    char const* d = std::getenv("TEST_TMPDIR");
    return std::string(d != nullptr ? d : ".");
}

LayerImage flatImage(std::uint16_t sample) {
    LayerImage image;
    image.width = 3;
    image.height = 3;
    image.samples.assign(9, sample);
    return image;
}

// `count` flat stacked layers, 3x3 pixels at 4000 mm.
ManifestSpec specWithLayers(int count) {
    ManifestSpec spec;
    spec.cell_size_mm = 4000.0;
    for (int i = 0; i < count; ++i) {
        LayerSource src;
        src.heightmap_path = "layer" + std::to_string(i) + ".png";
        src.z_zero_mm = 0.0;
        src.z_step_mm = 1.0;
        spec.layers.push_back(src);
    }
    return spec;
}

std::vector<LayerImage> imagesFor(int count) {
    std::vector<LayerImage> images;
    for (int i = 0; i < count; ++i) {
        images.push_back(flatImage(static_cast<std::uint16_t>(100 + 2000 * i)));
    }
    return images;
}

std::uint32_t maskOf(std::initializer_list<std::uint32_t> layers) {
    std::uint32_t m = 0;
    for (std::uint32_t l : layers) {
        m |= 1u << l;
    }
    return m;
}

TerrainPaint paint(std::vector<PaintVertex> outline, std::uint32_t mask) {
    TerrainPaint p;
    p.outline = std::move(outline);
    p.layer_mask = mask;
    p.fill_color = LayerRgba{0.25f, 0.5f, 0.75f, 1.0f};
    p.grid_color = LayerRgba{1.0f, 0.0f, 0.5f, 0.5f};
    return p;
}

std::vector<PaintVertex> circleOutline(double r) { return {{r, 0, 180}, {-r, 0, 180}}; }

// An asymmetric outline with an outward, an inward and a straight edge.
std::vector<PaintVertex> mixedOutline() {
    return {{0, 0, 0}, {3000, 500, 90}, {2500, 2500, 0}, {-500, 1500, -45}};
}

// A regular `n`-gon of radius 1000 mm about the origin, all edges straight.
std::vector<PaintVertex> regularPolygon(std::uint32_t n) {
    std::vector<PaintVertex> out;
    for (std::uint32_t k = 0; k < n; ++k) {
        double const t = 2 * k_pi * k / n;
        out.push_back({1000 * std::cos(t), 1000 * std::sin(t), 0});
    }
    return out;
}

template <class F>
void expectThrowWith(F&& f, std::string const& needle) {
    try {
        f();
        ADD_FAILURE() << "no throw, expected: " << needle;
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find(needle), std::string::npos)
            << "message: " << e.what() << "\nexpected to contain: " << needle;
    }
}

std::string manifestWithPaints(std::string const& paints_json) {
    return R"json({ "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1 },
                  { "heightmap": "l1.png", "z_zero_mm": 0, "z_step_mm": 1 },
                  { "heightmap": "l2.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "terrain_paints": )json" +
           paints_json + " }";
}

std::string const k_valid_entry =
    R"json({ "layers": [0], "points_mm": [[0, 0], [1000, 0], [1000, 1000]],
             "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] })json";

// --- parse --------------------------------------------------------------------------------

TEST(TerrainPaintParse, AbsentKeyLeavesNoPaints) {
    ManifestSpec const spec = parseManifest(
        R"json({ "cell_size_mm": 4000,
                 "layers": [ { "heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1 } ] })json");
    EXPECT_TRUE(spec.terrain_paints.empty());
}

TEST(TerrainPaintParse, ReadsEntriesInOrder) {
    ManifestSpec const spec = parseManifest(manifestWithPaints(R"json([
      { "layers": [2, 0], "points_mm": [[3000, 0], [-3000, 0]], "arc_deg": [180, -170],
        "fill_color": [0.25, 0.5, 0.75, 1], "grid_color": [1, 0, 0.5, 0.5] },
      { "layers": [1], "points_mm": [[0, 0], [1000, 0], [1000, 1000]],
        "fill_color": [0, 1, 0, 1], "grid_color": [0, 0, 1, 1] } ])json"));
    ASSERT_EQ(spec.terrain_paints.size(), 2u);
    TerrainPaint const& a = spec.terrain_paints[0];
    EXPECT_EQ(a.layer_mask, maskOf({0, 2}));
    EXPECT_EQ(a.outline, (std::vector<PaintVertex>{{3000, 0, 180}, {-3000, 0, -170}}));
    EXPECT_EQ(a.fill_color, (LayerRgba{0.25f, 0.5f, 0.75f, 1.0f}));
    EXPECT_EQ(a.grid_color, (LayerRgba{1.0f, 0.0f, 0.5f, 0.5f}));
    TerrainPaint const& b = spec.terrain_paints[1];
    EXPECT_EQ(b.layer_mask, maskOf({1}));
    // Absent arc_deg: every edge straight.
    EXPECT_EQ(b.outline, (std::vector<PaintVertex>{{0, 0, 0}, {1000, 0, 0}, {1000, 1000, 0}}));
    EXPECT_EQ(b.fill_color, (LayerRgba{0.0f, 1.0f, 0.0f, 1.0f}));
}

TEST(TerrainPaintParse, AcceptsTheHighestLayerIndex) {
    ManifestSpec const spec = parseManifest(
        manifestWithPaints("[{ \"layers\": [" + std::to_string(k_max_terrain_paint_layer) +
                           R"json(], "points_mm": [[0, 0], [1000, 0], [1000, 1000]],
             "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] }])json"));
    ASSERT_EQ(spec.terrain_paints.size(), 1u);
    EXPECT_EQ(spec.terrain_paints[0].layer_mask, 1u << k_max_terrain_paint_layer);
}

TEST(TerrainPaintParse, RejectsANonArray) {
    expectThrowWith([] { (void)parseManifest(manifestWithPaints(R"json({ "a": 1 })json")); },
                    "manifest.terrain_paints must be an array");
}

TEST(TerrainPaintParse, RejectsAnUnknownField) {
    expectThrowWith(
        [] {
            (void)parseManifest(manifestWithPaints("[" + k_valid_entry + R"json(,
              { "layers": [0], "points_mm": [[0, 0], [1000, 0], [1000, 1000]], "colour": 1,
                "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] } ])json"));
        },
        "manifest.terrain_paints[1]: unknown field \"colour\"");
}

TEST(TerrainPaintParse, RejectsBadLayerLists) {
    std::string const expected =
        "manifest.terrain_paints[0]: layers must be a non-empty array of "
        "distinct integers in [0, " +
        std::to_string(k_max_terrain_paint_layer) + "]";
    std::string const over = std::to_string(k_max_terrain_paint_layer + 1);
    for (std::string const& layers :
         {std::string("[]"), std::string("[1, 1]"), std::string("[-1]"), "[" + over + "]",
          std::string("[0.5]"), std::string("3"), std::string("[\"0\"]")}) {
        expectThrowWith(
            [&] {
                (void)parseManifest(
                    manifestWithPaints(R"json([{ "layers": )json" + layers +
                                       R"json(, "points_mm": [[0, 0], [1000, 0], [1000, 1000]],
                       "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] }])json"));
            },
            expected);
    }
}

TEST(TerrainPaintParse, RejectsAnArcListOfTheWrongLength) {
    for (std::string const& arcs : {"[0, 90]", "[0, 90, 0, 0]", "[]"}) {
        expectThrowWith(
            [&] {
                (void)parseManifest(manifestWithPaints(
                    R"json([{ "layers": [0], "points_mm": [[0, 0], [1000, 0], [1000, 1000]],
                       "arc_deg": )json" +
                    arcs +
                    R"json(, "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] }])json"));
            },
            "manifest.terrain_paints[0]: arc_deg must have one entry per point");
    }
}

TEST(TerrainPaintParse, RejectsPointsThatAreNotXyPairs) {
    for (std::string const& pts :
         {std::string("3"), std::string("[[0, 0], [1, 2, 3], [5, 5]]"),
          std::string("[[0, 0], [1], [5, 5]]"), std::string("[[0, 0], [], [5, 5]]"),
          std::string("{ \"x\": 0 }"), std::string("[[0, 0], 4, [5, 5]]")}) {
        expectThrowWith(
            [&] {
                (void)parseManifest(manifestWithPaints(
                    "[" + k_valid_entry + R"json(, { "layers": [0], "points_mm": )json" + pts +
                    R"json(, "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] }])json"));
            },
            "manifest.terrain_paints[1].points_mm: expected [x, y] pairs");
    }
}

TEST(TerrainPaintParse, RejectsANonNumericCoordinate) {
    for (std::string const& pts :
         {std::string("[[0, 0], [\"a\", 1], [5, 5]]"), std::string("[[0, 0], [1, null], [5, 5]]"),
          std::string("[[0, 0], [1, [2]], [5, 5]]")}) {
        expectThrowWith(
            [&] {
                (void)parseManifest(manifestWithPaints(
                    "[" + k_valid_entry + R"json(, { "layers": [0], "points_mm": )json" + pts +
                    R"json(, "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] }])json"));
            },
            "manifest.terrain_paints[1].points_mm: expected a number");
    }
}

TEST(TerrainPaintParse, RejectsANonObjectEntry) {
    for (std::string const& entry : {"7", "[1, 2]", "\"paint\""}) {
        expectThrowWith(
            [&] {
                (void)parseManifest(manifestWithPaints("[" + k_valid_entry + ", " + entry + "]"));
            },
            "manifest.terrain_paints[1]: expected an object");
    }
}

TEST(TerrainPaintParse, RejectsMissingOrMistypedFieldsNamingTheEntry) {
    for (std::string const& entry : {
             std::string(R"json({ "layers": [0], "points_mm": [[0, 0], [1000, 0], [1000, 1000]],
                                  "grid_color": [0, 0, 0, 1] })json"),
             std::string(R"json({ "layers": [0], "points_mm": [[0, 0], [1000, 0], [1000, 1000]],
                                  "fill_color": [1, 0, 0, 1] })json"),
             std::string(R"json({ "layers": [0],
                                  "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] })json"),
             std::string(R"json({ "points_mm": [[0, 0], [1000, 0], [1000, 1000]],
                                  "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] })json"),
             std::string(R"json({ "layers": [0], "points_mm": [[0, 0], [1000, 0], [1000, 1000]],
                                  "fill_color": [2, 0, 0, 1], "grid_color": [0, 0, 0, 1] })json"),
             std::string("7"),
         }) {
        expectThrowWith(
            [&] {
                (void)parseManifest(manifestWithPaints("[" + k_valid_entry + ", " + entry + "]"));
            },
            "manifest.terrain_paints[1]");
    }
}

// --- bake ---------------------------------------------------------------------------------

TEST(TerrainPaintBake, CopiesParsedPaintsInOrder) {
    ManifestSpec const spec = parseManifest(manifestWithPaints(R"json([
      { "layers": [0, 1], "points_mm": [[3000, 0], [-3000, 0]], "arc_deg": [180, 180],
        "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] },
      { "layers": [2], "points_mm": [[0, 0], [3000, 500], [2500, 2500], [-500, 1500]],
        "arc_deg": [0, 90, 0, -45], "fill_color": [0, 1, 0, 0.5], "grid_color": [1, 1, 1, 1] } ])json"));
    GameMap const map = bakeMap(spec, imagesFor(3));
    EXPECT_EQ(map.terrain_paints, spec.terrain_paints);
}

TEST(TerrainPaintBake, RejectsAnInvalidOutlineWithItsMessage) {
    ManifestSpec spec = specWithLayers(1);
    spec.terrain_paints = {paint(regularPolygon(4), 1u),
                           paint({{0, 0, 0}, {1000, 0, 0}, {1000, 0, 0}}, 1u)};
    std::string const reason = *paintOutlineError(spec.terrain_paints[1].outline);
    expectThrowWith([&] { (void)bakeMap(spec, imagesFor(1)); },
                    "bake: terrain_paints[1] " + reason);

    spec.terrain_paints = {paint({{0, 0, 90}, {1000, 0, 0}}, 1u)};
    expectThrowWith([&] { (void)bakeMap(spec, imagesFor(1)); },
                    "bake: terrain_paints[0] a two-point outline needs two arcs");
}

TEST(TerrainPaintBake, LayerIndexMustExist) {
    int const layers = 3;
    ManifestSpec spec = specWithLayers(layers);
    spec.terrain_paints = {paint(regularPolygon(4), maskOf({0, layers - 1}))};
    EXPECT_NO_THROW((void)bakeMap(spec, imagesFor(layers)));

    spec.terrain_paints.push_back(paint(regularPolygon(4), maskOf({0, layers})));
    expectThrowWith([&] { (void)bakeMap(spec, imagesFor(layers)); },
                    "bake: terrain_paints[1] layer " + std::to_string(layers) + " does not exist");
}

TEST(TerrainPaintBake, PaintsPerLayerCap) {
    ASSERT_LE(3 * (k_max_terrain_paints_per_layer + 1), k_max_terrain_paint_edges_per_layer);
    ManifestSpec spec = specWithLayers(3);
    for (std::uint32_t i = 0; i < k_max_terrain_paints_per_layer; ++i) {
        spec.terrain_paints.push_back(paint(regularPolygon(3), maskOf({1})));
    }
    // Another layer's paint does not count against layer 1.
    spec.terrain_paints.insert(spec.terrain_paints.begin(), paint(regularPolygon(3), maskOf({0})));
    EXPECT_NO_THROW((void)bakeMap(spec, imagesFor(3)));

    spec.terrain_paints.push_back(paint(regularPolygon(3), maskOf({0, 1})));
    std::string const over_index = std::to_string(k_max_terrain_paints_per_layer + 1);
    expectThrowWith([&] { (void)bakeMap(spec, imagesFor(3)); },
                    "bake: terrain_paints[" + over_index + "] layer 1 has more than " +
                        std::to_string(k_max_terrain_paints_per_layer) + " paints");
}

TEST(TerrainPaintBake, EdgesPerLayerCap) {
    // Spread exactly the edge cap over as few paints as the paint cap allows.
    std::uint32_t const count = k_max_terrain_paints_per_layer;
    ASSERT_GE(k_max_terrain_paint_edges_per_layer, 3 * count);
    ManifestSpec spec = specWithLayers(1);
    std::uint32_t remaining = k_max_terrain_paint_edges_per_layer;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint32_t const n = (i + 1 == count) ? remaining : remaining / (count - i);
        spec.terrain_paints.push_back(paint(regularPolygon(n), 1u));
        remaining -= n;
    }
    ASSERT_EQ(remaining, 0u);
    EXPECT_NO_THROW((void)bakeMap(spec, imagesFor(1)));

    // One more vertex on the second paint: it is the first to cross the cap.
    spec.terrain_paints[1] = paint(
        regularPolygon(static_cast<std::uint32_t>(spec.terrain_paints[1].outline.size()) + 1), 1u);
    expectThrowWith([&] { (void)bakeMap(spec, imagesFor(1)); },
                    "bake: terrain_paints[" + std::to_string(count - 1) +
                        "] layer 0 has more than " +
                        std::to_string(k_max_terrain_paint_edges_per_layer) + " paint edges");
}

// Per paint: outline first, then each mask bit ascending (existence, paint cap, edge cap).
TEST(TerrainPaintBake, ChecksTheOutlineFirstThenEachLayerBitAscending) {
    ManifestSpec spec = specWithLayers(3);
    spec.terrain_paints = {paint({{0, 0, 0}, {1000, 0, 0}, {2000, 0, 0}}, maskOf({5}))};
    expectThrowWith([&] { (void)bakeMap(spec, imagesFor(3)); },
                    "bake: terrain_paints[0] encloses no area");

    spec.terrain_paints.clear();
    for (std::uint32_t i = 0; i < k_max_terrain_paints_per_layer; ++i) {
        spec.terrain_paints.push_back(paint(regularPolygon(3), maskOf({1})));
    }
    spec.terrain_paints.push_back(paint(regularPolygon(3), maskOf({1, 5})));
    std::string const at =
        "bake: terrain_paints[" + std::to_string(k_max_terrain_paints_per_layer) + "] ";
    expectThrowWith(
        [&] { (void)bakeMap(spec, imagesFor(3)); },
        at + "layer 1 has more than " + std::to_string(k_max_terrain_paints_per_layer) + " paints");

    spec.terrain_paints.back().layer_mask = maskOf({0, 5});
    expectThrowWith([&] { (void)bakeMap(spec, imagesFor(3)); }, at + "layer 5 does not exist");
}

TEST(TerrainPaintBake, APaintMayReachBeyondTheMap) {
    ManifestSpec spec = specWithLayers(1);
    spec.terrain_paints = {paint(circleOutline(1.0e6), 1u)};
    GameMap const map = bakeMap(spec, imagesFor(1));
    EXPECT_EQ(map.terrain_paints, spec.terrain_paints);
}

// --- orientation --------------------------------------------------------------------------

TEST(TerrainPaintOrientation, FlipAndQuarterTurnsKeepTheInsideTestRigid) {
    ManifestSpec spec = specWithLayers(1);
    spec.terrain_paints = {paint(mixedOutline(), 1u), paint(circleOutline(2000), 1u)};
    ASSERT_FALSE(paintOutlineError(spec.terrain_paints[0].outline).has_value());
    GameMap const map = bakeMap(spec, imagesFor(1));
    ASSERT_EQ(map.terrain_paints.size(), 2u);

    for (bool flip : {false, true}) {
        for (int turns = 0; turns < 4; ++turns) {
            GameMap const t = transformMapOrientation(map, flip, turns);
            ASSERT_EQ(t.terrain_paints.size(), map.terrain_paints.size());
            for (std::size_t i = 0; i < map.terrain_paints.size(); ++i) {
                auto const& before = map.terrain_paints[i];
                auto const& after = t.terrain_paints[i];
                EXPECT_EQ(after.layer_mask, before.layer_mask);
                EXPECT_EQ(after.fill_color, before.fill_color);
                EXPECT_EQ(after.grid_color, before.grid_color);
                int checked = 0;
                for (double x = -3000; x <= 4000; x += 125) {
                    for (double y = -3000; y <= 4000; y += 125) {
                        if (paintOutlineDistanceMm(before.outline, x, y) < 1.0) {
                            continue;
                        }
                        RegionPoint const p =
                            rotatePointQuarterTurns(RegionPoint{flip ? -x : x, y}, turns);
                        EXPECT_EQ(pointInPaintOutline(after.outline, p.x_mm, p.y_mm),
                                  pointInPaintOutline(before.outline, x, y))
                            << "paint " << i << " flip " << flip << " turns " << turns << " at "
                            << x << ", " << y;
                        ++checked;
                    }
                }
                EXPECT_GT(checked, 0);
            }
        }
    }
}

// --- round trips --------------------------------------------------------------------------

TEST(TerrainPaintRoundTrip, SaveLoadKeepsEveryField) {
    GameMap map = bakeMap(specWithLayers(3), imagesFor(3));
    std::string const path = tempDir() + "/terrain_paint_round_trip.map.ubd";
    for (std::vector<TerrainPaint> const& paints : {
             std::vector<TerrainPaint>{},
             std::vector<TerrainPaint>{paint(circleOutline(1234.5), maskOf({0, 2}))},
             std::vector<TerrainPaint>{paint(mixedOutline(), maskOf({1})),
                                       paint(circleOutline(800), maskOf({0, 31}))},
         }) {
        map.terrain_paints = paints;
        saveMap(map, path);
        GameMap const loaded = loadMap(path);
        EXPECT_EQ(loaded.terrain_paints, paints);
    }
}

TEST(TerrainPaintRoundTrip, SerializeThenParseGivesEqualPaints) {
    ManifestSpec spec = specWithLayers(3);
    spec.terrain_paints = {paint(mixedOutline(), maskOf({2, 0})),
                           paint(regularPolygon(5), maskOf({1})),
                           paint(circleOutline(1500), maskOf({0, 1, 2}))};
    ManifestSpec const re = parseManifest(serializeManifest(spec));
    EXPECT_EQ(re.terrain_paints, spec.terrain_paints);
}

TEST(TerrainPaintRoundTrip, ExportThenCompileGivesEqualPaints) {
    ManifestSpec spec = specWithLayers(3);
    spec.terrain_paints = {paint(circleOutline(3000), maskOf({0, 1})),
                           paint(mixedOutline(), maskOf({2})),
                           paint(regularPolygon(6), maskOf({1}))};
    GameMap const src = bakeMap(spec, imagesFor(3));
    std::string const dir = tempDir() + "/terrain_paint_export";
    exportMap(src, dir, "p");
    GameMap const re = compileMap(dir + "/p.json");
    EXPECT_EQ(re.terrain_paints, src.terrain_paints);
}

// --- smoke --------------------------------------------------------------------------------

// A 3-layer map authored as files: a circle on layers 0 and 1, an arc-edged polygon on layer 2;
// compiled, saved, loaded, and every probe point classified the same before and after.
TEST(TerrainPaintSmoke, CompileSaveLoadKeepsThePaintsInsideAnswers) {
    std::string const dir = tempDir() + "/terrain_paint_smoke";
    std::filesystem::create_directories(dir);
    std::vector<LayerImage> const images = imagesFor(3);
    for (int i = 0; i < 3; ++i) {
        writeHeightmapPng(dir + "/l" + std::to_string(i) + ".png",
                          images[static_cast<std::size_t>(i)]);
    }
    {
        std::ofstream out(dir + "/smoke.json");
        out << manifestWithPaints(R"json([
          { "layers": [0, 1], "points_mm": [[3000, 0], [-3000, 0]], "arc_deg": [180, 180],
            "fill_color": [1, 0, 0, 1], "grid_color": [0, 0, 0, 1] },
          { "layers": [2], "points_mm": [[-2000, -2000], [2000, -2000], [2000, 2000], [-2000, 2000]],
            "arc_deg": [0, 120, 0, -60], "fill_color": [0, 1, 0, 0.5], "grid_color": [1, 1, 1, 1] }
        ])json");
    }
    GameMap const baked = compileMap(dir + "/smoke.json");
    ASSERT_EQ(baked.terrain_paints.size(), 2u);
    EXPECT_EQ(baked.terrain_paints[0].layer_mask, maskOf({0, 1}));
    EXPECT_EQ(baked.terrain_paints[1].layer_mask, maskOf({2}));

    saveMap(baked, dir + "/smoke.map.ubd");
    GameMap const loaded = loadMap(dir + "/smoke.map.ubd");
    ASSERT_EQ(loaded.terrain_paints.size(), baked.terrain_paints.size());
    for (std::size_t i = 0; i < baked.terrain_paints.size(); ++i) {
        int in_count = 0;
        int out_count = 0;
        for (double x = -5000; x <= 5000; x += 250) {
            for (double y = -5000; y <= 5000; y += 250) {
                bool const before = pointInPaintOutline(baked.terrain_paints[i].outline, x, y);
                EXPECT_EQ(pointInPaintOutline(loaded.terrain_paints[i].outline, x, y), before)
                    << "paint " << i << " at " << x << ", " << y;
                (before ? in_count : out_count)++;
            }
        }
        EXPECT_GT(in_count, 0);
        EXPECT_GT(out_count, 0);
    }
}

}  // namespace
}  // namespace unbound
