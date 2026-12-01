/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/world.hpp"

// Smoke test: on a listen host in ffa warmup, a joiner over the loopback link throws a hover
// mine that settles into a placed mine; when the warmup goes live the mine is gone and the
// joiner's arm pouch is full again.
namespace unbound {
namespace {

constexpr weapon::WeaponType k_mine = weapon::WeaponType::k_mine_explosive;

struct Joiner {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    ReliableStream stream;
    std::int64_t stream_ticks = 0;
    GameHost host;
    std::uint64_t id = k_unspawned_agent_id;

    static WorldState initialWorld() {
        WorldState w;
        w.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        return w;
    }

    Joiner()
        : host(
              map, initialWorld(), &link.server(),
              [](Loadout const&, double x, double y) {
                  PlayerState p = makeAgent(x, y, 0);
                  p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = k_mine;
                  p.spawn.arm_weapon = k_mine;
                  p.live.arm.item = armItemForWeapon(k_mine);
                  p.live.arm.items_ready = armCapacity(p.spawn.suit_type, p.live.arm.item);
                  return p;
              },
              256, 5) {}

    void step() {
        host.poll();
        host.tick();
        link.advance();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const welcome_id = decodeWelcomeAgentId(dg);
            if (welcome_id == k_unspawned_agent_id) {
                link.client().send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            } else {
                id = welcome_id;
            }
        }
        for (std::vector<std::byte>& out : stream.drainOutgoing(++stream_ticks)) {
            link.client().send(std::move(out));
        }
    }

    // Holds the throw key, releases it, then keeps the host running for `after` ticks.
    void throwAndWait(int after) {
        GameClient client(map, id, host.state(), 256);
        std::int64_t const base_ns = toNanos(host.state().tick);
        for (int t = 1; t <= 30 + after; ++t) {
            PlayerInputState in;
            in.controls.tick =
                tickFromNanos(base_ns + static_cast<std::int64_t>(t) * k_test_tick_ns);
            in.intents.throw_held = t < 30;
            in.controls.aim_target = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 0 * mm};
            PredictedTick const predicted = client.predict(in);
            link.client().send(encodeInputs({predicted.controls}));
            if (!predicted.actions.empty()) link.client().send(encodeActions(predicted.actions));
            step();
        }
    }

    [[nodiscard]] std::size_t ownMines() const {
        std::size_t n = 0;
        for (DeployableState const& d : host.state().deployables) {
            if (d.spawn.kind == DeployableKind::k_mine && d.spawn.owner == id) ++n;
        }
        return n;
    }

    [[nodiscard]] PlayerState const* body() const {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id == id) return &a;
        }
        return nullptr;
    }
};

ModeRules warmupFfa() {
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.warmup_s = 6;
    rules.time_limit_s = 0;
    return rules;
}

TEST(GoLiveMineSmoke, AWarmupMineIsGoneAfterGoLiveAndItsOwnersPouchIsFull) {
    Joiner j;
    j.host.setModeRules(warmupFfa());
    ASSERT_EQ(j.host.match().phase, MatchPhase::k_warmup);
    j.link.client().send(encodeHello());
    for (int t = 0; t < 200 && j.id == k_unspawned_agent_id; ++t) j.step();
    ASSERT_NE(j.id, k_unspawned_agent_id);
    ASSERT_NE(j.body(), nullptr);

    j.host.forceReady(k_ego_agent_id);  // the warmup still runs its full length
    j.throwAndWait(150);
    ASSERT_EQ(j.host.match().phase, MatchPhase::k_warmup) << "setup: the mine is a warmup mine";
    ASSERT_GE(j.ownMines(), 1u) << "setup: the thrown mine settled into a placed mine";
    PlayerState const* before = j.body();
    ASSERT_NE(before, nullptr);
    ASSERT_LT(before->live.arm.items_ready,
              armCapacity(before->spawn.suit_type, before->live.arm.item))
        << "setup: the placed mine holds a pouch slot";

    int const budget =
        static_cast<int>(std::int64_t{warmupFfa().warmup_s + 10} * 1'000'000'000 / k_test_tick_ns);
    std::size_t mines_before_live = 0;
    bool alive_before_live = false;
    for (int t = 0; t < budget && j.host.match().phase == MatchPhase::k_warmup; ++t) {
        mines_before_live = j.ownMines();
        alive_before_live = j.body() != nullptr;
        j.step();
    }
    ASSERT_EQ(j.host.match().phase, MatchPhase::k_live);
    ASSERT_GE(mines_before_live, 1u) << "setup: the mine lasted until the go-live tick";
    ASSERT_TRUE(alive_before_live) << "setup: the mine-layer lived until the go-live tick";

    EXPECT_EQ(j.ownMines(), 0u) << "going live clears the warmup mine";
    PlayerState const* after = j.body();
    ASSERT_NE(after, nullptr);
    EXPECT_EQ(after->live.arm.items_ready,
              armCapacity(after->spawn.suit_type, after->live.arm.item))
        << "the mine-layer's pouch is full on the go-live tick";
}

}  // namespace
}  // namespace unbound
