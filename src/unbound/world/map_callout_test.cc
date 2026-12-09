/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Callouts through the map pipeline: manifest parse, bake validation, orientation,
// serializeManifest/exportMap, the .map.ubd round trip and a bake-save-load-lookup smoke.

#include "src/unbound/world/map_callout.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/callout_area.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"

namespace unbound {
namespace {

std::string tempDir() {
    char const* d = std::getenv("TEST_TMPDIR");
    return std::string(d != nullptr ? d : ".");
}

// One flat layer, 3x3 pixels at 4000 mm.
ManifestSpec oneLayerSpec() {
    ManifestSpec spec;
    spec.cell_size_mm = 4000.0;
    LayerSource src;
    src.heightmap_path = "layer0.png";
    src.z_zero_mm = 0.0;
    src.z_step_mm = 1.0;
    spec.layers.push_back(src);
    return spec;
}

std::vector<LayerImage> oneImage() {
    LayerImage image;
    image.width = 3;
    image.height = 3;
    image.samples.assign(9, 100);
    return {image};
}

MapCallout callout(std::string name, std::vector<CalloutVertex> outline) {
    return MapCallout{std::move(name), std::move(outline)};
}

// `n` distinct vertices on a staircase (a valid vertex count; shape is not bake's concern).
std::vector<CalloutVertex> nPoints(std::size_t n) {
    std::vector<CalloutVertex> out;
    for (std::size_t k = 0; k < n; ++k) {
        out.push_back({100.0 * static_cast<double>(k), 37.5 * static_cast<double>(k * k % 11)});
    }
    return out;
}

std::vector<CalloutVertex> triangle() { return {{0, 0}, {1000, 0}, {500, 900}}; }

// An asymmetric quad so a wrong flip or turn is visible.
std::vector<CalloutVertex> asymmetric() {
    return {{100, 200}, {3000, 500}, {2500, 2500}, {-700, 1500.5}};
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

std::string manifestWithCallouts(std::string const& callouts_json) {
    return R"json({ "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "callouts": )json" +
           callouts_json + " }";
}

std::string const k_valid_entry =
    R"json({ "name": "Ok", "points_mm": [[0, 0], [1000, 0], [1000, 1000]] })json";

void expectBakeFails(std::vector<MapCallout> callouts, std::string const& needle) {
    ManifestSpec spec = oneLayerSpec();
    spec.callouts = std::move(callouts);
    expectThrowWith([&] { (void)bakeMap(spec, oneImage()); }, needle);
}

// --- parse --------------------------------------------------------------------------------

TEST(CalloutParse, AbsentKeyLeavesNoCallouts) {
    ManifestSpec const spec = parseManifest(
        R"json({ "cell_size_mm": 4000,
                 "layers": [ { "heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1 } ] })json");
    EXPECT_TRUE(spec.callouts.empty());
}

TEST(CalloutParse, ReadsEntriesInOrder) {
    ManifestSpec const spec = parseManifest(manifestWithCallouts(R"json([
      { "name": "West Aqueduct", "points_mm": [[-3000, -1000], [-1000, -1000], [-2000, 2500.5]] },
      { "points_mm": [[0, 0], [10, 0], [10, 10], [0, 10]], "name": "Hill" } ])json"));
    ASSERT_EQ(spec.callouts.size(), 2u);
    EXPECT_EQ(spec.callouts[0],
              callout("West Aqueduct", {{-3000, -1000}, {-1000, -1000}, {-2000, 2500.5}}));
    EXPECT_EQ(spec.callouts[1], callout("Hill", {{0, 0}, {10, 0}, {10, 10}, {0, 10}}));
}

TEST(CalloutParse, RejectsANonArray) {
    expectThrowWith([] { (void)parseManifest(manifestWithCallouts(R"json({ "a": 1 })json")); },
                    "manifest.callouts must be an array");
}

TEST(CalloutParse, RejectsANonObjectEntry) {
    for (std::string const& entry : {"7", "[1, 2]", "\"Hill\""}) {
        expectThrowWith(
            [&] {
                (void)parseManifest(manifestWithCallouts("[" + k_valid_entry + ", " + entry + "]"));
            },
            "manifest.callouts[1]: expected an object");
    }
}

TEST(CalloutParse, RejectsAnUnknownField) {
    expectThrowWith(
        [] {
            (void)parseManifest(manifestWithCallouts("[" + k_valid_entry + R"json(,
              { "name": "B", "points_mm": [[0, 0], [1, 0], [1, 1]], "colour": 1 } ])json"));
        },
        "manifest.callouts[1]: unknown field \"colour\"");
}

TEST(CalloutParse, RejectsANonStringName) {
    for (std::string const& name : {"7", "null", "[\"a\"]", "{}"}) {
        expectThrowWith(
            [&] {
                (void)parseManifest(
                    manifestWithCallouts("[" + k_valid_entry + R"json(, { "name": )json" + name +
                                         R"json(, "points_mm": [[0, 0], [1, 0], [1, 1]] }])json"));
            },
            "manifest.callouts[1]: name must be a string");
    }
}

TEST(CalloutParse, RejectsAMissingKeyNamingTheEntry) {
    for (std::string const& entry :
         {std::string(R"json({ "points_mm": [[0, 0], [1, 0], [1, 1]] })json"),
          std::string(R"json({ "name": "B" })json")}) {
        expectThrowWith(
            [&] {
                (void)parseManifest(manifestWithCallouts("[" + k_valid_entry + ", " + entry + "]"));
            },
            "manifest.callouts[1]");
    }
}

TEST(CalloutParse, RejectsPointsThatAreNotXyPairs) {
    for (std::string const& pts :
         {std::string("3"), std::string("[[0, 0], [1, 2, 3], [5, 5]]"),
          std::string("[[0, 0], [1], [5, 5]]"), std::string("[[0, 0], [], [5, 5]]"),
          std::string("{ \"x\": 0 }"), std::string("[[0, 0], 4, [5, 5]]")}) {
        expectThrowWith(
            [&] {
                (void)parseManifest(
                    manifestWithCallouts("[" + k_valid_entry +
                                         R"json(, { "name": "B", "points_mm": )json" + pts + "}]"));
            },
            "manifest.callouts[1].points_mm: expected [x, y] pairs");
    }
}

TEST(CalloutParse, RejectsANonNumericCoordinate) {
    for (std::string const& pts : {std::string("[[0, 0], [\"a\", 1], [5, 5]]"),
                                   std::string("[[0, 0], [1, null], [5, 5]]")}) {
        expectThrowWith(
            [&] {
                (void)parseManifest(
                    manifestWithCallouts("[" + k_valid_entry +
                                         R"json(, { "name": "B", "points_mm": )json" + pts + "}]"));
            },
            "manifest.callouts[1].points_mm: expected a number");
    }
}

// Name and vertex-count rules belong to bakeMap: parse keeps such entries as written.
TEST(CalloutParse, LeavesNameAndCountRulesToBake) {
    ManifestSpec const spec = parseManifest(manifestWithCallouts(R"json([
      { "name": "", "points_mm": [[0, 0], [1, 0]] } ])json"));
    ASSERT_EQ(spec.callouts.size(), 1u);
    EXPECT_EQ(spec.callouts[0], callout("", {{0, 0}, {1, 0}}));
}

// --- bake ---------------------------------------------------------------------------------

TEST(CalloutBake, CopiesCalloutsInOrderWithoutExtentCheck) {
    ManifestSpec spec = oneLayerSpec();
    spec.callouts = {callout("Far Away", {{1.0e6, 1.0e6}, {2.0e6, 1.0e6}, {1.5e6, 2.0e6}}),
                     callout("Home", asymmetric())};
    GameMap const map = bakeMap(spec, oneImage());
    EXPECT_EQ(map.callouts, spec.callouts);
}

TEST(CalloutBake, NoCalloutsBakesNone) {
    GameMap const map = bakeMap(oneLayerSpec(), oneImage());
    EXPECT_TRUE(map.callouts.empty());
}

TEST(CalloutBake, AcceptsTheBoundaryCases) {
    ManifestSpec spec = oneLayerSpec();
    spec.callouts = {callout(std::string(k_max_callout_name_bytes, 'x'), triangle()),
                     callout("Three", nPoints(k_min_callout_vertices)),
                     callout("Many", nPoints(k_max_callout_vertices)),
                     callout(" ~Printable Edge~ ", triangle())};
    GameMap const map = bakeMap(spec, oneImage());
    EXPECT_EQ(map.callouts, spec.callouts);
}

TEST(CalloutBake, RejectsAnEmptyName) {
    expectBakeFails({callout("Ok", triangle()), callout("", triangle())},
                    "manifest.callouts[1]: name is empty");
}

TEST(CalloutBake, RejectsANonPrintableByte) {
    for (std::string const& name : {std::string("Tab\there"), std::string("Del\x7f"),
                                    std::string("Nul\0x", 5), std::string("Caf\xc3\xa9")}) {
        expectBakeFails({callout(name, triangle())},
                        "manifest.callouts[0]: name holds a character outside printable ASCII");
    }
}

TEST(CalloutBake, RejectsANameOneByteTooLong) {
    expectBakeFails({callout(std::string(k_max_callout_name_bytes + 1, 'x'), triangle())},
                    "manifest.callouts[0]: name is longer than " +
                        std::to_string(k_max_callout_name_bytes) + " bytes");
}

TEST(CalloutBake, RejectsTooFewPoints) {
    expectBakeFails({callout("Two", nPoints(k_min_callout_vertices - 1))},
                    "manifest.callouts[0]: needs at least " +
                        std::to_string(k_min_callout_vertices) + " points");
}

TEST(CalloutBake, RejectsTooManyPoints) {
    expectBakeFails({callout("Many", nPoints(k_max_callout_vertices + 1))},
                    "manifest.callouts[0]: has more than " +
                        std::to_string(k_max_callout_vertices) + " points");
}

TEST(CalloutBake, RejectsADuplicateName) {
    expectBakeFails(
        {callout("Hill", triangle()), callout("Ridge", triangle()), callout("Hill", asymmetric())},
        "manifest.callouts[2]: duplicate name \"Hill\"");
}

TEST(CalloutBake, NamesDifferingOnlyInCaseAreDistinct) {
    ManifestSpec spec = oneLayerSpec();
    spec.callouts = {callout("Hill", triangle()), callout("hill", triangle())};
    EXPECT_NO_THROW((void)bakeMap(spec, oneImage()));
}

// The first rule that applies is reported, and the first offending entry in map order.
TEST(CalloutBake, ReportsTheFirstRuleThatApplies) {
    // Empty name beats a bad point count.
    expectBakeFails({callout("", nPoints(2))}, "manifest.callouts[0]: name is empty");
    // A non-printable byte beats the length rule.
    expectBakeFails({callout(std::string(k_max_callout_name_bytes + 5, '\t'), triangle())},
                    "manifest.callouts[0]: name holds a character outside printable ASCII");
    // Length beats the point count.
    expectBakeFails({callout(std::string(k_max_callout_name_bytes + 1, 'x'), nPoints(2))},
                    "manifest.callouts[0]: name is longer than");
    // Point count beats the duplicate rule.
    expectBakeFails({callout("Hill", triangle()), callout("Hill", nPoints(2))},
                    "manifest.callouts[1]: needs at least");
    // An earlier bad entry is reported before a later one.
    expectBakeFails({callout("A", nPoints(2)), callout("", triangle())},
                    "manifest.callouts[0]: needs at least");
}

// --- orientation --------------------------------------------------------------------------

TEST(CalloutOrientation, VerticesMoveLikePointsOrderKept) {
    ManifestSpec spec = oneLayerSpec();
    spec.callouts = {callout("A", asymmetric()), callout("B", triangle())};
    GameMap const map = bakeMap(spec, oneImage());
    for (bool flip : {false, true}) {
        for (int turns = 0; turns < 4; ++turns) {
            GameMap const t = transformMapOrientation(map, flip, turns);
            ASSERT_EQ(t.callouts.size(), map.callouts.size());
            for (std::size_t i = 0; i < map.callouts.size(); ++i) {
                MapCallout const& before = map.callouts[i];
                MapCallout const& after = t.callouts[i];
                EXPECT_EQ(after.name, before.name);
                ASSERT_EQ(after.outline.size(), before.outline.size());
                for (std::size_t k = 0; k < before.outline.size(); ++k) {
                    CalloutVertex const& v = before.outline[k];
                    RegionPoint const p = rotatePointQuarterTurns(
                        RegionPoint{flip ? -v.x_mm : v.x_mm, v.y_mm}, turns);
                    EXPECT_NEAR(after.outline[k].x_mm, p.x_mm, 1e-9)
                        << "callout " << i << " vertex " << k << " flip " << flip << " turns "
                        << turns;
                    EXPECT_NEAR(after.outline[k].y_mm, p.y_mm, 1e-9)
                        << "callout " << i << " vertex " << k << " flip " << flip << " turns "
                        << turns;
                }
            }
        }
    }
}

// --- round trips --------------------------------------------------------------------------

TEST(CalloutRoundTrip, SaveLoadKeepsEveryField) {
    GameMap map = bakeMap(oneLayerSpec(), oneImage());
    std::string const path = tempDir() + "/callout_round_trip.map.ubd";
    for (std::vector<MapCallout> const& callouts : {
             std::vector<MapCallout>{},
             std::vector<MapCallout>{callout("West Aqueduct", asymmetric())},
             std::vector<MapCallout>{callout(std::string(k_max_callout_name_bytes, 'Z'),
                                             nPoints(k_max_callout_vertices)),
                                     callout("B", {{0.125, -7.75}, {1e6, 3}, {-2.5e5, 9.0625}})},
         }) {
        map.callouts = callouts;
        saveMap(map, path);
        GameMap const loaded = loadMap(path);
        EXPECT_EQ(loaded.callouts, callouts);
    }
}

TEST(CalloutRoundTrip, LoadRejectsAnOverlongName) {
    GameMap map = bakeMap(oneLayerSpec(), oneImage());
    map.callouts = {callout(std::string(k_max_callout_name_bytes + 1, 'x'), triangle())};
    std::string const path = tempDir() + "/callout_long_name.map.ubd";
    saveMap(map, path);
    EXPECT_THROW((void)loadMap(path), std::runtime_error);
}

TEST(CalloutRoundTrip, LoadRejectsTooManyVertices) {
    GameMap map = bakeMap(oneLayerSpec(), oneImage());
    map.callouts = {callout("Many", nPoints(k_max_callout_vertices + 1))};
    std::string const path = tempDir() + "/callout_many_vertices.map.ubd";
    saveMap(map, path);
    EXPECT_THROW((void)loadMap(path), std::runtime_error);
}

TEST(CalloutRoundTrip, SerializeThenParseGivesEqualCallouts) {
    ManifestSpec spec = oneLayerSpec();
    spec.callouts = {callout("West Aqueduct", asymmetric()), callout("Hill", triangle()),
                     callout("Wide", nPoints(k_max_callout_vertices))};
    ManifestSpec const re = parseManifest(serializeManifest(spec));
    EXPECT_EQ(re.callouts, spec.callouts);
}

TEST(CalloutRoundTrip, SerializeWithoutCalloutsParsesToNone) {
    ManifestSpec const re = parseManifest(serializeManifest(oneLayerSpec()));
    EXPECT_TRUE(re.callouts.empty());
}

TEST(CalloutRoundTrip, ExportThenCompileGivesEqualCallouts) {
    ManifestSpec spec = oneLayerSpec();
    spec.callouts = {callout("Hill", triangle()), callout("West Aqueduct", asymmetric())};
    GameMap const src = bakeMap(spec, oneImage());
    std::string const dir = tempDir() + "/callout_export";
    exportMap(src, dir, "c");
    GameMap const re = compileMap(dir + "/c.json");
    EXPECT_EQ(re.callouts, src.callouts);
}

// --- smoke --------------------------------------------------------------------------------

// A manifest with one authored callout baked, saved and loaded; calloutAt names a point inside it
// and falls back to the compass cell in the far north-east corner outside it.
TEST(CalloutSmoke, BakeSaveLoadThenLookUp) {
    ManifestSpec const spec = parseManifest(manifestWithCallouts(R"json([
      { "name": "Low Ground", "points_mm": [[-1000, -1000], [1000, -1000], [1000, 1000],
                                            [-1000, 1000]] } ])json"));
    GameMap const baked = bakeMap(spec, oneImage());
    std::string const path = tempDir() + "/callout_smoke.map.ubd";
    saveMap(baked, path);
    GameMap const loaded = loadMap(path);

    PlayBoundsMm const box = boundsAabb(effectivePlayBounds(loaded));
    ASSERT_LT(box.min_x_mm, -1000.0);
    ASSERT_GT(box.max_x_mm, 1000.0);
    ASSERT_LT(box.min_y_mm, -1000.0);
    ASSERT_GT(box.max_y_mm, 1000.0);

    EXPECT_EQ(calloutAt(loaded, 0.0, 0.0), "Low Ground");
    double const ne_x = box.max_x_mm - 0.01 * (box.max_x_mm - box.min_x_mm);
    double const ne_y = box.max_y_mm - 0.01 * (box.max_y_mm - box.min_y_mm);
    EXPECT_EQ(calloutAt(loaded, ne_x, ne_y), "North East");
}

}  // namespace
}  // namespace unbound
