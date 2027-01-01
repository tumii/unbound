/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Flag zones through the map compiler: the manifest keys (a zone's "kind": "flag", an objective's
// "zone"), bakeMap's checks with their messages and order, and the round trips through
// serializeManifest, saveMap/loadMap and exportMap.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

std::string tempDir() {
    char const* d = std::getenv("TEST_TMPDIR");
    return std::string(d != nullptr ? d : ".");
}

// --- parseManifest ---

// A manifest with one layer and the given further top-level entries.
std::string manifestWith(std::string const& entries) {
    return R"({"cell_size_mm": 4000,
               "layers": [{"heightmap": "a.png", "z_zero_mm": 0, "z_step_mm": 1}], )" +
           entries + "}";
}

std::string manifestWithKind(std::string const& kind) {
    return manifestWith(
        R"("zones": [{"shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "name": "a",
                      "kind": ")" +
        kind + R"("}])");
}

// One flag stand; `zone_entry` is empty or a further key such as `"zone": 0`.
std::string manifestWithStand(std::string const& zone_entry) {
    std::string stand = R"({"kind": "flag_stand", "team": 0, "position_mm": [0, 0, 0])";
    if (!zone_entry.empty()) stand += ", " + zone_entry;
    return manifestWith(R"("objectives": [)" + stand + "}]");
}

std::string parseErrorOf(std::string const& json) {
    try {
        (void)parseManifest(json);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

TEST(MapFlagZonesParse, KindFlagGivesAFlagZone) {
    ManifestSpec const spec = parseManifest(manifestWithKind("flag"));
    ASSERT_EQ(spec.zones.size(), 1u);
    EXPECT_EQ(spec.zones[0].kind, MapZoneKind::k_flag);
    EXPECT_EQ(spec.zones[0].owner_team, 0);
}

TEST(MapFlagZonesParse, AnUnknownKindNamesItselfAndTheThreeKinds) {
    for (std::string const kind : {"Flag", "tutorial", ""}) {
        std::string const error = parseErrorOf(manifestWithKind(kind));
        EXPECT_NE(
            error.find("zone.kind: unknown value \"" + kind + "\" (expected capture|course|flag)"),
            std::string::npos)
            << error;
    }
}

TEST(MapFlagZonesParse, AnObjectiveWithoutZoneIsUnlinked) {
    ManifestSpec const spec = parseManifest(manifestWithStand(""));
    ASSERT_EQ(spec.objectives.size(), 1u);
    EXPECT_EQ(spec.objectives[0].zone_index, k_objective_unlinked);
}

TEST(MapFlagZonesParse, AnObjectivesZoneIsItsIndexWhetherOrNotTheZoneExists) {
    for (std::int32_t const zone : {0, 1, 7}) {
        ManifestSpec const spec =
            parseManifest(manifestWithStand("\"zone\": " + std::to_string(zone)));
        ASSERT_EQ(spec.objectives.size(), 1u);
        EXPECT_EQ(spec.objectives[0].zone_index, zone);
    }
}

TEST(MapFlagZonesParse, ANegativeObjectiveZoneFails) {
    for (std::string const zone : {"-1", "-2"}) {
        std::string const error = parseErrorOf(manifestWithStand("\"zone\": " + zone));
        EXPECT_NE(error.find("objective.zone: must be >= 0"), std::string::npos)
            << zone << ": " << error;
    }
}

TEST(MapFlagZonesParse, ANonIntegerObjectiveZoneFailsNamingTheKey) {
    for (std::string const zone : {"1.5", "\"0\"", "true", "[0]"}) {
        std::string const error = parseErrorOf(manifestWithStand("\"zone\": " + zone));
        EXPECT_NE(error.find("objective.zone: expected an integer"), std::string::npos)
            << zone << ": " << error;
    }
}

TEST(MapFlagZonesParse, AnObjectivesZoneFitsInAnInt32) {
    ManifestSpec const spec = parseManifest(manifestWithStand("\"zone\": 2147483647"));
    ASSERT_EQ(spec.objectives.size(), 1u);
    EXPECT_EQ(spec.objectives[0].zone_index, std::numeric_limits<std::int32_t>::max());
    for (std::string const zone : {"2147483648", "4294967296"}) {
        std::string const error = parseErrorOf(manifestWithStand("\"zone\": " + zone));
        EXPECT_NE(error.find("objective.zone: must be <= 2147483647"), std::string::npos)
            << zone << ": " << error;
    }
}

TEST(MapFlagZonesParse, ASpawnZonesZoneFitsInAnInt32) {
    auto const manifest = [](std::string const& zone) {
        return manifestWith(
            R"("spawn_zones": [{"shape": "circle", "center_mm": [0, 0], "radius_mm": 500,
                                "zone": )" +
            zone + "}]");
    };
    ManifestSpec const spec = parseManifest(manifest("2147483647"));
    ASSERT_EQ(spec.spawn_zones.size(), 1u);
    EXPECT_EQ(spec.spawn_zones[0].zone_index, std::numeric_limits<std::int32_t>::max());
    for (std::string const zone : {"2147483648", "4294967296"}) {
        std::string const error = parseErrorOf(manifest(zone));
        EXPECT_NE(error.find("spawn_zone.zone: must be <= 2147483647"), std::string::npos)
            << zone << ": " << error;
    }
}

// --- bakeMap ---

LayerImage flatImage() {
    LayerImage image;
    image.width = 5;
    image.height = 5;
    image.samples = std::vector<std::uint16_t>(25, 0);
    return image;
}

// A flat map reaching 8 m from its centre on every side, without any mode data.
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

PlanShape circle(double x_mm, double y_mm, double radius_mm) {
    PlanShape shape;
    shape.shape = RegionShape::k_circle;
    shape.center_x_mm = x_mm;
    shape.center_y_mm = y_mm;
    shape.radius_mm = radius_mm;
    return shape;
}

void addZone(ManifestSpec* spec, std::string name, MapZoneKind kind, std::uint8_t owner = 0) {
    MapZone zone;
    zone.footprint = circle(4000.0, 0.0, 2000.0);
    zone.kind = kind;
    zone.owner_team = owner;
    zone.name = std::move(name);
    spec->zones.push_back(zone);
}

void addStand(ManifestSpec* spec, std::uint8_t team, std::int32_t zone_index, double x_mm = 4000.0,
              double y_mm = 0.0) {
    spec->objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, team, x_mm, y_mm, 0.0, zone_index});
    spec->objective_placements.push_back(ObjectivePlacement{});
}

void addSpawn(ManifestSpec* spec, std::uint8_t team, std::int32_t zone_index) {
    SpawnZone zone;
    zone.footprint = circle(4000.0, 0.0, 1000.0);
    zone.team_id = team;
    zone.zone_index = zone_index;
    spec->spawn_zones.push_back(zone);
    spec->zone_placements.push_back(ZonePlacement{});
}

// two_flag with its two team stands (objectives 0 and 1) and nothing else.
ManifestSpec twoFlagSpec() {
    ManifestSpec spec = flatSpec();
    spec.flag_modes = {.one_flag = false, .two_flag = true};
    addStand(&spec, 1, k_objective_unlinked, 0.0, -6000.0);
    addStand(&spec, 2, k_objective_unlinked, 0.0, 6000.0);
    return spec;
}

// The index of sideBaseSpec's flag zone, of its linked stand and of its linked spawn zone: none is
// 0, and no two agree, so a message naming the wrong list's index shows.
constexpr std::int32_t k_flag_zone = 1;
constexpr std::size_t k_linked_stand = 2;
constexpr std::size_t k_linked_spawn = 3;

// A valid side base: a capture zone (0), a flag zone (1) with one linked stand and one linked spawn
// zone, behind two team stands and three unlinked spawn zones.
ManifestSpec sideBaseSpec() {
    ManifestSpec spec = twoFlagSpec();
    addZone(&spec, "centre", MapZoneKind::k_capture);
    addZone(&spec, "side", MapZoneKind::k_flag);
    addStand(&spec, 0, k_flag_zone);
    addSpawn(&spec, 1, k_spawn_zone_unlinked);
    addSpawn(&spec, 2, k_spawn_zone_unlinked);
    addSpawn(&spec, 0, k_spawn_zone_unlinked);
    addSpawn(&spec, 0, k_flag_zone);
    return spec;
}

std::string bakeErrorOf(ManifestSpec const& spec) {
    try {
        (void)bakeMap(spec, {flatImage()});
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

// Expects the bake of `spec` to fail with `message`.
void expectBakeError(ManifestSpec const& spec, std::string const& message) {
    std::string const error = bakeErrorOf(spec);
    EXPECT_NE(error.find(message), std::string::npos)
        << "expected: " << message << "\n  actual: " << error;
}

void removeSpawn(ManifestSpec* spec, std::size_t index) {
    spec->spawn_zones.erase(spec->spawn_zones.begin() + static_cast<std::ptrdiff_t>(index));
    spec->zone_placements.erase(spec->zone_placements.begin() + static_cast<std::ptrdiff_t>(index));
}

void unlinkStand(ManifestSpec* spec) {
    spec->objectives[k_linked_stand].zone_index = k_objective_unlinked;
}

void unlinkSpawn(ManifestSpec* spec) {
    spec->spawn_zones[k_linked_spawn].zone_index = k_spawn_zone_unlinked;
}

TEST(MapFlagZonesBake, AValidFlagZoneKeepsItsKindAndBothLinks) {
    GameMap const map = bakeMap(sideBaseSpec(), {flatImage()});
    ASSERT_EQ(map.zones.size(), 2u);
    EXPECT_EQ(map.zones[k_flag_zone].kind, MapZoneKind::k_flag);
    ASSERT_GT(map.objectives.size(), k_linked_stand);
    EXPECT_EQ(map.objectives[0].zone_index, k_objective_unlinked);
    EXPECT_EQ(map.objectives[k_linked_stand].zone_index, k_flag_zone);
    ASSERT_GT(map.spawn_zones.size(), k_linked_spawn);
    EXPECT_EQ(map.spawn_zones[k_linked_spawn].zone_index, k_flag_zone);
}

TEST(MapFlagZonesBake, SeveralSpawnZonesMayLinkOneFlagZone) {
    ManifestSpec spec = sideBaseSpec();
    addSpawn(&spec, 0, k_flag_zone);
    EXPECT_EQ(bakeErrorOf(spec), "");
}

TEST(MapFlagZonesBake, ACaptureZoneNeedsNoneOfAFlagZonesParts) {
    ManifestSpec spec = flatSpec();
    addZone(&spec, "centre", MapZoneKind::k_capture, /*owner=*/1);
    addSpawn(&spec, 2, 0);
    EXPECT_EQ(bakeErrorOf(spec), "");
}

TEST(MapFlagZonesBake, AnObjectiveLinkOutsideTheDeclaredZonesFails) {
    for (std::int32_t const zone : {2, 5, -2}) {  // two zones: 2 is the first index outside
        ManifestSpec spec = sideBaseSpec();
        spec.objectives[k_linked_stand].zone_index = zone;
        expectBakeError(spec, "bake: objective 2 links zone " + std::to_string(zone) +
                                  ", but the map declares 2 zones");
    }
}

TEST(MapFlagZonesBake, AnObjectiveLinkOnAMapWithoutZonesFails) {
    ManifestSpec spec = twoFlagSpec();
    addStand(&spec, 0, 0);
    expectBakeError(spec, "bake: objective 2 links zone 0, but the map declares 0 zones");
}

TEST(MapFlagZonesBake, AnObjectiveLinkedToAZoneOfAnotherKindFails) {
    for (MapZoneKind const kind : {MapZoneKind::k_capture, MapZoneKind::k_course}) {
        ManifestSpec spec = sideBaseSpec();
        spec.zones[0].kind = kind;
        addStand(&spec, 0, 0);
        expectBakeError(spec, "bake: objective 3 links zone 0, which is not of kind flag");
    }
}

TEST(MapFlagZonesBake, ALinkedStandOfANumberedTeamFails) {
    ManifestSpec spec = sideBaseSpec();
    spec.objectives[k_linked_stand].team_id = 1;
    expectBakeError(spec, "bake: objective 2 links a zone, so its team must be 0");
}

TEST(MapFlagZonesBake, ASpawnZoneOfANumberedTeamOnAFlagZoneFails) {
    ManifestSpec spec = sideBaseSpec();
    spec.spawn_zones[k_linked_spawn].team_id = 2;
    expectBakeError(spec, "bake: spawn_zone 3 links the flag zone 1, so its team must be 0");
}

TEST(MapFlagZonesBake, AnOwnedFlagZoneFails) {
    ManifestSpec spec = sideBaseSpec();
    spec.zones[k_flag_zone].owner_team = 1;
    expectBakeError(spec, "bake: zone 1 of kind flag must have owner 0");
}

TEST(MapFlagZonesBake, AFlagZoneWithoutTwoFlagFails) {
    ManifestSpec spec = sideBaseSpec();
    spec.flag_modes = {};
    expectBakeError(spec, "bake: zone 1 of kind flag needs modes two_flag");

    // one_flag alone, with the unlinked team-0 stand it needs, does not stand in for two_flag.
    addStand(&spec, 0, k_objective_unlinked);
    spec.flag_modes = {.one_flag = true, .two_flag = false};
    expectBakeError(spec, "bake: zone 1 of kind flag needs modes two_flag");
}

TEST(MapFlagZonesBake, AFlagZoneWithoutALinkedStandFails) {
    ManifestSpec spec = sideBaseSpec();
    unlinkStand(&spec);
    expectBakeError(spec, "bake: zone 1 of kind flag needs exactly one linked flag stand, has 0");
}

TEST(MapFlagZonesBake, AFlagZoneWithTwoLinkedStandsFails) {
    ManifestSpec spec = sideBaseSpec();
    addStand(&spec, 0, k_flag_zone);
    expectBakeError(spec, "bake: zone 1 of kind flag needs exactly one linked flag stand, has 2");
}

TEST(MapFlagZonesBake, AFlagZoneWithoutALinkedSpawnZoneFails) {
    ManifestSpec spec = sideBaseSpec();
    unlinkSpawn(&spec);
    expectBakeError(spec, "bake: zone 1 of kind flag has no linked spawn zone");
}

TEST(MapFlagZonesBake, EachOfTwoFlagZonesNeedsItsOwnStandAndSpawnZone) {
    ManifestSpec spec = sideBaseSpec();
    addZone(&spec, "other side", MapZoneKind::k_flag);
    expectBakeError(spec, "bake: zone 2 of kind flag needs exactly one linked flag stand, has 0");
    addStand(&spec, 0, 2);
    expectBakeError(spec, "bake: zone 2 of kind flag has no linked spawn zone");
    addSpawn(&spec, 0, 2);
    EXPECT_EQ(bakeErrorOf(spec), "");
}

TEST(MapFlagZonesBake, ALinkedStandDoesNotServeOneFlag) {
    ManifestSpec spec = sideBaseSpec();
    spec.flag_modes.one_flag = true;
    expectBakeError(spec, "bake: modes one_flag needs a team-0 flag stand");

    addStand(&spec, 0, k_objective_unlinked);
    EXPECT_EQ(bakeErrorOf(spec), "");
}

// --- bakeMap: the zones' number and names ---

TEST(MapZonesBake, AsManyZonesAsAMatchEventCanNameBakeAndOneMoreFails) {
    ManifestSpec spec = flatSpec();
    for (std::size_t i = 0; i < k_max_map_zones; ++i) {
        addZone(&spec, "zone " + std::to_string(i), MapZoneKind::k_capture);
    }
    ASSERT_EQ(spec.zones.size(), 255u);
    EXPECT_EQ(bakeMap(spec, {flatImage()}).zones.size(), 255u);

    addZone(&spec, "one more", MapZoneKind::k_capture);
    expectBakeError(spec, "bake: the map declares 256 zones, more than 255");

    // The number comes before the checks of the single zones.
    spec.zones[0].name = std::string(k_max_zone_name_bytes + 1, 'n');
    expectBakeError(spec, "bake: the map declares 256 zones, more than 255");
}

TEST(MapZonesBake, AZoneNameOfTheMostBytesBakesAndOneByteMoreFails) {
    ManifestSpec spec = flatSpec();
    addZone(&spec, "a", MapZoneKind::k_capture);
    addZone(&spec, std::string(32, 'n'), MapZoneKind::k_capture);
    EXPECT_EQ(bakeMap(spec, {flatImage()}).zones.at(1).name, std::string(32, 'n'));

    spec.zones[1].name += 'n';
    expectBakeError(spec, "bake: zone 1 has a name longer than 32 bytes");
}

TEST(MapZonesBake, AZoneNamesLengthIsCountedInBytes) {
    ManifestSpec spec = flatSpec();
    std::string name;
    for (int i = 0; i < 17; ++i) name += "\xC3\xA9";  // 17 letters of two bytes each
    addZone(&spec, name, MapZoneKind::k_capture);
    expectBakeError(spec, "bake: zone 0 has a name longer than 32 bytes");
}

// --- bakeMap: mirrored spawn zones ---

TEST(MapFlagZonesBake, AMirroredSpawnZoneOnAFlagZoneFailsWhetherOrNotTheMapMirrors) {
    for (MirrorMode const mirror : {MirrorMode::k_none, MirrorMode::k_e, MirrorMode::k_ne}) {
        SCOPED_TRACE(static_cast<int>(mirror));
        ManifestSpec spec = sideBaseSpec();
        spec.mirror = mirror;
        EXPECT_EQ(bakeErrorOf(spec), "");
        // The copies of this one move the linked spawn zone in the baked list, not in the manifest.
        spec.zone_placements[k_linked_spawn - 1].mirror = true;
        EXPECT_EQ(bakeErrorOf(spec), "");
        spec.zone_placements[k_linked_spawn].mirror = true;
        expectBakeError(spec,
                        "bake: spawn_zone 3 links the flag zone 1, so it must not be mirrored");
    }
}

TEST(MapFlagZonesBake, AMirroredSpawnZoneOnACaptureZoneKeepsItsLinkInTheCopy) {
    ManifestSpec spec = sideBaseSpec();
    spec.mirror = MirrorMode::k_e;
    spec.spawn_zones[0].zone_index = 0;
    spec.zone_placements[0].mirror = true;
    GameMap const map = bakeMap(spec, {flatImage()});
    ASSERT_EQ(map.spawn_zones.size(), spec.spawn_zones.size() + 1);
    SpawnZone const& original = map.spawn_zones[0];
    SpawnZone const& copy = map.spawn_zones[1];
    EXPECT_EQ(original.zone_index, 0);
    EXPECT_EQ(copy.zone_index, 0);
    EXPECT_EQ(copy.team_id, original.team_id);
    EXPECT_DOUBLE_EQ(copy.footprint.center_x_mm, -original.footprint.center_x_mm);

    // A message counts in the baked list: the copy stands before the added spawn zone.
    addSpawn(&spec, 0, 9);
    expectBakeError(spec, "bake: spawn_zone 5 links zone 9, but the map declares 2 zones");
}

// --- bakeMap: every team needs a spawn zone beside the flag zone ---

// sideBaseSpec without its unbound spawn zone, which serves both teams.
ManifestSpec teamSpawnsOnlySpec() {
    ManifestSpec spec = sideBaseSpec();
    removeSpawn(&spec, 2);
    return spec;
}

TEST(MapFlagZonesBake, AFlagZoneMapWithoutASpawnZoneForATeamFails) {
    ASSERT_EQ(bakeErrorOf(teamSpawnsOnlySpec()), "");
    ManifestSpec without_1 = teamSpawnsOnlySpec();
    removeSpawn(&without_1, 0);
    expectBakeError(without_1,
                    "bake: a map with a flag zone needs a spawn zone for team 1 outside it");

    ManifestSpec without_2 = teamSpawnsOnlySpec();
    removeSpawn(&without_2, 1);
    expectBakeError(without_2,
                    "bake: a map with a flag zone needs a spawn zone for team 2 outside it");

    ManifestSpec without_both = without_1;
    removeSpawn(&without_both, 0);
    expectBakeError(without_both,
                    "bake: a map with a flag zone needs a spawn zone for team 1 outside it");
}

TEST(MapFlagZonesBake, OneUnboundSpawnZoneServesBothTeamsOfAFlagZoneMap) {
    ManifestSpec spec = sideBaseSpec();
    removeSpawn(&spec, 1);
    removeSpawn(&spec, 0);
    ASSERT_EQ(spec.spawn_zones.size(), 2u);
    ASSERT_EQ(spec.spawn_zones[0].team_id, 0);
    EXPECT_EQ(bakeErrorOf(spec), "");
}

// A spawn zone linked to a capture zone serves the team that owns that zone in the manifest.
TEST(MapFlagZonesBake, AnOwnedCaptureZonesSpawnZoneServesItsOwner) {
    ManifestSpec spec = teamSpawnsOnlySpec();
    spec.spawn_zones[0].team_id = 0;
    spec.spawn_zones[0].zone_index = 0;
    spec.zones[0].owner_team = 1;
    EXPECT_EQ(bakeErrorOf(spec), "");
    spec.zones[0].owner_team = 2;
    expectBakeError(spec, "bake: a map with a flag zone needs a spawn zone for team 1 outside it");
}

TEST(MapFlagZonesBake, WithoutAFlagZoneNoTeamNeedsASpawnZone) {
    ManifestSpec spec = twoFlagSpec();
    EXPECT_EQ(bakeErrorOf(spec), "");
    addSpawn(&spec, 2, k_spawn_zone_unlinked);
    EXPECT_EQ(bakeErrorOf(spec), "");
}

// --- bakeMap: which message wins when two failures hold ---

TEST(MapFlagZonesBakeOrder, TheZonesComeBeforeTheMirrorAndThatBeforeTheTeamsSpawnZones) {
    ManifestSpec spec = teamSpawnsOnlySpec();
    removeSpawn(&spec, 0);  // team 1 has none; the linked spawn zone is now the second
    spec.zone_placements[1].mirror = true;
    spec.zones[k_flag_zone].owner_team = 1;
    expectBakeError(spec, "bake: zone 1 of kind flag must have owner 0");
    spec.zones[k_flag_zone].owner_team = 0;
    expectBakeError(spec, "bake: spawn_zone 1 links the flag zone 1, so it must not be mirrored");
}

TEST(MapFlagZonesBakeOrder, AnObjectivesLinkRangeComesBeforeItsExtent) {
    ManifestSpec spec = sideBaseSpec();
    spec.objectives[k_linked_stand].zone_index = 2;
    spec.objectives[k_linked_stand].x_mm = 90000.0;
    expectBakeError(spec, "bake: objective 2 links zone 2, but the map declares 2 zones");
}

TEST(MapFlagZonesBakeOrder, AnObjectivesTeamRangeComesBeforeItsLinkRange) {
    ManifestSpec spec = sideBaseSpec();
    spec.objectives[k_linked_stand].zone_index = 2;
    spec.objectives[k_linked_stand].team_id = static_cast<std::uint8_t>(k_max_teams + 1);
    std::string const error = bakeErrorOf(spec);
    EXPECT_NE(error, "");
    EXPECT_EQ(error.find("links zone"), std::string::npos) << error;
}

TEST(MapFlagZonesBakeOrder, TheLinkRangeComesBeforeTheFlagZoneChecks) {
    ManifestSpec spec = sideBaseSpec();
    spec.objectives[k_linked_stand].zone_index = 2;  // also leaves the flag zone without a stand
    spec.zones[k_flag_zone].owner_team = 1;
    expectBakeError(spec, "bake: objective 2 links zone 2, but the map declares 2 zones");
}

TEST(MapFlagZonesBakeOrder, TheFlagModesComeBeforeTheFlagZones) {
    ManifestSpec one_flag = sideBaseSpec();
    one_flag.flag_modes.one_flag = true;
    one_flag.objectives[k_linked_stand].zone_index = 0;  // also a link to a capture zone
    expectBakeError(one_flag, "bake: modes one_flag needs a team-0 flag stand");

    ManifestSpec two_flag = sideBaseSpec();
    two_flag.objectives[1].team_id = 1;  // no team-2 stand left
    two_flag.zones[k_flag_zone].owner_team = 1;
    expectBakeError(two_flag, "bake: modes two_flag needs a team-1 and a team-2 flag stand");
}

TEST(MapFlagZonesBakeOrder, WithinAnObjectiveTheZonesKindComesBeforeTheTeam) {
    ManifestSpec spec = sideBaseSpec();
    addStand(&spec, 1, 0);
    expectBakeError(spec, "bake: objective 3 links zone 0, which is not of kind flag");
}

TEST(MapFlagZonesBakeOrder, ObjectivesAreCheckedOneAfterTheOther) {
    ManifestSpec spec = sideBaseSpec();
    spec.objectives[k_linked_stand].team_id = 1;  // objective 2 breaks the second rule
    addStand(&spec, 0, 0);                        // objective 3 the first
    expectBakeError(spec, "bake: objective 2 links a zone, so its team must be 0");
}

TEST(MapFlagZonesBakeOrder, ObjectivesComeBeforeSpawnZones) {
    ManifestSpec spec = sideBaseSpec();
    spec.objectives[k_linked_stand].team_id = 1;
    spec.spawn_zones[k_linked_spawn].team_id = 1;
    expectBakeError(spec, "bake: objective 2 links a zone, so its team must be 0");
}

TEST(MapFlagZonesBakeOrder, TheFirstBadSpawnZoneIsNamed) {
    ManifestSpec spec = sideBaseSpec();
    spec.spawn_zones[k_linked_spawn].team_id = 1;
    addSpawn(&spec, 2, k_flag_zone);
    expectBakeError(spec, "bake: spawn_zone 3 links the flag zone 1, so its team must be 0");
}

TEST(MapFlagZonesBakeOrder, SpawnZonesComeBeforeTheZonesThemselves) {
    ManifestSpec spec = sideBaseSpec();
    spec.spawn_zones[k_linked_spawn].team_id = 1;
    spec.zones[k_flag_zone].owner_team = 1;
    expectBakeError(spec, "bake: spawn_zone 3 links the flag zone 1, so its team must be 0");
}

TEST(MapFlagZonesBakeOrder, WithinAZoneTheOwnerComesFirstThenModesStandAndSpawnZone) {
    ManifestSpec spec = sideBaseSpec();
    unlinkStand(&spec);
    unlinkSpawn(&spec);
    spec.flag_modes = {};
    spec.zones[k_flag_zone].owner_team = 1;
    expectBakeError(spec, "bake: zone 1 of kind flag must have owner 0");

    spec.zones[k_flag_zone].owner_team = 0;
    expectBakeError(spec, "bake: zone 1 of kind flag needs modes two_flag");

    spec.flag_modes.two_flag = true;
    expectBakeError(spec, "bake: zone 1 of kind flag needs exactly one linked flag stand, has 0");

    spec.objectives[k_linked_stand].zone_index = k_flag_zone;
    expectBakeError(spec, "bake: zone 1 of kind flag has no linked spawn zone");
}

TEST(MapFlagZonesBakeOrder, FlagZonesAreCheckedOneAfterTheOther) {
    ManifestSpec spec = sideBaseSpec();
    unlinkSpawn(&spec);                                              // zone 1 breaks the last rule
    addZone(&spec, "other side", MapZoneKind::k_flag, /*owner=*/1);  // zone 2 the first
    expectBakeError(spec, "bake: zone 1 of kind flag has no linked spawn zone");
}

// --- round trips ---

// Expects zone kinds, owners and names, spawn-zone teams and links and every objective field of
// `actual` to equal `expected`'s; a ManifestSpec and a GameMap both carry the three lists.
template <typename Map>
void expectSameZonesAndObjectives(Map const& expected, Map const& actual) {
    ASSERT_EQ(actual.zones.size(), expected.zones.size());
    for (std::size_t i = 0; i < expected.zones.size(); ++i) {
        SCOPED_TRACE("zone " + std::to_string(i));
        EXPECT_EQ(actual.zones[i].kind, expected.zones[i].kind);
        EXPECT_EQ(actual.zones[i].owner_team, expected.zones[i].owner_team);
        EXPECT_EQ(actual.zones[i].name, expected.zones[i].name);
    }
    ASSERT_EQ(actual.spawn_zones.size(), expected.spawn_zones.size());
    for (std::size_t i = 0; i < expected.spawn_zones.size(); ++i) {
        SCOPED_TRACE("spawn zone " + std::to_string(i));
        EXPECT_EQ(actual.spawn_zones[i].team_id, expected.spawn_zones[i].team_id);
        EXPECT_EQ(actual.spawn_zones[i].zone_index, expected.spawn_zones[i].zone_index);
    }
    ASSERT_EQ(actual.objectives.size(), expected.objectives.size());
    for (std::size_t i = 0; i < expected.objectives.size(); ++i) {
        SCOPED_TRACE("objective " + std::to_string(i));
        EXPECT_EQ(actual.objectives[i].kind, expected.objectives[i].kind);
        EXPECT_EQ(actual.objectives[i].team_id, expected.objectives[i].team_id);
        EXPECT_DOUBLE_EQ(actual.objectives[i].x_mm, expected.objectives[i].x_mm);
        EXPECT_DOUBLE_EQ(actual.objectives[i].y_mm, expected.objectives[i].y_mm);
        EXPECT_DOUBLE_EQ(actual.objectives[i].z_mm, expected.objectives[i].z_mm);
        EXPECT_EQ(actual.objectives[i].zone_index, expected.objectives[i].zone_index);
    }
}

TEST(MapFlagZonesRoundTrip, ParseSerializeParseKeepsTheFlagZoneAndItsLinks) {
    ManifestSpec const first = parseManifest(manifestWith(R"(
        "modes": ["two_flag"],
        "zones": [{"shape": "circle", "center_mm": [4000, 0], "radius_mm": 2000, "kind": "flag",
                   "name": "side"}],
        "spawn_zones": [{"shape": "circle", "center_mm": [4000, 0], "radius_mm": 1000, "zone": 0}],
        "objectives": [
            {"kind": "flag_stand", "team": 1, "position_mm": [0, -6000, 0]},
            {"kind": "flag_stand", "team": 0, "position_mm": [4000, 0, 0], "zone": 0},
            {"kind": "flag_stand", "team": 2, "position_mm": [0, 6000, 0]}])"));
    ManifestSpec const second = parseManifest(serializeManifest(first));
    ASSERT_EQ(second.zones.size(), 1u);
    EXPECT_EQ(second.zones[0].kind, MapZoneKind::k_flag);
    expectSameZonesAndObjectives(first, second);
}

TEST(MapFlagZonesRoundTrip, OnlyALinkedObjectiveWritesAZoneKey) {
    ManifestSpec spec = twoFlagSpec();
    EXPECT_EQ(serializeManifest(spec).find("\"zone\""), std::string::npos);

    addZone(&spec, "side", MapZoneKind::k_flag);
    addStand(&spec, 0, 0);
    std::string const json = serializeManifest(spec);
    std::size_t const first = json.find("\"zone\"");
    ASSERT_NE(first, std::string::npos);
    EXPECT_EQ(json.find("\"zone\"", first + 1), std::string::npos);
}

TEST(MapFlagZonesRoundTrip, BakeSaveLoadExportAndRecompileKeepTheFlagZoneAndItsLinks) {
    GameMap const baked = bakeMap(sideBaseSpec(), {flatImage()});
    std::string const dir = tempDir() + "/flag_zone_round_trip";
    std::filesystem::create_directories(dir);

    saveMap(baked, dir + "/baked.map.ubd");
    GameMap const loaded = loadMap(dir + "/baked.map.ubd");
    {
        SCOPED_TRACE("loaded");
        expectSameZonesAndObjectives(baked, loaded);
    }

    exportMap(loaded, dir, "side");
    GameMap const recompiled = compileMap(dir + "/side.json");
    {
        SCOPED_TRACE("recompiled");
        expectSameZonesAndObjectives(baked, recompiled);
        EXPECT_EQ(recompiled.flag_modes, baked.flag_modes);
    }
}

}  // namespace
}  // namespace unbound
