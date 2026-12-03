/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The routes tab's JSON and rollout (route_view.hpp): the file name rule, the listing, the stands,
// the view rollout on a two-stand flat map and the rollout JSON.

#include "src/unbound/serve/route_view.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_file.hpp"
#include "src/unbound/route/route_follow.hpp"
#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound::serve {
namespace {

using route::Route;

constexpr double k_stand_x_mm = 40000.0;
constexpr double k_zone_x_mm = 60000.0;

// A 240 m flat floor at z 0 with team 1's stand at (-40 m, 0, 0) and team 2's at (+40 m, 0,
// `enemy_z_mm`), and a 10 m spawn circle per team 20 m behind its stand; region index built.
GameMap twoStandFlatMap(double enemy_z_mm = 0.0) {
    GameMap map = flatGroundMap(60);
    map.objectives.push_back(
        {.kind = ObjectiveKind::k_flag_stand, .team_id = 1, .x_mm = -k_stand_x_mm});
    map.objectives.push_back({.kind = ObjectiveKind::k_flag_stand,
                              .team_id = 2,
                              .x_mm = k_stand_x_mm,
                              .z_mm = enemy_z_mm});
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        SpawnZone zone;
        zone.footprint.shape = RegionShape::k_circle;
        zone.footprint.center_x_mm = team == 1 ? -k_zone_x_mm : k_zone_x_mm;
        zone.footprint.radius_mm = 10000.0;
        zone.team_id = team;
        map.spawn_zones.push_back(zone);
    }
    map.flag_modes.two_flag = true;
    buildRegionIndex(&map);
    return map;
}

// A team-1 route with no waypoints spawning at (x, 0).
Route directRoute(std::int64_t spawn_x_mm) {
    Route r;
    r.map_name = "flat2";
    r.team = 1;
    r.spawn_x_mm = spawn_x_mm;
    r.policies = {route::LegPolicy{}, route::LegPolicy{}};
    return r;
}

std::string stripSpaces(std::string text) {
    std::erase_if(text, [](char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; });
    return text;
}

std::string tempDir(char const* name) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    std::string const dir = std::string(tmp != nullptr ? tmp : "/tmp") + "/" + name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);
    return dir;
}

void writeText(std::string const& path, std::string const& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}

// --- isRouteFileName ---

TEST(IsRouteFileName, AcceptsANonEmptyStemWithTheJsonSuffix) {
    EXPECT_TRUE(isRouteFileName("a.json"));
    EXPECT_TRUE(isRouteFileName("katabatic_ta.json"));
}

TEST(IsRouteFileName, RejectsEmptyStemsOtherSuffixesSeparatorsAndDotDot) {
    for (char const* name :
         {"", ".json", "a.jso", "a/b.json", "a\\b.json", "..x.json", "a.json.txt"}) {
        EXPECT_FALSE(isRouteFileName(name)) << name;
    }
}

// --- routeListingJson ---

TEST(RouteListingJson, AMissingAndAnEmptyDirListNothing) {
    std::string const empty = tempDir("route_view_listing_empty");
    for (std::string const& dir : {empty, empty + "/missing"}) {
        std::string const json = stripSpaces(routeListingJson(dir));
        EXPECT_NE(json.find(R"("ok":true)"), std::string::npos) << json;
        EXPECT_NE(json.find(R"("routes":[])"), std::string::npos) << json;
    }
}

route::RouteScore scoreOf(std::int32_t tier, std::int32_t grab, std::int32_t capture,
                          route::RouteEnd end) {
    route::RouteScore s;
    s.tier = tier;
    s.grab_tick = grab;
    s.capture_tick = capture;
    s.end = end;
    return s;
}

void writeRoute(std::string const& dir, std::string const& file, std::string const& map,
                std::optional<route::RouteScore> const& score, std::size_t waypoints = 0) {
    Route r = directRoute(-60000);
    r.map_name = map;
    for (std::size_t i = 0; i < waypoints; ++i) {
        r.approach.push_back({.x_mm = 1000, .y_mm = 2000});
        r.ret.push_back({.x_mm = -1000, .y_mm = -2000});
        r.policies.push_back(route::LegPolicy{});
        r.policies.push_back(route::LegPolicy{});
    }
    route::RouteStands const stands{{-40000, 0, 0}, {40000, 0, 0}};
    writeText(dir + "/" + file, route::routeToJson(r, stands, score));
}

TEST(RouteListingJson, OnlyJsonFilesAreListedAndBadOnesComeAfterOkOnes) {
    std::string const dir = tempDir("route_view_listing_mixed");
    // "0bad" sorts before every ok name, so a purely name-ordered listing would put it first.
    writeText(dir + "/0bad.json", "{ not json");
    writeRoute(dir, "z.json", "m", std::nullopt);
    writeText(dir + "/notes.txt", "hello");
    std::filesystem::create_directories(dir + "/sub.json");
    std::string const json = stripSpaces(routeListingJson(dir));
    std::size_t const ok_at = json.find(R"("file":"z.json")");
    std::size_t const bad_at = json.find(R"("file":"0bad.json")");
    ASSERT_NE(ok_at, std::string::npos) << json;
    ASSERT_NE(bad_at, std::string::npos) << json;
    EXPECT_LT(ok_at, bad_at) << json;
    EXPECT_NE(json.find(R"("ok":false)", bad_at), std::string::npos) << json;
    EXPECT_NE(json.find(R"("error":")", bad_at), std::string::npos) << json;
    EXPECT_EQ(json.find("notes.txt"), std::string::npos) << json;
    EXPECT_EQ(json.find("sub.json"), std::string::npos) << json;
}

TEST(RouteListingJson, OrdersByMapThenTierThenReturnThenFile) {
    std::string const dir = tempDir("route_view_listing_order");
    using route::RouteEnd;
    // Map "b" sorts after "a" whatever its tier.
    writeRoute(dir, "a_first.json", "b", scoreOf(5, 10, 20, RouteEnd::k_captured));
    writeRoute(dir, "slow.json", "a", scoreOf(5, 100, 400, RouteEnd::k_captured));
    writeRoute(dir, "fast.json", "a", scoreOf(5, 100, 200, RouteEnd::k_captured));
    writeRoute(dir, "fast2.json", "a", scoreOf(5, 300, 400, RouteEnd::k_captured));
    writeRoute(dir, "grabbed.json", "a", scoreOf(3, 100, -1, RouteEnd::k_timeout));
    writeRoute(dir, "aaa_noscore.json", "a", std::nullopt);
    std::string const json = stripSpaces(routeListingJson(dir));
    std::vector<std::string> const order = {"fast.json",    "fast2.json",       "slow.json",
                                            "grabbed.json", "aaa_noscore.json", "a_first.json"};
    std::size_t last = 0;
    for (std::string const& file : order) {
        std::size_t const at = json.find("\"file\":\"" + file + "\"");
        ASSERT_NE(at, std::string::npos) << file << ": " << json;
        EXPECT_GT(at, last) << file << " out of order: " << json;
        last = at;
    }
}

// The text of the listing entry for `file`: from its "file" key to the next "file" key.
std::string entryOf(std::string const& json, std::string const& file) {
    std::size_t const at = json.find("\"file\":\"" + file + "\"");
    if (at == std::string::npos) return {};
    std::size_t const next = json.find("\"file\":", at + 1);
    return json.substr(at, next == std::string::npos ? std::string::npos : next - at);
}

TEST(RouteListingJson, ScoreTicksBecomeMillisecondsAndReturnIsTheirDifference) {
    std::string const dir = tempDir("route_view_listing_score");
    writeRoute(dir, "cap.json", "a", scoreOf(5, 123, 223, route::RouteEnd::k_captured));
    writeRoute(dir, "grab.json", "a", scoreOf(3, 77, -1, route::RouteEnd::k_stalled));
    writeRoute(dir, "none.json", "a", scoreOf(1, -1, -1, route::RouteEnd::k_lost_body));
    std::string const json = stripSpaces(routeListingJson(dir));
    std::string const cap = entryOf(json, "cap.json");
    EXPECT_NE(cap.find(R"("tier":5)"), std::string::npos) << cap;
    EXPECT_NE(cap.find(R"("grab_ms":1230)"), std::string::npos) << cap;
    EXPECT_NE(cap.find(R"("capture_ms":2230)"), std::string::npos) << cap;
    EXPECT_NE(cap.find(R"("return_ms":1000)"), std::string::npos) << cap;
    EXPECT_NE(cap.find(R"("end":"captured")"), std::string::npos) << cap;
    std::string const grab = entryOf(json, "grab.json");
    EXPECT_NE(grab.find(R"("grab_ms":770)"), std::string::npos) << grab;
    EXPECT_NE(grab.find(R"("capture_ms":-1)"), std::string::npos) << grab;
    EXPECT_NE(grab.find(R"("return_ms":-1)"), std::string::npos) << grab;
    EXPECT_NE(grab.find(R"("end":"stalled")"), std::string::npos) << grab;
    std::string const none = entryOf(json, "none.json");
    EXPECT_NE(none.find(R"("grab_ms":-1)"), std::string::npos) << none;
    EXPECT_NE(none.find(R"("end":"lost_body")"), std::string::npos) << none;
}

TEST(RouteListingJson, AnEntryCarriesItsRouteFieldsAndLegsIsThePolicyCount) {
    std::string const dir = tempDir("route_view_listing_fields");
    writeRoute(dir, "two.json", "mapx", std::nullopt, 2);
    writeRoute(dir, "zero.json", "mapx", std::nullopt, 0);
    std::string const json = stripSpaces(routeListingJson(dir));
    std::string const two = entryOf(json, "two.json");
    EXPECT_NE(two.find(R"("ok":true)"), std::string::npos) << two;
    EXPECT_NE(two.find(R"("map":"mapx")"), std::string::npos) << two;
    EXPECT_NE(two.find(R"("team":1)"), std::string::npos) << two;
    EXPECT_NE(two.find(R"("suit":")"), std::string::npos) << two;
    EXPECT_NE(two.find(R"("spawn_mm":[-60000,0])"), std::string::npos) << two;
    EXPECT_NE(two.find(R"("approach_mm":[[1000,2000],[1000,2000]])"), std::string::npos) << two;
    EXPECT_NE(two.find(R"("return_mm":[[-1000,-2000],[-1000,-2000]])"), std::string::npos) << two;
    EXPECT_NE(two.find(R"("legs":6)"), std::string::npos) << two;
    EXPECT_NE(two.find(R"("score":null)"), std::string::npos) << two;
    std::string const zero = entryOf(json, "zero.json");
    EXPECT_NE(zero.find(R"("legs":2)"), std::string::npos) << zero;
    EXPECT_NE(zero.find(R"("approach_mm":[])"), std::string::npos) << zero;
}

// --- routeStandsJson ---

TEST(RouteStandsJson, ATwoStandMapGivesBothTeamsAtTheirRouteStands) {
    GameMap const map = twoStandFlatMap(1500.0);
    std::optional<route::RouteStands> const stands = route::routeStands(map, 1);
    ASSERT_TRUE(stands.has_value());
    auto const entry = [](int team, route::StandPoint const& p) {
        return "{\"team\":" + std::to_string(team) + ",\"x_mm\":" + std::to_string(p.x_mm) +
               ",\"y_mm\":" + std::to_string(p.y_mm) + ",\"z_mm\":" + std::to_string(p.z_mm) + "}";
    };
    EXPECT_EQ(stripSpaces(routeStandsJson(map)),
              "[" + entry(1, stands->own) + "," + entry(2, stands->enemy) + "]");
}

TEST(RouteStandsJson, AMapWithoutStandsGivesAnEmptyArray) {
    EXPECT_EQ(stripSpaces(routeStandsJson(flatGroundMap())), "[]");
}

// --- runRouteForView ---

GameMap const& flatMap() {
    static GameMap const* const k_map = new GameMap(twoStandFlatMap());
    return *k_map;
}

// Spawned 10 m short of the enemy stand: grabs it and runs home.
Route capturingRoute() { return directRoute(30000); }

struct HandLoop {
    std::int32_t grab_tick = -1;
    std::int32_t capture_tick = -1;
};

// The grab and capture run ticks, stepped by hand with startRouteRun / stepRouteRun.
HandLoop handLoop(GameMap const& map, Route const& r) {
    HandLoop out;
    route::RouteRun run = route::startRouteRun(map, r);
    while (route::routeRunner(run) != nullptr && run.run_ticks < route::k_max_rollout_ticks &&
           out.capture_tick < 0) {
        route::RouteStepResult const step = route::stepRouteRun(map, r, &run);
        for (FlagEvent const& e : step.events.flags) {
            if (e.agent != k_ego_agent_id) continue;
            if (e.kind == FlagEventKind::k_grabbed && out.grab_tick < 0) {
                out.grab_tick = run.run_ticks - 1;
            }
            if (e.kind == FlagEventKind::k_captured && out.capture_tick < 0) {
                out.capture_tick = run.run_ticks - 1;
            }
        }
    }
    return out;
}

void expectSampleSpacing(RouteViewRun const& run) {
    ASSERT_FALSE(run.samples.empty());
    EXPECT_EQ(run.samples.front().t_ms, 0);
    std::int64_t const step_ms = std::int64_t{k_route_sample_ticks} * 10;
    for (std::size_t i = 1; i < run.samples.size(); ++i) {
        std::int64_t const dt = run.samples[i].t_ms - run.samples[i - 1].t_ms;
        if (i + 1 < run.samples.size()) {
            EXPECT_EQ(dt, step_ms) << "sample " << i;
        } else {
            EXPECT_GT(dt, 0);
            EXPECT_LE(dt, step_ms);
        }
    }
}

TEST(RunRouteForView, ACapturingRouteEndsCapturedAfterItsTail) {
    RouteViewRun const run = runRouteForView(flatMap(), capturingRoute());
    ASSERT_EQ(run.end, RouteViewEnd::k_captured);
    ASSERT_GE(run.grab_tick, 0);
    ASSERT_GT(run.capture_tick, run.grab_tick);
    expectSampleSpacing(run);
    std::int64_t const last_ms = run.samples.back().t_ms;
    EXPECT_GE(last_ms, std::int64_t{run.capture_tick} * 10);
    // The run stopped when run_ticks - capture_tick - 1 == k_route_tail_ticks; the last sample is
    // the final state, or the last regular sample when that tick is a multiple of the spacing.
    std::int64_t const end_ms = (std::int64_t{run.capture_tick} + 1 + k_route_tail_ticks) * 10;
    EXPECT_LE(last_ms, end_ms);
    EXPECT_GT(last_ms, end_ms - (std::int64_t{k_route_sample_ticks} * 10) - 1);
    if (end_ms % (std::int64_t{k_route_sample_ticks} * 10) != 0) EXPECT_EQ(last_ms, end_ms);
}

TEST(RunRouteForView, FirstSampleIsTheSpawnedBodyNotCarrying) {
    Route const r = capturingRoute();
    RouteViewRun const run = runRouteForView(flatMap(), r);
    ASSERT_FALSE(run.samples.empty());
    route::RouteRun const start = route::startRouteRun(flatMap(), r);
    PlayerState const* body = route::routeRunner(start);
    ASSERT_NE(body, nullptr);
    RouteViewSample const& first = run.samples.front();
    EXPECT_EQ(first.x_mm, r.spawn_x_mm);
    EXPECT_EQ(first.y_mm, r.spawn_y_mm);
    EXPECT_GT(first.z_mm, 0);
    EXPECT_EQ(first.leg, 0);
    EXPECT_FALSE(first.carrying);
}

TEST(RunRouteForView, CarryingAndLegFollowTheGrab) {
    RouteViewRun const run = runRouteForView(flatMap(), capturingRoute());
    ASSERT_GE(run.grab_tick, 0);
    for (RouteViewSample const& s : run.samples) {
        // A sample before tick t shows the follower after tick t - 1.
        std::int64_t const tick = s.t_ms / 10;
        if (tick <= run.grab_tick) {
            EXPECT_FALSE(s.carrying) << s.t_ms;
            EXPECT_EQ(s.leg, 0) << s.t_ms;
        }
        if (tick > run.grab_tick + 1) {
            EXPECT_TRUE(s.carrying || tick > run.capture_tick + 1) << s.t_ms;
            EXPECT_EQ(s.leg, 1) << s.t_ms;
        }
    }
}

TEST(RunRouteForView, GrabAndCaptureTicksEqualAHandLoop) {
    Route const r = capturingRoute();
    RouteViewRun const run = runRouteForView(flatMap(), r);
    HandLoop const hand = handLoop(flatMap(), r);
    EXPECT_EQ(run.grab_tick, hand.grab_tick);
    EXPECT_EQ(run.capture_tick, hand.capture_tick);
}

TEST(RunRouteForView, HeightOverGroundOnTheFlatMapIsTheHeightWithinOneRayStep) {
    RouteViewRun const run = runRouteForView(flatMap(), capturingRoute());
    auto const step = static_cast<std::int64_t>(k_ground_ray_step_mm);
    bool airborne = false;
    for (RouteViewSample const& s : run.samples) {
        EXPECT_NE(s.agl_mm, -1) << s.t_ms;
        EXPECT_GE(s.agl_mm, 0) << s.t_ms;
        EXPECT_GT(s.agl_mm, s.z_mm - step) << s.t_ms;
        EXPECT_LE(s.agl_mm, std::max<std::int64_t>(s.z_mm, 0) + step) << s.t_ms;
        if (s.z_mm > 2 * step) airborne = true;
    }
    EXPECT_TRUE(airborne) << "the spawned body starts above the ground";
}

TEST(RunRouteForView, ARouteThatNeverGrabsTimesOutWithinTheRunCap) {
    // The enemy stand floats far out of a jet's reach.
    GameMap const map = twoStandFlatMap(5'000'000.0);
    RouteViewRun const run = runRouteForView(map, directRoute(-60000));
    EXPECT_EQ(run.end, RouteViewEnd::k_timeout);
    EXPECT_EQ(run.grab_tick, -1);
    EXPECT_EQ(run.capture_tick, -1);
    expectSampleSpacing(run);
    EXPECT_LE(run.samples.back().t_ms, std::int64_t{route::k_max_rollout_ticks} * 10);
}

TEST(RunRouteForView, IsDeterministic) {
    Route const r = capturingRoute();
    EXPECT_EQ(runRouteForView(flatMap(), r), runRouteForView(flatMap(), r));
}

// --- routeRolloutJson ---

TEST(RouteRolloutJson, CarriesTheKeysAndSevenWideSamplesInOrder) {
    RouteViewRun run;
    run.end = RouteViewEnd::k_captured;
    run.grab_tick = 12;
    run.capture_tick = 345;
    run.samples = {{0, 1, 2, 3, 4, 0, false}, {100, -5, 6, 7, -1, 1, true}};
    std::string const json = stripSpaces(routeRolloutJson("r.json", run));
    EXPECT_NE(json.find(R"("ok":true)"), std::string::npos) << json;
    EXPECT_NE(json.find(R"("file":"r.json")"), std::string::npos) << json;
    EXPECT_NE(json.find(R"("end":"captured")"), std::string::npos) << json;
    EXPECT_NE(json.find(R"("grab_ms":120)"), std::string::npos) << json;
    EXPECT_NE(json.find(R"("capture_ms":3450)"), std::string::npos) << json;
    EXPECT_NE(json.find(R"("samples":[[0,1,2,3,4,0,0],[100,-5,6,7,-1,1,1]])"), std::string::npos)
        << json;
}

TEST(RouteRolloutJson, AMissingGrabOrCaptureIsMinusOneAndEachEndHasItsName) {
    RouteViewRun run;
    run.end = RouteViewEnd::k_timeout;
    std::string json = stripSpaces(routeRolloutJson("t.json", run));
    EXPECT_NE(json.find(R"("grab_ms":-1)"), std::string::npos) << json;
    EXPECT_NE(json.find(R"("capture_ms":-1)"), std::string::npos) << json;
    EXPECT_NE(json.find(R"("end":"timeout")"), std::string::npos) << json;
    EXPECT_NE(json.find(R"("samples":[])"), std::string::npos) << json;
    run.end = RouteViewEnd::k_lost_body;
    json = stripSpaces(routeRolloutJson("t.json", run));
    EXPECT_NE(json.find(R"("end":"lost_body")"), std::string::npos) << json;
}

}  // namespace
}  // namespace unbound::serve
