/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

// A bounded layer pair through the manifest, the bake, serialisation and export.
namespace unbound {
namespace {

// --- fixtures ----------------------------------------------------------------

// A square grid of k_n x k_n samples, k_cell_mm apart, centred on the origin.
constexpr std::uint32_t k_n = 21;
constexpr double k_cell_mm = 1000.0;
constexpr double k_half_mm = (k_n - 1) * k_cell_mm / 2.0;

// Correctly ordered heights (pixel value = mm), and the two kinds of wrong pair sample.
constexpr std::uint16_t k_ground_mm = 2000;
constexpr std::uint16_t k_ceiling_mm = 3000;
constexpr std::uint16_t k_top_mm = 4000;

enum class Wrong { k_inverted_pair, k_pair_below_layer0 };

double sampleX(std::uint32_t ix) { return ix * k_cell_mm - k_half_mm; }

LayerImage uniformImage(std::uint16_t value) {
    LayerImage image;
    image.width = k_n;
    image.height = k_n;
    image.samples.assign(static_cast<std::size_t>(k_n) * k_n, value);
    return image;
}

ManifestSpec specWithLayerCount(std::size_t count) {
    ManifestSpec spec;
    spec.cell_size_mm = k_cell_mm;
    for (std::size_t i = 0; i < count; ++i) {
        LayerSource src;
        src.heightmap_path = "layer.png";
        spec.layers.push_back(src);
    }
    spec.spawn_layer = 0;
    return spec;
}

Region footprint(double radius_mm, RegionSign sign = RegionSign::k_solid,
                 std::uint32_t base_layer = 1, double cx = 0.0, double cy = 0.0) {
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = sign;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = base_layer;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius_mm;
    return r;
}

void addRegion(ManifestSpec* spec, Region const& r) {
    spec->regions.push_back(r);
    spec->region_placements.push_back(RegionPlacement{});
}

// Three layers, layer 1 bounded, one solid layer_gap footprint of `radius_mm` at the origin.
ManifestSpec boundedSpec(double radius_mm) {
    ManifestSpec spec = specWithLayerCount(3);
    spec.layers[1].bounded = true;
    addRegion(&spec, footprint(radius_mm));
    return spec;
}

// Images of a correct three-layer stack, with the pair samples where `wrong(x, y)` holds made
// wrong in the given way.
std::vector<LayerImage> stackImages(Wrong how, std::function<bool(double, double)> const& wrong) {
    std::vector<LayerImage> images = {uniformImage(k_ground_mm), uniformImage(k_ceiling_mm),
                                      uniformImage(k_top_mm)};
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            if (!wrong(sampleX(ix), sampleX(iy))) {
                continue;
            }
            std::size_t const i = static_cast<std::size_t>(iy) * k_n + ix;
            if (how == Wrong::k_inverted_pair) {
                images[1].samples[i] = k_top_mm + 500;  // ceiling above the ground over it
                images[2].samples[i] = k_ceiling_mm + 500;
            } else {
                images[1].samples[i] = 500;  // both under layer 0
                images[2].samples[i] = 1000;
            }
        }
    }
    return images;
}

// The bake's error message, or "" when it bakes.
std::string bakeError(ManifestSpec const& spec, std::vector<LayerImage> const& images) {
    try {
        static_cast<void>(bakeMap(spec, images));
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

bool contains(std::string const& text, std::string const& part) {
    return text.find(part) != std::string::npos;
}

// The message naming the two layers a wrong sample of the given kind puts out of order.
std::string orderMessage(Wrong how) {
    return how == Wrong::k_inverted_pair ? "layer 2 dips below layer 1"
                                         : "layer 1 dips below layer 0";
}

std::string tempDir() {
    char const* d = std::getenv("TEST_TMPDIR");
    return std::string(d != nullptr ? d : ".");
}

std::string readFile(std::string const& path) {
    std::ifstream in(path);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// A footprint border between two lattice lines, and one on a lattice line.
constexpr double k_radius_between_mm = 3500.0;
constexpr double k_radius_on_line_mm = 3000.0;
constexpr Wrong k_wrong_kinds[] = {Wrong::k_inverted_pair, Wrong::k_pair_below_layer0};

// --- parseManifest -----------------------------------------------------------

std::string manifestWithLayer1Key(std::string const& layer1_extra,
                                  std::string const& layer2_extra = "",
                                  std::string const& layer0_extra = "") {
    return R"json({ "cell_size_mm": 1000, "layers": [
        { "heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1)json" +
           layer0_extra + R"json( },
        { "heightmap": "l1.png", "z_zero_mm": 0, "z_step_mm": 1)json" +
           layer1_extra + R"json( },
        { "heightmap": "l2.png", "z_zero_mm": 0, "z_step_mm": 1)json" +
           layer2_extra + R"json( } ] })json";
}

TEST(MapCompileBoundedParse, AbsentKeyLeavesEveryLayerUnbounded) {
    ManifestSpec const spec = parseManifest(manifestWithLayer1Key(""));
    ASSERT_EQ(spec.layers.size(), 3u);
    for (LayerSource const& layer : spec.layers) {
        EXPECT_FALSE(layer.bounded);
    }
}

TEST(MapCompileBoundedParse, FalseIsStoredAsUnbounded) {
    ManifestSpec const spec = parseManifest(manifestWithLayer1Key(R"(, "bounded": false)"));
    EXPECT_FALSE(spec.layers[1].bounded);
}

TEST(MapCompileBoundedParse, TrueOnAnOddLayerIsStoredOnThatLayerOnly) {
    ManifestSpec const spec = parseManifest(manifestWithLayer1Key(R"(, "bounded": true)"));
    EXPECT_FALSE(spec.layers[0].bounded);
    EXPECT_TRUE(spec.layers[1].bounded);
    EXPECT_FALSE(spec.layers[2].bounded);
}

TEST(MapCompileBoundedParse, TrueOnLayerZeroFails) {
    try {
        parseManifest(manifestWithLayer1Key("", "", R"(, "bounded": true)"));
        FAIL() << "bounded on layer 0 parsed";
    } catch (std::runtime_error const& e) {
        EXPECT_TRUE(
            contains(e.what(), "layer.bounded: only a ceiling layer (odd index) can be bounded"))
            << e.what();
    }
}

TEST(MapCompileBoundedParse, TrueOnAnEvenLayerAboveZeroFails) {
    try {
        parseManifest(manifestWithLayer1Key("", R"(, "bounded": true)"));
        FAIL() << "bounded on layer 2 parsed";
    } catch (std::runtime_error const& e) {
        EXPECT_TRUE(
            contains(e.what(), "layer.bounded: only a ceiling layer (odd index) can be bounded"))
            << e.what();
    }
}

TEST(MapCompileBoundedParse, NonBooleanValueFails) {
    for (char const* value : {"1", "\"true\"", "null", "[true]"}) {
        EXPECT_THROW(parseManifest(manifestWithLayer1Key(std::string(R"(, "bounded": )") + value)),
                     std::runtime_error)
            << value;
    }
}

// --- bakeMap: flag transfer --------------------------------------------------

TEST(MapCompileBoundedBake, ThreeLayersCarryTheFlagOnTheBoundedLayerOnly) {
    GameMap const map =
        bakeMap(boundedSpec(k_radius_between_mm),
                stackImages(Wrong::k_inverted_pair, [](double, double) { return false; }));
    ASSERT_EQ(map.layers.size(), 3u);
    EXPECT_FALSE(map.layers[0].pair_bounded);
    EXPECT_TRUE(map.layers[1].pair_bounded);
    EXPECT_FALSE(map.layers[2].pair_bounded);
}

TEST(MapCompileBoundedBake, WithoutTheKeyNoLayerIsBounded) {
    ManifestSpec spec = specWithLayerCount(3);
    addRegion(&spec, footprint(k_radius_between_mm));
    GameMap const map =
        bakeMap(spec, stackImages(Wrong::k_inverted_pair, [](double, double) { return false; }));
    for (MapLayer const& layer : map.layers) {
        EXPECT_FALSE(layer.pair_bounded);
    }
}

std::vector<LayerImage> fiveLayerImages(std::uint16_t l3, std::uint16_t l4) {
    return {uniformImage(k_ground_mm), uniformImage(k_ceiling_mm), uniformImage(k_top_mm),
            uniformImage(l3), uniformImage(l4)};
}

TEST(MapCompileBoundedBake, FiveLayersCarryEachLayersOwnFlag) {
    for (std::size_t bounded : {1u, 3u}) {
        ManifestSpec spec = specWithLayerCount(5);
        spec.layers[bounded].bounded = true;
        addRegion(&spec, footprint(k_radius_between_mm, RegionSign::k_solid,
                                   static_cast<std::uint32_t>(bounded)));
        GameMap const map = bakeMap(spec, fiveLayerImages(6000, 7000));
        ASSERT_EQ(map.layers.size(), 5u);
        for (std::size_t i = 0; i < 5; ++i) {
            EXPECT_EQ(map.layers[i].pair_bounded, i == bounded)
                << "bounded " << bounded << " layer " << i;
        }
    }
}

TEST(MapCompileBoundedBake, FiveLayersWithBothPairsBounded) {
    ManifestSpec spec = specWithLayerCount(5);
    spec.layers[1].bounded = true;
    spec.layers[3].bounded = true;
    addRegion(&spec, footprint(k_radius_between_mm, RegionSign::k_solid, 1));
    addRegion(&spec, footprint(k_radius_between_mm, RegionSign::k_solid, 3));
    GameMap const map = bakeMap(spec, fiveLayerImages(6000, 7000));
    EXPECT_FALSE(map.layers[0].pair_bounded);
    EXPECT_TRUE(map.layers[1].pair_bounded);
    EXPECT_FALSE(map.layers[2].pair_bounded);
    EXPECT_TRUE(map.layers[3].pair_bounded);
    EXPECT_FALSE(map.layers[4].pair_bounded);
}

TEST(MapCompileBoundedBake, MirroredMapKeepsTheFlagAndMirrorsTheFootprint) {
    ManifestSpec spec = specWithLayerCount(3);
    spec.layers[1].bounded = true;
    spec.mirror = MirrorMode::k_e;
    addRegion(&spec, footprint(2000.0, RegionSign::k_solid, 1, 4000.0, 1000.0));
    GameMap const map =
        bakeMap(spec, stackImages(Wrong::k_inverted_pair, [](double, double) { return false; }));
    EXPECT_FALSE(map.layers[0].pair_bounded);
    EXPECT_TRUE(map.layers[1].pair_bounded);
    EXPECT_FALSE(map.layers[2].pair_bounded);
    ASSERT_EQ(map.regions.size(), 2u);
    for (Region const& r : map.regions) {
        EXPECT_EQ(r.sign, RegionSign::k_solid);
        EXPECT_EQ(r.extent, RegionExtent::k_layer_gap);
        EXPECT_EQ(r.base_layer, 1u);
        EXPECT_DOUBLE_EQ(r.center_y_mm, 1000.0);
    }
    EXPECT_DOUBLE_EQ(map.regions[0].center_x_mm, -map.regions[1].center_x_mm);
}

// --- bakeMap: rejections -----------------------------------------------------

constexpr char const* k_no_footprint =
    "layer 1 is bounded but no solid layer_gap region has base_layer 1";

TEST(MapCompileBoundedBake, RejectsBoundedLayerWithoutAnyRegion) {
    ManifestSpec spec = specWithLayerCount(3);
    spec.layers[1].bounded = true;
    EXPECT_TRUE(contains(
        bakeError(spec, stackImages(Wrong::k_inverted_pair, [](double, double) { return false; })),
        k_no_footprint));
}

TEST(MapCompileBoundedBake, RejectsBoundedLayerWithOnlyAVoidLayerGapRegion) {
    ManifestSpec spec = specWithLayerCount(3);
    spec.layers[1].bounded = true;
    addRegion(&spec, footprint(k_radius_between_mm, RegionSign::k_void, 1));
    EXPECT_TRUE(contains(
        bakeError(spec, stackImages(Wrong::k_inverted_pair, [](double, double) { return false; })),
        k_no_footprint));
}

TEST(MapCompileBoundedBake, RejectsBoundedLayerWhoseSolidRegionSitsOnAnotherBaseLayer) {
    ManifestSpec spec = specWithLayerCount(5);
    spec.layers[1].bounded = true;
    addRegion(&spec, footprint(k_radius_between_mm, RegionSign::k_solid, 3));
    EXPECT_TRUE(contains(bakeError(spec, fiveLayerImages(6000, 7000)), k_no_footprint));
}

TEST(MapCompileBoundedBake, RejectsHandBuiltBoundedEvenLayer) {
    for (std::size_t even : {0u, 2u}) {
        ManifestSpec spec = specWithLayerCount(3);
        spec.layers[even].bounded = true;
        addRegion(&spec, footprint(k_radius_between_mm, RegionSign::k_solid,
                                   static_cast<std::uint32_t>(even)));
        std::string const error = bakeError(
            spec, stackImages(Wrong::k_inverted_pair, [](double, double) { return false; }));
        EXPECT_TRUE(contains(
            error, "layer " + std::to_string(even) +
                       " is bounded but is not a ceiling layer with a ground layer above it"))
            << error;
    }
}

// --- bakeMap: layer order around a bounded pair --------------------------------

TEST(MapCompileBoundedOrder, WrongPairSamplesFarFromTheFootprintBake) {
    for (double radius : {k_radius_between_mm, k_radius_on_line_mm}) {
        for (Wrong how : k_wrong_kinds) {
            // Euclidean distance r + 3 cells keeps every such sample more than two cells away
            // in x or in y.
            auto const far = [radius](double x, double y) {
                return std::hypot(x, y) > radius + 3.0 * k_cell_mm;
            };
            EXPECT_EQ(bakeError(boundedSpec(radius), stackImages(how, far)), "") << radius;
        }
    }
}

TEST(MapCompileBoundedOrder, WrongPairSampleInsideTheFootprintFails) {
    for (double radius : {k_radius_between_mm, k_radius_on_line_mm}) {
        for (Wrong how : k_wrong_kinds) {
            auto const centre = [](double x, double y) { return x == 0.0 && y == 0.0; };
            std::string const error = bakeError(boundedSpec(radius), stackImages(how, centre));
            EXPECT_TRUE(contains(error, orderMessage(how))) << radius << ": " << error;
        }
    }
}

TEST(MapCompileBoundedOrder, WrongPairSampleOnTheFirstSampleOutsideFails) {
    for (double radius : {k_radius_between_mm, k_radius_on_line_mm}) {
        // The first lattice sample strictly beyond the border along +x.
        double const first_out = (std::floor(radius / k_cell_mm) + 1.0) * k_cell_mm;
        for (Wrong how : k_wrong_kinds) {
            auto const one = [first_out](double x, double y) { return x == first_out && y == 0.0; };
            std::string const error = bakeError(boundedSpec(radius), stackImages(how, one));
            EXPECT_TRUE(contains(error, orderMessage(how))) << radius << ": " << error;
        }
    }
}

TEST(MapCompileBoundedOrder, WrongPairSampleAnywhereWithinOneCellOfTheFootprintFails) {
    for (double radius : {k_radius_between_mm, k_radius_on_line_mm}) {
        for (std::uint32_t iy = 0; iy < k_n; ++iy) {
            for (std::uint32_t ix = 0; ix < k_n; ++ix) {
                double const sx = sampleX(ix);
                double const sy = sampleX(iy);
                double const d = std::hypot(sx, sy);
                if (d <= radius || d > radius + k_cell_mm) {
                    continue;
                }
                auto const here = [sx, sy](double x, double y) { return x == sx && y == sy; };
                std::string const error =
                    bakeError(boundedSpec(radius), stackImages(Wrong::k_inverted_pair, here));
                EXPECT_TRUE(contains(error, orderMessage(Wrong::k_inverted_pair)))
                    << radius << " at (" << sx << ", " << sy << "): " << error;
            }
        }
    }
}

// --- bakeMap: layer order of the other layers --------------------------------

ManifestSpec fiveLayerBoundedPairUnderTotalPair() {
    ManifestSpec spec = specWithLayerCount(5);
    spec.layers[1].bounded = true;
    addRegion(&spec, footprint(k_radius_between_mm));
    return spec;
}

// Five layers, pair 1-2 bounded and inverted far from its footprint, pair 3-4 above layer 0
// everywhere; `layer3_far_corner` is layer 3's height at the far south-west corner sample.
std::vector<LayerImage> fiveLayerStack(std::uint16_t layer3_far_corner) {
    auto const far = [](double x, double y) {
        return std::hypot(x, y) > k_radius_between_mm + 3.0 * k_cell_mm;
    };
    std::vector<LayerImage> images = stackImages(Wrong::k_inverted_pair, far);
    images.push_back(uniformImage(6000));
    images.push_back(uniformImage(7000));
    images[3].samples[0] = layer3_far_corner;
    return images;
}

TEST(MapCompileBoundedOrder, LayersAboveABoundedPairOrderedAgainstLayerZeroBake) {
    EXPECT_EQ(bakeError(fiveLayerBoundedPairUnderTotalPair(), fiveLayerStack(6000)), "");
}

TEST(MapCompileBoundedOrder, LayerAboveABoundedPairDippingBelowLayerZeroFarAwayFails) {
    std::string const error =
        bakeError(fiveLayerBoundedPairUnderTotalPair(), fiveLayerStack(k_ground_mm - 500));
    EXPECT_TRUE(contains(error, "layer 3 dips below layer 0")) << error;
}

TEST(MapCompileBoundedOrder, UnboundedPairWithAFootprintShapedRegionStillChecksEverywhere) {
    ManifestSpec spec = specWithLayerCount(3);
    addRegion(&spec, footprint(k_radius_between_mm));
    auto const corner = [](double x, double y) { return x == -k_half_mm && y == -k_half_mm; };
    std::string const error = bakeError(spec, stackImages(Wrong::k_inverted_pair, corner));
    EXPECT_TRUE(contains(error, "layer 2 dips below layer 1")) << error;
}

TEST(MapCompileBoundedOrder, ARegionErrorIsReportedBeforeALayerOrderError) {
    ManifestSpec spec = specWithLayerCount(3);
    addRegion(&spec, footprint(k_radius_between_mm, RegionSign::k_void, 2));  // no layer 3
    auto const centre = [](double x, double y) { return x == 0.0 && y == 0.0; };
    std::string const only_region =
        bakeError(spec, stackImages(Wrong::k_inverted_pair, [](double, double) { return false; }));
    std::string const both = bakeError(spec, stackImages(Wrong::k_inverted_pair, centre));
    ASSERT_NE(only_region, "");
    EXPECT_FALSE(contains(both, "dips below")) << both;
    EXPECT_EQ(both, only_region);
}

// --- serializeManifest / exportMap -------------------------------------------

TEST(MapCompileBoundedExport, SerializeWritesTheKeyOnlyWhenSet) {
    EXPECT_FALSE(contains(serializeManifest(specWithLayerCount(3)), "bounded"));
    ManifestSpec bounded = specWithLayerCount(3);
    bounded.layers[1].bounded = true;
    EXPECT_TRUE(contains(serializeManifest(bounded), "\"bounded\""));
}

TEST(MapCompileBoundedExport, SerializeParseRoundTripKeepsEachLayersFlag) {
    ManifestSpec spec = specWithLayerCount(5);
    spec.layers[3].bounded = true;
    ManifestSpec const back = parseManifest(serializeManifest(spec));
    ASSERT_EQ(back.layers.size(), 5u);
    for (std::size_t i = 0; i < 5; ++i) {
        EXPECT_EQ(back.layers[i].bounded, i == 3) << i;
    }
}

TEST(MapCompileBoundedExport, ExportThenParseAndBakeKeepsEachLayersFlag) {
    ManifestSpec spec = specWithLayerCount(5);
    spec.layers[3].bounded = true;
    addRegion(&spec, footprint(k_radius_between_mm, RegionSign::k_solid, 3));
    GameMap const src = bakeMap(spec, fiveLayerImages(6000, 7000));

    std::string const dir = tempDir() + "/exp_bounded";
    std::filesystem::create_directories(dir);
    exportMap(src, dir, "b");
    ManifestSpec const parsed = parseManifest(readFile(dir + "/b.json"));
    ASSERT_EQ(parsed.layers.size(), 5u);
    for (std::size_t i = 0; i < 5; ++i) {
        EXPECT_EQ(parsed.layers[i].bounded, i == 3) << i;
    }
    GameMap const re = compileMap(dir + "/b.json");
    ASSERT_EQ(re.layers.size(), 5u);
    for (std::size_t i = 0; i < 5; ++i) {
        EXPECT_EQ(re.layers[i].pair_bounded, i == 3) << i;
    }
}

TEST(MapCompileBoundedExport, ExportOfAnUnboundedMapWritesNoKey) {
    GameMap const src =
        bakeMap(specWithLayerCount(3),
                stackImages(Wrong::k_inverted_pair, [](double, double) { return false; }));
    std::string const dir = tempDir() + "/exp_unbounded";
    std::filesystem::create_directories(dir);
    exportMap(src, dir, "u");
    EXPECT_FALSE(contains(readFile(dir + "/u.json"), "bounded"));
}

// --- smoke: manifest -> bake -> saveMap/loadMap -> column ------------------------

TEST(MapCompileBoundedSmoke, LoadedBoundedPairIsASlabOnlyInsideItsFootprint) {
    constexpr char const* k_text = R"json({ "cell_size_mm": 1000, "spawn_layer": 0, "layers": [
        { "heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1 },
        { "heightmap": "l1.png", "z_zero_mm": 0, "z_step_mm": 1, "bounded": true },
        { "heightmap": "l2.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "regions": [ { "shape": "circle", "sign": "solid", "extent": "layer_gap", "base_layer": 1,
                     "center_mm": [0, 0], "radius_mm": 3500 } ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    GameMap const baked =
        bakeMap(spec, stackImages(Wrong::k_inverted_pair, [](double, double) { return false; }));

    std::string const path = tempDir() + "/bounded_smoke.ubdmap";
    saveMap(baked, path);
    GameMap const map = loadMap(path);

    ASSERT_EQ(map.layers.size(), 3u);
    EXPECT_TRUE(map.layers[1].pair_bounded);
    EXPECT_EQ(solidIntervals(map, 8000.0 * mm, 8000.0 * mm).size(), 1u);  // ground only
    EXPECT_EQ(solidIntervals(map, 0.0 * mm, 0.0 * mm).size(), 2u);        // ground plus slab
}

}  // namespace
}  // namespace unbound
