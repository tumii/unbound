/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// runHostThread and runClientThread and a side base (a k_flag zone with a spawn zone): what a duel
// replays of a pick there, and what a rebuilt world or a new map leaves of the zone in the
// published match view. The host thread's zone changes hands through the game itself: a body spawns
// within reach of the zone's flag and of its own flag stand. The client thread plays on a GameHost
// the test steps, one tick per 10 ms, over loopback UDP. Last the smoke on the baked
// maps/ubdev_side_base.
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/session/host_session.hpp"
#include "src/unbound/session/hosting.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;
using Owners = std::vector<std::uint8_t>;

constexpr NanosecondI64 k_long_hold = 60'000'000'000 * ns;  // longer than any test runs
constexpr NanosecondI64 k_no_hold = 0 * ns;
constexpr milliseconds k_patience = 10s;
// Longer than a few of the promotion's retries.
constexpr milliseconds k_watch = 3s;
// Duel has places for mediums only.
constexpr suit::SuitType k_suit = suit::SuitType::k_medium;

// --- the maps -------------------------------------------------------------------------------

// Everything lies on y = 0, the slice a host starts clamped to.
constexpr double k_home_x_mm = -4600.0;
// Also a home pick, away from the middle of the area, where the host's default pick goes.
constexpr double k_off_centre_x_mm = -2500.0;
constexpr double k_spot_x_mm = 20'000.0;
// Still in team 1's area, in reach of the near map's zone flag and of team 1's stand.
constexpr double k_capture_x_mm = -650.0;

SpawnZone areaAt(double x_mm, double radius_mm, std::uint8_t team, std::int32_t zone_index) {
    SpawnZone z;
    z.footprint.shape = RegionShape::k_circle;
    z.footprint.center_x_mm = x_mm;
    z.footprint.radius_mm = radius_mm;
    z.team_id = team;
    z.zone_index = zone_index;
    return z;
}

MapObjective standAt(std::uint8_t team, double x_mm, double y_mm, std::int32_t zone_index) {
    return MapObjective{.kind = ObjectiveKind::k_flag_stand,
                        .team_id = team,
                        .x_mm = x_mm,
                        .y_mm = y_mm,
                        .z_mm = 0.0,
                        .zone_index = zone_index};
}

// A home area per team and one side base. Near: its flag stands between the teams' stands, so that
// a body can reach it and its own stand at once. Far: every stand is out of everybody's reach.
GameMap sideBaseMap(bool near) {
    GameMap map = makeFlatMap();
    MapZone zone;
    zone.kind = MapZoneKind::k_flag;
    zone.name = "side";
    zone.footprint = areaAt(k_spot_x_mm, 3000.0, 0, 0).footprint;
    map.zones = {zone};
    map.spawn_zones = {areaAt(k_home_x_mm, 4000.0, 1, k_spawn_zone_unlinked),
                       areaAt(650.0, 200.0, 2, k_spawn_zone_unlinked),
                       areaAt(k_spot_x_mm, 3000.0, 0, 0)};
    double const y_mm = near ? 0.0 : 60'000.0;
    double const apart_mm = near ? 1300.0 : 60'000.0;
    map.objectives = {standAt(1, -apart_mm, y_mm, k_objective_unlinked),
                      standAt(2, apart_mm, y_mm, k_objective_unlinked), standAt(0, 0.0, y_mm, 0)};
    return map;
}

// Whether `body` stands in the spawn zone of the side base.
bool inSideBase(GameMap const& map, PlayerState const& body) {
    auto const side = std::ranges::find(map.spawn_zones, 0, &SpawnZone::zone_index);
    if (side == map.spawn_zones.end()) {
        ADD_FAILURE() << "test setup: a map without a side base";
        return false;
    }
    RegionPoint const at = planShapeAnchorMm(side->footprint, map.region_points);
    return std::hypot(static_cast<double>(toMillimeters(body.live.body.position.x)) - at.x_mm,
                      static_cast<double>(toMillimeters(body.live.body.position.y)) - at.y_mm) <=
           side->footprint.radius_mm;
}

ModeRules warmupRules(ModeKind kind) {
    ModeRules rules = rulesFor(kind);
    rules.warmup_s = 600;  // the warmup outlasts the test
    return rules;
}
ModeRules ctfRules() {
    ModeRules rules = warmupRules(ModeKind::k_ctf);
    rules.time_limit_s = 0;
    rules.suit_cap_thirds = {3, 3, 3};
    return rules;
}

// --- a published view -----------------------------------------------------------------------

std::ptrdiff_t lostLines(SessionView const& v) {
    return std::ranges::count_if(
        *v.chat, [](ChatLineTag const& line) { return line.text == k_spawn_spot_lost_line; });
}

std::vector<MatchEventData> eventsOf(SessionView const& v, bool of_a_zone) {
    std::vector<MatchEventData> out;
    for (MatchEventTag const& tag : v.match.events) {
        if ((tag.event.zone_index != k_flag_no_zone) == of_a_zone) out.push_back(tag.event);
    }
    return out;
}

// `now` shows what `before` showed, in that order, and maybe newer events after it.
void expectStillShown(std::vector<MatchEventData> const& before,
                      std::vector<MatchEventData> const& now) {
    ASSERT_GE(now.size(), before.size());
    EXPECT_TRUE(std::equal(before.begin(), before.end(), now.begin()));
}

// One session thread's request and view buffers, and what its player asks for.
struct Player {
    LatchedInputBuffer input;
    SnapshotBuffer<SessionView> view;
    SnapshotBuffer<RespawnRequest> respawn;
    SnapshotBuffer<IdentityRequest> identity;
    SnapshotBuffer<ConstraintRequest> constraint;
    SnapshotBuffer<TeamRequest> team;
    SnapshotBuffer<SuicideRequest> suicide;
    SnapshotBuffer<ChatRequest> chat;
    SoundQueue sounds;
    SoundSceneQueue scenes;
    std::uint64_t ids = 0;

    void askForTeam(std::uint8_t id) { team.publish(TeamRequest{++ids, id, /*spectate=*/false}); }
    void askForBody(GameMap const& map, double x_mm, double y_mm, NanosecondI64 hold) {
        RespawnRequest r;
        r.request_id = ++ids;
        r.loadout = defaultLoadout(k_suit);
        r.initial_state = makeSpawnState(map, x_mm, y_mm, r.loadout, hold);
        respawn.publish(r);
    }
    void die() { suicide.publish(SuicideRequest{++ids}); }
    void say(std::string text) {
        chat.publish(ChatRequest{++ids, ChatScope::k_all, std::move(text)});
    }
};

// --- a death in the warmup of a duel --------------------------------------------------------

// The promotion gives the player the host's default body at once. Only its death leaves the session
// with a promoted player without a body, who is given the remembered pick or nothing.

// How a test follows one player: `await` until a view holds, `pass` a time, `view` now.
struct Watch {
    std::function<bool(std::function<bool(SessionView const&)> const&)> await;
    std::function<void(milliseconds)> pass;
    std::function<SessionView()> view;
};

bool standsAt(SessionView const& v, double x_mm) {
    return v.local.has_body &&
           std::abs(static_cast<double>(toMillimeters(v.local.state.live.body.position.x)) - x_mm) <
               100.0;
}

void dieOfTheDefaultBody(Player& player, Watch const& watch, GameMap const& map) {
    ASSERT_TRUE(watch.await([&](SessionView const& v) {
        return v.local.has_body && !inSideBase(map, v.local.state) &&
               v.match.phase == MatchPhase::k_warmup;
    })) << "the host's ladder places its default pick";
    ASSERT_FALSE(standsAt(watch.view(), k_off_centre_x_mm)) << "test setup: it is the home pick";
    std::uint32_t const deaths = watch.view().local_death.count;
    player.die();
    ASSERT_TRUE(watch.await([&](SessionView const& v) {
        return v.local_death.count == deaths + 1;
    })) << "test setup: no death";
}

void expectALostPickStaysForgotten(Player& player, Watch const& watch, GameMap const& map) {
    ASSERT_NO_FATAL_FAILURE(dieOfTheDefaultBody(player, watch, map));
    watch.pass(300ms);  // the death's own refusal
    SessionView const dead = watch.view();
    ASSERT_FALSE(dead.local.has_body);

    watch.pass(k_watch);

    SessionView const after = watch.view();
    ASSERT_EQ(after.match.phase, MatchPhase::k_warmup) << "test setup";
    EXPECT_EQ(lostLines(after), lostLines(dead));
    EXPECT_EQ(after.local.respawn_refusals, dead.local.respawn_refusals);
    EXPECT_FALSE(after.local.has_body) << "it picks on the spawn screen";

    player.askForBody(map, k_off_centre_x_mm, 0.0, k_long_hold);
    EXPECT_TRUE(watch.await([](SessionView const& v) { return standsAt(v, k_off_centre_x_mm); }))
        << "a new pick works at once";
    EXPECT_EQ(watch.view().local.respawn_refusals, dead.local.respawn_refusals);
}

void expectTheHomePickIsReplayedOnce(Player& player, Watch const& watch, GameMap const& map) {
    ASSERT_NO_FATAL_FAILURE(dieOfTheDefaultBody(player, watch, map));
    ASSERT_TRUE(watch.await([](SessionView const& v) { return standsAt(v, k_off_centre_x_mm); }))
        << "the pick is replayed without a new request";
    SessionView const replayed = watch.view();

    for (auto const end = Clock::now() + k_watch; Clock::now() < end;) {
        ASSERT_TRUE(standsAt(watch.view(), k_off_centre_x_mm));
        watch.pass(10ms);
    }

    SessionView const after = watch.view();
    EXPECT_EQ(after.local_death.count, replayed.local_death.count);
    EXPECT_EQ(after.local.respawn_refusals, replayed.local.respawn_refusals);
    EXPECT_EQ(lostLines(after), 0);
}

// --- the listen host ------------------------------------------------------------------------

// runHostThread on the near map in ctf, without bots.
class HostPlay {
   public:
    HostPlay() {
        PlayerState const start =
            makeSpawnState(m_map, k_home_x_mm, 0.0, defaultLoadout(k_suit), k_long_hold);
        m_thread = std::jthread(
            runHostThread, &m_ego.input, &m_ego.view, &m_ego.respawn, &m_ego.identity,
            &m_ego.constraint, &m_ego.team, &m_ego.suicide, &m_ego.chat, &m_ego.sounds,
            &m_ego.scenes, &m_map, start, Slice{}, PlayerIdentity{},
            ServeSettings{"test", "test", 8}, /*port=*/0, MovementConstraint{}, ctfRules(),
            /*ctf_overtime_min=*/0, /*respawn_delay_s=*/0.3, /*spawn_reservation_distance_m=*/0.0,
            /*bots=*/0, /*bot_team=*/0, /*upnp_enabled=*/false, nullptr, nullptr, nullptr, nullptr,
            /*kill_cam=*/false, nullptr, nullptr, nullptr);
    }

    [[nodiscard]] GameMap const& map() const { return m_map; }
    [[nodiscard]] SessionView view() { return m_ego.view.read(); }
    Player& ego() { return m_ego; }

    bool await(std::function<bool(SessionView const&)> const& done) {
        auto const deadline = Clock::now() + k_patience;
        while (!done(view())) {
            if (Clock::now() > deadline) return false;
            std::this_thread::sleep_for(2ms);
        }
        return true;
    }
    Watch watch() {
        return {.await = [this](auto const& done) { return await(done); },
                .pass = [](milliseconds span) { std::this_thread::sleep_for(span); },
                .view = [this] { return view(); }};
    }
    void awaitOwner(std::uint8_t team) {
        ASSERT_TRUE(await([&](SessionView const& v) {
            return v.match.zone_owners == Owners{team};
        })) << "test setup: the zone never went to team "
            << int{team};
    }
    void joinTeamOne() {
        m_ego.askForTeam(1);
        ASSERT_TRUE(await([](SessionView const& v) { return v.local.server_team == 1; }))
            << "test setup";
    }
    // A held body of the ego at `x_mm`.
    void spawnHeldAt(double x_mm) {
        m_ego.askForBody(m_map, x_mm, 0.0, k_long_hold);
        bool const side = x_mm == k_spot_x_mm;
        ASSERT_TRUE(await([&](SessionView const& v) {
            return v.local.has_body && v.local.spawn_hold_left > 0 * ns &&
                   inSideBase(m_map, v.local.state) == side;
        })) << "test setup: no held body";
    }
    void egoCaptures() {
        ASSERT_NO_FATAL_FAILURE(joinTeamOne());
        m_ego.askForBody(m_map, k_capture_x_mm, 0.0, k_no_hold);
        ASSERT_NO_FATAL_FAILURE(awaitOwner(1));
    }
    void changeToDuelAndJoin() {
        m_ego.say("/mode duel");
        ASSERT_TRUE(await([](SessionView const& v) { return v.match.mode == ModeKind::k_duel; }))
            << "test setup: no duel";
        m_ego.askForTeam(1);
    }

   private:
    GameMap const m_map = sideBaseMap(/*near=*/true);
    Player m_ego;
    std::jthread m_thread;  // last: stopped and joined first
};

class HostSideBaseTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            UdpChannel const probe(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP here: " << e.what();
        }
    }
};

TEST_F(HostSideBaseTest, AfterADeathInADuelsWarmupALostPickIsNotAskedForAgain) {
    for (bool const lost_by_capture : {true, false}) {
        SCOPED_TRACE(lost_by_capture ? "captured by the enemy" : "lost with the mode");
        HostPlay play;
        ASSERT_NO_FATAL_FAILURE(play.egoCaptures());
        ASSERT_NO_FATAL_FAILURE(play.spawnHeldAt(k_spot_x_mm));
        if (lost_by_capture) {
            play.ego().say("/bot spawn 2 1 l");
            ASSERT_NO_FATAL_FAILURE(play.awaitOwner(2));
            ASSERT_TRUE(play.await([](SessionView const& v) {
                return lostLines(v) == 1 && v.local.respawn_refusals == 1 && !v.local.has_body;
            }));
        }

        ASSERT_NO_FATAL_FAILURE(play.changeToDuelAndJoin());
        expectALostPickStaysForgotten(play.ego(), play.watch(), play.map());
    }
}

TEST_F(HostSideBaseTest, AfterADeathInADuelsWarmupTheHomePickIsReplayedOnce) {
    HostPlay play;
    ASSERT_NO_FATAL_FAILURE(play.joinTeamOne());
    ASSERT_NO_FATAL_FAILURE(play.spawnHeldAt(k_off_centre_x_mm));

    ASSERT_NO_FATAL_FAILURE(play.changeToDuelAndJoin());
    expectTheHomePickIsReplayedOnce(play.ego(), play.watch(), play.map());
}

TEST_F(HostSideBaseTest, ARestartDropsTheEventsOfTheZoneAndKeepsTheOthers) {
    HostPlay play;
    ASSERT_NO_FATAL_FAILURE(play.egoCaptures());
    play.ego().suicide.publish(SuicideRequest{1});
    ASSERT_TRUE(play.await([](SessionView const& v) {
        return v.local_death.count == 1 && !eventsOf(v, true).empty() &&
               !eventsOf(v, false).empty();
    })) << "test setup: no capture or no kill";
    std::vector<MatchEventData> const others = eventsOf(play.view(), false);

    play.ego().say("/restart");

    EXPECT_TRUE(play.await([](SessionView const& v) { return eventsOf(v, true).empty(); }));
    expectStillShown(others, eventsOf(play.view(), false));
}

// --- the joined client ----------------------------------------------------------------------

// The host's end of the link. While `mutes_match_states` is set it loses every k_match_state.
class MutingChannel final : public Channel {
   public:
    explicit MutingChannel(Channel& inner) : m_inner(inner) {}

    bool mutes_match_states = false;
    int muted = 0;

    void sendTo(PeerId peer, std::vector<std::byte> payload) override {
        if (!mutes(payload)) m_inner.sendTo(peer, std::move(payload));
    }
    void broadcast(std::vector<std::byte> payload) override {
        if (!mutes(payload)) m_inner.broadcast(std::move(payload));
    }
    std::vector<Datagram> receive() override { return m_inner.receive(); }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }

   private:
    bool mutes(std::vector<std::byte> const& payload) {
        bool const lost = mutes_match_states && !payload.empty() &&
                          messageType(payload) == MessageType::k_match_state;
        if (lost) ++muted;
        return lost;
    }
    Channel& m_inner;
};

// A joined client on a GameHost in ctf with a bot per team on its own flag stand, who can bring the
// zone's flag home.
class ClientSideBaseTest : public ::testing::Test {
   protected:
    // `with_ego`: the host plays too, so that it is on the duel's ladder.
    void start(GameMap map, std::string const& stem, bool with_ego = false) {
        try {
            m_udp.emplace(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP here: " << e.what();
        }
        m_map = std::move(map);
        m_stem = stem;
        std::string const path = "maps/" + stem + ".map.ubd";
        m_link.emplace(*m_udp);
        WorldState initial;
        if (with_ego) initial.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
        m_host.emplace(
            m_map, initial, &*m_link,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, k_long_hold);
            },
            256, 5);
        m_host->configureServerInfo("test", path, 8, /*local_player_is_playing=*/true);
        m_host->setConstraint(freeHeading());
        m_host->setSpawnReservationDistance(0.0);
        m_host->setModeRules(ctfRules());
        m_host->spectateLocal();
        for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
            m_capturer[team] = m_host->addBot(capturerOf(team));
        }
        m_thread = std::jthread(runClientThread, &m_joiner.input, &m_joiner.view, &m_joiner.respawn,
                                &m_joiner.identity, &m_joiner.team, &m_joiner.suicide,
                                &m_joiner.chat, &m_joiner.sounds, &m_joiner.scenes, &m_map, path,
                                std::string("127.0.0.1"), m_udp->localPort(), PlayerIdentity{},
                                nullptr, replay::Settings{}, nullptr, nullptr, nullptr,
                                /*kill_cam=*/false, nullptr, nullptr, nullptr);
        ASSERT_TRUE(until([](SessionView const& v) {
            return v.connect.connected && v.match.mode_announced;
        })) << "test setup: never connected";
    }
    void TearDown() override {
        m_thread = {};
        if (!m_old_directory.empty()) std::filesystem::current_path(m_old_directory);
    }

    PlayerState capturerOf(std::uint8_t team) const {
        PlayerState p = makeAgent(0.0, 0.0);
        p.spawn.team_id = team;
        for (MapObjective const& o : flagStandObjectives(m_map)) {
            if (o.team_id != team) continue;
            p.live.body.position = Vec3Point<ExactLength>{
                std::llround(o.x_mm) * mm, std::llround(o.y_mm) * mm, std::llround(o.z_mm) * mm};
            p.live.body.prev_position = p.live.body.position;
        }
        return p;
    }

    void step() {
        m_next = std::max(m_next + 10ms, Clock::now() - 50ms);
        std::this_thread::sleep_until(m_next);
        m_host->poll();
        m_host->tick();
    }
    void run(milliseconds span) {
        auto const end = Clock::now() + span;
        while (Clock::now() < end) step();
    }
    bool until(std::function<bool(SessionView const&)> const& done) {
        auto const deadline = Clock::now() + k_patience;
        while (!done(view())) {
            if (Clock::now() > deadline) return false;
            step();
        }
        return true;
    }
    SessionView view() { return m_joiner.view.read(); }
    Watch watch() {
        return {.await = [this](auto const& done) { return until(done); },
                .pass = [this](milliseconds span) { run(span); },
                .view = [this] { return view(); }};
    }

    void joinTeamOne() {
        m_joiner.askForTeam(1);
        run(200ms);  // the pick has reached the host
    }
    void capture(std::uint8_t team) {
        ASSERT_TRUE(m_host->stageFlagCarry(0, m_capturer[team])) << "test setup";
        ASSERT_TRUE(until([&](SessionView const& v) {
            return v.match.zone_owners == Owners{team};
        })) << "test setup: the client never saw the capture";
    }
    void spawnHeldAt(double x_mm, double y_mm, bool side) {
        m_joiner.askForBody(m_map, x_mm, y_mm, k_long_hold);
        ASSERT_TRUE(until([&](SessionView const& v) {
            return v.local.has_body && inSideBase(m_map, v.local.state) == side;
        })) << "test setup: no body";
    }
    // What `/mode duel` does (session/host_commands.hpp), and the joiner enters the ladder.
    // The ladder's default body comes one tick after the change, so a view without a body may never
    // be published; that the body held before is gone lasts.
    void changeToDuelAndJoin() {
        SessionView const before = view();
        double const held_x_mm =
            static_cast<double>(toMillimeters(before.local.state.live.body.position.x));
        m_host->setModeRules(warmupRules(ModeKind::k_duel));
        m_host->changeMap(m_stem, m_map, WorldState{});
        m_host->resetTeamsForNewMode();
        ASSERT_TRUE(until([&](SessionView const& v) {
            bool const holds_old_body = before.local.has_body && standsAt(v, held_x_mm);
            return v.match.mode == ModeKind::k_duel && !holds_old_body;
        })) << "test setup: the client never saw the duel";
        m_joiner.askForTeam(1);
    }
    // The client was refused and told at most once in all, and has a body outside the side base.
    void expectOneRefusalAtMostAndABody() {
        EXPECT_TRUE(until([&](SessionView const& v) {
            return v.local.has_body && !inSideBase(m_map, v.local.state);
        })) << "the host's ladder places its default pick";
        run(k_watch);
        SessionView const after = view();
        ASSERT_EQ(after.match.phase, MatchPhase::k_warmup) << "test setup";
        EXPECT_LE(lostLines(after), 1);
        EXPECT_LE(after.local.respawn_refusals, 1u);
        EXPECT_TRUE(after.local.has_body);
    }

    GameMap m_map;
    std::string m_stem;
    std::optional<UdpChannel> m_udp;
    std::optional<MutingChannel> m_link;
    std::optional<GameHost> m_host;
    std::uint64_t m_capturer[3] = {0, 0, 0};  // index = team
    std::filesystem::path m_old_directory;
    Clock::time_point m_next = Clock::now();
    Player m_joiner;
    std::jthread m_thread;  // last: stopped and joined first
};

TEST_F(ClientSideBaseTest, AfterADeathInADuelsWarmupALostPickIsNotAskedForAgain) {
    ASSERT_NO_FATAL_FAILURE(start(sideBaseMap(/*near=*/false), "side"));
    if (IsSkipped()) return;
    joinTeamOne();
    ASSERT_NO_FATAL_FAILURE(capture(1));
    ASSERT_NO_FATAL_FAILURE(spawnHeldAt(k_spot_x_mm, 0.0, /*side=*/true));
    ASSERT_NO_FATAL_FAILURE(capture(2));
    ASSERT_TRUE(until([](SessionView const& v) {
        return lostLines(v) == 1 && v.local.respawn_refusals == 1 && !v.local.has_body;
    }));

    ASSERT_NO_FATAL_FAILURE(changeToDuelAndJoin());
    expectALostPickStaysForgotten(m_joiner, watch(), m_map);
}

TEST_F(ClientSideBaseTest, AfterADeathInADuelsWarmupAPickLostWithTheModeIsNotAskedFor) {
    ASSERT_NO_FATAL_FAILURE(start(sideBaseMap(/*near=*/false), "side"));
    if (IsSkipped()) return;
    joinTeamOne();
    ASSERT_NO_FATAL_FAILURE(capture(1));
    ASSERT_NO_FATAL_FAILURE(spawnHeldAt(k_spot_x_mm, 0.0, /*side=*/true));

    ASSERT_NO_FATAL_FAILURE(changeToDuelAndJoin());
    expectALostPickStaysForgotten(m_joiner, watch(), m_map);
}

TEST_F(ClientSideBaseTest, AfterADeathInADuelsWarmupTheHomePickIsReplayedOnce) {
    ASSERT_NO_FATAL_FAILURE(start(sideBaseMap(/*near=*/false), "side"));
    if (IsSkipped()) return;
    joinTeamOne();
    ASSERT_NO_FATAL_FAILURE(spawnHeldAt(k_off_centre_x_mm, 0.0, /*side=*/false));

    ASSERT_NO_FATAL_FAILURE(changeToDuelAndJoin());
    expectTheHomePickIsReplayedOnce(m_joiner, watch(), m_map);
}

TEST_F(ClientSideBaseTest, ATeamPickReadsZeroUntilTheHostNamesTheTeam) {
    ASSERT_NO_FATAL_FAILURE(start(sideBaseMap(/*near=*/false), "side"));
    if (IsSkipped()) return;
    joinTeamOne();
    ASSERT_FALSE(view().local.agent_id.has_value()) << "test setup";
    EXPECT_EQ(view().local.server_team, 0);

    ASSERT_NO_FATAL_FAILURE(spawnHeldAt(k_home_x_mm, 0.0, /*side=*/false));
    EXPECT_TRUE(until([](SessionView const& v) { return v.local.server_team == 1; }));
}

// Both maps have one zone, so the old owners would fit the new map.
TEST_F(ClientSideBaseTest, ANewMapForgetsTheOldOnesOwnersAndZoneEventsBeforeItsMatchState) {
    m_old_directory = std::filesystem::current_path();
    std::filesystem::path const directory =
        std::filesystem::path(::testing::TempDir()) / "side_base_session";
    std::filesystem::create_directories(directory / "maps");
    std::filesystem::current_path(directory);
    ASSERT_NO_FATAL_FAILURE(start(sideBaseMap(/*near=*/false), "side"));
    if (IsSkipped()) return;
    joinTeamOne();
    ASSERT_NO_FATAL_FAILURE(spawnHeldAt(k_home_x_mm, 0.0, /*side=*/false));
    ASSERT_NO_FATAL_FAILURE(capture(1));
    ASSERT_TRUE(until([](SessionView const& v) {
        return !eventsOf(v, true).empty() && !eventsOf(v, false).empty();
    })) << "test setup: no capture or nobody joined";
    std::vector<MatchEventData> const others = eventsOf(view(), false);
    std::string const next = "maps/next.map.ubd";
    saveMap(m_map, next);
    auto const on_next = [&](SessionView const& v) { return v.session.map_name == next; };

    m_link->mutes_match_states = true;
    m_host->changeMap("next", m_map, WorldState{});
    ASSERT_TRUE(until(on_next)) << "test setup: the new map was never announced";

    auto const watched_until = Clock::now() + 500ms;
    while (Clock::now() < watched_until) {
        SessionView const v = view();
        ASSERT_TRUE(v.match.zone_owners.empty());
        ASSERT_FALSE(v.match.mode_announced);
        ASSERT_TRUE(eventsOf(v, true).empty());
        ASSERT_NO_FATAL_FAILURE(expectStillShown(others, eventsOf(v, false)));
        step();
    }
    EXPECT_GT(m_link->muted, 0) << "test setup: no match state was held off";

    m_link->mutes_match_states = false;
    EXPECT_TRUE(until([](SessionView const& v) { return v.match.mode_announced; }));
    EXPECT_EQ(view().match.zone_owners, Owners{0});
    EXPECT_TRUE(eventsOf(view(), true).empty());
}

// --- smoke: ubdev_side_base -----------------------------------------------------------------

TEST_F(ClientSideBaseTest, SmokeAfterALostSideBaseHostAndClientBothSpawnInADuel) {
    ASSERT_NO_FATAL_FAILURE(start(loadMap("maps/ubdev_side_base.map.ubd"), "ubdev_side_base",
                                  /*with_ego=*/true));
    if (IsSkipped()) return;
    auto const anchor_of = [this](std::int32_t zone_index, std::uint8_t team) {
        auto const zone = std::ranges::find_if(m_map.spawn_zones, [&](SpawnZone const& z) {
            return z.zone_index == zone_index && z.team_id == team;
        });
        EXPECT_NE(zone, m_map.spawn_zones.end()) << "test setup";
        return planShapeAnchorMm(zone->footprint, m_map.region_points);
    };
    RegionPoint const side = anchor_of(0, 0);
    RegionPoint const enemy_home = anchor_of(k_spawn_zone_unlinked, 2);
    auto const ego = [this]() -> PlayerState const* {
        for (PlayerState const& a : m_host->state().agents) {
            if (a.spawn.agent_id == k_ego_agent_id) return &a;
        }
        return nullptr;
    };
    ASSERT_TRUE(m_host->requestLocalTeam(2));
    m_host->respawnLocal(makeSpawnState(m_map, enemy_home.x_mm, enemy_home.y_mm,
                                        defaultLoadout(k_suit), k_long_hold),
                         Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false);
    ASSERT_NE(ego(), nullptr);

    joinTeamOne();
    ASSERT_NO_FATAL_FAILURE(capture(1));
    ASSERT_NO_FATAL_FAILURE(spawnHeldAt(side.x_mm, side.y_mm, /*side=*/true));
    ASSERT_NO_FATAL_FAILURE(capture(2));
    ASSERT_TRUE(until([](SessionView const& v) {
        return lostLines(v) == 1 && v.local.respawn_refusals == 1 && !v.local.has_body;
    }));

    ASSERT_NO_FATAL_FAILURE(changeToDuelAndJoin());
    expectOneRefusalAtMostAndABody();

    EXPECT_EQ(m_host->localRespawnRefusals(), 0u);
    ASSERT_NE(ego(), nullptr);
    EXPECT_FALSE(inSideBase(m_map, *ego()));
    EXPECT_NE(ego()->spawn.team_id, view().local.server_team);
}

}  // namespace
}  // namespace unbound
