/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A joined client against someone who forges its host's address: a real client thread
// (runClientThread) against a GameHost that tags its datagrams (UdpChannel::setHostTags), with a
// relay between them that passes every datagram on byte for byte and adds its own. And what the
// client keeps when its host restarts or its address changes: its team and its count of mode
// changes (client_session.hpp, "Rejoin" and "Mode changes").

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/host_tag.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/raw_udp_socket.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/snapshot_intake.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/net/wire_time.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/sync/snapshot_groups.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

// No more than a bound on a failing run.
constexpr milliseconds k_patience{15'000};
std::string const k_map = "maps/flat.map.ubd";
std::string const k_other_map = "maps/elsewhere.map.ubd";

bool starts(Bytes const& datagram, MessageType type) {
    return !datagram.empty() && datagram.front() == static_cast<std::byte>(type);
}

Bytes littleEndian(std::uint64_t value, std::size_t size) {
    Bytes out(size);
    for (std::size_t i = 0; i < size; ++i) out[i] = static_cast<std::byte>(value >> (8 * i));
    return out;
}

Bytes challengeWith(std::uint64_t token) {
    Bytes challenge{std::byte{0}};
    Bytes const bytes = littleEndian(token, k_transport_trailer_bytes);
    challenge.insert(challenge.end(), bytes.begin(), bytes.end());
    return challenge;
}

// Sits at the address the client takes for its host's.
class Relay {
   public:
    bool passes = true;
    std::size_t hellos = 0;                     // the client has said
    std::optional<std::uint32_t> hello_nonce;   // of the newest one
    std::optional<std::uint32_t> welcomed;      // the nonce the newest Welcome to it answers
    std::optional<std::uint64_t> token;         // the client's, from its newest real challenge
    std::function<void(Bytes&)> edits_hello;    // changes each Hello on its way
    std::function<void(Bytes const&)> ahead;    // called before a datagram goes to the client
    std::function<void(Bytes const&)> behind;   // called when a datagram has gone to the client
    std::set<MessageType> loses;                // the plain datagrams that never reach the client
    std::map<MessageType, std::size_t> passed;  // the plain datagrams that went to it, by type
    std::map<MessageType, std::size_t> lost;    // and those it lost
    // The team requests the client has sent, by stream epoch and seq: a resent one counts once.
    std::map<std::pair<std::uint32_t, std::uint64_t>, TeamRequestData> team_requests;

    bool open(std::uint16_t host_port) {
        m_host_port = host_port;
        return m_front.open(milliseconds{0}) && moveClient();
    }
    // From now on the host sees the client at another address.
    bool moveClient() { return m_back.emplace().open(milliseconds{0}); }
    [[nodiscard]] std::uint16_t port() const { return m_front.port(); }

    void passUp() {
        while (auto got = m_front.receiveFrom()) {
            auto& [from, d] = *got;
            m_client_port = from;
            if (starts(d, MessageType::k_hello)) {
                ++hellos;
                hello_nonce = decodeHelloNonce(d);
                if (edits_hello) edits_hello(d);
            }
            noteTeamRequests(d);
            if (passes) m_back->sendTo(m_host_port, d);
        }
    }
    void passDown() {
        while (auto got = m_back->receiveFrom()) {
            Bytes const& d = got->bytes;
            if (!passes) continue;
            if (d.size() == 1 + k_transport_trailer_bytes && d[0] == std::byte{0}) {
                token = 0;
                for (std::size_t i = 0; i < k_transport_trailer_bytes; ++i) {
                    *token |= std::to_integer<std::uint64_t>(d[1 + i]) << (8 * i);
                }
            }
            if (!d.empty()) {
                auto const type = static_cast<MessageType>(d.front());
                bool const is_lost = loses.contains(type);
                ++(is_lost ? lost : passed)[type];
                if (is_lost) continue;
            }
            if (starts(d, MessageType::k_welcome)) welcomed = decodeWelcomeStreamEpoch(d);
            if (ahead) ahead(d);
            toClient(d);
            if (behind) behind(d);
        }
    }
    // Sends the client `d` from the address it takes for its host's.
    void toClient(Bytes const& d) const { m_front.sendTo(m_client_port, d); }
    // The same with the tag the real host would put behind it.
    void signedToClient(Bytes d) const {
        Bytes const tag = littleEndian(UdpChannel::hostTag(*token), UdpChannel::k_host_tag_bytes);
        d.insert(d.end(), tag.begin(), tag.end());
        toClient(d);
    }

   private:
    void noteTeamRequests(Bytes d) {
        if (!starts(d, MessageType::k_reliable)) return;
        d.resize(d.size() - k_transport_trailer_bytes);  // the client's token
        ReliableBundle const bundle = decodeReliableBundle(d);
        for (ReliableEntry const& entry : bundle.entries) {
            if (!starts(entry.bytes, MessageType::k_team_request)) continue;
            team_requests[{bundle.epoch, entry.seq}] = decodeTeamRequest(entry.bytes);
        }
    }

    RawUdpSocket m_front;
    std::optional<RawUdpSocket> m_back;
    std::uint16_t m_host_port = 0;
    std::uint16_t m_client_port = 0;
};

class ClientHostTagTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            startHost(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP here: " << e.what();
        }
        ASSERT_TRUE(m_relay.open(m_udp->localPort()));
        // A client that believed a forged map change would find the map (platform/paths.hpp).
        m_old_directory = std::filesystem::current_path();
        std::filesystem::path const directory =
            std::filesystem::path(::testing::TempDir()) /
            ::testing::UnitTest::GetInstance()->current_test_info()->name();
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory / "maps");
        std::filesystem::current_path(directory);
        saveMap(m_map, k_other_map);
    }
    void TearDown() override {
        m_client = {};
        if (!m_old_directory.empty()) std::filesystem::current_path(m_old_directory);
    }

    // A new host on `port` (0 = any), in place of the one before.
    void startHost(std::uint16_t port) {
        m_host.reset();
        m_udp.reset();
        m_udp.emplace(port);
        m_udp->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
        m_udp->setHostTags(k_untagged_host_messages);
        m_host.emplace(
            m_map, WorldState{}, &*m_udp,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            256, 5);
        m_host->configureServerInfo("test", k_map, 8, /*local_player_is_playing=*/false,
                                    /*max_spectators=*/4);
        if (m_rules) m_host->setModeRules(*m_rules);
    }

    // Starts the client; it asks for a body at once.
    void start() {
        askForABody();
        startWithoutABody();
    }
    void askForABody() {
        Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
        m_respawn.publish(RespawnRequest{++m_respawn_requests,
                                         makeSpawnState(m_map, 0.0, 0.0, loadout, 0 * ns), loadout,
                                         Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
    }
    void startWithoutABody() {
        m_client = std::jthread(
            runClientThread, &m_input, &m_view, &m_respawn, &m_identity, &m_team, &m_suicide,
            &m_chat, &m_sounds, &m_scenes, &m_map, k_map, std::string("127.0.0.1"), m_relay.port(),
            PlayerIdentity{}, /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);
    }
    void play() {
        start();
        ASSERT_TRUE(until([&] { return hasBody(); })) << "the client never got a body";
        ASSERT_NO_FATAL_FAILURE(expectItTakesNewSnapshots());
    }

    // One host tick per 10 ms.
    void step() {
        m_next = std::max(m_next + milliseconds(10), Clock::now() - milliseconds(50));
        std::this_thread::sleep_until(m_next);
        m_relay.passUp();
        m_host->poll();
        m_host->tick();
        m_relay.passDown();
    }
    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) step();
    }
    template <typename Done>
    [[nodiscard]] bool until(Done done, milliseconds budget = k_patience) {
        auto const deadline = Clock::now() + budget;
        while (Clock::now() < deadline) {
            if (done()) return true;
            step();
        }
        return done();
    }
    // Runs `forge` before each of 50 host ticks, then 100 ticks more: past the 500 ms after which
    // a client that waits for a new map says Hello and honours a refusal.
    template <typename Forge>
    void whilePlaying(Forge forge) {
        for (int t = 0; t < 50; ++t) {
            forge();
            step();
        }
        for (int t = 0; t < 100; ++t) {
            if (m_refuses) m_relay.toClient(encodeJoinRefused(JoinRefusalReason::k_kicked));
            step();
        }
    }

    [[nodiscard]] bool hasBody() const { return m_view.read().local.has_body; }

    [[nodiscard]] bool shows(std::uint64_t agent) const {
        SessionView const v = m_view.read();
        return std::ranges::any_of(*v.others,
                                   [&](PlayerState const& a) { return a.spawn.agent_id == agent; });
    }
    // Only a snapshot shows the client a bot that joins now.
    void expectItTakesNewSnapshots(milliseconds budget = milliseconds(4000)) {
        std::uint64_t bot = m_host->addBot(makeAgent(50'000.0, 0.0));
        // A new host may give an id the client still shows from the old one.
        for (int i = 0; i < 4 && shows(bot); ++i) bot = m_host->addBot(makeAgent(50'000.0, 0.0));
        ASSERT_FALSE(shows(bot)) << "test setup: no bot the client does not show yet";
        ASSERT_TRUE(until([&] { return shows(bot); }, budget))
            << "the client takes no new snapshots";
    }
    // The client plays on in the session it had at `before`, after `hellos` Hellos.
    void expectItPlaysOn(SessionView const& before, std::size_t hellos) {
        SessionView const v = m_view.read();
        EXPECT_TRUE(v.local.has_body);
        EXPECT_TRUE(v.connect.connected);
        EXPECT_EQ(v.connect.refusal, ConnectRefusal::k_none);
        EXPECT_EQ(v.session.map_name, k_map);
        EXPECT_EQ(v.world_epoch, before.world_epoch);
        EXPECT_EQ(m_relay.hellos, hellos) << "it started its session over";
        expectItTakesNewSnapshots();
    }

    // Cuts the host off and sends the playing client `forged` every 200 ms in its place: the client
    // says Hello again, and takes the host's snapshots once the host is back.
    void expectItNoticesTheOutageBehind(Bytes const& forged) {
        std::size_t const hellos = m_relay.hellos;
        m_relay.passes = false;
        int ticks = 0;
        ASSERT_TRUE(until([&] {
            if (ticks++ % 20 == 0) m_relay.toClient(forged);
            return m_relay.hellos > hellos;
        })) << "the client never noticed the outage";
        m_relay.passes = true;
        expectTheOutageEnds();
    }
    // The client lost its host and has said Hello again: it is welcomed and plays on.
    void expectTheOutageEnds() {
        ASSERT_TRUE(until([&] { return m_relay.welcomed == m_relay.hello_nonce; }))
            << "the host never answered the Hello of the outage";
        std::size_t const hellos_when_back = m_relay.hellos;
        // Longer than the second between two Hellos of an outage.
        run(200);
        EXPECT_EQ(m_relay.hellos, hellos_when_back) << "the outage did not end";
        expectItTakesNewSnapshots();
    }

    GameMap const m_map = makeFlatMap();
    std::optional<ModeRules> m_rules;  // of every host started from now on; unset: the default ones
    bool m_refuses = false;            // whilePlaying goes on with raw refusals to its end
    std::uint64_t m_respawn_requests = 0;
    std::filesystem::path m_old_directory;
    std::optional<UdpChannel> m_udp;
    std::optional<GameHost> m_host;
    Relay m_relay;
    Clock::time_point m_next = Clock::now();
    LatchedInputBuffer m_input;
    SnapshotBuffer<SessionView> m_view;
    SnapshotBuffer<RespawnRequest> m_respawn;
    SnapshotBuffer<IdentityRequest> m_identity;
    SnapshotBuffer<TeamRequest> m_team;
    SnapshotBuffer<SuicideRequest> m_suicide;
    SnapshotBuffer<ChatRequest> m_chat;
    SoundQueue m_sounds;
    SoundSceneQueue m_scenes;
    std::jthread m_client;  // last: joined before the buffers it reads die
};

// The control of the cases below: what the relay sends reaches the client and is believed exactly
// when it is tagged.
TEST_F(ClientHostTagTest, AClientPlaysBehindTheRelayAndBelievesOnlyTheTag) {
    ASSERT_NO_FATAL_FAILURE(play());
    SessionView const before = m_view.read();
    std::size_t const hellos = m_relay.hellos;
    ASSERT_TRUE(m_relay.token.has_value()) << "test setup: the host sent no challenge";
    double const forged_delay_s = before.session.respawn_delay_s + 40.0;
    Bytes const info = encodeSessionInfo({.respawn_delay_s = forged_delay_s, .map_name = k_map});
    auto const shown = [&] { return m_view.read().session.respawn_delay_s == forged_delay_s; };
    bool untagged_shown = false;
    for (int t = 0; t < 30; ++t) {
        m_relay.toClient(info);
        step();
        untagged_shown = untagged_shown || shown();
    }
    EXPECT_FALSE(untagged_shown);
    EXPECT_TRUE(until([&] {
        m_relay.signedToClient(info);
        return shown();
    })) << "test setup: the client did not get what the relay sends";
    expectItPlaysOn(before, hellos);
}

// The part is what the host would send at that tick, so nothing but the missing tag gives it away.
TEST_F(ClientHostTagTest, SmokeAForgedSnapshotOfTheFarFutureDoesNotFreezeTheClient) {
    ASSERT_NO_FATAL_FAILURE(play());
    SessionView const before = m_view.read();
    std::size_t const hellos = m_relay.hellos;
    ASSERT_TRUE(before.local.agent_id.has_value()) << "test setup";
    WorldState future = m_host->state();
    future.tick = tickFromNanos(toNanos(future.tick) + 100'000 * k_test_tick_ns);
    Bytes const forged = encodeSnapshotPart(
        {.tick_ns = toNanos(future.tick), .map_generation = m_host->mapGeneration()},
        encodeRecordDelta(
            SnapshotRecords{},
            snapshotRecords(future, k_joined_snapshot_sections, nullptr, before.local.agent_id),
            AgentEntryCoding::k_fields));
    SnapshotIntake intake;
    intake.setMapGeneration(m_host->mapGeneration());
    intake.add(forged);
    ASSERT_EQ(intake.rememberComplete().size(), 1U) << "test setup: no client would take it";
    whilePlaying([&] { m_relay.toClient(forged); });
    expectItPlaysOn(before, hellos);
}

TEST_F(ClientHostTagTest, AForgedMapChangeAndRefusalsDoNotEndTheSession) {
    ASSERT_NO_FATAL_FAILURE(play());
    SessionView const before = m_view.read();
    std::size_t const hellos = m_relay.hellos;
    m_refuses = true;
    whilePlaying([&] {
        m_relay.toClient(encodeSessionInfo({.map_name = k_other_map}));
        m_relay.toClient(encodeJoinRefused(JoinRefusalReason::k_kicked));
    });
    expectItPlaysOn(before, hellos);
}

TEST_F(ClientHostTagTest, ForgedRefusalsAloneDoNotEndTheSession) {
    ASSERT_NO_FATAL_FAILURE(play());
    SessionView const before = m_view.read();
    std::size_t const hellos = m_relay.hellos;
    m_refuses = true;
    whilePlaying([&] { m_relay.toClient(encodeJoinRefused(JoinRefusalReason::k_server_full)); });
    expectItPlaysOn(before, hellos);
}

TEST_F(ClientHostTagTest, AForgedChallengeWhilePlayingDoesNotCostTheClientItsHost) {
    ASSERT_NO_FATAL_FAILURE(play());
    SessionView const before = m_view.read();
    std::size_t const hellos = m_relay.hellos;
    whilePlaying([&] { m_relay.toClient(challengeWith(*m_relay.token + 1)); });
    expectItPlaysOn(before, hellos);
}

TEST_F(ClientHostTagTest, RandomBytesWhilePlayingChangeNothing) {
    ASSERT_NO_FATAL_FAILURE(play());
    SessionView const before = m_view.read();
    std::size_t const hellos = m_relay.hellos;
    std::mt19937 random{0x5EED};
    whilePlaying([&] {
        for (int i = 0; i < 10; ++i) {
            Bytes junk(1 + random() % 200);
            for (std::byte& b : junk) b = static_cast<std::byte>(random());
            if (std::ranges::find(k_untagged_host_messages,
                                  std::to_integer<std::uint8_t>(junk[0])) !=
                k_untagged_host_messages.end()) {
                continue;
            }
            m_relay.toClient(junk);
        }
    });
    expectItPlaysOn(before, hellos);
}

TEST_F(ClientHostTagTest, AForgedChallengeRightBehindTheWelcomeDoesNotSpoilTheJoin) {
    bool forged = false;
    m_relay.behind = [&](Bytes const& d) {
        if (forged || !starts(d, MessageType::k_welcome)) return;
        forged = true;
        m_relay.toClient(challengeWith(*m_relay.token + 1));
    };
    start();
    // With a wrong token the host would drop the request for a body, and the client the snapshots.
    ASSERT_TRUE(until([&] { return hasBody(); })) << "the client never got a body";
    ASSERT_TRUE(forged) << "test setup: no plain Welcome passed the relay";
    expectItTakesNewSnapshots();
}

// A refusal needs no tag, so anyone can send one.
TEST_F(ClientHostTagTest, ARefusalRightBehindTheWelcomeDoesNotEndTheSession) {
    bool forged = false;
    m_relay.behind = [&](Bytes const& d) {
        if (forged || !starts(d, MessageType::k_welcome)) return;
        forged = true;
        m_relay.toClient(encodeJoinRefused(JoinRefusalReason::k_kicked));
    };
    ASSERT_NO_FATAL_FAILURE(play());
    EXPECT_TRUE(forged) << "test setup: no plain Welcome passed the relay";
    EXPECT_EQ(m_view.read().connect.refusal, ConnectRefusal::k_none);
}

TEST_F(ClientHostTagTest, ARefusalRightAheadOfTheWelcomeEndsTheJoin) {
    m_relay.ahead = [&](Bytes const& d) {
        if (!starts(d, MessageType::k_welcome)) return;
        m_relay.toClient(encodeJoinRefused(JoinRefusalReason::k_kicked));
    };
    start();
    ASSERT_TRUE(until([&] { return m_view.read().connect.refusal != ConnectRefusal::k_none; }))
        << "the refusal never reached the view";
    EXPECT_EQ(m_view.read().connect.refusal, ConnectRefusal::k_kicked);
    EXPECT_FALSE(m_view.read().connect.connected);
    m_client.join();  // a refusal ends the thread by itself
}

// Someone who reads the traffic can tag what he sends. "Connected" would prove nothing: a client
// that took the forged Welcome would be connected too, and refuse every honest one as older.
TEST_F(ClientHostTagTest, SmokeAForgedWelcomeOfAnImpossibleTimeDoesNotSpoilTheJoin) {
    bool forged = false;
    m_relay.ahead = [&](Bytes const& d) {
        if (forged || !starts(d, MessageType::k_welcome)) return;
        forged = true;
        WorldState world = m_host->state();
        world.tick = tickFromNanos(k_max_wire_time_ns + 1);
        m_relay.signedToClient(
            encodeWelcome(decodeWelcomeAgentId(d), world, decodeWelcomeMapGeneration(d),
                          decodeWelcomeStreamEpoch(d), decodeWelcomeActionSeqFloor(d)));
    };
    ASSERT_NO_FATAL_FAILURE(play());
    EXPECT_TRUE(forged) << "test setup: no plain Welcome passed the relay";
}

// A k_reliable without a whole epoch does not stand in for the host.
TEST_F(ClientHostTagTest, ForgedOneByteBundlesDoNotHideThatTheHostIsGone) {
    ASSERT_NO_FATAL_FAILURE(play());
    expectItNoticesTheOutageBehind({static_cast<std::byte>(MessageType::k_reliable)});
}

// Nor does a whole one of another stream.
TEST_F(ClientHostTagTest, ForgedBundlesOfAnotherStreamDoNotHideThatTheHostIsGone) {
    ASSERT_NO_FATAL_FAILURE(play());
    ASSERT_TRUE(m_relay.hello_nonce.has_value()) << "test setup";
    expectItNoticesTheOutageBehind(encodeReliableBundle({.epoch = *m_relay.hello_nonce + 1000}));
}

// A new host on the same port has another secret, so the client's token and tag are worthless.
TEST_F(ClientHostTagTest, AClientFollowsAHostThatRestartsOnItsPort) {
    ASSERT_NO_FATAL_FAILURE(play());
    std::size_t const hellos = m_relay.hellos;
    std::optional<std::uint64_t> const old_token = m_relay.token;
    startHost(m_udp->localPort());
    ASSERT_TRUE(until([&] { return m_relay.hellos > hellos; }))
        << "the client never noticed that its host is another one";
    ASSERT_NO_FATAL_FAILURE(expectTheOutageEnds());
    EXPECT_NE(m_relay.token, old_token) << "test setup: the new host gave the old token";
}

// Its token is bound to the address it had, as after a NAT gives it a new port.
TEST_F(ClientHostTagTest, AClientWhoseAddressChangesGetsItsHostBack) {
    ASSERT_NO_FATAL_FAILURE(play());
    std::size_t const hellos = m_relay.hellos;
    std::optional<std::uint64_t> const old_token = m_relay.token;
    ASSERT_TRUE(m_relay.moveClient());
    ASSERT_TRUE(until([&] { return m_relay.hellos > hellos; }))
        << "the client never noticed that its host is out of reach";
    ASSERT_NO_FATAL_FAILURE(expectTheOutageEnds());
    EXPECT_NE(m_relay.token, old_token) << "test setup: the new address got the old token";
}

// The refusal must be readable before the client and the host agree on anything.
TEST_F(ClientHostTagTest, AClientOfAnotherVersionReadsTheRefusalOfAHostWithTags) {
    GameVersion const another = k_game_versions.end()[-2].version;
    m_relay.edits_hello = [&](Bytes& hello) {
        // Bytes 0..3 are the type and the version (encodeHello).
        std::ranges::copy_n(encodeHello(another).begin(), 4, hello.begin());
    };
    start();
    ASSERT_TRUE(until([&] { return m_view.read().connect.refusal != ConnectRefusal::k_none; }))
        << "the refusal never reached the view";
    ConnectProgress const progress = m_view.read().connect;
    EXPECT_EQ(progress.refusal, ConnectRefusal::k_version_mismatch);
    EXPECT_EQ(progress.server_version, k_game_version);
    EXPECT_FALSE(progress.connected);
    m_client.join();  // a refusal ends the thread by itself
}

// --- a host that no longer knows the client ------------------------------------------------------

// A warmup that outlasts the test, so that no phase change gives a body.
ModeRules longWarmup(ModeKind kind) {
    ModeRules rules = rulesFor(kind);
    rules.warmup_s = 600;
    return rules;
}

// A match with two teams. The client picks its team, or to watch, before it asks for a body.
class ClientRejoinTest : public ClientHostTagTest {
   protected:
    ClientRejoinTest() { m_rules = longWarmup(ModeKind::k_tdm); }

    void pickTeam(std::uint8_t team) {
        m_team.publish(TeamRequest{.request_id = ++m_team_requests, .team_id = team});
    }
    void pickToWatch() {
        m_team.publish(TeamRequest{.request_id = ++m_team_requests, .spectate = true});
    }
    void playOnTeamTwo() {
        pickTeam(2);
        startWithoutABody();
        ASSERT_TRUE(until([&] { return m_host->serverInfo().player_count == 1; }))
            << "the pick never reached the host";
        askForABody();
        ASSERT_TRUE(until([&] { return hasBodyOn(2); })) << "the client never got a body";
    }
    void watch() {
        pickToWatch();
        startWithoutABody();
        ASSERT_TRUE(until([&] { return pickOnThisStream() && watches(); }));
        ASSERT_NO_FATAL_FAILURE(expectItTakesAMatchState());
    }
    // `/mode` on the running host.
    void changeMode(ModeKind kind) {
        m_rules = longWarmup(kind);
        m_host->setModeRules(*m_rules);
        m_host->resetTeamsForNewMode();
    }
    void restartTheHost() {
        m_hellos_before = m_relay.hellos;
        startHost(m_udp->localPort());
    }

    [[nodiscard]] bool hasBodyOn(std::uint8_t team) const {
        SessionView const v = m_view.read();
        return v.local.has_body && v.local.state.spawn.team_id == team;
    }
    [[nodiscard]] bool watches() const {
        SessionView const v = m_view.read();
        return !v.local.has_body && v.local.bodiless_kind == ui::BodilessKind::k_watching &&
               v.local.server_team == k_spectator_team;
    }
    [[nodiscard]] std::uint32_t modeChanges() const { return m_view.read().local.mode_changes; }

    // The first team request on the stream of the newest Hello.
    [[nodiscard]] std::optional<TeamRequestData> pickOnThisStream() const {
        if (!m_relay.hello_nonce) return std::nullopt;
        for (auto const& [id, request] : m_relay.team_requests) {
            if (id.first == *m_relay.hello_nonce) return request;
        }
        return std::nullopt;
    }
    // The client has found a host that does not know it and has repeated its pick there.
    void expectItRepeatsItsPick() {
        ASSERT_TRUE(until([&] {
            return m_relay.hellos > m_hellos_before && pickOnThisStream().has_value();
        })) << "the client repeated no pick";
    }
    // One more request for a body is all it takes to play on `team` again.
    void expectOneSpawnRequestGivesABodyOn(std::uint8_t team) {
        ASSERT_NO_FATAL_FAILURE(expectItRepeatsItsPick());
        EXPECT_EQ(pickOnThisStream()->kind, TeamRequestKind::k_join_team);
        EXPECT_EQ(pickOnThisStream()->team_id, team);
        ASSERT_TRUE(until([&] { return !hasBody(); })) << "the old body is still shown";
        ASSERT_NO_FATAL_FAILURE(expectItTakesNewSnapshots(k_patience));
        EXPECT_FALSE(hasBody()) << "nobody asked for a body";
        askForABody();
        ASSERT_TRUE(until([&] { return hasBody(); })) << "the client never got a body";
        EXPECT_TRUE(hasBodyOn(team));
    }
    // A k_match_state reaches the client, and then a snapshot the view shows: so the view has taken
    // the match state too.
    void expectItTakesAMatchState() {
        std::size_t const before = m_relay.passed[MessageType::k_match_state];
        ASSERT_TRUE(until([&] { return m_relay.passed[MessageType::k_match_state] > before; }))
            << "test setup: the host sent no match state";
        ASSERT_NO_FATAL_FAILURE(expectItTakesNewSnapshots(k_patience));
    }
    // The published count leaves `before`, by one, and stays there.
    void expectOneModeChangeAfter(std::uint32_t before) {
        ASSERT_TRUE(until([&] { return modeChanges() != before; })) << "no mode change shown";
        EXPECT_EQ(modeChanges(), before + 1);
        ASSERT_NO_FATAL_FAILURE(expectItTakesAMatchState());
        EXPECT_EQ(modeChanges(), before + 1);
    }

    std::size_t m_hellos_before = 0;
    std::uint64_t m_team_requests = 0;
};

TEST_F(ClientRejoinTest, SmokeAfterAHostRestartOneSpawnRequestGivesABodyOnTheOldTeam) {
    ASSERT_NO_FATAL_FAILURE(playOnTeamTwo());
    restartTheHost();
    ASSERT_NO_FATAL_FAILURE(expectOneSpawnRequestGivesABodyOn(2));
}

TEST_F(ClientRejoinTest, AfterAnAddressChangeOneSpawnRequestGivesABodyOnTheOldTeam) {
    ASSERT_NO_FATAL_FAILURE(playOnTeamTwo());
    m_hellos_before = m_relay.hellos;
    ASSERT_TRUE(m_relay.moveClient());
    ASSERT_NO_FATAL_FAILURE(expectOneSpawnRequestGivesABodyOn(2));
}

// The request waits for the new host's Welcome and then goes out behind the repeated pick.
TEST_F(ClientRejoinTest, ASpawnRequestDuringTheOutageGivesABodyOnTheOldTeam) {
    ASSERT_NO_FATAL_FAILURE(playOnTeamTwo());
    m_relay.loses = {MessageType::k_welcome};
    restartTheHost();
    ASSERT_TRUE(until([&] { return m_relay.hellos > m_hellos_before; })) << "no outage declared";
    askForABody();
    std::size_t const hellos = m_relay.hellos;
    ASSERT_TRUE(until([&] { return m_relay.hellos > hellos; }));
    ASSERT_TRUE(m_host->clientIds().empty()) << "test setup: the new host knows the client";

    m_relay.loses.clear();
    ASSERT_TRUE(until([&] { return !m_host->clientIds().empty(); })) << "the host gave no body";
    ASSERT_NO_FATAL_FAILURE(expectItTakesNewSnapshots(k_patience));
    EXPECT_TRUE(hasBodyOn(2));
}

TEST_F(ClientRejoinTest, APlayerTheServerMovedRejoinsOnTheTeamItWasMovedTo) {
    ASSERT_NO_FATAL_FAILURE(playOnTeamTwo());
    ASSERT_TRUE(m_host->forceTeam(m_host->clientIds().front(), 1)) << "test setup";
    ASSERT_TRUE(until([&] { return m_view.read().local.server_team == 1; }));
    restartTheHost();
    ASSERT_NO_FATAL_FAILURE(expectOneSpawnRequestGivesABodyOn(1));
}

// A joiner that has picked nothing counts as a spectator as well, so the host's count alone does
// not tell a choice.
TEST_F(ClientRejoinTest, AWatcherIsASpectatorByChoiceAgainAfterAHostRestart) {
    ASSERT_NO_FATAL_FAILURE(watch());
    restartTheHost();
    ASSERT_NO_FATAL_FAILURE(expectItRepeatsItsPick());
    EXPECT_EQ(pickOnThisStream()->kind, TeamRequestKind::k_spectate);
    ASSERT_NO_FATAL_FAILURE(expectItTakesAMatchState());
    EXPECT_EQ(m_host->serverInfo().spectator_count, 1);
    EXPECT_EQ(m_host->serverInfo().player_count, 0);
    EXPECT_TRUE(watches());
}

// The host answers the first spawn on the held stream, and the Hello of the outage with the id it
// kept.
TEST_F(ClientRejoinTest, AHostThatKeptThePlayerGetsItsPickOnce) {
    ASSERT_NO_FATAL_FAILURE(playOnTeamTwo());
    std::vector<std::uint64_t> const ids = m_host->clientIds();
    std::size_t const hellos = m_relay.hellos;
    // The host stands still meanwhile, so it cannot give the player up.
    m_relay.passes = false;
    auto const deadline = Clock::now() + k_patience;
    while (m_relay.hellos == hellos) {
        ASSERT_LT(Clock::now(), deadline) << "the client never noticed the outage";
        std::this_thread::sleep_for(milliseconds(10));
        m_relay.passUp();
    }
    m_relay.passes = true;
    ASSERT_TRUE(until([&] { return m_relay.welcomed == m_relay.hello_nonce; }))
        << "the host never answered the Hello of the outage";
    ASSERT_NO_FATAL_FAILURE(expectItTakesAMatchState());
    ASSERT_EQ(m_host->clientIds(), ids) << "test setup: the host gave the player up";
    EXPECT_TRUE(hasBodyOn(2));
    EXPECT_EQ(m_relay.team_requests.size(), 1U);
}

// --- mode changes across a rejoin ----------------------------------------------------------------

// The match state that answers the Hello is the first one: a change right behind it counts.
TEST_F(ClientRejoinTest, AModeChangeRightAfterTheJoinCounts) {
    // The repeats of the match state are lost until then, however long the join takes.
    m_relay.behind = [&](Bytes const& d) {
        if (starts(d, MessageType::k_match_state)) m_relay.loses = {MessageType::k_match_state};
    };
    pickToWatch();
    startWithoutABody();
    ASSERT_TRUE(until([&] { return pickOnThisStream() && watches(); }));
    ASSERT_NO_FATAL_FAILURE(expectItTakesNewSnapshots(k_patience));
    m_relay.behind = nullptr;
    m_relay.loses.clear();
    SessionView const before = m_view.read();
    changeMode(ModeKind::k_ctf);
    ASSERT_NO_FATAL_FAILURE(expectItTakesAMatchState());
    EXPECT_EQ(m_view.read().match.mode, ModeKind::k_ctf);
    EXPECT_EQ(modeChanges(), before.local.mode_changes + 1)
        << "before the change the view showed the mode " << modeName(before.match.mode)
        << ", announced " << before.match.mode_announced;
}

TEST_F(ClientRejoinTest, AHostRestartInTheSameModeIsNoModeChangeAndTheNextOneCountsOnce) {
    ASSERT_NO_FATAL_FAILURE(watch());
    std::uint32_t const at_first = modeChanges();
    changeMode(ModeKind::k_tdm);
    ASSERT_TRUE(until([&] { return modeChanges() == at_first + 1; }));
    pickToWatch();
    ASSERT_TRUE(until([&] { return watches(); }));

    restartTheHost();
    ASSERT_NO_FATAL_FAILURE(expectItRepeatsItsPick());
    ASSERT_NO_FATAL_FAILURE(expectItTakesAMatchState());
    EXPECT_EQ(modeChanges(), at_first + 1);
    EXPECT_TRUE(watches());

    changeMode(ModeKind::k_tdm);
    ASSERT_NO_FATAL_FAILURE(expectOneModeChangeAfter(at_first + 1));
    EXPECT_FALSE(watches()) << "a mode change ends watching by choice";
}

TEST_F(ClientRejoinTest, AHostRestartInAnotherModeIsOneModeChange) {
    ASSERT_NO_FATAL_FAILURE(watch());
    std::uint32_t const at_first = modeChanges();
    changeMode(ModeKind::k_tdm);
    ASSERT_TRUE(until([&] { return modeChanges() == at_first + 1; }));
    pickToWatch();
    ASSERT_TRUE(until([&] { return watches(); }));

    m_rules = longWarmup(ModeKind::k_ctf);
    restartTheHost();
    ASSERT_NO_FATAL_FAILURE(expectOneModeChangeAfter(at_first + 1));
    EXPECT_EQ(m_view.read().match.mode, ModeKind::k_ctf);
    EXPECT_FALSE(watches()) << "a mode change ends watching by choice";
}

// The Welcome of the spawn carries an agent id: it leaves the count to the next match state.
TEST_F(ClientRejoinTest, AMatchStateLostBehindTheWelcomeIsMadeUpForByTheNextOneAfterTheSpawn) {
    ASSERT_NO_FATAL_FAILURE(playOnTeamTwo());
    ASSERT_NO_FATAL_FAILURE(expectItTakesAMatchState());
    std::uint32_t const at_first = modeChanges();
    changeMode(ModeKind::k_tdm);
    ASSERT_TRUE(until([&] { return modeChanges() == at_first + 1; }));

    m_relay.loses = {MessageType::k_match_state};
    restartTheHost();
    ASSERT_NO_FATAL_FAILURE(expectOneSpawnRequestGivesABodyOn(2));
    EXPECT_GT(m_relay.lost[MessageType::k_match_state], 0U) << "test setup";
    EXPECT_EQ(modeChanges(), at_first + 1);

    m_relay.loses.clear();
    ASSERT_NO_FATAL_FAILURE(expectItTakesAMatchState());
    EXPECT_EQ(modeChanges(), at_first + 1);
    changeMode(ModeKind::k_tdm);
    ASSERT_NO_FATAL_FAILURE(expectOneModeChangeAfter(at_first + 1));
}

// The new host has changed its mode twice by then, which makes no difference.
TEST_F(ClientRejoinTest, AMatchStateAheadOfTheWelcomeIsShownButNotCounted) {
    ASSERT_NO_FATAL_FAILURE(watch());
    std::uint32_t const before = modeChanges();
    m_relay.loses = {MessageType::k_welcome};
    restartTheHost();
    changeMode(ModeKind::k_ctf);
    changeMode(ModeKind::k_ctf);
    ASSERT_TRUE(until([&] { return m_view.read().match.mode == ModeKind::k_ctf; }))
        << "the new host's match state is not shown";
    std::size_t const shown = m_relay.passed[MessageType::k_match_state];
    ASSERT_TRUE(until([&] { return m_relay.passed[MessageType::k_match_state] > shown + 1; }));
    EXPECT_GT(m_relay.lost[MessageType::k_welcome], 0U) << "test setup";
    EXPECT_EQ(modeChanges(), before);
    EXPECT_TRUE(watches());

    m_relay.loses.clear();
    ASSERT_NO_FATAL_FAILURE(expectOneModeChangeAfter(before));
}

}  // namespace
}  // namespace unbound
