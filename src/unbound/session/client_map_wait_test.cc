/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// runClientThread between a map change's session info and its Welcome (client_session.hpp: "The
// first Hello of that wait goes out 500 ms after the new map is loaded, the next ones every
// 500 ms"): a real client thread against a GameHost over loopback UDP, one host tick per 10 ms. The
// new map is a tiny file or, for a slow load, a named pipe the test feeds late.

#include <fcntl.h>
#include <gtest/gtest.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/udp_channel.hpp"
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
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

// The bounds around the documented 500 ms.
constexpr milliseconds k_no_hello_before{400};
constexpr milliseconds k_hello_by{700};
constexpr milliseconds k_slow_load{700};
constexpr milliseconds k_patience{5000};
std::string const k_first_map = "flat";
std::string const k_new_stem = "map_wait";
std::string const k_new_map = "maps/map_wait.map.ubd";
std::string const k_password = "pw";

// The host's end of the link: notes when each Hello arrives and, while `hold` is set, keeps every
// datagram that carries a Welcome, plain or in a reliable bundle, until release().
class WelcomeHoldingChannel final : public Channel {
   public:
    explicit WelcomeHoldingChannel(Channel& inner) : m_inner(inner) {}

    bool hold = false;
    std::vector<Clock::time_point> hellos;

    // Loses this share of what the host sends, never a Welcome that `hold` keeps.
    int loss_percent = 0;
    // The rounds whose k_fire went out past a held Welcome.
    std::set<std::uint64_t> fires_past_the_welcome;

    void sendTo(PeerId peer, Bytes payload) override {
        if (hold && carriesAWelcome(payload)) {
            m_held.emplace_back(peer, std::move(payload));
        } else if (static_cast<int>(m_random() % 100) >= loss_percent) {
            if (hold && !m_held.empty()) noteFires(payload);
            m_inner.sendTo(peer, std::move(payload));
        }
    }
    void broadcast(Bytes payload) override { m_inner.broadcast(std::move(payload)); }
    std::vector<Datagram> receive() override {
        std::vector<Datagram> got = m_inner.receive();
        for (Datagram const& d : got) {
            if (!d.bytes.empty() && messageType(d.bytes) == MessageType::k_hello) {
                hellos.push_back(Clock::now());
            }
        }
        return got;
    }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }

    [[nodiscard]] std::size_t heldCount() const { return m_held.size(); }
    void release() {
        hold = false;
        for (auto& [peer, payload] : m_held) m_inner.sendTo(peer, std::move(payload));
        m_held.clear();
    }

   private:
    static bool carriesAWelcome(Bytes const& payload) {
        if (payload.empty()) return false;
        if (messageType(payload) == MessageType::k_welcome) return true;
        if (messageType(payload) != MessageType::k_reliable) return false;
        ReliableBundle const bundle = decodeReliableBundle(payload);
        return std::ranges::any_of(bundle.entries, [](ReliableEntry const& e) {
            return !e.bytes.empty() &&
                   e.bytes.front() == static_cast<std::byte>(MessageType::k_welcome);
        });
    }
    void noteFires(Bytes const& payload) {
        if (payload.empty() || messageType(payload) != MessageType::k_reliable) return;
        for (ReliableEntry const& entry : decodeReliableBundle(payload).entries) {
            if (entry.bytes.empty() ||
                entry.bytes.front() != static_cast<std::byte>(MessageType::k_game_events)) {
                continue;
            }
            for (NetGameEvent const& e : decodeGameEvents(entry.bytes)) {
                if (e.kind == NetEventKind::k_fire) fires_past_the_welcome.insert(e.projectile_id);
            }
        }
    }
    Channel& m_inner;
    std::mt19937 m_random{0x5EED};
    std::vector<std::pair<PeerId, Bytes>> m_held;
};

class ClientMapWaitTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            m_udp.emplace(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP here: " << e.what();
        }
        // The client finds the new map under the working directory (platform/paths.hpp).
        m_old_directory = std::filesystem::current_path();
        std::filesystem::path const directory =
            std::filesystem::path(::testing::TempDir()) /
            ::testing::UnitTest::GetInstance()->current_test_info()->name();
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory / "maps");
        std::filesystem::current_path(directory);

        m_link.emplace(*m_udp);
        m_host.emplace(
            m_map, WorldState{}, &*m_link,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            256, 5);
        m_host->configureServerInfo("test", k_first_map, 8, /*local_player_is_playing=*/false);
        m_host->setAdminPassword(k_password);
        m_client = std::jthread(
            runClientThread, &m_input, &m_view, &m_respawn, &m_identity, &m_team, &m_suicide,
            &m_chat, &m_sounds, &m_scenes, &m_map, k_first_map, std::string("127.0.0.1"),
            m_udp->localPort(), PlayerIdentity{}, /*replay_buffer=*/nullptr, replay::Settings{},
            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);
        ASSERT_TRUE(until([&] { return m_view.read().connect.connected; })) << "never connected";
        run(milliseconds(100));
    }
    void TearDown() override {
        // A load still blocked on the pipe ends with it.
        if (m_pipe < 0) m_pipe = ::open(k_new_map.c_str(), O_WRONLY | O_NONBLOCK);
        if (m_pipe >= 0) ::close(m_pipe);
        m_client = {};
        if (!m_old_directory.empty()) std::filesystem::current_path(m_old_directory);
    }

    // --- time, one host tick per 10 ms ---

    void step() {
        m_next = std::max(m_next + milliseconds(10), Clock::now() - milliseconds(50));
        std::this_thread::sleep_until(m_next);
        m_host->poll();
        m_host->tick();
    }
    void run(milliseconds span) {
        auto const end = Clock::now() + span;
        while (Clock::now() < end) step();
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

    // --- the map change ---

    // The host goes to the new map, whose file loads at once.
    void changeToASmallMap() {
        saveMap(m_map, k_new_map);
        m_host->changeMap(k_new_stem, m_map, WorldState{});
    }
    // The host goes to the new map and the client's load of it takes k_slow_load; `loaded` is when
    // the last byte of the file came.
    void changeToASlowMap(Clock::time_point& loaded) {
        std::string const file = "source.map.ubd";
        saveMap(m_map, file);
        std::ifstream in(file, std::ios::binary);
        std::string const bytes{std::istreambuf_iterator<char>(in),
                                std::istreambuf_iterator<char>()};
        ASSERT_EQ(::mkfifo(k_new_map.c_str(), 0600), 0);
        m_host->changeMap(k_new_stem, m_map, WorldState{});
        // Opening the write end succeeds once the client has the read end open.
        ASSERT_TRUE(until([&] {
            m_pipe = ::open(k_new_map.c_str(), O_WRONLY | O_NONBLOCK);
            return m_pipe >= 0;
        })) << "the client never loaded the new map";
        run(k_slow_load);
        ASSERT_EQ(::write(m_pipe, bytes.data(), bytes.size()), static_cast<ssize_t>(bytes.size()));
        ::close(std::exchange(m_pipe, -1));
        loaded = Clock::now();
    }

    // Hello number `seen` (from 0) comes no sooner than k_no_hello_before after `from`, and by
    // k_hello_by after it.
    void expectHelloAfter(Clock::time_point from, std::size_t seen) {
        ASSERT_TRUE(until([&] { return m_link->hellos.size() > seen; })) << "no Hello at all";
        EXPECT_GE(m_link->hellos[seen] - from, k_no_hello_before);
        EXPECT_LE(m_link->hellos[seen] - from, k_hello_by);
    }

    // The client is in the new map's match: a spawn request gets it a body there.
    void expectItSpawnsOnTheNewMap() {
        Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
        m_respawn.publish(RespawnRequest{/*request_id=*/1,
                                         makeSpawnState(m_map, 0.0, 0.0, loadout, 0 * ns), loadout,
                                         Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
        EXPECT_TRUE(until([&] { return m_view.read().local.has_body; })) << "no body";
        EXPECT_EQ(m_view.read().session.map_name, k_new_map);
    }

    [[nodiscard]] bool showsLine(std::string_view text) const {
        SessionView const v = m_view.read();
        return std::ranges::any_of(*v.chat, [&](auto const& line) { return line.text == text; });
    }

    GameMap const m_map = makeFlatMap();
    std::filesystem::path m_old_directory;
    std::optional<UdpChannel> m_udp;
    std::optional<WelcomeHoldingChannel> m_link;
    std::optional<GameHost> m_host;
    int m_pipe = -1;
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

TEST_F(ClientMapWaitTest, WithoutAWelcomeItRepeatsItsHelloAndRecovers) {
    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    auto const changed = Clock::now();
    changeToASmallMap();
    ASSERT_NO_FATAL_FAILURE(expectHelloAfter(changed, seen));
    ASSERT_GT(m_link->heldCount(), 0u) << "test setup: the Welcome was held back";
    ASSERT_NO_FATAL_FAILURE(expectHelloAfter(m_link->hellos[seen], seen + 1));
    m_link->release();
    expectItSpawnsOnTheNewMap();
}

TEST_F(ClientMapWaitTest, TheWaitCountsFromTheEndOfASlowLoad) {
    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    Clock::time_point loaded;
    ASSERT_NO_FATAL_FAILURE(changeToASlowMap(loaded));
    ASSERT_NO_FATAL_FAILURE(expectHelloAfter(loaded, seen));
    m_link->release();
    expectItSpawnsOnTheNewMap();
}

TEST_F(ClientMapWaitTest, ASlowLoadWithTheWelcomeAlreadyInTheSocketSendsNoHello) {
    std::size_t const seen = m_link->hellos.size();
    Clock::time_point loaded;
    ASSERT_NO_FATAL_FAILURE(changeToASlowMap(loaded));
    run(k_hello_by);
    EXPECT_EQ(m_link->hellos.size(), seen);
    expectItSpawnsOnTheNewMap();
    EXPECT_EQ(m_link->hellos.size(), seen);
}

// A Hello of the wait would restart the stream, which ends the admin hold (game_host.hpp).
TEST_F(ClientMapWaitTest, AnAdminWithoutAnAgentIdStaysAdminWhenTheWelcomeIsLate) {
    m_chat.publish(ChatRequest{/*request_id=*/1, ChatScope::k_all, "/admin " + k_password});
    ASSERT_TRUE(until([&] { return showsLine("you are admin"); })) << "test setup: no admin";
    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    changeToASmallMap();
    run(milliseconds(200));
    ASSERT_GT(m_link->heldCount(), 0u) << "test setup: the Welcome was held back";
    m_link->release();
    run(k_hello_by);
    EXPECT_EQ(m_link->hellos.size(), seen);
    expectItSpawnsOnTheNewMap();
    ASSERT_EQ(m_host->clientIds().size(), 1u);
    EXPECT_TRUE(m_host->isAdmin(m_host->clientIds().front()));
}

// The shots reach the client ahead of the Welcome of their world; it must not lose them. The bots
// stop firing before the Welcome is let through, so no later event can stand in for an early one.
TEST_F(ClientMapWaitTest, ShotsFiredBeforeALateWelcomeAreSeenAfterItOverALossyLink) {
    constexpr std::uint64_t k_bot = 100;
    constexpr int k_bots = 4;
    WorldState world;
    for (int i = 0; i < k_bots; ++i) {
        PlayerState bot = makeAgent(5'000.0 * i, 0.0, k_bot + static_cast<std::uint64_t>(i));
        bot.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
            weapon::WeaponType::k_disc_launcher_m;
        world.agents.push_back(bot);
    }
    m_link->loss_percent = 10;
    m_link->hold = true;
    saveMap(m_map, k_new_map);
    m_host->changeMap(k_new_stem, m_map, world);

    std::set<std::uint64_t> fired;
    std::set<std::uint64_t> seen;
    auto const note = [&] {
        for (NetGameEvent const& e : toNetEvents(m_host->events())) {
            if (e.kind == NetEventKind::k_fire) fired.insert(e.projectile_id);
        }
        SessionView const v = m_view.read();
        if (v.session.map_name != k_new_map) return;
        for (ProjectileState const& p : *v.projectiles) seen.insert(p.spawn.id);
        for (EndedRound const& r : *v.ended_rounds) seen.insert(r.id);
    };
    for (int i = 0; i < k_bots; ++i) {
        PlayerInputState shoot;
        shoot.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        shoot.controls.fire_held = true;
        shoot.intents.fire_pressed = true;
        // Upwards, so nobody is hit and the discs fly on.
        shoot.controls.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(5'000 * i), 0 * mm,
                                                           exactLengthFromMm(400'000)};
        m_host->setBotInput(k_bot + static_cast<std::uint64_t>(i), shoot);
    }
    for (int t = 0; t < 25; ++t) {
        step();
        note();
    }
    for (int i = 0; i < k_bots; ++i) {
        m_host->setBotInput(k_bot + static_cast<std::uint64_t>(i), PlayerInputState{});
    }
    ASSERT_FALSE(fired.empty()) << "test setup: nobody fired";
    ASSERT_GT(m_link->heldCount(), 0u) << "test setup: the Welcome was held back";
    ASSERT_FALSE(m_link->fires_past_the_welcome.empty()) << "test setup: no shot overtook it";
    EXPECT_TRUE(seen.empty()) << "the client has no Welcome yet";

    m_link->release();
    EXPECT_TRUE(until([&] {
        note();
        return std::ranges::includes(seen, fired);
    })) << seen.size()
        << " rounds seen of " << fired.size();
}

}  // namespace
}  // namespace unbound
