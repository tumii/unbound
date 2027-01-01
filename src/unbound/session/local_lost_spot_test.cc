/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// runPhysicsThread and a spawn spot in a flag zone the ego's team does not own: the request for it,
// and what a tick that loses the zone takes from the ego (local_session.hpp, "Lost spot"). The zone
// changes hands through the game itself: the ego, and later a typed-in bot, spawns within reach of
// both the zone's flag and its own flag stand, grabs the one and brings it home to the other. Then
// what a duel replays of such a pick, and the zone's events after a rebuilt world. Last the smoke
// on the baked maps/ubdev_side_base.
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/session/local_session.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/tutorial/channels.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

using namespace std::chrono_literals;

constexpr NanosecondI64 k_long_hold = 60'000'000'000 * ns;  // longer than any test runs
constexpr NanosecondI64 k_no_hold = 0 * ns;
constexpr std::uint32_t k_endless_warmup_s = 600;
constexpr std::chrono::milliseconds k_patience = 10s;
// Long enough for a second line, refusal or body to show up if the thread made one.
constexpr std::chrono::milliseconds k_settle = 200ms;

// Everything lies on y = 0, the slice local play starts clamped to.
constexpr double k_home_x_mm = -4600.0;
// Still in team 1's area, in reach of the zone's flag and of team 1's stand.
constexpr double k_capture_x_mm = -650.0;
constexpr double k_spot_x_mm = 20'000.0;

constexpr std::size_t k_home_area = 0;
constexpr std::size_t k_flag_area = 2;

SpawnZone areaAt(double x_mm, double radius_mm, std::uint8_t team, std::int32_t zone_index) {
    SpawnZone z;
    z.footprint.shape = RegionShape::k_circle;
    z.footprint.center_x_mm = x_mm;
    z.footprint.radius_mm = radius_mm;
    z.team_id = team;
    z.zone_index = zone_index;
    return z;
}

MapObjective standAt(std::uint8_t team, double x_mm, std::int32_t zone_index) {
    return MapObjective{.kind = ObjectiveKind::k_flag_stand,
                        .team_id = team,
                        .x_mm = x_mm,
                        .y_mm = 0.0,
                        .z_mm = 0.0,
                        .zone_index = zone_index};
}

// The zone's flag at the origin between the teams' stands, team 2's spawn area in reach of the flag
// and its own stand only; the zone and its spawn area stand apart.
GameMap zoneMap() {
    GameMap map = makeFlatMap();
    MapZone zone;
    zone.kind = MapZoneKind::k_flag;
    zone.name = "side";
    zone.footprint = areaAt(k_spot_x_mm, 3000.0, 0, 0).footprint;
    map.zones = {zone};
    map.spawn_zones = {areaAt(k_home_x_mm, 4000.0, 1, k_spawn_zone_unlinked),
                       areaAt(650.0, 200.0, 2, k_spawn_zone_unlinked),
                       areaAt(k_spot_x_mm, 3000.0, 0, 0)};
    map.objectives = {standAt(1, -1300.0, k_objective_unlinked),
                      standAt(2, 1300.0, k_objective_unlinked), standAt(0, 0.0, 0)};
    return map;
}

bool inArea(GameMap const& map, std::size_t area, PlayerState const& body) {
    PlanShape const& s = map.spawn_zones.at(area).footprint;
    RegionPoint const at = planShapeAnchorMm(s, map.region_points);
    return std::hypot(static_cast<double>(toMillimeters(body.live.body.position.x)) - at.x_mm,
                      static_cast<double>(toMillimeters(body.live.body.position.y)) - at.y_mm) <=
           s.radius_mm;
}

ModeRules ctfRules(std::uint32_t warmup_s) {
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = warmup_s;
    rules.time_limit_s = 0;
    rules.suit_cap_thirds = {3, 3, 3};
    return rules;
}

struct LocalPlaySettings {
    ModeRules rules = ctfRules(k_endless_warmup_s);
    int simulated_ping_ms = 0;
    double respawn_delay_s = 0.3;
};

// How a request asks for its body.
struct Ask {
    NanosecondI64 hold = k_long_hold;
    bool hold_until_release = true;
    bool reserve_only = false;
    suit::SuitType suit = suit::SuitType::k_light;
};

// Local play on `map` without bots.
class LocalPlay {
   public:
    LocalPlay(GameMap given, LocalPlaySettings const& given_settings) : m_map(std::move(given)) {
        PlayerState const start = makeSpawnState(
            m_map, k_home_x_mm, 0.0, defaultLoadout(suit::SuitType::k_light), k_long_hold);
        m_thread = std::jthread(runPhysicsThread, &m_input, &m_view, &m_respawn, &m_identity,
                                &m_constraint, &m_team, &m_suicide, &m_chat, &m_sounds, &m_scenes,
                                &m_map, std::string("test"), start, Slice{}, PlayerIdentity{},
                                given_settings.rules, /*ctf_overtime_min=*/0,
                                given_settings.respawn_delay_s,
                                /*bots=*/0, /*bot_team=*/0, given_settings.simulated_ping_ms,
                                tutorial::TutorialChannels{}, nullptr, &m_release, nullptr, nullptr,
                                nullptr, nullptr, std::nullopt);
    }

    [[nodiscard]] GameMap const& map() const { return m_map; }
    [[nodiscard]] SessionView view() { return m_view.read(); }

    // Waits until the published view satisfies `done`.
    bool await(std::function<bool(SessionView const&)> const& done) {
        auto const deadline = std::chrono::steady_clock::now() + k_patience;
        while (!done(view())) {
            if (std::chrono::steady_clock::now() > deadline) return false;
            std::this_thread::sleep_for(2ms);
        }
        return true;
    }

    void askForTeam(std::uint8_t team) {
        m_team.publish(TeamRequest{++m_ids, team, /*spectate=*/false});
    }
    void joinTeam(std::uint8_t team) {
        askForTeam(team);
        ASSERT_TRUE(await([&](SessionView const& v) { return v.local.server_team == team; }))
            << "test setup";
    }
    void spectate() {
        m_team.publish(TeamRequest{++m_ids, 0, /*spectate=*/true});
        ASSERT_TRUE(await([](SessionView const& v) {
            return v.local.server_team == k_spectator_team;
        })) << "test setup";
    }
    void setFreeHeading() {
        m_constraint.publish(ConstraintRequest{++m_ids, MovementConstraint{std::nullopt}});
    }
    void say(std::string text) {
        m_chat.publish(ChatRequest{++m_ids, ChatScope::k_all, std::move(text)});
    }

    void ask(double x_mm, double y_mm, Ask const& how = {}) {
        RespawnRequest r;
        r.request_id = ++m_ids;
        r.loadout = defaultLoadout(how.suit);
        r.initial_state = makeSpawnState(m_map, x_mm, y_mm, r.loadout, how.hold);
        r.reserve_only = how.reserve_only;
        r.hold_until_release = how.hold_until_release;
        m_respawn.publish(r);
    }
    // ask, and the body it gives in `area`.
    void spawnIn(std::size_t area, double x_mm, Ask const& how = {}) {
        ask(x_mm, 0.0, how);
        ASSERT_TRUE(await([&](SessionView const& v) {
            return v.local.has_body && inArea(m_map, area, v.local.state) &&
                   (v.local.spawn_hold_left > 0 * ns) == (how.hold > 0 * ns);
        })) << "test setup: no body in area "
            << area;
    }

    void awaitOwner(std::uint8_t team) {
        ASSERT_TRUE(await([&](SessionView const& v) {
            return v.match.zone_owners.size() == 1 && v.match.zone_owners[0] == team;
        })) << "test setup: the zone never went to team "
            << int{team};
    }
    // The ego joins team 1 and takes the zone for it.
    void egoCaptures() {
        ASSERT_NO_FATAL_FAILURE(joinTeam(1));
        ask(k_capture_x_mm, 0.0, {.hold = k_no_hold, .hold_until_release = false});
        ASSERT_NO_FATAL_FAILURE(awaitOwner(1));
    }
    // A new bot takes the zone for team 2.
    void enemyCaptures() {
        say("/bot spawn 2 1 l");
        ASSERT_NO_FATAL_FAILURE(awaitOwner(2));
    }

    // The ego's `death`-th death, a suicide.
    void die(std::uint32_t death) {
        m_suicide.publish(SuicideRequest{++m_ids});
        ASSERT_TRUE(await([&](SessionView const& v) { return v.local_death.count == death; }))
            << "test setup: the ego did not die";
    }

    static std::ptrdiff_t countLines(SessionView const& v, std::string_view text) {
        return std::ranges::count_if(*v.chat,
                                     [&](ChatLineTag const& line) { return line.text == text; });
    }

    // In the end the ego was told `lines` times that its spot is lost and refused `refusals` times.
    void expectTold(std::ptrdiff_t lines, std::uint32_t refusals) {
        (void)await([&](SessionView const& v) {
            return countLines(v, k_spawn_spot_lost_line) == lines &&
                   v.local.respawn_refusals == refusals;
        });
        std::this_thread::sleep_for(k_settle);
        SessionView const v = view();
        EXPECT_EQ(countLines(v, k_spawn_spot_lost_line), lines);
        EXPECT_EQ(v.local.respawn_refusals, refusals);
    }
    void expectBodyIn(std::size_t area) {
        LocalPlayerView const local = view().local;
        ASSERT_TRUE(local.has_body);
        EXPECT_TRUE(inArea(m_map, area, local.state));
    }

   private:
    GameMap m_map;
    std::uint64_t m_ids = 0;
    LatchedInputBuffer m_input;
    SnapshotBuffer<SessionView> m_view;
    SnapshotBuffer<RespawnRequest> m_respawn;
    SnapshotBuffer<IdentityRequest> m_identity;
    SnapshotBuffer<ConstraintRequest> m_constraint;
    SnapshotBuffer<TeamRequest> m_team;
    SnapshotBuffer<SuicideRequest> m_suicide;
    SnapshotBuffer<ChatRequest> m_chat;
    SnapshotBuffer<SpawnReleaseRequest> m_release;
    SoundQueue m_sounds;
    SoundSceneQueue m_scenes;
    std::jthread m_thread;  // last: stopped and joined first
};

// The parameter is the simulated ping: without one the view shows the server, with one a client.
class LocalLostSpotTest : public ::testing::TestWithParam<int> {
   protected:
    static LocalPlaySettings settings(std::uint32_t warmup_s = k_endless_warmup_s) {
        return {.rules = ctfRules(warmup_s), .simulated_ping_ms = GetParam()};
    }
};

INSTANTIATE_TEST_SUITE_P(Ping, LocalLostSpotTest, ::testing::Values(0, 60),
                         [](auto const& param) { return "Ms" + std::to_string(param.param); });

// --- a request for a lost spot --------------------------------------------------------------

TEST_P(LocalLostSpotTest, ARequestInAZoneOfNobodyKeepsTheBodyAndForgetsTheEarlierRequest) {
    LocalPlay play(zoneMap(), settings());
    ASSERT_NO_FATAL_FAILURE(play.joinTeam(1));
    ASSERT_NO_FATAL_FAILURE(play.spawnIn(k_home_area, k_home_x_mm));

    play.ask(k_spot_x_mm, 0.0);
    play.expectTold(1, 1);
    play.expectBodyIn(k_home_area);
    EXPECT_EQ(play.view().local_death.count, 0u);

    ASSERT_NO_FATAL_FAILURE(play.die(1));
    play.expectTold(1, 2);
    EXPECT_FALSE(play.view().local.has_body) << "the request at home is forgotten too";
}

TEST_P(LocalLostSpotTest, AReserveOnlyOrASpectatorsRequestInALostZoneIsSwallowed) {
    LocalPlay play(zoneMap(), settings());
    ASSERT_NO_FATAL_FAILURE(play.joinTeam(1));
    ASSERT_NO_FATAL_FAILURE(play.spawnIn(k_home_area, k_home_x_mm));

    play.ask(k_spot_x_mm, 0.0, {.reserve_only = true});
    play.expectTold(0, 0);
    ASSERT_NO_FATAL_FAILURE(play.die(1));
    EXPECT_TRUE(play.await([](SessionView const& v) { return v.local.has_body; }))
        << "the request at home is still remembered";
    play.expectBodyIn(k_home_area);

    ASSERT_NO_FATAL_FAILURE(play.spectate());
    play.ask(k_spot_x_mm, 0.0);
    play.expectTold(0, 0);
}

// --- a zone lost in a tick ------------------------------------------------------------------

TEST_P(LocalLostSpotTest, AHeldBodyInTheLostZoneIsGoneWithoutADeathAndANewSpotWorks) {
    LocalPlay play(zoneMap(), settings());
    ASSERT_NO_FATAL_FAILURE(play.egoCaptures());
    ASSERT_NO_FATAL_FAILURE(play.spawnIn(k_flag_area, k_spot_x_mm));
    play.expectTold(0, 0);

    ASSERT_NO_FATAL_FAILURE(play.enemyCaptures());

    play.expectTold(1, 1);
    SessionView const lost = play.view();
    EXPECT_FALSE(lost.local.has_body);
    EXPECT_EQ(lost.local_death.count, 0u);
    EXPECT_EQ(lost.local.server_team, 1);

    ASSERT_NO_FATAL_FAILURE(play.spawnIn(k_home_area, k_home_x_mm));
    play.expectTold(1, 1);
}

TEST_P(LocalLostSpotTest, ABodyPastItsHoldStaysAndOnlyItsNextDeathIsRefused) {
    LocalPlay play(zoneMap(), settings());
    ASSERT_NO_FATAL_FAILURE(play.egoCaptures());
    ASSERT_NO_FATAL_FAILURE(play.spawnIn(k_flag_area, k_spot_x_mm, {.hold = k_no_hold}));

    ASSERT_NO_FATAL_FAILURE(play.enemyCaptures());

    play.expectTold(1, 0);
    play.expectBodyIn(k_flag_area);

    ASSERT_NO_FATAL_FAILURE(play.die(1));
    play.expectTold(1, 1);
    EXPECT_FALSE(play.view().local.has_body);
}

TEST_P(LocalLostSpotTest, AZoneTheEgoHasNoSpotInIsNoConcern) {
    LocalPlay play(zoneMap(), settings());
    ASSERT_NO_FATAL_FAILURE(play.egoCaptures());
    ASSERT_NO_FATAL_FAILURE(play.spawnIn(k_home_area, k_home_x_mm));

    ASSERT_NO_FATAL_FAILURE(play.enemyCaptures());

    play.expectTold(0, 0);
    play.expectBodyIn(k_home_area);
}

// --- the go ---------------------------------------------------------------------------------

// Long enough to take the zone and spawn in it.
constexpr std::uint32_t k_short_warmup_s = 5;

void awaitGo(LocalPlay& play) {
    ASSERT_EQ(play.view().match.phase, MatchPhase::k_warmup)
        << "test setup: it went live before the ego had its body in the zone";
    ASSERT_TRUE(play.await([](SessionView const& v) {
        return v.match.phase == MatchPhase::k_live;
    })) << "test setup: it never went live";
}

TEST_P(LocalLostSpotTest, TheGoMovesAHeldBodyToAZoneOfItsTeamWithoutARefusal) {
    for (bool const hold_until_release : {true, false}) {
        SCOPED_TRACE(hold_until_release ? "held until release" : "held for its time");
        LocalPlaySettings given = settings(k_short_warmup_s);
        given.respawn_delay_s = 30.0;  // the moved body's hold, still running when it is looked at
        LocalPlay play(zoneMap(), given);
        ASSERT_NO_FATAL_FAILURE(play.egoCaptures());
        ASSERT_NO_FATAL_FAILURE(
            play.spawnIn(k_flag_area, k_spot_x_mm, {.hold_until_release = hold_until_release}));

        ASSERT_NO_FATAL_FAILURE(awaitGo(play));

        play.expectTold(1, 0);
        ASSERT_EQ(play.view().match.zone_owners.at(0), 0)
            << "test setup: the go makes the zone neutral";
        play.expectBodyIn(k_home_area);
        LocalPlayerView const moved = play.view().local;
        EXPECT_GT(moved.spawn_hold_left, 0 * ns);
        EXPECT_EQ(moved.state.spawn.hold_until_release, hold_until_release);
        EXPECT_EQ(play.view().local_death.count, 0u);

        ASSERT_NO_FATAL_FAILURE(play.die(1));
        play.expectTold(1, 1);
        EXPECT_FALSE(play.view().local.has_body) << "the lost request is forgotten";
    }
}

TEST_P(LocalLostSpotTest, TheGoLeavesABodyPastItsHoldWhereItIs) {
    LocalPlay play(zoneMap(), settings(k_short_warmup_s));
    ASSERT_NO_FATAL_FAILURE(play.egoCaptures());
    ASSERT_NO_FATAL_FAILURE(play.spawnIn(k_flag_area, k_spot_x_mm, {.hold = k_no_hold}));

    ASSERT_NO_FATAL_FAILURE(awaitGo(play));

    play.expectTold(1, 0);
    play.expectBodyIn(k_flag_area);
}

// A heavy bot beside the heavy ego puts the team over its heavies, so the go's respawn is refused.
TEST_P(LocalLostSpotTest, AGoRespawnOverTheSuitCapPrintsItsOwnLineAndCounts) {
    LocalPlaySettings given = settings(k_short_warmup_s);
    given.rules.suit_cap_thirds = {3, 3, 1};
    LocalPlay play(zoneMap(), given);
    ASSERT_NO_FATAL_FAILURE(play.egoCaptures());
    ASSERT_NO_FATAL_FAILURE(
        play.spawnIn(k_flag_area, k_spot_x_mm, {.suit = suit::SuitType::k_heavy}));
    play.say("/bot spawn 1 1 h");
    ASSERT_TRUE(play.await([](SessionView const& v) { return !v.others->empty(); }))
        << "test setup: no bot";

    ASSERT_NO_FATAL_FAILURE(awaitGo(play));

    std::string const full = spawnRefusalLine(SpawnRefusal{.kind = SpawnRefusalKind::k_suit_full,
                                                           .team_id = 1,
                                                           .suit = suit::SuitType::k_heavy,
                                                           .cap = 1});
    EXPECT_TRUE(play.await([&](SessionView const& v) {
        return LocalPlay::countLines(v, full) > 0;
    })) << full;
    std::this_thread::sleep_for(k_settle);
    SessionView const after = play.view();
    EXPECT_EQ(LocalPlay::countLines(after, full), 1);
    EXPECT_EQ(LocalPlay::countLines(after, k_spawn_spot_lost_line), 1);
    EXPECT_EQ(after.local.respawn_refusals, 1u);
    EXPECT_FALSE(after.local.has_body) << "the body held in the lost zone is withdrawn";
    EXPECT_EQ(after.local_death.count, 0u);
}

// --- a change to duel -----------------------------------------------------------------------

// Longer than a few of the promotion's retries.
constexpr std::chrono::milliseconds k_watch = 3s;

// Duel has places for mediums only.
constexpr Ask k_medium_ask{.suit = suit::SuitType::k_medium};

// The ego is a duelist of the warmup.
void changeToDuelAndJoin(LocalPlay& play) {
    play.say("/mode duel");
    ASSERT_TRUE(play.await([](SessionView const& v) {
        return v.match.mode == ModeKind::k_duel && v.local.server_team == k_spectator_team;
    })) << "test setup: no duel";
    play.askForTeam(1);
    ASSERT_TRUE(play.await([](SessionView const& v) {
        return v.local.server_team == 1 || v.local.server_team == 2;
    })) << "test setup: the ego was not promoted";
}

TEST_P(LocalLostSpotTest, ALostPickIsNotAskedForAgainInADuel) {
    for (bool const lost_by_capture : {true, false}) {
        SCOPED_TRACE(lost_by_capture ? "captured by the enemy" : "lost with the mode");
        LocalPlay play(zoneMap(), settings());
        ASSERT_NO_FATAL_FAILURE(play.egoCaptures());
        ASSERT_NO_FATAL_FAILURE(play.spawnIn(k_flag_area, k_spot_x_mm, k_medium_ask));
        if (lost_by_capture) {
            ASSERT_NO_FATAL_FAILURE(play.enemyCaptures());
            play.expectTold(1, 1);
        }

        ASSERT_NO_FATAL_FAILURE(changeToDuelAndJoin(play));
        std::this_thread::sleep_for(k_watch);

        SessionView const after = play.view();
        ASSERT_EQ(after.match.phase, MatchPhase::k_warmup) << "test setup";
        EXPECT_LE(LocalPlay::countLines(after, k_spawn_spot_lost_line), 1);
        EXPECT_LE(after.local.respawn_refusals, 1u);
        EXPECT_FALSE(after.local.has_body) << "it picks on the spawn screen";

        play.ask(k_home_x_mm, 0.0, k_medium_ask);
        EXPECT_TRUE(play.await([](SessionView const& v) { return v.local.has_body; }))
            << "a new pick works at once";
        EXPECT_EQ(play.view().local.respawn_refusals, after.local.respawn_refusals);
    }
}

TEST_P(LocalLostSpotTest, AHomePickGivesOneBodyInADuel) {
    LocalPlay play(zoneMap(), settings());
    ASSERT_NO_FATAL_FAILURE(play.joinTeam(1));
    ASSERT_NO_FATAL_FAILURE(play.spawnIn(k_home_area, k_home_x_mm, k_medium_ask));

    ASSERT_NO_FATAL_FAILURE(changeToDuelAndJoin(play));
    ASSERT_TRUE(play.await([](SessionView const& v) { return v.local.has_body; }))
        << "the pick is replayed without a new request";

    // A second body would start its hold anew.
    NanosecondI64 const first = play.view().local.spawn_hold_left;
    std::this_thread::sleep_for(k_watch);
    SessionView const after = play.view();
    EXPECT_TRUE(after.local.has_body);
    EXPECT_LT(after.local.spawn_hold_left, first - k_watch / 2ns * ns);
    EXPECT_EQ(after.local.respawn_refusals, 0u);
    EXPECT_EQ(LocalPlay::countLines(after, k_spawn_spot_lost_line), 0);
}

// --- a rebuilt world ------------------------------------------------------------------------

TEST_P(LocalLostSpotTest, ARestartDropsTheEventsOfTheZoneAndKeepsTheOthers) {
    LocalPlay play(zoneMap(), settings());
    ASSERT_NO_FATAL_FAILURE(play.egoCaptures());
    ASSERT_NO_FATAL_FAILURE(play.die(1));
    auto const count = [](SessionView const& v, bool of_a_zone) {
        return std::ranges::count_if(v.match.events, [&](MatchEventTag const& tag) {
            return (tag.event.zone_index != k_flag_no_zone) == of_a_zone;
        });
    };
    ASSERT_TRUE(play.await([&](SessionView const& v) {
        return count(v, true) > 0 && count(v, false) > 0;
    })) << "test setup: no capture or no kill";
    std::ptrdiff_t const others = count(play.view(), false);

    play.say("/restart");

    EXPECT_TRUE(play.await([&](SessionView const& v) { return count(v, true) == 0; }));
    EXPECT_GE(count(play.view(), false), others);
}

// --- smoke: ubdev_side_base -----------------------------------------------------------------

TEST_P(LocalLostSpotTest, SmokeTheNeutralSideBaseIsRefusedAndTheHomeZoneGivesABody) {
    LocalPlay play(loadMap("maps/ubdev_side_base.map.ubd"), settings());
    GameMap const& map = play.map();
    auto const anchor_of = [&map](auto const& wanted) {
        auto const zone = std::ranges::find_if(map.spawn_zones, wanted);
        EXPECT_NE(zone, map.spawn_zones.end()) << "test setup";
        return planShapeAnchorMm(zone->footprint, map.region_points);
    };
    RegionPoint const side = anchor_of([](SpawnZone const& z) { return z.zone_index == 0; });
    RegionPoint const home = anchor_of(
        [](SpawnZone const& z) { return z.zone_index == k_spawn_zone_unlinked && z.team_id == 1; });
    play.setFreeHeading();  // the zones do not share one 2D slice
    ASSERT_NO_FATAL_FAILURE(play.joinTeam(1));

    play.ask(side.x_mm, side.y_mm);
    play.expectTold(1, 1);
    EXPECT_FALSE(play.view().local.has_body);

    play.ask(home.x_mm, home.y_mm);
    ASSERT_TRUE(play.await([](SessionView const& v) { return v.local.has_body; }));
    play.expectTold(1, 1);
    PlayerState const body = play.view().local.state;
    EXPECT_EQ(
        spawnPickRefusal(map, 1, {}, static_cast<double>(toMillimeters(body.live.body.position.x)),
                         static_cast<double>(toMillimeters(body.live.body.position.y)), {}, 0.0),
        SpawnPickRefusal::k_none)
        << "the body stands in a zone of its team";
}

}  // namespace
}  // namespace unbound
