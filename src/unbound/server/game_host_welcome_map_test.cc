/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/world.hpp"

// "Every Welcome to a joiner, a delayed one included, names the map of the k_session_info the host
// announces" (GameHost), over the loopback link.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

// A host and one joiner, and the map names the joiner was told.
struct Rig {
    LoopbackLink link;
    GameHost host;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::vector<std::string> welcomed;     // by each Welcome
    std::optional<std::string> announced;  // by the last session info
    std::uint64_t agent_id = k_unspawned_agent_id;
    std::uint32_t generation = 0;  // of the last Welcome
    bool delayed = false;

    Rig()
        : host(
              makeFlatMap(), WorldState{}, &link.server(),
              [](Loadout const& loadout, double x, double y) {
                  return makeAgent(x, y, 0, loadout.suit);
              },
              256, 5) {
        host.setModeRules(rulesFor(ModeKind::k_ffa));
    }

    void step() {
        for (Bytes& out : stream.drainOutgoing(++now_ticks)) link.client().send(std::move(out));
        link.client().send(encodePing(now_ticks));
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        std::vector<Bytes> inner;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        for (Bytes const& m : inner) take(m);
    }
    void take(Bytes const& m) {
        if (messageType(m) == MessageType::k_session_info) {
            announced = decodeSessionInfo(m).map_name;
        } else if (messageType(m) == MessageType::k_delay_state) {
            delayed = decodeDelayState(m).delayed;
        } else if (messageType(m) == MessageType::k_welcome) {
            welcomed.push_back(decodeWelcomeMapName(m));
            agent_id = decodeWelcomeAgentId(m);
            generation = decodeWelcomeMapGeneration(m);
        }
    }
    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) step();
    }
    void hello() {
        run(static_cast<int>(k_hello_repeat_min_ticks) + 1);
        link.client().send(encodeHello(k_game_version, stream.epoch()));
        run(3);
    }
    void spawn() {
        link.client().send(
            encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
        run(3);
    }
    void expectEveryWelcomeNames(std::string const& map) const {
        ASSERT_FALSE(welcomed.empty()) << "setup: no Welcome";
        for (std::string const& name : welcomed) EXPECT_EQ(name, map);
    }
};

TEST(GameHostWelcomeMapTest, TheJoinAndTheSpawnNameTheConfiguredMap) {
    Rig rig;
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/false);
    rig.hello();
    ASSERT_EQ(rig.agent_id, k_unspawned_agent_id) << "setup";
    EXPECT_EQ(rig.announced, "flat");
    rig.expectEveryWelcomeNames("flat");

    rig.welcomed.clear();
    rig.spawn();
    ASSERT_NE(rig.agent_id, k_unspawned_agent_id) << "setup: no body";
    rig.expectEveryWelcomeNames("flat");
}

TEST(GameHostWelcomeMapTest, AMapChangeNamesTheNewMapAlsoWhenItIsTheSameOne) {
    Rig rig;
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/false);
    rig.hello();
    rig.spawn();
    for (char const* const what : {"another map", "the same map"}) {
        SCOPED_TRACE(what);
        std::uint32_t const old_generation = rig.generation;
        rig.welcomed.clear();
        rig.host.changeMap("cave", makeFlatMap(), WorldState{});
        rig.run(5);
        ASSERT_NE(rig.generation, old_generation) << "setup: no Welcome of the new world";
        ASSERT_TRUE(rig.announced.has_value());
        EXPECT_NE(rig.announced->find("cave"), std::string::npos) << *rig.announced;
        EXPECT_GE(rig.welcomed.size(), 2U) << "the plain one and its reliable copy";
        rig.expectEveryWelcomeNames(*rig.announced);
    }
}

TEST(GameHostWelcomeMapTest, ADelayedJoinersWelcomesNameTheAnnouncedMap) {
    Rig rig;
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/false);
    rig.host.setSpectatorDelay(2);
    rig.hello();
    ASSERT_TRUE(rig.delayed) << "setup";
    rig.expectEveryWelcomeNames("flat");

    // The map change itself sends a delayed joiner no Welcome; its next Hello is answered with one.
    rig.host.changeMap("cave", makeFlatMap(), WorldState{});
    rig.welcomed.clear();
    rig.hello();
    ASSERT_TRUE(rig.delayed) << "setup";
    ASSERT_TRUE(rig.announced.has_value());
    ASSERT_NE(*rig.announced, "flat") << "setup: the change was not announced";
    rig.expectEveryWelcomeNames(*rig.announced);
}

TEST(GameHostWelcomeMapTest, AHostWithoutAServerInfoNamesNoMapUntilAMapChange) {
    Rig rig;
    rig.hello();
    rig.spawn();
    rig.expectEveryWelcomeNames("");

    rig.welcomed.clear();
    rig.host.changeMap("cave", makeFlatMap(), WorldState{});
    rig.run(5);
    ASSERT_TRUE(rig.announced.has_value());
    EXPECT_NE(rig.announced->find("cave"), std::string::npos) << *rig.announced;
    rig.expectEveryWelcomeNames(*rig.announced);
}

}  // namespace
}  // namespace unbound
