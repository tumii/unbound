/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The browser overview's delay end to end: runDedicatedServer with a short spectator delay and
// bots, queried out of band over loopback UDP as the config panel does.
#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <thread>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/host_tag.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/platform/stop_signal.hpp"
#include "src/unbound/session/dedicated_server.hpp"
#include "src/unbound/session/hosting.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Clock = std::chrono::steady_clock;

// Long enough that the first query is answered well before the first frame is due.
constexpr int k_delay_s = 2;
constexpr std::int64_t k_delay_ns = std::int64_t{k_delay_s} * 1'000'000'000;
constexpr int k_bots = 3;

std::optional<std::uint16_t> freePort() {
    try {
        UdpChannel probe(0);
        return probe.localPort();
    } catch (std::exception const&) {
        return std::nullopt;
    }
}

// Calls `send` every 100 ms, which stays under the server's query limit, until a datagram of
// `type` arrives; nullopt after 5 s.
template <typename Send>
std::optional<Bytes> ask(UdpChannel& channel, MessageType type, Send send) {
    auto const deadline = Clock::now() + std::chrono::seconds(5);
    while (Clock::now() < deadline) {
        send();
        auto const resend = Clock::now() + std::chrono::milliseconds(100);
        while (Clock::now() < resend) {
            for (auto& [from, datagram] : channel.receive()) {
                if (!datagram.empty() && messageType(datagram) == type) return datagram;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    return std::nullopt;
}

// The dedicated server on its own thread, stopped and joined at the end of the scope.
struct ServerThread {
    GameMap const map = makeFlatMap();
    std::thread thread;

    explicit ServerThread(std::uint16_t port) {
        ServeSettings settings{"test", "test", 8};
        settings.spectator_delay_s = k_delay_s;
        thread = std::thread([this, settings, port] {
            (void)runDedicatedServer(&map, settings, port, MovementConstraint{},
                                     rulesFor(ModeKind::k_tdm), /*ctf_overtime_min=*/0,
                                     /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0,
                                     k_bots, /*bot_team=*/0, /*upnp_enabled=*/false);
        });
    }
    ~ServerThread() {
        platform::requestStop();
        thread.join();
    }
};

// One test only: the stop request holds for the rest of the process.
TEST(OverviewDelaySmokeTest, AWatcherFirstSeesNothingAndThenTheMatchLate) {
    std::optional<std::uint16_t> const port = freePort();
    if (!port) GTEST_SKIP() << "no loopback UDP here";
    ServerThread server(*port);

    UdpChannel watcher(0);
    watcher.connectTo("127.0.0.1", *port);
    auto const overview = [&]() -> std::optional<OverviewFrame> {
        std::optional<Bytes> const answer = ask(
            watcher, MessageType::k_overview, [&] { watcher.sendQuery(encodeOverviewRequest()); });
        if (!answer) return std::nullopt;
        return decodeOverview(*answer);
    };

    std::optional<OverviewFrame> const first = overview();
    ASSERT_TRUE(first) << "the server never answered";
    EXPECT_EQ(first->tick_ns, 0);
    EXPECT_TRUE(first->agents.empty());
    EXPECT_GT(first->map_width_mm, 0);

    std::optional<Bytes> const terrain = ask(watcher, MessageType::k_overview_terrain, [&] {
        watcher.sendQuery(encodeOverviewTerrainRequest());
    });
    ASSERT_TRUE(terrain);
    EXPECT_EQ(*terrain, encodeOverviewTerrain(buildOverviewTerrain(
                            server.map, k_overview_terrain_cells, k_overview_terrain_cells)));

    std::optional<OverviewFrame> late;
    auto const deadline = Clock::now() + std::chrono::seconds(20);
    while (Clock::now() < deadline) {
        late = overview();
        ASSERT_TRUE(late);
        if (!late->agents.empty()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    EXPECT_EQ(late->agents.size(), static_cast<std::size_t>(k_bots));

    // A Welcome names the world's live tick. Its first Hello leaves after the frame above arrived,
    // so that tick is no earlier than the one the frame was answered at.
    UdpChannel joiner(0);
    joiner.connectTo("127.0.0.1", *port);
    joiner.setHostTags(k_untagged_host_messages);
    std::optional<Bytes> const welcome =
        ask(joiner, MessageType::k_welcome, [&] { joiner.broadcast(encodeHello()); });
    ASSERT_TRUE(welcome) << "the server never welcomed the joiner";
    std::int64_t const live_ns = toNanos(decodeWelcomeWorld(*welcome).tick);
    EXPECT_LE(late->tick_ns, live_ns - k_delay_ns);

    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    std::optional<OverviewFrame> const later = overview();
    ASSERT_TRUE(later);
    EXPECT_GT(later->tick_ns, late->tick_ns) << "the watch view stands still";
}

}  // namespace
}  // namespace unbound
