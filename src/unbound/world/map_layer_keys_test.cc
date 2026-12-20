/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The map's spawn and overview layer keys: upmostGroundLayer, the .map.ubd presence-flag encoding
// (saveMap/loadMap), the manifest keys (parseManifest, bakeMap's defaults and checks,
// serializeManifest, exportMap).
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_surface.hpp"
#include "src/unbound/world/region.hpp"

namespace unbound {
namespace {

using Key = std::optional<std::uint32_t>;

constexpr std::uint32_t k_n = 5;
constexpr double k_cell_mm = 4000.0;

std::string tempDir() {
    char const* d = std::getenv("TEST_TMPDIR");
    return std::string(d != nullptr ? d : ".");
}

std::string readFile(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void writeFile(std::string const& path, std::string const& bytes) {
    std::ofstream out(path, std::ios::binary);
    out << bytes;
}

// A hand-built map of `count` flat layers, 1000 mm apart.
GameMap mapWithLayers(std::size_t count) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    for (std::size_t i = 0; i < count; ++i) {
        double const h = 1000.0 * static_cast<double>(i);
        map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm,
                                                             [h](double, double) { return h; }));
    }
    return map;
}

std::string loadError(std::string const& path) {
    try {
        (void)loadMap(path);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

GameMap saveAndLoad(GameMap const& map, std::string const& file) {
    std::string const path = tempDir() + "/" + file;
    saveMap(map, path);
    return loadMap(path);
}

// --- upmostGroundLayer ---

TEST(UpmostGroundLayer, IsTheHighestEvenIndexBelowTheLayerCount) {
    EXPECT_EQ(upmostGroundLayer(mapWithLayers(1)), 0u);
    EXPECT_EQ(upmostGroundLayer(mapWithLayers(2)), 0u);
    EXPECT_EQ(upmostGroundLayer(mapWithLayers(3)), 2u);
    EXPECT_EQ(upmostGroundLayer(mapWithLayers(4)), 2u);
    EXPECT_EQ(upmostGroundLayer(mapWithLayers(5)), 4u);
}

// --- saveMap / loadMap ---

TEST(MapLayerKeysFile, AllFourPresenceCombinationsRoundTripAtIndexZeroAndTheUpmostIndex) {
    for (std::uint32_t const g : {0u, 2u}) {
        for (Key const spawn : {Key{}, Key{g}}) {
            for (Key const overview : {Key{}, Key{g}}) {
                GameMap map = mapWithLayers(3);
                map.spawn_layer = spawn;
                map.overview_layer = overview;
                GameMap const back = saveAndLoad(map, "keys_rt.map.ubd");
                EXPECT_EQ(back.spawn_layer, spawn) << g;
                EXPECT_EQ(back.overview_layer, overview) << g;
            }
        }
    }
}

TEST(MapLayerKeysFile, BothKeysRoundTripOnASingleLayerMap) {
    GameMap map = mapWithLayers(1);
    map.spawn_layer = 0u;
    map.overview_layer = 0u;
    GameMap const back = saveAndLoad(map, "keys_rt1.map.ubd");
    EXPECT_EQ(back.spawn_layer, Key{0u});
    EXPECT_EQ(back.overview_layer, Key{0u});
}

TEST(MapLayerKeysFile, SpawnLayerAtTheLayerCountOrOddFailsToLoad) {
    for (std::uint32_t const bad : {3u, 1u}) {
        GameMap map = mapWithLayers(3);
        map.spawn_layer = bad;
        std::string const path = tempDir() + "/bad_spawn.map.ubd";
        saveMap(map, path);
        EXPECT_NE(loadError(path).find("bad spawn layer"), std::string::npos) << bad;
    }
}

TEST(MapLayerKeysFile, OverviewLayerAtTheLayerCountOrOddFailsToLoad) {
    for (std::uint32_t const bad : {3u, 1u}) {
        GameMap map = mapWithLayers(3);
        map.overview_layer = bad;
        std::string const path = tempDir() + "/bad_overview.map.ubd";
        saveMap(map, path);
        EXPECT_NE(loadError(path).find("bad overview layer"), std::string::npos) << bad;
    }
}

// The presence bytes follow the 8-byte magic, the uint32 format version and the flag-modes byte:
// the spawn layer's at k_spawn_presence, and with the spawn layer absent the overview layer's
// directly after it.
constexpr std::size_t k_spawn_presence = 8 + sizeof(k_map_format_version) + 1;
TEST(MapLayerKeysFile, SpawnPresenceByteOfTwoFailsWithBadLayerKey) {
    std::string const path = tempDir() + "/presence_spawn.map.ubd";
    saveMap(mapWithLayers(3), path);
    std::string bytes = readFile(path);
    ASSERT_GT(bytes.size(), k_spawn_presence + 1);
    ASSERT_EQ(bytes[k_spawn_presence], '\0');
    bytes[k_spawn_presence] = static_cast<char>(2);
    std::string const patched = tempDir() + "/presence_spawn_patched.map.ubd";
    writeFile(patched, bytes);
    EXPECT_NE(loadError(patched).find("bad layer key"), std::string::npos);
}

TEST(MapLayerKeysFile, OverviewPresenceByteOfTwoFailsWithBadLayerKey) {
    std::string const path = tempDir() + "/presence_overview.map.ubd";
    saveMap(mapWithLayers(3), path);
    std::string bytes = readFile(path);
    ASSERT_GT(bytes.size(), k_spawn_presence + 1);
    ASSERT_EQ(bytes[k_spawn_presence + 1], '\0');
    bytes[k_spawn_presence + 1] = static_cast<char>(2);
    std::string const patched = tempDir() + "/presence_overview_patched.map.ubd";
    writeFile(patched, bytes);
    EXPECT_NE(loadError(patched).find("bad layer key"), std::string::npos);
}

// --- parseManifest ---

std::string manifestWith(std::string const& entry) {
    std::string json =
        R"({"cell_size_mm": 4000, "layers": [{"heightmap": "a.png", "z_zero_mm": 0, "z_step_mm": 1}])";
    if (!entry.empty()) json += ", " + entry;
    return json + "}";
}

std::string parseError(std::string const& json) {
    try {
        (void)parseManifest(json);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

constexpr std::array<char const*, 2> k_keys = {"spawn_layer", "overview_layer"};

Key keyOf(ManifestSpec const& spec, std::string const& key) {
    return key == "spawn_layer" ? spec.spawn_layer : spec.overview_layer;
}

TEST(MapLayerKeysParse, AbsentKeysLeaveBothMembersUnset) {
    ManifestSpec const spec = parseManifest(manifestWith(""));
    EXPECT_EQ(spec.spawn_layer, Key{});
    EXPECT_EQ(spec.overview_layer, Key{});
}

TEST(MapLayerKeysParse, IntegersFromZeroToTheUint32MaximumParse) {
    for (std::string const key : k_keys) {
        for (std::uint32_t const v : {0u, 4u, 4294967295u}) {
            ManifestSpec const spec =
                parseManifest(manifestWith("\"" + key + "\": " + std::to_string(v)));
            EXPECT_EQ(keyOf(spec, key), Key{v}) << key << " " << v;
        }
    }
}

TEST(MapLayerKeysParse, OneKeySetLeavesTheOtherUnset) {
    EXPECT_EQ(parseManifest(manifestWith(R"("spawn_layer": 0)")).overview_layer, Key{});
    EXPECT_EQ(parseManifest(manifestWith(R"("overview_layer": 0)")).spawn_layer, Key{});
}

TEST(MapLayerKeysParse, NegativeTooLargeFractionalStringAndNullFail) {
    for (std::string const key : k_keys) {
        std::string const expected = "manifest." + key + " must be an integer in [0, 4294967295]";
        for (char const* value : {"-1", "4294967296", "1.5", "\"0\"", "null"}) {
            EXPECT_NE(parseError(manifestWith("\"" + key + "\": " + value)).find(expected),
                      std::string::npos)
                << key << " = " << value;
        }
    }
}

// --- bakeMap ---

constexpr std::uint16_t k_floor_mm = 0;
constexpr std::uint16_t k_ceiling_mm = 3000;
constexpr std::uint16_t k_top_mm = 4000;

LayerImage uniformImage(std::uint16_t value) {
    LayerImage image;
    image.width = k_n;
    image.height = k_n;
    image.samples.assign(static_cast<std::size_t>(k_n) * k_n, value);
    return image;
}

std::vector<LayerImage> imagesFor(std::size_t count) {
    std::vector<LayerImage> images = {uniformImage(k_floor_mm), uniformImage(k_ceiling_mm),
                                      uniformImage(k_top_mm)};
    images.resize(count);
    return images;
}

ManifestSpec specWithLayers(std::size_t count) {
    ManifestSpec spec;
    spec.cell_size_mm = k_cell_mm;
    for (std::size_t i = 0; i < count; ++i) {
        LayerSource src;
        src.heightmap_path = "layer.png";
        src.z_zero_mm = 0.0;
        src.z_step_mm = 1.0;
        spec.layers.push_back(src);
    }
    return spec;
}

// Three layers, layer 1 bounded with a solid layer_gap footprint at the origin.
ManifestSpec boundedSpec() {
    ManifestSpec spec = specWithLayers(3);
    spec.layers[1].bounded = true;
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 1;
    r.radius_mm = 4000.0;
    spec.regions.push_back(r);
    spec.region_placements.push_back(RegionPlacement{});
    return spec;
}

std::string bakeError(ManifestSpec const& spec) {
    try {
        (void)bakeMap(spec, imagesFor(spec.layers.size()));
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

TEST(MapLayerKeysBake, MissingSpawnIsTheUpmostGroundLayerAndMissingOverviewTheSpawnLayer) {
    for (std::size_t const count : {std::size_t{1}, std::size_t{3}}) {
        GameMap const map = bakeMap(specWithLayers(count), imagesFor(count));
        EXPECT_EQ(map.spawn_layer, Key{upmostGroundLayer(map)}) << count;
        EXPECT_EQ(map.overview_layer, map.spawn_layer) << count;
        EXPECT_EQ(map.spawn_layer, Key{static_cast<std::uint32_t>(count - 1)}) << count;
    }
}

TEST(MapLayerKeysBake, MissingOverviewLayerIsTheNamedSpawnLayer) {
    // Five flat layers 1000 mm apart, so every layer is a ground or a ceiling of its own.
    std::vector<LayerImage> images;
    for (std::uint16_t i = 0; i < 5; ++i) images.push_back(uniformImage(1000 * i));
    for (std::uint32_t const spawn : {0u, 2u}) {
        ManifestSpec spec = specWithLayers(5);
        spec.spawn_layer = spawn;
        GameMap const map = bakeMap(spec, images);
        EXPECT_EQ(map.spawn_layer, Key{spawn});
        EXPECT_EQ(map.overview_layer, Key{spawn});
    }
}

// Five flat layers with the floor's ceiling on the floor (layer 0 closed), then 1000 mm steps.
std::vector<LayerImage> closedFloorImages() {
    std::vector<LayerImage> images;
    for (std::uint16_t const h : {0, 0, 1000, 2000, 3000}) images.push_back(uniformImage(h));
    return images;
}

TEST(MapLayerKeysBake, AClosedSpawnLayerFallbackFoldsUpToTheNextOpenLayer) {
    ManifestSpec spec = specWithLayers(5);
    spec.spawn_layer = 0u;
    GameMap const map = bakeMap(spec, closedFloorImages());
    EXPECT_EQ(map.spawn_layer, Key{0u});
    ASSERT_TRUE(isClosedGroundLayer(map, 0));
    EXPECT_EQ(map.overview_layer, Key{foldedGroundLayer(map, 0)});
    EXPECT_EQ(map.overview_layer, Key{2u});
}

TEST(MapLayerKeysBake, ANamedClosedOverviewLayerIsKeptAsNamed) {
    ManifestSpec spec = specWithLayers(5);
    spec.spawn_layer = 0u;
    spec.overview_layer = 0u;
    EXPECT_EQ(bakeMap(spec, closedFloorImages()).overview_layer, Key{0u});
}

TEST(MapLayerKeysBake, AFoldedSpawnFallbackUnderABoundedPairFailsAskingForAnOverviewLayer) {
    // Layer 0 closed folds to 2; layer 3 is a bounded pair's ceiling over it.
    ManifestSpec spec = specWithLayers(5);
    spec.spawn_layer = 0u;
    spec.layers[3].bounded = true;
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 3;
    r.radius_mm = 4000.0;
    spec.regions.push_back(r);
    spec.region_placements.push_back(RegionPlacement{});
    std::string error;
    try {
        (void)bakeMap(spec, closedFloorImages());
    } catch (std::runtime_error const& e) {
        error = e.what();
    }
    EXPECT_NE(error.find("bake: overview_layer 2 (the spawn layer) lies under a bounded pair; name "
                         "an overview_layer"),
              std::string::npos)
        << error;
}

TEST(MapLayerKeysBake, ExplicitGroundLayersAreKept) {
    for (auto const& [spawn, overview] : {std::pair{0u, 2u}, std::pair{2u, 0u}}) {
        ManifestSpec spec = specWithLayers(3);
        spec.spawn_layer = spawn;
        spec.overview_layer = overview;
        GameMap const map = bakeMap(spec, imagesFor(3));
        EXPECT_EQ(map.spawn_layer, Key{spawn});
        EXPECT_EQ(map.overview_layer, Key{overview});
    }
}

TEST(MapLayerKeysBake, AnOddOrTooHighSpawnLayerIsNotAGroundLayer) {
    for (std::uint32_t const g : {1u, 3u}) {
        ManifestSpec spec = specWithLayers(3);
        spec.spawn_layer = g;
        std::string const expected = "bake: spawn_layer " + std::to_string(g) +
                                     " is not a ground layer (an even index below 3)";
        EXPECT_NE(bakeError(spec).find(expected), std::string::npos) << bakeError(spec);
    }
}

TEST(MapLayerKeysBake, AnOddOrTooHighOverviewLayerIsNotAGroundLayer) {
    for (std::uint32_t const g : {1u, 3u}) {
        ManifestSpec spec = specWithLayers(3);
        spec.overview_layer = g;
        std::string const expected = "bake: overview_layer " + std::to_string(g) +
                                     " is not a ground layer (an even index below 3)";
        EXPECT_NE(bakeError(spec).find(expected), std::string::npos) << bakeError(spec);
    }
}

TEST(MapLayerKeysBake, ASpawnLayerToppingABoundedPairFails) {
    ManifestSpec spec = boundedSpec();
    spec.spawn_layer = 2u;
    EXPECT_NE(bakeError(spec).find("bake: spawn_layer 2 tops a bounded pair"), std::string::npos)
        << bakeError(spec);
}

TEST(MapLayerKeysBake, MissingKeysOverABoundedPairFailOnTheSpawnLayerFirst) {
    std::string const error = bakeError(boundedSpec());
    EXPECT_NE(error.find("bake: spawn_layer 2 tops a bounded pair"), std::string::npos) << error;
}

TEST(MapLayerKeysBake, AnOverviewLayerUnderABoundedPairFails) {
    ManifestSpec spec = boundedSpec();
    spec.spawn_layer = 0u;
    spec.overview_layer = 0u;
    EXPECT_NE(bakeError(spec).find("bake: overview_layer 0 lies under a bounded pair"),
              std::string::npos)
        << bakeError(spec);
}

TEST(MapLayerKeysBake, ASpawnLayerFallbackUnderABoundedPairFailsAskingForAnOverviewLayer) {
    ManifestSpec spec = boundedSpec();
    spec.spawn_layer = 0u;
    std::string const error = bakeError(spec);
    EXPECT_NE(error.find("bake: overview_layer 0 (the spawn layer) lies under a bounded pair; name "
                         "an overview_layer"),
              std::string::npos)
        << error;
}

TEST(MapLayerKeysBake, SpawnOnTheFloorAndOverviewOnTopOfABoundedPairBake) {
    ManifestSpec spec = boundedSpec();
    spec.spawn_layer = 0u;
    spec.overview_layer = 2u;
    EXPECT_EQ(bakeError(spec), "");
}

// --- serializeManifest / exportMap ---

TEST(MapLayerKeysSerialize, UnsetAndSetMembersRoundTrip) {
    for (Key const spawn : {Key{}, Key{0u}, Key{2u}}) {
        for (Key const overview : {Key{}, Key{0u}, Key{2u}}) {
            ManifestSpec spec = specWithLayers(3);
            spec.spawn_layer = spawn;
            spec.overview_layer = overview;
            ManifestSpec const back = parseManifest(serializeManifest(spec));
            EXPECT_EQ(back.spawn_layer, spawn);
            EXPECT_EQ(back.overview_layer, overview);
        }
    }
}

TEST(MapLayerKeysSerialize, UnsetMembersWriteNoKey) {
    std::string const text = serializeManifest(specWithLayers(1));
    EXPECT_EQ(text.find("\"spawn_layer\""), std::string::npos);
    EXPECT_EQ(text.find("\"overview_layer\""), std::string::npos);
}

TEST(MapLayerKeysExport, ReBakingTheExportGivesBackEqualFields) {
    for (Key const spawn : {Key{}, Key{0u}}) {
        for (Key const overview : {Key{}, Key{0u}}) {
            ManifestSpec spec = specWithLayers(3);
            spec.spawn_layer = spawn;
            spec.overview_layer = overview;
            GameMap const map = bakeMap(spec, imagesFor(3));
            std::string const dir = tempDir() + "/keys_export";
            exportMap(map, dir, "m");
            GameMap const again = bakeMap(parseManifest(readFile(dir + "/m.json")), imagesFor(3));
            EXPECT_EQ(again.spawn_layer, map.spawn_layer);
            EXPECT_EQ(again.overview_layer, map.overview_layer);
        }
    }
}

}  // namespace
}  // namespace unbound
