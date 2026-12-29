/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A death answered by a held body, end to end through the app's own thread mains: local play
// (runPhysicsThread), and a listen host (runHostThread) with one joiner (runClientThread) over
// loopback UDP. The dead player is shown a body held until release, released by SPAWN NOW; a
// death the server refuses to answer counts one more respawn refusal.
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/host_tag.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/session/host_session.hpp"
#include "src/unbound/session/hosting.hpp"
#include "src/unbound/session/local_death.hpp"
#include "src/unbound/session/local_session.hpp"
#include "src/unbound/session/spawn_retry.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_respawn_delay_s = 0.5;

// Flat ground at z=0, up-normal everywhere -- no on-disk asset needed.
GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

// Waits up to `budget` for `done()`.
template <typename Done>
bool waitFor(Done done, std::chrono::milliseconds budget) {
    auto const deadline = std::chrono::steady_clock::now() + budget;
    while (std::chrono::steady_clock::now() < deadline) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return done();
}

// One session thread's request and view buffers.
struct Buffers {
    LatchedInputBuffer input;
    SnapshotBuffer<SessionView> view;
    SnapshotBuffer<RespawnRequest> respawn;
    SnapshotBuffer<IdentityRequest> identity;
    SnapshotBuffer<ConstraintRequest> constraint;
    SnapshotBuffer<TeamRequest> team;
    SnapshotBuffer<SuicideRequest> suicide;
    SnapshotBuffer<ChatRequest> chat;
    SnapshotBuffer<SpawnReleaseRequest> release;
    SoundQueue sounds;
    SoundSceneQueue scenes;
};

bool heldForRelease(LocalPlayerView const& local) {
    return local.has_body && local.state.spawn.hold_until_release && local.spawn_hold_left > 0 * ns;
}

ModeRules noWarmup(ModeKind kind) {
    ModeRules r = rulesFor(kind);
    r.warmup_s = 0;
    r.time_limit_s = 0;
    return r;
}

TEST(DeathRespawnSmokeTest, LocalPlayAnswersASuicideWithAHeldBodyThatSpawnNowReleases) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    // As main.cpp stamps it: the pick carries the session's spawn hold.
    PlayerState const spawn =
        makeSpawnState(map, 0.0, 0.0, loadout, spawnHoldFromDelay(k_respawn_delay_s));
    Buffers b;
    std::jthread physics(
        runPhysicsThread, &b.input, &b.view, &b.respawn, &b.identity, &b.constraint, &b.team,
        &b.suicide, &b.chat, &b.sounds, &b.scenes, &map, std::string("test"), spawn, Slice{},
        PlayerIdentity{}, noWarmup(ModeKind::k_ffa), /*ctf_overtime_min=*/0, k_respawn_delay_s,
        /*bots=*/0, /*bot_team=*/0, /*simulated_ping_ms=*/0, tutorial::TutorialChannels{}, nullptr,
        &b.release, nullptr, nullptr, nullptr, nullptr, std::nullopt);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    b.team.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/false});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    b.respawn.publish(RespawnRequest{1, spawn, loadout, Slice{}, Vec3d{1.0, 0.0, 0.0},
                                     /*reserve_only=*/false});
    ASSERT_TRUE(waitFor([&] { return b.view.read().local.has_body; }, std::chrono::seconds(2)))
        << "the ego never spawned";
    ASSERT_TRUE(waitFor([&] { return b.view.read().local.spawn_hold_left == 0 * ns; },
                        std::chrono::seconds(3)))
        << "the first spawn's hold never ran out";

    b.suicide.publish(SuicideRequest{/*request_id=*/1});
    ASSERT_TRUE(
        waitFor([&] { return b.view.read().local_death.count > 0; }, std::chrono::seconds(2)))
        << "the suicide never killed the ego";
    SessionView const after_death = b.view.read();
    EXPECT_TRUE(heldForRelease(after_death.local))
        << "has_body " << after_death.local.has_body << " flag "
        << after_death.local.state.spawn.hold_until_release << " hold "
        << after_death.local.spawn_hold_left.numerical_value_in(ns) << " "
        << "the death's own tick answers it with a body held until release";
    EXPECT_EQ(after_death.local.respawn_refusals, 0u);
    EXPECT_QUANTITY_NEAR(spawn.live.body.position.x, after_death.local.state.live.body.position.x,
                         10 * mm)
        << "the held body stands at the last pick";
    EXPECT_QUANTITY_NEAR(spawn.live.body.position.y, after_death.local.state.live.body.position.y,
                         10 * mm);

    ASSERT_TRUE(
        waitFor([&] { return b.view.read().local.spawn_release_ready; }, std::chrono::seconds(3)))
        << "the held body's hold never ran out";
    EXPECT_TRUE(b.view.read().local.has_body);
    b.release.publish(SpawnReleaseRequest{/*request_id=*/1});
    EXPECT_TRUE(waitFor(
        [&] {
            LocalPlayerView const l = b.view.read().local;
            return l.has_body && l.spawn_hold_left == 0 * ns;
        },
        std::chrono::milliseconds(500)))
        << "SPAWN NOW never released the held body";
    EXPECT_EQ(b.view.read().local_death.count, 1u) << "the release is no second death";
}

// The death respawn takes the hold of the last pick's initial_state: a pick with hold 0 gives a
// live body, not one held until release.
TEST(DeathRespawnSmokeTest, LocalPlayAnswersADeathAfterAHoldlessPickWithALiveBody) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    Buffers b;
    std::jthread physics(
        runPhysicsThread, &b.input, &b.view, &b.respawn, &b.identity, &b.constraint, &b.team,
        &b.suicide, &b.chat, &b.sounds, &b.scenes, &map, std::string("test"), spawn, Slice{},
        PlayerIdentity{}, noWarmup(ModeKind::k_ffa), /*ctf_overtime_min=*/0, k_respawn_delay_s,
        /*bots=*/0, /*bot_team=*/0, /*simulated_ping_ms=*/0, tutorial::TutorialChannels{}, nullptr,
        &b.release, nullptr, nullptr, nullptr, nullptr, std::nullopt);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    b.team.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/false});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    b.respawn.publish(RespawnRequest{1, spawn, loadout, Slice{}, Vec3d{1.0, 0.0, 0.0},
                                     /*reserve_only=*/false});
    ASSERT_TRUE(waitFor([&] { return b.view.read().local.has_body; }, std::chrono::seconds(2)));

    b.suicide.publish(SuicideRequest{/*request_id=*/1});
    ASSERT_TRUE(
        waitFor([&] { return b.view.read().local_death.count > 0; }, std::chrono::seconds(2)));
    LocalPlayerView const local = b.view.read().local;
    EXPECT_TRUE(local.has_body);
    EXPECT_TRUE(app::bodyStartsLife(local.state)) << "a holdless pick gives a live body";
    EXPECT_EQ(local.respawn_refusals, 0u);
}

// A listen host and one joiner (team 2), optionally a bot on team 1; returns false (with a failure)
// when the joiner never spawned.
struct HostAndJoiner {
    GameMap map = makeFlatMap();
    Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
    Buffers h;
    Buffers j;
    std::jthread host;
    std::jthread joiner;

    RespawnRequest respawnAt(double x_m, std::uint64_t id) const {
        return RespawnRequest{id,
                              makeSpawnState(map, x_m, 0.0, loadout, 0 * ns),
                              loadout,
                              Slice{},
                              Vec3d{1.0, 0.0, 0.0},
                              /*reserve_only=*/false};
    }

    // Starts both threads on `rules`; true once the joiner has a body.
    bool start(std::uint16_t port, ModeRules const& rules, std::uint8_t host_team = 1, int bots = 0,
               std::optional<std::uint16_t> joiner_port = std::nullopt) {
        PlayerState const host_spawn = respawnAt(0.0, 1).initial_state;
        PlayerIdentity host_identity;
        host_identity.name = "hosty";
        PlayerIdentity joiner_identity;
        joiner_identity.name = "tester";
        host = std::jthread(
            runHostThread, &h.input, &h.view, &h.respawn, &h.identity, &h.constraint, &h.team,
            &h.suicide, &h.chat, &h.sounds, &h.scenes, &map, host_spawn, Slice{}, host_identity,
            ServeSettings{"test", "test", 8}, port, MovementConstraint{}, rules,
            /*ctf_overtime_min=*/0, k_respawn_delay_s, /*spawn_reservation_distance_m=*/5.0, bots,
            /*bot_team=*/1, /*upnp_enabled=*/false, /*replay_buffer=*/nullptr,
            /*playback_commands=*/nullptr, &h.release, /*killcam_requests=*/nullptr,
            /*kill_cam=*/false, nullptr, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        h.team.publish(TeamRequest{/*request_id=*/1, host_team, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        h.respawn.publish(respawnAt(0.0, 1));
        if (!waitFor([&] { return h.view.read().local.has_body; }, std::chrono::seconds(2))) {
            ADD_FAILURE() << "the host never spawned";
            return false;
        }

        j.team.publish(TeamRequest{/*request_id=*/1, /*team_id=*/2, /*spectate=*/false});
        j.respawn.publish(respawnAt(20.0, 1));
        joiner = std::jthread(runClientThread, &j.input, &j.view, &j.respawn, &j.identity, &j.team,
                              &j.suicide, &j.chat, &j.sounds, &j.scenes, &map, std::string("test"),
                              std::string("127.0.0.1"), joiner_port.value_or(port), joiner_identity,
                              /*replay_buffer=*/nullptr, replay::Settings{},
                              /*playback_commands=*/nullptr, &j.release,
                              /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr,
                              nullptr);
        if (!waitFor([&] { return j.view.read().connect.connected; }, std::chrono::seconds(3))) {
            ADD_FAILURE() << "the joiner never connected";
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        j.respawn.publish(respawnAt(20.0, 2));
        if (!waitFor([&] { return j.view.read().local.has_body; }, std::chrono::seconds(3))) {
            ADD_FAILURE() << "the joiner never spawned";
            return false;
        }
        return true;
    }

    ~HostAndJoiner() {
        joiner = {};  // joiner first, as in the app
        host = {};
    }
};

std::optional<std::uint16_t> freePort() {
    try {
        UdpChannel probe(0);
        return probe.localPort();
    } catch (std::exception const&) {
        return std::nullopt;
    }
}

// A UDP relay between the joiner and the host that counts the joiner's k_spawn_request payloads
// (each reliable seq once, so a stream retransmission is not a second send; a spawn retry is).
class SpawnRequestTap {
   public:
    explicit SpawnRequestTap(std::uint16_t host_port) {
        m_back.connectTo("127.0.0.1", host_port);
        m_back.setHostTags(k_untagged_host_messages);
        m_thread = std::jthread([this](std::stop_token stop) { run(stop); });
    }
    [[nodiscard]] std::uint16_t port() const { return m_front.localPort(); }
    [[nodiscard]] int sends() const { return m_sends.load(); }
    // Each counted send's seq, reserve flag and wall time, for failure messages.
    [[nodiscard]] std::string log() const {
        std::lock_guard const lock(m_log_mutex);
        return m_log;
    }

    // From now on, drops every unreliable k_welcome from the host to the joiner.
    void dropWelcomes() { m_drop_welcomes = true; }
    [[nodiscard]] int droppedWelcomes() const { return m_dropped_welcomes.load(); }

   private:
    void run(std::stop_token stop) {
        while (!stop.stop_requested()) {
            for (Datagram& d : m_front.receive()) {
                m_joiner = d.from;
                inspect(d.bytes);
                m_back.send(std::move(d.bytes));
            }
            for (Datagram& d : m_back.receive()) {
                if (m_drop_welcomes.load() && isWelcome(d.bytes)) {
                    ++m_dropped_welcomes;
                    continue;
                }
                m_front.sendTo(m_joiner, std::move(d.bytes));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    static bool isWelcome(std::vector<std::byte> const& dg) {
        try {
            return messageType(dg) == MessageType::k_welcome;
        } catch (std::exception const&) {
            return false;
        }
    }
    void inspect(std::vector<std::byte> const& dg) {
        try {
            if (messageType(dg) != MessageType::k_reliable) return;
            for (ReliableEntry const& e : decodeReliableBundle(dg).entries) {
                if (e.more || !m_seen.insert(e.seq).second) continue;
                if (messageType(e.bytes) != MessageType::k_spawn_request) continue;
                ++m_sends;
                SpawnRequestData const r = decodeSpawnRequest(e.bytes);
                std::lock_guard const lock(m_log_mutex);
                m_log +=
                    "seq " + std::to_string(e.seq) + " reserve " + std::to_string(r.reserve_only) +
                    " at " +
                    std::to_string(std::chrono::steady_clock::now().time_since_epoch().count() /
                                   1000000) +
                    "; ";
            }
        } catch (std::exception const&) {
        }
    }

    UdpChannel m_front{0};
    UdpChannel m_back{0};
    PeerId m_joiner = PeerId::k_none;
    std::set<std::uint64_t> m_seen;
    std::atomic<int> m_sends{0};
    std::atomic<bool> m_drop_welcomes{false};
    std::atomic<int> m_dropped_welcomes{0};
    mutable std::mutex m_log_mutex;
    std::string m_log;
    std::jthread m_thread;  // last: stopped and joined first
};

TEST(DeathRespawnSmokeTest, AJoinersDeathShowsItsClientAHeldBody) {
    std::optional<std::uint16_t> const port = freePort();
    if (!port) GTEST_SKIP() << "no loopback UDP here";
    HostAndJoiner s;
    SpawnRequestTap tap(*port);
    ModeRules rules = noWarmup(ModeKind::k_tdm);
    rules.score_limit = 10;
    ASSERT_TRUE(s.start(*port, rules, 1, 0, tap.port()));
    ASSERT_GT(tap.sends(), 0) << "test setup: the tap must see the joiner's own spawn request";
    ASSERT_TRUE(waitFor([&] { return s.j.view.read().local.spawn_hold_left == 0 * ns; },
                        std::chrono::seconds(3)));
    int const sends_before_death = tap.sends();

    s.j.suicide.publish(SuicideRequest{/*request_id=*/1});
    ASSERT_TRUE(
        waitFor([&] { return s.j.view.read().local_death.count > 0; }, std::chrono::seconds(2)))
        << "the joiner's suicide never reached its view";
    // One snapshot period plus the loopback delay: a generous bound on a loaded machine.
    EXPECT_TRUE(waitFor([&] { return heldForRelease(s.j.view.read().local); },
                        std::chrono::milliseconds(500)))
        << "the joiner's client never showed the held body its death was answered with";
    EXPECT_EQ(s.j.view.read().local.respawn_refusals, 0u);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    EXPECT_EQ(tap.sends(), sends_before_death) << "a death sends no k_spawn_request";
}

TEST(DeathRespawnSmokeTest, AJoinersDeathAtNoLivesLeftCountsOneRefusal) {
    std::optional<std::uint16_t> const port = freePort();
    if (!port) GTEST_SKIP() << "no loopback UDP here";
    HostAndJoiner s;
    ModeRules rules = noWarmup(ModeKind::k_tdm);
    ASSERT_EQ(rules.scoring, ScoringKind::k_lives) << "test setup: tdm counts team lives";
    rules.score_limit = 1;
    // The host stays alive on the joiner's team and a bot holds the other, so the joiner's death
    // spends its team's last life without ending the match.
    ASSERT_TRUE(s.start(*port, rules, /*host_team=*/2, /*bots=*/1));
    ASSERT_TRUE(waitFor([&] { return s.j.view.read().match.phase == MatchPhase::k_live; },
                        std::chrono::seconds(3)))
        << "test setup: the match never went live, phase "
        << static_cast<int>(s.j.view.read().match.phase);
    ASSERT_TRUE(waitFor([&] { return s.j.view.read().local.has_body; }, std::chrono::seconds(2)));
    std::uint32_t const before = s.j.view.read().local.respawn_refusals;

    s.j.suicide.publish(SuicideRequest{/*request_id=*/1});
    ASSERT_TRUE(
        waitFor([&] { return s.j.view.read().local_death.count > 0; }, std::chrono::seconds(2)))
        << "the joiner's suicide never reached its view";
    EXPECT_TRUE(waitFor([&] { return s.j.view.read().local.respawn_refusals > before; },
                        std::chrono::seconds(1)))
        << "the refused death respawn never reached the joiner's view; team 2 lives "
        << s.j.view.read().match.team_scores[2];
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(s.j.view.read().local.respawn_refusals, before + 1) << "one death, one refusal";
    EXPECT_FALSE(s.j.view.read().local.has_body);
}

// A refused non-reserve spawn request draws a k_respawn_refused, which clears the client's armed
// spawn retry: the request goes out once and is not re-sent. The tap withholds the host's raw
// k_welcome, so only the refusal can disarm the retry.
TEST(DeathRespawnSmokeTest, ARefusedSpawnRequestIsNotRetried) {
    std::optional<std::uint16_t> const port = freePort();
    if (!port) GTEST_SKIP() << "no loopback UDP here";
    HostAndJoiner s;
    SpawnRequestTap tap(*port);
    ModeRules rules = noWarmup(ModeKind::k_tdm);
    rules.score_limit = 1;
    ASSERT_TRUE(s.start(*port, rules, /*host_team=*/2, /*bots=*/1, tap.port()));
    ASSERT_TRUE(waitFor([&] { return s.j.view.read().match.phase == MatchPhase::k_live; },
                        std::chrono::seconds(3)));
    ASSERT_TRUE(waitFor([&] { return s.j.view.read().local.has_body; }, std::chrono::seconds(2)));
    s.j.suicide.publish(SuicideRequest{/*request_id=*/1});
    ASSERT_TRUE(waitFor([&] { return s.j.view.read().local.respawn_refusals == 1; },
                        std::chrono::seconds(2)))
        << "test setup: the death at no lives left must be refused";
    // Past the host's per-joiner spawn rate limit, so the request is answered on arrival rather
    // than deferred beyond the client's first retry wait.
    std::this_thread::sleep_for(std::chrono::nanoseconds(k_spawn_request_min_interval_ns));
    int const sends = tap.sends();

    tap.dropWelcomes();
    s.j.respawn.publish(s.respawnAt(20.0, 3));
    ASSERT_TRUE(waitFor([&] { return s.j.view.read().local.respawn_refusals == 2; },
                        std::chrono::seconds(2)))
        << "the refused spawn request never counted";
    EXPECT_EQ(tap.sends(), sends + 1) << "before the request: " << sends << "; " << tap.log();
    // Several doublings of the retry's first wait (floor k_spawn_retry_min_rto_ns on loopback).
    std::this_thread::sleep_for(std::chrono::nanoseconds(10 * k_spawn_retry_min_rto_ns));
    EXPECT_EQ(tap.sends(), sends + 1) << "a refused request is not re-sent: " << tap.log()
                                      << "; welcomes withheld " << tap.droppedWelcomes();
    EXPECT_EQ(s.j.view.read().local.respawn_refusals, 2u);
    ::testing::Test::RecordProperty("welcomes_withheld", tap.droppedWelcomes());
}

// Two bots beside the ego on team 1 at one life per team, so the ego's death spends its team's
// last life while its teammates keep the match live.
TEST(DeathRespawnSmokeTest, LocalPlayRefusesTheDeathRespawnAtNoLivesLeft) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const spawn =
        makeSpawnState(map, 0.0, 0.0, loadout, spawnHoldFromDelay(k_respawn_delay_s));
    ModeRules rules = noWarmup(ModeKind::k_tdm);
    rules.score_limit = 1;
    Buffers b;
    std::jthread physics(runPhysicsThread, &b.input, &b.view, &b.respawn, &b.identity,
                         &b.constraint, &b.team, &b.suicide, &b.chat, &b.sounds, &b.scenes, &map,
                         std::string("test"), spawn, Slice{}, PlayerIdentity{}, rules,
                         /*ctf_overtime_min=*/0, k_respawn_delay_s, /*bots=*/2,
                         /*bot_team=*/1, /*simulated_ping_ms=*/0, tutorial::TutorialChannels{},
                         nullptr, &b.release, nullptr, nullptr, nullptr, nullptr, std::nullopt);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    b.team.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    b.respawn.publish(RespawnRequest{1, spawn, loadout, Slice{}, Vec3d{1.0, 0.0, 0.0},
                                     /*reserve_only=*/false});
    ASSERT_TRUE(waitFor([&] { return b.view.read().local.has_body; }, std::chrono::seconds(2)));
    ASSERT_EQ(b.view.read().match.phase, MatchPhase::k_live);
    std::size_t const lines = b.view.read().chat->size();

    b.suicide.publish(SuicideRequest{/*request_id=*/1});
    ASSERT_TRUE(
        waitFor([&] { return b.view.read().local_death.count > 0; }, std::chrono::seconds(2)));
    EXPECT_TRUE(
        waitFor([&] { return b.view.read().local.respawn_refusals == 1; }, std::chrono::seconds(1)))
        << "team 1 lives " << b.view.read().match.team_scores[1] << ", phase "
        << static_cast<int>(b.view.read().match.phase);
    EXPECT_FALSE(b.view.read().local.has_body);
    EXPECT_GT(b.view.read().chat->size(), lines) << "the refusal posts its line";
}

// Local play on the flat map with `spawn` served as the ego's pick on team 0 (ffa).
struct LocalPlay {
    GameMap map = makeFlatMap();
    Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
    Buffers b;
    std::jthread physics;

    void start(PlayerState const& spawn, tutorial::TutorialChannels channels = {}) {
        physics = std::jthread(
            runPhysicsThread, &b.input, &b.view, &b.respawn, &b.identity, &b.constraint, &b.team,
            &b.suicide, &b.chat, &b.sounds, &b.scenes, &map, std::string("test"), spawn, Slice{},
            PlayerIdentity{}, noWarmup(ModeKind::k_ffa), /*ctf_overtime_min=*/0, k_respawn_delay_s,
            /*bots=*/0, /*bot_team=*/0, /*simulated_ping_ms=*/0, channels, nullptr, &b.release,
            nullptr, nullptr, nullptr, nullptr, std::nullopt);
    }

    void pick(PlayerState const& spawn) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        b.team.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        b.respawn.publish(RespawnRequest{1, spawn, loadout, Slice{}, Vec3d{1.0, 0.0, 0.0},
                                         /*reserve_only=*/false});
    }

    // Publishes a suicide and waits until the death count passes `deaths`.
    bool die(std::uint64_t request_id, std::uint32_t deaths) {
        b.suicide.publish(SuicideRequest{request_id});
        return waitFor([&] { return b.view.read().local_death.count > deaths; },
                       std::chrono::seconds(2));
    }
};

// A holdless pick outside the play bounds: selectSpawn moves it, so the death respawn is a fresh
// state with the session hold, not the pick's own (a holdless pick at the pick gives a live body).
TEST(DeathRespawnSmokeTest, LocalPlayAnswersADeathOffThePickWithTheSessionHold) {
    LocalPlay p;
    PlayerState const spawn = makeSpawnState(p.map, 5'000'000.0, 0.0, p.loadout, 0 * ns);
    p.start(spawn);
    p.pick(spawn);
    ASSERT_TRUE(waitFor([&] { return p.b.view.read().local.has_body; }, std::chrono::seconds(2)));
    ASSERT_TRUE(waitFor([&] { return p.b.view.read().local.spawn_hold_left == 0 * ns; },
                        std::chrono::seconds(3)))
        << "test setup: the first spawn's hold runs out";

    ASSERT_TRUE(p.die(1, 0));
    LocalPlayerView const local = p.b.view.read().local;
    ASSERT_TRUE(local.has_body);
    EXPECT_FALSE(app::bodyStartsLife(local.state)) << "the session hold, not the pick's 0";
    EXPECT_TRUE(heldForRelease(local));
    EXPECT_LT(local.state.live.body.position.x, spawn.live.body.position.x)
        << "the body is not at the pick";
}

TEST(DeathRespawnSmokeTest, AListenHostsViewCountsItsOwnRefusedDeathRespawn) {
    std::optional<std::uint16_t> const port = freePort();
    if (!port) GTEST_SKIP() << "no loopback UDP here";
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    ModeRules rules = noWarmup(ModeKind::k_tdm);
    rules.score_limit = 1;
    Buffers h;
    std::jthread host(runHostThread, &h.input, &h.view, &h.respawn, &h.identity, &h.constraint,
                      &h.team, &h.suicide, &h.chat, &h.sounds, &h.scenes, &map, spawn, Slice{},
                      PlayerIdentity{}, ServeSettings{"test", "test", 8}, *port,
                      MovementConstraint{}, rules, /*ctf_overtime_min=*/0, k_respawn_delay_s,
                      /*spawn_reservation_distance_m=*/5.0, /*bots=*/2, /*bot_team=*/1,
                      /*upnp_enabled=*/false, nullptr, nullptr, &h.release, nullptr,
                      /*kill_cam=*/false, nullptr, nullptr, nullptr);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    h.team.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    h.respawn.publish(RespawnRequest{1, spawn, loadout, Slice{}, Vec3d{1.0, 0.0, 0.0},
                                     /*reserve_only=*/false});
    ASSERT_TRUE(waitFor([&] { return h.view.read().local.has_body; }, std::chrono::seconds(2)));
    ASSERT_TRUE(waitFor([&] { return h.view.read().match.phase == MatchPhase::k_live; },
                        std::chrono::seconds(2)));
    EXPECT_EQ(h.view.read().local.respawn_refusals, 0u);

    h.suicide.publish(SuicideRequest{/*request_id=*/1});
    EXPECT_TRUE(
        waitFor([&] { return h.view.read().local.respawn_refusals == 1; }, std::chrono::seconds(1)))
        << "team 1 lives " << h.view.read().match.team_scores[1] << ", phase "
        << static_cast<int>(h.view.read().match.phase);
    EXPECT_FALSE(h.view.read().local.has_body);
}

}  // namespace
}  // namespace unbound
