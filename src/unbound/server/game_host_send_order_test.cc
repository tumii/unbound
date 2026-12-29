/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

// In which order GameHost sends in one tick() (its "Order" entry), seen on the host's end of the
// link.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr std::uint64_t k_first_bot_id = 100;
constexpr int k_bots = 2;

// The host's end of the link: notes what the host sends, in order, and passes it on.
class RecordingChannel final : public Channel {
   public:
    explicit RecordingChannel(Channel& inner) : m_inner(inner) {}
    std::vector<std::pair<PeerId, Bytes>> sent;

    void sendTo(PeerId peer, Bytes payload) override {
        sent.emplace_back(peer, payload);
        m_inner.sendTo(peer, std::move(payload));
    }
    void broadcast(Bytes payload) override {
        sent.emplace_back(PeerId::k_none, payload);
        m_inner.broadcast(std::move(payload));
    }
    std::vector<Datagram> receive() override { return m_inner.receive(); }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }

   private:
    Channel& m_inner;
};

WorldState worldWithBots() {
    WorldState w;
    for (int i = 0; i < k_bots; ++i) {
        w.agents.push_back(
            makeAgent(400.0 * i, 0.0, k_first_bot_id + static_cast<std::uint64_t>(i)));
    }
    return w;
}

struct Rig {
    LoopbackLink link;
    RecordingChannel wire{link.server()};
    GameHost host;
    struct Joiner {
        Channel* channel = nullptr;
        ReliableStream stream;
    };
    std::deque<Joiner> joiners;
    std::int64_t now = 0;

    explicit Rig(int period)
        : host(
              makeFlatMap(), worldWithBots(), &wire,
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, period) {}

    Joiner& join() {
        Channel& channel = joiners.empty() ? link.client() : link.addClient();
        joiners.push_back(Joiner{.channel = &channel, .stream = {}});
        channel.send(encodeHello());
        return joiners.back();
    }

    // Every joiner acks what it got, then one host tick; `wire.sent` holds what tick() sent.
    void step() {
        for (Joiner& j : joiners) {
            std::vector<Bytes> inner;
            for (auto& [from, dg] : j.channel->receive()) j.stream.unwrap(std::move(dg), &inner);
            j.channel->send(
                encodeInputs({}, {}, host.mapGeneration(), {.reliable = j.stream.takeAck(now)}));
            for (Bytes& out : j.stream.drainOutgoing(now)) j.channel->send(std::move(out));
        }
        host.poll();
        wire.sent.clear();
        host.tick();
        ++now;
    }
};

bool bundleCarries(Bytes const& dg, MessageType type) {
    if (messageType(dg) != MessageType::k_reliable) return false;
    return std::ranges::any_of(decodeReliableBundle(dg).entries, [&](ReliableEntry const& e) {
        return !e.bytes.empty() && !e.more && messageType(e.bytes) == type;
    });
}

// Bots fire without a pause, so a cadence tick has events of its own to send.
TEST(GameHostSendOrderTest, OnACadenceTickEveryJoinersEventsLeaveBeforeAnySnapshotPart) {
    Rig rig(/*period=*/5);
    for (int n = 0; n < 3; ++n) (void)rig.join();
    for (int t = 0; t < 20; ++t) rig.step();
    for (int i = 0; i < k_bots; ++i) {
        PlayerInputState fire;
        fire.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        fire.intents.fire_pressed = true;
        fire.controls.fire_held = true;
        fire.controls.aim_target = Vec3Point<ExactLength>{50'000 * mm, 0 * mm, 1000 * mm};
        rig.host.setBotInput(k_first_bot_id + static_cast<std::uint64_t>(i), fire);
    }
    int checked = 0;
    for (int t = 0; t < 300; ++t) {
        rig.step();
        std::optional<std::size_t> first_part;
        std::map<PeerId, std::size_t> last_events;
        std::map<std::pair<PeerId, std::uint64_t>, int> copies;
        for (std::size_t i = 0; i < rig.wire.sent.size(); ++i) {
            auto const& [peer, dg] = rig.wire.sent[i];
            if (messageType(dg) == MessageType::k_snapshot_part && !first_part) first_part = i;
            if (bundleCarries(dg, MessageType::k_game_events)) last_events[peer] = i;
            if (messageType(dg) != MessageType::k_reliable) continue;
            for (ReliableEntry const& e : decodeReliableBundle(dg).entries) {
                ++copies[{peer, e.seq}];
            }
        }
        for (auto const& [key, n] : copies) EXPECT_EQ(n, 1) << "seq " << key.second;
        if (!first_part || last_events.empty()) continue;
        ++checked;
        EXPECT_EQ(last_events.size(), rig.joiners.size()) << "every joiner gets the events";
        for (auto const& [peer, at] : last_events) EXPECT_LT(at, *first_part) << "tick " << t;
    }
    EXPECT_GT(checked, 5) << "test setup: hardly an event on a cadence tick";
}

// Every tick is a cadence tick here. A joiner that has picked no team is answered by an unspawned
// Welcome and one reliable line; its second request comes too soon, so tick() answers it.
TEST(GameHostSendOrderTest, TheLineOfAHeldSpawnRequestFollowsItsWelcome) {
    Rig rig(/*period=*/1);
    ModeRules rules;
    rules.team_count = 2;
    rig.host.setModeRules(rules);
    Rig::Joiner& joiner = rig.join();
    for (int t = 0; t < 30; ++t) rig.step();
    for (int n = 0; n < 2; ++n) {
        joiner.channel->send(
            encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), n, 0}));
    }
    int answered = 0;
    for (int t = 0; t < 100; ++t) {
        rig.step();
        std::optional<std::size_t> welcome;
        std::optional<std::size_t> line;
        for (std::size_t i = 0; i < rig.wire.sent.size(); ++i) {
            Bytes const& dg = rig.wire.sent[i].second;
            if (messageType(dg) == MessageType::k_welcome) welcome = i;
            if (bundleCarries(dg, MessageType::k_chat_line)) line = i;
        }
        if (!welcome) continue;
        ++answered;
        ASSERT_TRUE(line.has_value()) << "the line leaves in the same tick";
        EXPECT_LT(*welcome, *line);
    }
    EXPECT_EQ(answered, 1) << "test setup: tick() applied one held request";
}

}  // namespace
}  // namespace unbound
