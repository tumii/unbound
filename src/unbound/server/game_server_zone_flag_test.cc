/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameServer and the zones' flags, from game_server.hpp's Doxygen: which mode changes put them into
// play, and the zone owners that follow them. Then the smoke on the baked maps/ubdev_side_base:
// each team brings the side base's flag home and gets the zone and its spawn area, the match
// events name the team that owned it, and both feeds name the side base with each team's tone.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/session_derivations.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr int k_tick_budget = 2'000;
constexpr std::uint64_t k_red = 1;   // team 1
constexpr std::uint64_t k_blue = 2;  // team 2

// The zones of zonesMap(): two flag zones and a capture zone authored for team 2.
constexpr std::size_t k_zone_a = 0;
constexpr std::size_t k_zone_b = 1;
constexpr std::size_t k_capture_zone = 2;

MapObjective standAt(std::uint8_t team, double x_mm, double y_mm, std::int32_t zone_index) {
    return MapObjective{.kind = ObjectiveKind::k_flag_stand,
                        .team_id = team,
                        .x_mm = x_mm,
                        .y_mm = y_mm,
                        .z_mm = 0.0,
                        .zone_index = zone_index};
}

// makeFlatMap with a stand per team and one per flag zone, far enough apart that nobody touches two
// flags at once.
GameMap zonesMap() {
    GameMap map = makeFlatMap();
    map.zones.resize(3);
    map.zones[k_zone_a].kind = MapZoneKind::k_flag;
    map.zones[k_zone_b].kind = MapZoneKind::k_flag;
    map.zones[k_capture_zone].kind = MapZoneKind::k_capture;
    map.zones[k_capture_zone].owner_team = 2;
    map.objectives = {standAt(1, -20'000.0, 0.0, k_objective_unlinked),
                      standAt(0, 0.0, 20'000.0, static_cast<std::int32_t>(k_zone_b)),
                      standAt(0, 0.0, -20'000.0, static_cast<std::int32_t>(k_zone_a)),
                      standAt(2, 20'000.0, 0.0, k_objective_unlinked)};
    return map;
}

// An agent of `team` with its feet on that team's stand of `map`.
PlayerState agentAtItsStand(GameMap const& map, std::uint64_t id, std::uint8_t team) {
    PlayerState p = makeAgent(0.0, 0.0, id);
    p.spawn.team_id = team;
    for (MapObjective const& o : flagStandObjectives(map)) {
        if (o.team_id != team) continue;
        p.live.body.position = Vec3Point<ExactLength>{
            std::llround(o.x_mm) * mm, std::llround(o.y_mm) * mm, std::llround(o.z_mm) * mm};
        p.live.body.prev_position = p.live.body.position;
    }
    return p;
}

// k_red and k_blue, each at its own team's stand.
WorldState twoCappers(GameMap const& map) {
    WorldState w;
    w.agents = {agentAtItsStand(map, k_red, 1), agentAtItsStand(map, k_blue, 2)};
    return w;
}

ModeRules ctfRules(std::uint32_t warmup_s) {
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = warmup_s;
    rules.time_limit_s = 0;
    return rules;
}

std::size_t zoneFlagCount(GameServer const& server) {
    return static_cast<std::size_t>(std::ranges::count_if(server.state().flags, isZoneFlag));
}

bool anyFlagCarrier(WorldState const& w) {
    return std::ranges::any_of(
        w.agents, [](PlayerState const& a) { return a.live.arm.item == ArmItem::k_flag; });
}

bool allHome(WorldState const& w) {
    return std::ranges::all_of(
        w.flags, [](FlagState const& f) { return f.live.phase == FlagPhase::k_home; });
}

bool goLive(GameServer& server) {
    for (int t = 0; t < k_tick_budget && server.match().phase != MatchPhase::k_live; ++t) {
        server.tick();
    }
    return server.match().phase == MatchPhase::k_live;
}

// --- mode changes -------------------------------------------------------------------------

TEST(GameServerZoneFlagTest, RoamToCtfReseedsAMapWithLinkedStandsAndFreesACarrier) {
    GameMap const map = zonesMap();
    GameServer server(map, twoCappers(map), 64);
    server.setModeRules(rulesFor(ModeKind::k_roam));
    ASSERT_EQ(zoneFlagCount(server), 0u);
    ASSERT_TRUE(server.stageFlagCarry(1, k_blue));
    ASSERT_TRUE(anyFlagCarrier(server.state()));

    server.setModeRules(ctfRules(30));

    EXPECT_EQ(server.state().flags.size(), 4u);
    EXPECT_EQ(zoneFlagCount(server), 2u);
    EXPECT_TRUE(allHome(server.state()));
    EXPECT_FALSE(anyFlagCarrier(server.state()));
}

// A ctf server in warmup in which team 1 has captured the zone of the first linked stand.
GameServer capturedByRed() {
    GameMap const map = zonesMap();
    GameServer server(map, twoCappers(map), 64);
    server.setModeRules(ctfRules(30));
    EXPECT_TRUE(server.stageFlagCarry(0, k_red));
    server.tick();
    EXPECT_EQ(server.match().phase, MatchPhase::k_warmup);
    EXPECT_EQ(server.zoneOwners().at(k_zone_b), 1);
    return server;
}

TEST(GameServerZoneFlagTest, CtfToRoamRemovesTheZoneFlagsAndLeavesTheAuthoredOwners) {
    GameServer server = capturedByRed();

    server.setModeRules(rulesFor(ModeKind::k_roam));

    EXPECT_EQ(zoneFlagCount(server), 0u);
    EXPECT_EQ(server.state().flags.size(), 2u) << "the team flags stay";
    for (int t = 0; t < 5; ++t) {
        EXPECT_EQ(server.zoneOwners(), (std::vector<std::uint8_t>{0, 0, 2})) << t;
        server.tick();
    }
}

TEST(GameServerZoneFlagTest, CtfToCtfKeepsTheOwnedFlagWhichGivesItsZoneBackOnTheNextTick) {
    GameServer server = capturedByRed();

    server.setModeRules(ctfRules(30));

    EXPECT_EQ(server.zoneOwners().at(k_zone_b), 0) << "authored until the flags are read again";
    server.tick();
    EXPECT_EQ(server.zoneOwners().at(k_zone_b), 1);
}

// --- owners -------------------------------------------------------------------------------

TEST(GameServerZoneFlagTest, TwoZoneCapturesInOneTickGiveEachZoneToItsOwnCapturer) {
    GameMap const map = zonesMap();
    GameServer server(map, twoCappers(map), 64);
    server.setModeRules(ctfRules(30));
    // The first home zone flag goes to the first call, so red carries zone B's and blue zone A's.
    ASSERT_TRUE(server.stageFlagCarry(0, k_red));
    ASSERT_TRUE(server.stageFlagCarry(0, k_blue));
    auto const scores = server.teamScores();

    server.tick();

    ASSERT_TRUE(allHome(server.state())) << "test setup: both captured";
    EXPECT_EQ(server.zoneOwners(), (std::vector<std::uint8_t>{2, 1, 2}));
    EXPECT_EQ(server.teamScores(), scores);
}

TEST(GameServerZoneFlagTest, SetZoneOwnersLastsOnlyForZonesWithoutASeededFlag) {
    GameMap const map = zonesMap();
    GameServer server(map, twoCappers(map), 64);
    server.setModeRules(ctfRules(30));
    std::vector<std::uint8_t> const staged{1, 2, 1};
    ASSERT_TRUE(server.setZoneOwners(staged));
    EXPECT_EQ(server.zoneOwners(), staged);
    server.tick();
    EXPECT_EQ(server.zoneOwners(), (std::vector<std::uint8_t>{0, 0, 1}));
}

// --- ubdev_side_base ----------------------------------------------------------------------

GameMap const& sideBaseMap() {
    static GameMap const k_map = loadMap("maps/ubdev_side_base.map.ubd");
    return k_map;
}

TEST(SideBaseZoneFlagTest, CtfAddsTheSideBasesFlagToTheTeamFlagsOfRoamAndTdmHasNone) {
    GameServer server(sideBaseMap(), WorldState{}, 64);
    server.setModeRules(rulesFor(ModeKind::k_ctf));
    EXPECT_EQ(server.state().flags.size(), 3u);
    EXPECT_EQ(zoneFlagCount(server), 1u);
    server.setModeRules(rulesFor(ModeKind::k_roam));
    EXPECT_EQ(server.state().flags.size(), 2u);
    EXPECT_EQ(zoneFlagCount(server), 0u);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    EXPECT_TRUE(server.state().flags.empty());
}

// Why `team` may not spawn at the anchor of the spawn zone linked to zone 0, by the server's
// owners.
SpawnPickRefusal sideBaseRefusal(GameServer const& server, std::uint8_t team) {
    GameMap const& map = sideBaseMap();
    auto const linked =
        std::ranges::find_if(map.spawn_zones, [](SpawnZone const& z) { return z.zone_index == 0; });
    if (linked == map.spawn_zones.end()) {
        ADD_FAILURE() << "test setup: no spawn zone is linked to zone 0";
        return SpawnPickRefusal::k_none;
    }
    RegionPoint const anchor = planShapeAnchorMm(linked->footprint, map.region_points);
    return spawnPickRefusal(map, team, server.zoneOwners(), anchor.x_mm, anchor.y_mm, {}, 0.0);
}

void expectNoScoreAndNoCapture(GameServer const& server) {
    for (std::int64_t const score : server.teamScores()) EXPECT_EQ(score, 0);
    for (auto const& [id, row] : server.stats()) {
        EXPECT_EQ(row.captures, 0) << id;
        EXPECT_EQ(row.returns, 0) << id;
    }
    EXPECT_TRUE(server.matchStats().match.rows.empty());
    EXPECT_TRUE(server.flagDenials().empty());
}

TEST(SideBaseZoneFlagTest, SmokeEachTeamCapturesTheSideBaseAndItsSpawnAreaFollows) {
    GameServer server(sideBaseMap(), twoCappers(sideBaseMap()), 64);
    server.setConstraint(freeHeading());  // the stands do not share one 2D slice
    server.setModeRules(ctfRules(0));
    ASSERT_TRUE(goLive(server));
    EXPECT_EQ(server.zoneOwners().at(0), 0);
    EXPECT_EQ(sideBaseRefusal(server, 1), SpawnPickRefusal::k_outside_zone);
    EXPECT_EQ(sideBaseRefusal(server, 2), SpawnPickRefusal::k_outside_zone);

    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        SCOPED_TRACE(int{team});
        ASSERT_TRUE(server.stageFlagCarry(0, team == 1 ? k_red : k_blue));
        server.tick();
        EXPECT_EQ(server.zoneOwners().at(0), team);
        EXPECT_EQ(sideBaseRefusal(server, team), SpawnPickRefusal::k_none);
        EXPECT_EQ(sideBaseRefusal(server, team == 1 ? 2 : 1), SpawnPickRefusal::k_outside_zone);
        expectNoScoreAndNoCapture(server);
    }
}

// The event of `kind` in the last tick's announcements.
std::optional<MatchEventData> announced(GameServer const& server, MatchEventKind kind) {
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == kind) return e;
    }
    return std::nullopt;
}

// Puts k_blue on the side base's stand and ticks until it takes the flag: that tick's event, or
// nullopt when it never does.
std::optional<MatchEventData> tickUntilBlueGrabsTheSideBase(GameServer& server) {
    auto const flag = std::ranges::find_if(server.state().flags, isZoneFlag);
    if (flag == server.state().flags.end()) return std::nullopt;
    PlayerState grabber = makeAgent(0.0, 0.0, k_blue);
    grabber.spawn.team_id = 2;
    grabber.live.body.position = flag->spawn.stand;
    grabber.live.body.prev_position = grabber.live.body.position;
    if (!server.resetAgent(k_blue, grabber)) return std::nullopt;
    for (int t = 0; t < 10; ++t) {
        server.tick();
        if (auto const grab = announced(server, MatchEventKind::k_flag_taken)) return grab;
    }
    return std::nullopt;
}

TEST(SideBaseZoneFlagTest, SmokeTheSideBasesEventsNameTheTeamThatOwnedIt) {
    GameServer server(sideBaseMap(), twoCappers(sideBaseMap()), 64);
    server.setConstraint(freeHeading());  // the stands do not share one 2D slice
    server.setModeRules(ctfRules(0));
    ASSERT_TRUE(goLive(server));

    ASSERT_TRUE(server.stageFlagCarry(0, k_red));
    server.tick();
    std::optional<MatchEventData> const first = announced(server, MatchEventKind::k_flag_captured);
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->subject_agent, k_red);
    EXPECT_EQ(first->winner_team, 0) << "the zone was neutral";
    EXPECT_EQ(first->zone_index, 0);

    std::optional<MatchEventData> const grab = tickUntilBlueGrabsTheSideBase(server);
    ASSERT_TRUE(grab.has_value()) << "blue never grabbed the side base's flag";
    EXPECT_EQ(grab->subject_agent, k_blue);
    EXPECT_EQ(grab->detail, 0) << "from its stand";
    EXPECT_EQ(grab->winner_team, 1) << "red owns the zone";
    EXPECT_EQ(grab->zone_index, 0);
}

// What a viewer on `viewer_team` reads in both feeds about the last tick's flag event.
struct FeedLines {
    HudAnnouncement log;
    HudAnnouncement announced;
};

std::string textOf(HudAnnouncement const& line) {
    std::string text;
    for (HudTextSegment const& segment : line.segments) text += segment.text;
    return text;
}

// The last tick's events through both feeds, with the map's zones and the server's stats and teams.
FeedLines feedLines(GameServer const& server, std::uint8_t viewer_team) {
    std::vector<MatchEventTag> events;
    for (MatchEventData const& e : server.matchEvents()) events.push_back(MatchEventTag{e, 0});
    std::vector<PlayerScore> stats;
    for (auto const& [id, row] : server.stats()) {
        stats.push_back(PlayerScore{.agent_id = id, .team_id = server.teamOf(id)});
    }
    std::vector<MapZone> const& zones = sideBaseMap().zones;
    std::vector<HudAnnouncement> const log =
        ui::eventLogFrom(events, {}, {}, {}, stats, /*viewer_agent=*/99, viewer_team,
                         render::SpeedUnit::k_kmh, /*now_ns=*/0, ColorPalette{}, zones);
    std::vector<HudAnnouncement> const announced = ui::announcementsFrom(
        events, {}, {}, {}, viewer_team, /*now_ns=*/0, ColorPalette{}, stats, zones);
    EXPECT_EQ(log.size(), 1u);
    EXPECT_EQ(announced.size(), 1u);
    return FeedLines{log.empty() ? HudAnnouncement{} : log[0],
                     announced.empty() ? HudAnnouncement{} : announced[0]};
}

void expectTones(GameServer const& server, AnnouncementTone team_1, AnnouncementTone team_2) {
    struct Case {
        std::uint8_t viewer;
        AnnouncementTone tone;
    };
    for (Case const& c :
         {Case{1, team_1}, Case{2, team_2}, Case{k_spectator_team, AnnouncementTone::k_neutral}}) {
        FeedLines const lines = feedLines(server, c.viewer);
        EXPECT_EQ(lines.log.tone, c.tone) << "log, viewer team " << int{c.viewer};
        EXPECT_EQ(lines.announced.tone, c.tone) << "announcement, viewer team " << int{c.viewer};
    }
}

// Whether `line` has a segment `text` in team 1's flag colour.
bool inTeam1sColour(HudAnnouncement const& line, std::string const& text) {
    Color const want = paletteTeam(ColorPalette{}, 1).effect;
    return std::ranges::any_of(line.segments, [&](HudTextSegment const& s) {
        return s.text == text && s.color.has_value() && s.color->r == want.r &&
               s.color->g == want.g && s.color->b == want.b;
    });
}

TEST(SideBaseZoneFlagTest, SmokeBothFeedsNameTheSideBaseAndToneItForEachTeam) {
    GameServer server(sideBaseMap(), twoCappers(sideBaseMap()), 64);
    server.setConstraint(freeHeading());  // the stands do not share one 2D slice
    server.setModeRules(ctfRules(0));
    ASSERT_TRUE(goLive(server));

    ASSERT_TRUE(server.stageFlagCarry(0, k_red));
    server.tick();
    ASSERT_TRUE(announced(server, MatchEventKind::k_flag_captured).has_value());
    FeedLines const captured = feedLines(server, 1);
    EXPECT_EQ(textOf(captured.log), "agent 1 captured [SIDE BASE FLAG]");
    EXPECT_EQ(textOf(captured.announced), "the side base flag was captured by agent 1");
    expectTones(server, AnnouncementTone::k_good, AnnouncementTone::k_bad);

    ASSERT_TRUE(tickUntilBlueGrabsTheSideBase(server).has_value());
    FeedLines const grabbed = feedLines(server, 1);
    EXPECT_TRUE(textOf(grabbed.log).ends_with("agent 2 grabbed [SIDE BASE FLAG]"))
        << textOf(grabbed.log);
    EXPECT_EQ(textOf(grabbed.announced), "the side base flag was taken by agent 2");
    EXPECT_TRUE(inTeam1sColour(grabbed.log, "[SIDE BASE FLAG]"));
    EXPECT_TRUE(inTeam1sColour(grabbed.announced, "side base flag"));
    expectTones(server, AnnouncementTone::k_bad, AnnouncementTone::k_good);
}

TEST(SideBaseZoneFlagTest, SmokeAZoneCapturedInWarmupIsNeutralOnTheTickTheMatchGoesLive) {
    GameServer server(sideBaseMap(), twoCappers(sideBaseMap()), 64);
    server.setConstraint(freeHeading());  // the stands do not share one 2D slice
    server.setModeRules(ctfRules(1));
    ASSERT_TRUE(server.stageFlagCarry(0, k_red));
    server.tick();
    ASSERT_EQ(server.match().phase, MatchPhase::k_warmup);

    for (int t = 0; t < k_tick_budget && server.match().phase == MatchPhase::k_warmup; ++t) {
        ASSERT_EQ(server.zoneOwners().at(0), 1) << "warmup tick " << t;
        server.tick();
    }

    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(server.zoneOwners().at(0), 0);
    EXPECT_EQ(sideBaseRefusal(server, 1), SpawnPickRefusal::k_outside_zone);
    ASSERT_EQ(zoneFlagCount(server), 1u);
    for (FlagState const& f : server.state().flags) {
        EXPECT_EQ(f.live.phase, FlagPhase::k_home);
        EXPECT_EQ(f.live.owner_team, 0);
    }
    expectNoScoreAndNoCapture(server);
}

}  // namespace
}  // namespace unbound
