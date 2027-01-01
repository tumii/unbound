/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A structure's "outline_color": "team" through the map compiler: the manifest value and where it
// is refused, the spawn zone bakeMap gives each baked structure (cut pieces, bowl ends and mirror
// copies by their own centre), and the round trips through serializeManifest and exportMap.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/structure/layer_style.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"

namespace unbound {
namespace {

// A manifest with one layer and the given further top-level entries.
std::string manifestWith(std::string const& entries) {
    return R"({"cell_size_mm": 4000,
               "layers": [{"heightmap": "a.png", "z_zero_mm": 0, "z_step_mm": 1}], )" +
           entries + "}";
}

// A box of 2 m edges at (x, y); `extra` holds further keys, each with a leading comma.
std::string box(int x_mm, int y_mm, std::string const& extra = "") {
    return R"({"kind": "box", "half_mm": [1000, 1000, 1000], "center_mm": [)" +
           std::to_string(x_mm) + ", " + std::to_string(y_mm) + ", 1000]" + extra + "}";
}

constexpr char const* k_team = R"(, "outline_color": "team")";

// An unbound spawn zone of 1 m radius at (x, y).
std::string spawnCircle(int x_mm, int y_mm, std::string const& extra = "") {
    return R"({"shape": "circle", "radius_mm": 1000, "center_mm": [)" + std::to_string(x_mm) +
           ", " + std::to_string(y_mm) + "]" + extra + "}";
}

// The "structures" and "spawn_zones" entries, and `more` top-level entries with a leading comma.
std::string mapWith(std::string const& structures, std::string const& spawn_zones,
                    std::string const& more = "") {
    return manifestWith(R"("structures": [)" + structures + R"(], "spawn_zones": [)" + spawn_zones +
                        "]" + more);
}

std::string parseErrorOf(std::string const& json) {
    try {
        (void)parseManifest(json);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

void expectParseError(std::string const& json, std::string const& message) {
    std::string const error = parseErrorOf(json);
    EXPECT_NE(error.find(message), std::string::npos)
        << "expected: " << message << "\n  actual: " << error;
}

// Bakes `json` on flat ground reaching 80 m from the centre (160 m along a mirrored axis).
GameMap bake(std::string const& json) {
    LayerImage image;
    image.width = 41;
    image.height = 41;
    image.samples = std::vector<std::uint16_t>(41 * 41, 0);
    return bakeMap(parseManifest(json), {image});
}

std::string bakeErrorOf(std::string const& json) {
    try {
        (void)bake(json);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

// The outline spawn zone of the one baked structure centred at (x, y); -99 when there is not
// exactly one.
std::int32_t outlineZoneAt(GameMap const& map, double x_mm, double y_mm) {
    std::int32_t zone = -99;
    int found = 0;
    for (StructurePrimitive const& s : map.structures) {
        if (std::hypot(s.center_x_mm - x_mm, s.center_y_mm - y_mm) > 1.0) continue;
        zone = s.style.outline_spawn_zone;
        ++found;
    }
    EXPECT_EQ(found, 1) << "structures at (" << x_mm << ", " << y_mm << ")";
    return found == 1 ? zone : -99;
}

// The spawn zone whose anchor is nearest in plan to the structure's centre, the first on a tie.
std::int32_t nearestSpawnZone(GameMap const& map, StructurePrimitive const& s) {
    std::int32_t nearest = -1;
    double best = 0.0;
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        RegionPoint const a = planShapeAnchorMm(map.spawn_zones[i].footprint, map.region_points);
        double const distance = std::hypot(a.x_mm - s.center_x_mm, a.y_mm - s.center_y_mm);
        if (nearest >= 0 && distance >= best) continue;
        nearest = static_cast<std::int32_t>(i);
        best = distance;
    }
    return nearest;
}

std::vector<std::int32_t> outlineZones(GameMap const& map) {
    std::vector<std::int32_t> zones;
    for (StructurePrimitive const& s : map.structures) zones.push_back(s.style.outline_spawn_zone);
    return zones;
}

// --- parseManifest ---

TEST(MapTeamOutlineParse, TeamSetsTheFlagAndLeavesTheColourAbsent) {
    ManifestSpec const spec = parseManifest(mapWith(box(0, 0, k_team), ""));
    ASSERT_EQ(spec.placements.size(), 1u);
    EXPECT_TRUE(spec.placements[0].outline_team);
    EXPECT_FALSE(spec.placements[0].outline_color.has_value());
}

TEST(MapTeamOutlineParse, AColourOrNoKeyIsNoTeamOutline) {
    ManifestSpec const spec = parseManifest(
        mapWith(box(0, 0, R"(, "outline_color": [1, 0, 0, 1])") + ", " + box(0, 0), ""));
    ASSERT_EQ(spec.placements.size(), 2u);
    EXPECT_FALSE(spec.placements[0].outline_team);
    ASSERT_TRUE(spec.placements[0].outline_color.has_value());
    EXPECT_EQ(*spec.placements[0].outline_color, (LayerRgba{1.0f, 0.0f, 0.0f, 1.0f}));
    EXPECT_FALSE(spec.placements[1].outline_team);
    EXPECT_FALSE(spec.placements[1].outline_color.has_value());
}

TEST(MapTeamOutlineParse, AnyOtherValueThatIsNoColourFails) {
    for (std::string const value : {"\"Team\"", "\"\"", "\"team \"", "1", "true", "null", "{}",
                                    "[1, 0, 0]", "[1, 0, 0, 2]", "[\"team\"]"}) {
        SCOPED_TRACE(value);
        expectParseError(mapWith(box(0, 0, ", \"outline_color\": " + value), ""),
                         R"(structure.outline_color: expected [r, g, b, a] in [0, 1] or "team")");
    }
}

TEST(MapTeamOutlineParse, AnyStringFailsInAFeatureBlock) {
    for (std::string const value : {"\"team\"", "\"Team\"", "\"\""}) {
        SCOPED_TRACE(value);
        expectParseError(
            manifestWith(R"("features": [{"look": "rock", "blocks": [)" + box(0, 0) + ", " +
                         box(5000, 0, ", \"outline_color\": " + value) + "]}]"),
            R"(manifest.features[0].blocks[1]: "outline_color" must be a colour in a feature block)");
    }
}

TEST(MapTeamOutlineParse, AColourParsesInAFeatureBlock) {
    EXPECT_EQ(parseErrorOf(manifestWith(R"("features": [{"look": "rock", "blocks": [)" +
                                        box(0, 0, R"(, "outline_color": [1, 0, 0, 1])") + "]}]")),
              "");
}

TEST(MapTeamOutlineParse, TeamFailsOnAFeatureOfEveryForm) {
    for (std::string const form :
         {R"("look": "rock", "blocks": [)" + box(0, 0) + "]",
          std::string(R"("look": "crystal", "center_mm": [0, 0, 0], "radius_mm": 500)"),
          std::string(R"("look": "cliff", "points_mm": [[0, 0], [9000, 0]], "half_width_mm": 500,
                         "z_mm": [0, 2000])")}) {
        SCOPED_TRACE(form);
        ASSERT_EQ(parseErrorOf(manifestWith(R"("features": [{)" + form + "}]")), "");
        expectParseError(
            manifestWith(R"("features": [{)" + form + k_team + "}]"),
            "manifest.features[0]: structure.outline_color: expected [r, g, b, a] in [0, 1]");
    }
}

TEST(MapTeamOutlineParse, TeamFailsOnARegion) {
    std::string const region = R"({"shape": "circle", "sign": "void", "extent": "layer_gap",
                                   "base_layer": 0, "center_mm": [0, 0], "radius_mm": 1000)";
    ASSERT_EQ(parseErrorOf(manifestWith(R"("regions": [)" + region + "}]")), "");
    expectParseError(manifestWith(R"("regions": [)" + region + k_team + "}]"),
                     "region.outline_color: expected [r, g, b, a] in [0, 1]");
}

TEST(MapTeamOutlineParse, TeamFailsAsTheMapDefault) {
    expectParseError(manifestWith(R"("structure_outline_color": "team")"),
                     "manifest.structure_outline_color: expected [r, g, b, a] in [0, 1]");
}

// --- bakeMap: which spawn zone ---

TEST(MapTeamOutlineBake, AStructureTakesTheSpawnZoneNearestToItsOwnCentre) {
    GameMap const map = bake(mapWith(
        box(-38000, 3000, k_team) + ", " + box(2000, 41000, k_team) + ", " +
            box(39000, -2000, k_team),
        spawnCircle(0, 40000) + ", " + spawnCircle(40000, 0) + ", " + spawnCircle(-40000, 0)));
    EXPECT_EQ(outlineZoneAt(map, -38000, 3000), 2);
    EXPECT_EQ(outlineZoneAt(map, 2000, 41000), 0);
    EXPECT_EQ(outlineZoneAt(map, 39000, -2000), 1);
}

TEST(MapTeamOutlineBake, ACentreOutsideEverySpawnZoneStillTakesTheNearest) {
    GameMap const map = bake(
        mapWith(box(10000, 70000, k_team), spawnCircle(0, -40000) + ", " + spawnCircle(0, 40000)));
    EXPECT_EQ(outlineZoneAt(map, 10000, 70000), 1);
}

// The box stands inside the wide zone 0, nearer to the centre of the small zone 1 outside which it
// is.
TEST(MapTeamOutlineBake, TheAnchorsDistanceDecidesNotTheFootprint) {
    GameMap const map = bake(mapWith(
        box(25000, 0, k_team), R"({"shape": "circle", "radius_mm": 30000, "center_mm": [0, 0]}, )" +
                                   spawnCircle(35000, 0)));
    EXPECT_EQ(outlineZoneAt(map, 25000, 0), 1);
}

TEST(MapTeamOutlineBake, ATieTakesTheLowestIndex) {
    std::string const far = spawnCircle(0, 60000);
    std::string const west = spawnCircle(-20000, 0);
    std::string const east = spawnCircle(20000, 0);
    for (std::string const& zones :
         {far + ", " + west + ", " + east, far + ", " + east + ", " + west}) {
        EXPECT_EQ(outlineZoneAt(bake(mapWith(box(0, 0, k_team), zones)), 0, 0), 1) << zones;
    }
}

TEST(MapTeamOutlineBake, AnUnmarkedStructureBetweenMarkedOnesHasNone) {
    GameMap const map = bake(
        mapWith(box(-5000, 0, k_team) + ", " + box(0, 0, R"(, "outline_color": [1, 0, 0, 1])") +
                    ", " + box(0, 5000) + ", " + box(5000, 0, k_team),
                spawnCircle(0, 0), R"(, "structure_outline_color": [0, 1, 0, 1],
                              "features": [{"look": "rock", "center_mm": [0, 9000, 0],
                                            "radius_mm": 500}])"));
    EXPECT_EQ(outlineZoneAt(map, -5000, 0), 0);
    EXPECT_EQ(outlineZoneAt(map, 0, 0), k_no_outline_spawn_zone);
    EXPECT_EQ(outlineZoneAt(map, 0, 5000), k_no_outline_spawn_zone);
    EXPECT_EQ(outlineZoneAt(map, 5000, 0), 0);
    EXPECT_EQ(outlineZoneAt(map, 0, 9000), k_no_outline_spawn_zone) << "a feature block";
    EXPECT_EQ(map.structure_style.outline_spawn_zone, k_no_outline_spawn_zone);
}

TEST(MapTeamOutlineBake, AMarkedStructureKeepsTheMapDefaultsOutlineColour) {
    GameMap const map =
        bake(mapWith(box(0, 0, std::string(k_team) + R"(, "fill_color": [1, 0, 0, 1])"),
                     spawnCircle(0, 0), R"(, "structure_outline_color": [0, 1, 0, 1])"));
    ASSERT_EQ(map.structures.size(), 1u);
    EXPECT_EQ(map.structures[0].style.outline_color, map.structure_style.outline_color);
    EXPECT_EQ(map.structures[0].style.fill_color, (LayerRgba{1.0f, 0.0f, 0.0f, 1.0f}));
}

// A 60 m wall cut through in its middle: the western pieces are zone 1's, the eastern ones zone
// 0's.
TEST(MapTeamOutlineBake, EachCutPieceTakesTheSpawnZoneNearestToItself) {
    GameMap const map = bake(mapWith(
        R"({"kind": "box", "center_mm": [0, 0, 1000], "half_mm": [30000, 1000, 1000],
            "cuts": [{"center_mm": [0, 0, 0], "half_mm": [5000, 2000, 2000]}],
            "outline_color": "team"})",
        spawnCircle(20000, 0) + ", " + spawnCircle(-20000, 0)));
    bool west = false;
    bool east = false;
    for (StructurePrimitive const& s : map.structures) {
        ASSERT_GT(std::abs(s.center_x_mm), 1000.0);
        EXPECT_EQ(s.style.outline_spawn_zone, s.center_x_mm > 0.0 ? 0 : 1) << s.center_x_mm;
        (s.center_x_mm > 0.0 ? east : west) = true;
    }
    EXPECT_TRUE(west && east);
}

// A pipe with a spawn zone at its middle and four around it: its bowls stand at its two ends.
TEST(MapTeamOutlineBake, EachBowlEndTakesTheSpawnZoneNearestToItself) {
    GameMap const map = bake(mapWith(
        R"({"kind": "arc", "center_mm": [0, 0, 6000], "radius_mm": 6000, "sweep_deg": 180,
            "sweep_start_deg": -90, "length_mm": 50000, "bowl_ends": "both",
            "outline_color": "team"})",
        spawnCircle(0, 0) + ", " + spawnCircle(25000, 0) + ", " + spawnCircle(-25000, 0) + ", " +
            spawnCircle(0, 25000) + ", " + spawnCircle(0, -25000)));
    ASSERT_EQ(map.structures.size(), 3u);
    std::set<std::int32_t> zones;
    for (StructurePrimitive const& s : map.structures) {
        EXPECT_EQ(s.style.outline_spawn_zone, nearestSpawnZone(map, s));
        zones.insert(s.style.outline_spawn_zone);
    }
    EXPECT_EQ(outlineZoneAt(map, 0, 0), 0);
    EXPECT_EQ(zones.size(), 3u) << "the pipe and its two bowls lie nearest to three zones";
}

// --- bakeMap: mirror and orientation ---

// One zone per quadrant, in an order that is neither the box's nor its copies'.
std::string quadrantZones() {
    return spawnCircle(30000, 30000) + ", " + spawnCircle(-30000, -30000) + ", " +
           spawnCircle(-30000, 30000) + ", " + spawnCircle(30000, -30000);
}

GameMap mirroredBake(std::string const& mirror) {
    return bake(
        mapWith(box(-25000, -28000, k_team), quadrantZones(), R"(, "mirror": ")" + mirror + "\""));
}

TEST(MapTeamOutlineMirror, ACopyOverXTakesTheOtherHalfsZone) {
    GameMap const map = mirroredBake("e");
    ASSERT_EQ(map.structures.size(), 2u);
    EXPECT_EQ(outlineZoneAt(map, -25000, -28000), 1);
    EXPECT_EQ(outlineZoneAt(map, 25000, -28000), 3);
}

TEST(MapTeamOutlineMirror, ACopyOverYTakesTheOtherHalfsZone) {
    GameMap const map = mirroredBake("n");
    ASSERT_EQ(map.structures.size(), 2u);
    EXPECT_EQ(outlineZoneAt(map, -25000, -28000), 1);
    EXPECT_EQ(outlineZoneAt(map, -25000, 28000), 2);
}

TEST(MapTeamOutlineMirror, EachOfTheThreeCopiesOverBothAxesTakesItsOwnQuadrantsZone) {
    GameMap const map = mirroredBake("ne");
    ASSERT_EQ(map.structures.size(), 4u);
    EXPECT_EQ(outlineZoneAt(map, -25000, -28000), 1);
    EXPECT_EQ(outlineZoneAt(map, 25000, -28000), 3);
    EXPECT_EQ(outlineZoneAt(map, -25000, 28000), 2);
    EXPECT_EQ(outlineZoneAt(map, 25000, 28000), 0);
}

TEST(MapTeamOutlineMirror, TheCopiesOfASpawnZoneCount) {
    GameMap const map =
        bake(mapWith(box(-25000, -28000, k_team),
                     spawnCircle(-30000, -30000, R"(, "mirror": true)"), R"(, "mirror": "e")"));
    ASSERT_EQ(map.spawn_zones.size(), 2u);
    EXPECT_EQ(outlineZoneAt(map, -25000, -28000), 0);
    EXPECT_EQ(outlineZoneAt(map, 25000, -28000), 1);
}

TEST(MapTeamOutlineOrientation, AFlipAndAQuarterTurnKeepEveryStructuresZone) {
    std::string const structures = box(-25000, -28000, k_team) + ", " + box(27000, 24000, k_team) +
                                   ", " + box(1000, 2000) + ", " + box(-20000, 33000, k_team);
    GameMap const plain = bake(mapWith(structures, quadrantZones()));
    GameMap const turned = bake(
        mapWith(structures, quadrantZones(), R"(, "flip_x": true, "rotate_quarter_turns": 1)"));
    EXPECT_EQ(outlineZones(plain), (std::vector<std::int32_t>{1, 0, k_no_outline_spawn_zone, 2}));
    EXPECT_EQ(outlineZones(turned), outlineZones(plain));
    for (std::size_t const i : {0u, 1u, 3u}) {
        StructurePrimitive const& s = turned.structures.at(i);
        EXPECT_EQ(s.style.outline_spawn_zone, nearestSpawnZone(turned, s)) << i;
    }
}

// --- bakeMap: no spawn zones ---

// The cut box before it and the mirror make the baked index differ from the authored one.
TEST(MapTeamOutlineBake, WithoutSpawnZonesTheFirstMarkedStructureIsNamedByItsAuthoredIndex) {
    std::string const cut_box =
        R"({"kind": "box", "center_mm": [-40000, -40000, 1000], "half_mm": [9000, 1000, 1000],
            "cuts": [{"center_mm": [0, 0, 0], "half_mm": [2000, 2000, 2000]}]})";
    std::string const error =
        bakeErrorOf(mapWith(cut_box + ", " + box(-20000, -20000) + ", " +
                                box(-30000, -20000, k_team) + ", " + box(-20000, -30000, k_team),
                            "", R"(, "mirror": "ne")"));
    EXPECT_NE(
        error.find(
            R"(bake: structure 2 has outline_color "team", but the map declares no spawn zones)"),
        std::string::npos)
        << error;
}

TEST(MapTeamOutlineBake, WithoutATeamOutlineNoSpawnZoneIsNeeded) {
    GameMap const map = bake(mapWith(box(0, 0), ""));
    EXPECT_EQ(outlineZoneAt(map, 0, 0), k_no_outline_spawn_zone);
}

// --- round trips ---

TEST(MapTeamOutlineRoundTrip, SerializeWritesTeamOnlyForAMarkedStructure) {
    ManifestSpec const spec =
        parseManifest(mapWith(box(0, 0) + ", " + box(5000, 0, k_team) + ", " +
                                  box(0, 5000, R"(, "outline_color": [1, 0, 0, 1])"),
                              ""));
    ManifestSpec const back = parseManifest(serializeManifest(spec));
    ASSERT_EQ(back.placements.size(), 3u);
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(back.placements[i].outline_team, spec.placements[i].outline_team) << i;
        EXPECT_EQ(back.placements[i].outline_color, spec.placements[i].outline_color) << i;
    }
}

// Marked, unmarked, coloured and cut structures with mirror copies, exported from the loaded map
// file and baked again.
TEST(MapTeamOutlineRoundTrip, BakingTheExportGivesEveryStructureTheSameStyle) {
    GameMap const baked = bake(
        mapWith(box(-25000, -28000, k_team) + ", " + box(-10000, -10000) + ", " +
                    box(-12000, -20000, R"(, "outline_color": [1, 0, 0, 1])") + R"(,
            {"kind": "box", "center_mm": [-40000, -40000, 1000], "half_mm": [9000, 1000, 1000],
             "cuts": [{"center_mm": [0, 0, 0], "half_mm": [2000, 2000, 2000]}],
             "outline_color": "team"})",
                quadrantZones(), R"(, "mirror": "ne", "structure_outline_color": [0, 1, 0, 1])"));
    char const* tmp = std::getenv("TEST_TMPDIR");
    std::string const dir = std::string(tmp != nullptr ? tmp : ".") + "/team_outline_round_trip";
    std::filesystem::create_directories(dir);
    saveMap(baked, dir + "/baked.map.ubd");
    exportMap(loadMap(dir + "/baked.map.ubd"), dir, "team");
    GameMap const again = compileMap(dir + "/team.json");

    EXPECT_EQ(std::set<std::int32_t>({-1, 0, 1, 2, 3}), [&] {
        std::vector<std::int32_t> const zones = outlineZones(baked);
        return std::set<std::int32_t>(zones.begin(), zones.end());
    }()) << "the map shows every zone and an unmarked structure";
    ASSERT_EQ(again.structures.size(), baked.structures.size());
    for (std::size_t i = 0; i < baked.structures.size(); ++i) {
        EXPECT_EQ(again.structures[i].style, baked.structures[i].style) << i;
    }
}

}  // namespace
}  // namespace unbound
