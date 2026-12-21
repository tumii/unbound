/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/map_flag_modes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {
namespace {

constexpr std::array<MapFlagModes, 4> k_all_modes = {
    MapFlagModes{.one_flag = false, .two_flag = false},
    MapFlagModes{.one_flag = true, .two_flag = false},
    MapFlagModes{.one_flag = false, .two_flag = true},
    MapFlagModes{.one_flag = true, .two_flag = true},
};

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

LayerImage flatImage() {
    LayerImage image;
    image.width = 5;
    image.height = 5;
    image.samples = std::vector<std::uint16_t>(25, 0);
    return image;
}

ManifestSpec flatSpec() {
    ManifestSpec spec;
    spec.cell_size_mm = 4000.0;
    LayerSource src;
    src.heightmap_path = "layer.png";
    src.z_zero_mm = 0.0;
    src.z_step_mm = 1.0;
    spec.layers.push_back(src);
    return spec;
}

void addStand(ManifestSpec* spec, std::uint8_t team, double x_mm) {
    spec->objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, team, x_mm, 0.0, 0.0});
    spec->objective_placements.push_back(ObjectivePlacement{});
}

std::string runtimeErrorOf(ManifestSpec const& spec) {
    try {
        (void)bakeMap(spec, {flatImage()});
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

std::string parseErrorOf(std::string const& json) {
    try {
        (void)parseManifest(json);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

std::string manifestWith(std::string const& modes_entry) {
    std::string json =
        R"({"cell_size_mm": 4000, "layers": [{"heightmap": "a.png", "z_zero_mm": 0, "z_step_mm": 1}])";
    if (!modes_entry.empty()) json += ", " + modes_entry;
    return json + "}";
}

// --- byte encoding ---

TEST(MapFlagModesByte, AllFourValuesRoundTrip) {
    for (MapFlagModes const m : k_all_modes) {
        std::optional<MapFlagModes> const back = flagModesFromByte(flagModesByte(m));
        ASSERT_TRUE(back.has_value());
        EXPECT_EQ(*back, m);
    }
}

TEST(MapFlagModesByte, BitsAboveBitOneGiveNullopt) {
    EXPECT_FALSE(flagModesFromByte(4).has_value());
    EXPECT_FALSE(flagModesFromByte(8).has_value());
    EXPECT_FALSE(flagModesFromByte(255).has_value());
}

TEST(MapFlagModesByte, ByteThreeSetsBoth) {
    std::optional<MapFlagModes> const m = flagModesFromByte(3);
    ASSERT_TRUE(m.has_value());
    EXPECT_TRUE(m->one_flag);
    EXPECT_TRUE(m->two_flag);
}

TEST(MapFlagModesByte, DefaultIsNoMode) {
    EXPECT_EQ(MapFlagModes{}, (MapFlagModes{.one_flag = false, .two_flag = false}));
    EXPECT_EQ(GameMap{}.flag_modes, MapFlagModes{});
}

// --- parseManifest "modes" ---

TEST(MapFlagModesParse, AbsentGivesNone) {
    EXPECT_EQ(parseManifest(manifestWith("")).flag_modes, MapFlagModes{});
}

TEST(MapFlagModesParse, EmptyArrayGivesNone) {
    EXPECT_EQ(parseManifest(manifestWith(R"("modes": [])")).flag_modes, MapFlagModes{});
}

TEST(MapFlagModesParse, ListedModesSetTheirFlags) {
    EXPECT_EQ(parseManifest(manifestWith(R"("modes": ["one_flag"])")).flag_modes,
              (MapFlagModes{.one_flag = true, .two_flag = false}));
    EXPECT_EQ(parseManifest(manifestWith(R"("modes": ["two_flag"])")).flag_modes,
              (MapFlagModes{.one_flag = false, .two_flag = true}));
    EXPECT_EQ(parseManifest(manifestWith(R"("modes": ["two_flag", "one_flag"])")).flag_modes,
              (MapFlagModes{.one_flag = true, .two_flag = true}));
}

TEST(MapFlagModesParse, NonArrayFails) {
    EXPECT_NE(parseErrorOf(manifestWith(R"("modes": "one_flag")"))
                  .find("manifest.modes must be an array"),
              std::string::npos);
}

TEST(MapFlagModesParse, UnknownStringFails) {
    EXPECT_NE(parseErrorOf(manifestWith(R"("modes": ["three_flag"])"))
                  .find(R"(manifest.modes: unknown mode "three_flag")"),
              std::string::npos);
}

TEST(MapFlagModesParse, NonStringElementFailsAsUnknown) {
    EXPECT_NE(parseErrorOf(manifestWith(R"("modes": [1])")).find("manifest.modes: unknown mode"),
              std::string::npos);
}

TEST(MapFlagModesParse, DuplicateFails) {
    EXPECT_NE(parseErrorOf(manifestWith(R"("modes": ["one_flag", "one_flag"])"))
                  .find(R"(manifest.modes: duplicate "one_flag")"),
              std::string::npos);
}

// --- serializeManifest ---

TEST(MapFlagModesSerialize, NoneWritesNoModesKey) {
    EXPECT_EQ(serializeManifest(flatSpec()).find("\"modes\""), std::string::npos);
}

TEST(MapFlagModesSerialize, BothWriteOneFlagBeforeTwoFlag) {
    ManifestSpec spec = flatSpec();
    spec.flag_modes = {.one_flag = true, .two_flag = true};
    std::string const text = serializeManifest(spec);
    std::size_t const key = text.find("\"modes\"");
    ASSERT_NE(key, std::string::npos);
    std::size_t const one = text.find("\"one_flag\"", key);
    std::size_t const two = text.find("\"two_flag\"", key);
    ASSERT_NE(one, std::string::npos);
    ASSERT_NE(two, std::string::npos);
    EXPECT_LT(one, two);
}

TEST(MapFlagModesSerialize, RoundTripsAllFourValues) {
    for (MapFlagModes const m : k_all_modes) {
        ManifestSpec spec = flatSpec();
        spec.flag_modes = m;
        EXPECT_EQ(parseManifest(serializeManifest(spec)).flag_modes, m);
    }
}

// --- bakeMap ---

TEST(MapFlagModesBake, OneFlagWithTeamZeroStandBakes) {
    ManifestSpec spec = flatSpec();
    spec.flag_modes = {.one_flag = true, .two_flag = false};
    addStand(&spec, 0, 0.0);
    EXPECT_EQ(bakeMap(spec, {flatImage()}).flag_modes, spec.flag_modes);
}

TEST(MapFlagModesBake, OneFlagWithoutTeamZeroStandFails) {
    ManifestSpec spec = flatSpec();
    spec.flag_modes = {.one_flag = true, .two_flag = false};
    addStand(&spec, 1, -4000.0);
    addStand(&spec, 2, 4000.0);
    EXPECT_NE(runtimeErrorOf(spec).find("bake: modes one_flag needs a team-0 flag stand"),
              std::string::npos);
}

TEST(MapFlagModesBake, TwoFlagWithTeamOneAndTwoStandsBakes) {
    ManifestSpec spec = flatSpec();
    spec.flag_modes = {.one_flag = false, .two_flag = true};
    addStand(&spec, 1, -4000.0);
    addStand(&spec, 2, 4000.0);
    EXPECT_EQ(bakeMap(spec, {flatImage()}).flag_modes, spec.flag_modes);
}

TEST(MapFlagModesBake, TwoFlagWithOnlyTeamOneStandFails) {
    ManifestSpec spec = flatSpec();
    spec.flag_modes = {.one_flag = false, .two_flag = true};
    addStand(&spec, 1, -4000.0);
    EXPECT_NE(
        runtimeErrorOf(spec).find("bake: modes two_flag needs a team-1 and a team-2 flag stand"),
        std::string::npos);
}

TEST(MapFlagModesBake, TwoFlagWithOnlyTeamZeroStandFails) {
    ManifestSpec spec = flatSpec();
    spec.flag_modes = {.one_flag = false, .two_flag = true};
    addStand(&spec, 0, 0.0);
    EXPECT_NE(
        runtimeErrorOf(spec).find("bake: modes two_flag needs a team-1 and a team-2 flag stand"),
        std::string::npos);
}

TEST(MapFlagModesBake, StandWithoutModesBakesWithNone) {
    ManifestSpec spec = flatSpec();
    addStand(&spec, 0, 0.0);
    EXPECT_EQ(bakeMap(spec, {flatImage()}).flag_modes, MapFlagModes{});
}

// --- saveMap / loadMap ---

GameMap bakedWithAllStands(MapFlagModes m) {
    ManifestSpec spec = flatSpec();
    spec.flag_modes = m;
    addStand(&spec, 0, 0.0);
    addStand(&spec, 1, -4000.0);
    addStand(&spec, 2, 4000.0);
    return bakeMap(spec, {flatImage()});
}

TEST(MapFlagModesFile, SaveLoadRoundTripsAllFourValues) {
    for (MapFlagModes const m : k_all_modes) {
        std::string const path = tempDir() + "/modes_rt.map.ubd";
        saveMap(bakedWithAllStands(m), path);
        EXPECT_EQ(loadMap(path).flag_modes, m);
    }
}

TEST(MapFlagModesFile, UnknownFlagModesByteThrows) {
    std::string const path = tempDir() + "/modes_bad.map.ubd";
    saveMap(bakedWithAllStands({}), path);
    std::string bytes = readFile(path);
    std::size_t const flag_modes_offset = 8 + sizeof(k_map_format_version);
    ASSERT_GT(bytes.size(), flag_modes_offset);
    bytes[flag_modes_offset] = static_cast<char>(0x04);
    std::string const patched = tempDir() + "/modes_bad_patched.map.ubd";
    {
        std::ofstream out(patched, std::ios::binary);
        out << bytes;
    }
    std::string message;
    try {
        (void)loadMap(patched);
    } catch (std::runtime_error const& e) {
        message = e.what();
    }
    EXPECT_NE(message.find("unknown flag modes"), std::string::npos) << message;
}

// --- exportMap ---

TEST(MapFlagModesExport, ModesSurviveExportThenParse) {
    for (MapFlagModes const m : k_all_modes) {
        GameMap const map = bakedWithAllStands(m);
        std::string const dir = tempDir() + "/modes_export";
        exportMap(map, dir, "m");
        EXPECT_EQ(parseManifest(readFile(dir + "/m.json")).flag_modes, m);
    }
}

// --- baked maps ---

TEST(MapFlagModesBakedMaps, ShippedMapsDeclareTheirModes) {
    std::vector<std::pair<std::string, MapFlagModes>> const cases = {
        {"maps/ubd_drop.map.ubd", {.one_flag = true, .two_flag = false}},
        {"maps/raindance_ta.map.ubd", {.one_flag = false, .two_flag = true}},
        {"maps/katabatic_t2.map.ubd", {.one_flag = false, .two_flag = true}},
        {"maps/ubd_tutorial.map.ubd", {.one_flag = false, .two_flag = true}},
    };
    for (auto const& [path, modes] : cases) {
        SCOPED_TRACE(path);
        EXPECT_EQ(loadMap(path).flag_modes, modes);
    }
}

TEST(MapFlagModesBakedMaps, TheCaveFixtureDeclaresNoFlagMode) {
    EXPECT_EQ(loadMap("maps/ubdev_cave_fixture.map.ubd").flag_modes,
              (MapFlagModes{.one_flag = false, .two_flag = false}));
}

}  // namespace
}  // namespace unbound
