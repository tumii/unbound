/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// What a joined client confirms to its host: a real client thread (runClientThread) against a
// GameHost over loopback UDP, one host tick per 10 ms, seen on the host's end of the link.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_ack.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr std::uint64_t k_first_bot_id = 100;
constexpr int k_bots = 2;
// Until an outage is declared and answered; no more than a bound on a failing run.
constexpr milliseconds k_patience{15'000};
// The bounds around the documented 3 s of silence that declare an outage.
constexpr milliseconds k_no_outage_before{2'900};
constexpr milliseconds k_outage_by{4'500};

// The host's end of the link: notes what the client sends and which snapshots it was sent.
class UplinkRecorder final : public Channel {
   public:
    explicit UplinkRecorder(Channel& inner) : m_inner(inner) {}

    std::vector<InputsMessage> inputs;
    std::vector<ReliableBundle> bundles;
    std::optional<std::uint32_t> hello_nonce;    // of the newest Hello
    std::optional<std::uint32_t> welcome_epoch;  // of the newest plain Welcome sent
    std::optional<std::int64_t> newest_base;     // of the newest snapshot part sent
    // k_inputs that name a tick no snapshot of their map generation was sent for.
    int inputs_naming_no_snapshot = 0;
    // Nothing passes in either direction; what the client sends is still noted.
    bool silent = false;
    Clock::time_point last_sent;  // when the newest datagram that passed went out

    void sendTo(PeerId peer, Bytes payload) override {
        if (silent) return;
        noteSent(payload);
        last_sent = Clock::now();
        m_inner.sendTo(peer, std::move(payload));
    }
    void broadcast(Bytes payload) override {
        if (silent) return;
        noteSent(payload);
        last_sent = Clock::now();
        m_inner.broadcast(std::move(payload));
    }
    std::vector<Datagram> receive() override {
        std::vector<Datagram> got = m_inner.receive();
        for (Datagram const& d : got) noteReceived(d.bytes);
        if (silent) got.clear();
        return got;
    }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }

    [[nodiscard]] std::size_t bareAcks() const {
        return static_cast<std::size_t>(std::ranges::count_if(
            bundles, [](ReliableBundle const& b) { return b.entries.empty(); }));
    }
    void forget() {
        inputs.clear();
        bundles.clear();
    }
    // A new host sends from now on: a tick of the old one's snapshots names none of its own.
    void forgetSnapshots() {
        m_snapshots.clear();
        newest_base.reset();
        inputs_naming_no_snapshot = 0;
    }

   private:
    void noteSent(Bytes const& dg) {
        if (dg.empty()) return;
        if (messageType(dg) == MessageType::k_welcome) welcome_epoch = decodeWelcomeStreamEpoch(dg);
        if (messageType(dg) != MessageType::k_snapshot_part) return;
        SnapshotPartHeader const h = decodeSnapshotPartHeader(dg);
        m_snapshots[h.map_generation].insert(h.tick_ns);
        newest_base = h.base_tick_ns;
    }
    void noteReceived(Bytes const& dg) {
        if (dg.empty()) return;
        switch (messageType(dg)) {
            case MessageType::k_hello:
                hello_nonce = decodeHelloNonce(dg);
                break;
            case MessageType::k_reliable:
                bundles.push_back(decodeReliableBundle(dg));
                break;
            case MessageType::k_inputs: {
                InputsMessage const m = decodeInputsMessage(dg);
                inputs.push_back(m);
                if (m.acks.snapshot_tick_ns &&
                    !m_snapshots[m.map_generation].contains(*m.acks.snapshot_tick_ns)) {
                    ++inputs_naming_no_snapshot;
                }
                break;
            }
            default:
                break;
        }
    }
    Channel& m_inner;
    std::map<std::uint32_t, std::set<std::int64_t>> m_snapshots;
};

class ClientUplinkAcksTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            m_udp.emplace(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP here: " << e.what();
        }
        // The client finds a new map under the working directory (platform/paths.hpp).
        m_old_directory = std::filesystem::current_path();
        std::filesystem::path const directory =
            std::filesystem::path(::testing::TempDir()) /
            ::testing::UnitTest::GetInstance()->current_test_info()->name();
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory / "maps");
        std::filesystem::current_path(directory);

        m_wire.emplace(*m_udp);
        startHost();
    }
    void TearDown() override {
        m_client = {};
        if (!m_old_directory.empty()) std::filesystem::current_path(m_old_directory);
    }

    // A host on the first map whose clock starts at zero, in place of the one before.
    void startHost() {
        m_host.emplace(
            m_map, worldWithBots(), &*m_wire,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            256, 5);
        m_host->configureServerInfo("test", "flat", 8, /*local_player_is_playing=*/false);
        letBotsFire();
    }

    // Starts the client on the map the host names `map_name` and waits until it is connected.
    void join(std::string const& map_name) {
        m_client = std::jthread(
            runClientThread, &m_input, &m_view, &m_respawn, &m_identity, &m_team, &m_suicide,
            &m_chat, &m_sounds, &m_scenes, &m_map, map_name, std::string("127.0.0.1"),
            m_udp->localPort(), PlayerIdentity{}, /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);
        ASSERT_TRUE(until([&] { return m_view.read().connect.connected; })) << "never connected";
    }
    void spawn() {
        Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
        m_respawn.publish(RespawnRequest{/*request_id=*/1,
                                         makeSpawnState(m_map, 0.0, 0.0, loadout, 0 * ns), loadout,
                                         Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
        ASSERT_TRUE(until([&] { return m_view.read().local.has_body; })) << "no body";
    }

    // One host tick per 10 ms.
    void step() {
        m_next = std::max(m_next + milliseconds(10), Clock::now() - milliseconds(50));
        std::this_thread::sleep_until(m_next);
        m_host->poll();
        m_host->tick();
    }
    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) step();
    }
    template <typename Done>
    [[nodiscard]] bool until(Done done) {
        auto const deadline = Clock::now() + k_patience;
        while (Clock::now() < deadline) {
            if (done()) return true;
            step();
        }
        return done();
    }

    static WorldState worldWithBots() {
        WorldState w;
        for (int i = 0; i < k_bots; ++i) {
            w.agents.push_back(makeAgent(100'000.0 + 5'000.0 * i, 0.0,
                                         k_first_bot_id + static_cast<std::uint64_t>(i)));
        }
        return w;
    }
    // The bots hold their triggers down, away from where the client stands.
    void letBotsFire() {
        PlayerInputState fire;
        fire.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        fire.intents.fire_pressed = true;
        fire.controls.fire_held = true;
        fire.controls.aim_target = Vec3Point<ExactLength>{300'000 * mm, 0 * mm, 1000 * mm};
        for (int i = 0; i < k_bots; ++i) {
            m_host->setBotInput(k_first_bot_id + static_cast<std::uint64_t>(i), fire);
        }
    }

    // The named snapshot ticks of the recorded inputs never fall and end above where they began,
    // and each was sent on the map the datagram names.
    void expectRisingSnapshotTicks() const {
        std::optional<std::int64_t> last;
        std::optional<std::int64_t> first;
        for (InputsMessage const& m : m_wire->inputs) {
            std::optional<std::int64_t> const named = m.acks.snapshot_tick_ns;
            if (last) EXPECT_TRUE(named.has_value()) << "it forgot its newest tick";
            if (!named) continue;
            if (last) EXPECT_GE(*named, *last);
            if (!first) first = named;
            last = named;
        }
        ASSERT_TRUE(last.has_value()) << "no snapshot tick was named";
        EXPECT_GT(*last, *first);
        EXPECT_EQ(m_wire->inputs_naming_no_snapshot, 0);
    }

    GameMap const m_map = makeFlatMap();
    std::filesystem::path m_old_directory;
    std::optional<UdpChannel> m_udp;
    std::optional<UplinkRecorder> m_wire;
    std::optional<GameHost> m_host;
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

// Smoke: while the bots' events keep the client owing acks, its inputs carry them all, and the only
// bundles are those of a chat line it says.
TEST_F(ClientUplinkAcksTest, APlayingClientAcksInItsInputsAndBundlesOnlyItsChatLine) {
    ASSERT_NO_FATAL_FAILURE(join("flat"));
    ASSERT_NO_FATAL_FAILURE(spawn());
    run(5);  // what was on its way at the spawn
    m_wire->forget();
    run(40);  // what the join queued is through
    EXPECT_EQ(m_wire->bareAcks(), 0U);
    m_wire->forget();

    std::string const text = "one line";
    run(50);
    m_chat.publish(ChatRequest{/*request_id=*/1, ChatScope::k_all, text});
    run(150);

    ASSERT_GT(m_wire->inputs.size(), 100U);
    ASSERT_TRUE(m_wire->welcome_epoch.has_value());
    std::uint64_t acked = 0;
    for (InputsMessage const& m : m_wire->inputs) {
        EXPECT_EQ(m.acks.reliable.epoch, *m_wire->welcome_epoch);
        EXPECT_GE(m.acks.reliable.ack, acked) << "the ack fell";
        acked = std::max(acked, m.acks.reliable.ack);
    }
    EXPECT_GT(acked, m_wire->inputs.front().acks.reliable.ack) << "the events are acked";
    expectRisingSnapshotTicks();

    std::set<std::uint64_t> chat_seqs;
    for (ReliableBundle const& b : m_wire->bundles) {
        EXPECT_FALSE(b.entries.empty()) << "a bundle that only acks";
        for (ReliableEntry const& e : b.entries) {
            EXPECT_EQ(messageType(e.bytes), MessageType::k_chat);
            chat_seqs.insert(e.seq);
        }
    }
    EXPECT_EQ(chat_seqs.size(), 1U);
    SessionView const view = m_view.read();
    EXPECT_EQ(std::ranges::count_if(*view.chat, [&](auto const& l) { return l.text == text; }), 1)
        << "the line came back once";
}

TEST_F(ClientUplinkAcksTest, AfterAMapChangeTheNamedTicksAreOfTheNewMap) {
    ASSERT_NO_FATAL_FAILURE(join("flat"));
    ASSERT_NO_FATAL_FAILURE(spawn());
    run(50);
    ASSERT_TRUE(m_wire->inputs.back().acks.snapshot_tick_ns.has_value()) << "test setup";
    saveMap(m_map, "maps/uplink_acks.map.ubd");
    m_host->changeMap("uplink_acks", m_map, worldWithBots());
    letBotsFire();
    std::uint32_t const generation = m_host->mapGeneration();
    ASSERT_TRUE(until([&] { return m_wire->inputs.back().map_generation == generation; }))
        << "no inputs on the new map";
    run(50);
    std::erase_if(m_wire->inputs,
                  [&](InputsMessage const& m) { return m.map_generation != generation; });
    expectRisingSnapshotTicks();
}

// The Welcome of the handshake is the only one a client that never spawns gets.
TEST_F(ClientUplinkAcksTest, ASpectatorOfAHostThatChangedItsMapBeforeNamesSnapshots) {
    saveMap(m_map, "maps/uplink_acks.map.ubd");
    m_host->changeMap("uplink_acks", m_map, worldWithBots());
    letBotsFire();
    ASSERT_NE(m_host->mapGeneration(), 0U);
    ASSERT_NO_FATAL_FAILURE(join("maps/uplink_acks.map.ubd"));
    run(100);
    ASSERT_FALSE(m_view.read().local.has_body);
    ASSERT_FALSE(m_wire->inputs.empty());
    EXPECT_EQ(m_wire->inputs.back().map_generation, m_host->mapGeneration());
    expectRisingSnapshotTicks();
    EXPECT_TRUE(m_wire->newest_base.has_value()) << "so its snapshots are deltas";
}

// The Welcome of a map change comes twice, plain and reliable; without a body no spawn Welcome
// follows.
TEST_F(ClientUplinkAcksTest, ASpectatorNamesSnapshotsOfTheNewMapAfterAMapChange) {
    ASSERT_NO_FATAL_FAILURE(join("flat"));
    run(20);
    saveMap(m_map, "maps/uplink_acks.map.ubd");
    m_host->changeMap("uplink_acks", m_map, worldWithBots());
    letBotsFire();
    std::uint32_t const generation = m_host->mapGeneration();
    ASSERT_TRUE(until([&] {
        return !m_wire->inputs.empty() && m_wire->inputs.back().map_generation == generation;
    })) << "no inputs on the new map";
    run(50);
    ASSERT_FALSE(m_view.read().local.has_body);
    std::erase_if(m_wire->inputs,
                  [&](InputsMessage const& m) { return m.map_generation != generation; });
    expectRisingSnapshotTicks();
}

TEST_F(ClientUplinkAcksTest, AnOutageIsDeclaredAfterThreeSecondsWithoutADatagram) {
    ASSERT_NO_FATAL_FAILURE(join("flat"));
    ASSERT_NO_FATAL_FAILURE(spawn());
    run(20);
    std::optional<std::uint32_t> const nonce = m_wire->hello_nonce;
    m_wire->silent = true;
    ASSERT_TRUE(until([&] { return m_wire->hello_nonce != nonce; })) << "no outage was declared";
    auto const silence = Clock::now() - m_wire->last_sent;
    EXPECT_GE(silence, k_no_outage_before);
    EXPECT_LE(silence, k_outage_by);
}

TEST_F(ClientUplinkAcksTest, AfterAnOutageItAcksInTheNewEpochAndNothingDuringIt) {
    ASSERT_NO_FATAL_FAILURE(join("flat"));
    ASSERT_NO_FATAL_FAILURE(spawn());
    run(20);
    std::uint32_t const old_epoch = m_wire->inputs.back().acks.reliable.epoch;
    ASSERT_EQ(m_wire->hello_nonce, std::optional{old_epoch}) << "test setup";
    m_wire->silent = true;
    ASSERT_TRUE(until([&] { return m_wire->hello_nonce != std::optional{old_epoch}; }))
        << "test setup: no outage was declared";
    m_wire->forget();
    // Not even an own payload goes out.
    m_chat.publish(ChatRequest{/*request_id=*/1, ChatScope::k_all, "said in the outage"});
    run(100);
    EXPECT_TRUE(m_wire->inputs.empty());
    EXPECT_TRUE(m_wire->bundles.empty());

    m_wire->newest_base.reset();
    m_wire->silent = false;
    ASSERT_TRUE(until([&] { return m_wire->newest_base.has_value(); }))
        << "the snapshots never became deltas again";
    run(20);
    ASSERT_FALSE(m_wire->inputs.empty());
    ASSERT_NE(m_wire->welcome_epoch, std::optional{old_epoch});
    for (InputsMessage const& m : m_wire->inputs) {
        EXPECT_EQ(m.acks.reliable.epoch, *m_wire->welcome_epoch);
    }
    expectRisingSnapshotTicks();
}

// The restarted host has the map generation the client holds, and a clock behind the old one's.
TEST_F(ClientUplinkAcksTest, AfterAnOutageItNamesTheLowerTicksOfARestartedHost) {
    ASSERT_NO_FATAL_FAILURE(join("flat"));
    run(200);
    ASSERT_FALSE(m_wire->inputs.empty());
    std::optional<std::int64_t> const old_tick = m_wire->inputs.back().acks.snapshot_tick_ns;
    ASSERT_TRUE(old_tick.has_value()) << "test setup";
    std::uint32_t const generation = m_host->mapGeneration();
    std::optional<std::uint32_t> const nonce = m_wire->hello_nonce;
    m_wire->silent = true;
    ASSERT_TRUE(until([&] { return m_wire->hello_nonce != nonce; }))
        << "test setup: no outage was declared";

    startHost();
    ASSERT_EQ(m_host->mapGeneration(), generation) << "test setup";
    m_wire->forget();
    m_wire->forgetSnapshots();
    m_wire->silent = false;
    ASSERT_TRUE(until([&] {
        return !m_wire->inputs.empty() && m_wire->inputs.back().acks.snapshot_tick_ns.has_value();
    })) << "no snapshot of the new host was named";
    EXPECT_LT(*m_wire->inputs.back().acks.snapshot_tick_ns, *old_tick)
        << "it waited for the old host's tick";
    run(50);
    expectRisingSnapshotTicks();
    EXPECT_TRUE(m_wire->newest_base.has_value()) << "so its snapshots are deltas";
}

}  // namespace
}  // namespace unbound
