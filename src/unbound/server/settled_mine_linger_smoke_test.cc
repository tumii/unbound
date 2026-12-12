/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/game_events.hpp"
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
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// Smoke test: a joiner over the loopback link throws a hover mine. A spectator's reconstructor,
// fed the game events the host broadcasts as they arrive, shows the mine until the host's settle
// despawn arrives, and never longer than k_remote_settled_mine_linger past its settle tick, even
// when that one despawn event is withheld.
namespace unbound {
namespace {

constexpr weapon::WeaponType k_mine = weapon::WeaponType::k_mine_explosive;

// The game events one host tick delivered, and that tick.
struct Delivery {
    TickPoint now;
    std::vector<NetGameEvent> events;
};

struct Thrower {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    ReliableStream stream;
    std::int64_t stream_ticks = 0;
    GameHost host;
    std::uint64_t id = k_unspawned_agent_id;
    std::vector<Delivery> deliveries;

    static WorldState initialWorld() {
        WorldState w;
        w.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        return w;
    }

    Thrower()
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
        Delivery d{host.state().tick, {}};
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_welcome) {
                std::uint64_t const welcome_id = decodeWelcomeAgentId(dg);
                if (welcome_id == k_unspawned_agent_id) {
                    link.client().send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                } else {
                    id = welcome_id;
                }
            }
            if (messageType(dg) != MessageType::k_game_events) continue;
            for (NetGameEvent const& e : decodeGameEvents(dg)) d.events.push_back(e);
        }
        for (std::vector<std::byte>& out : stream.drainOutgoing(++stream_ticks)) {
            link.client().send(std::move(out));
        }
        deliveries.push_back(std::move(d));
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

    [[nodiscard]] std::optional<std::uint64_t> mineId() const {
        for (Delivery const& d : deliveries) {
            for (NetGameEvent const& e : d.events) {
                if (e.kind == NetEventKind::k_fire && e.owner == id && e.weapon == k_mine) {
                    return e.projectile_id;
                }
            }
        }
        return std::nullopt;
    }
};

bool isEnd(NetGameEvent const& e, std::uint64_t round) {
    return e.projectile_id == round &&
           (e.kind == NetEventKind::k_despawn || e.kind == NetEventKind::k_explosion);
}

// Per delivery of a spectator's reconstructor run: whether the mine was shown after that step,
// and the first step's tick at which it was shown settled.
struct ReplayRun {
    std::vector<bool> shown;
    std::optional<TickPoint> settled_at;
};

ReplayRun replay(Thrower const& j, std::uint64_t round, bool withhold_end) {
    RemoteProjectileReconstructor reconstructor(/*local_agent_id=*/k_ego_agent_id);
    MovementConstraint const constraint;
    ReplayRun run;
    for (Delivery const& d : j.deliveries) {
        std::vector<NetGameEvent> batch;
        for (NetGameEvent const& e : d.events) {
            if (withhold_end && isEnd(e, round)) continue;
            batch.push_back(e);
        }
        reconstructor.ingest(batch, constraint);
        reconstructor.step(d.now, j.map, constraint, {}, {});
        bool shown = false;
        for (ProjectileState const& p : reconstructor.projectiles()) {
            if (p.spawn.id != round) continue;
            shown = true;
            if (!run.settled_at && settledHoverMine(p)) run.settled_at = d.now;
        }
        run.shown.push_back(shown);
    }
    return run;
}

bool pastLinger(TickPoint now, TickPoint settled) {
    return toNanos(now) - toNanos(settled) >= toNanos(k_remote_settled_mine_linger);
}

TEST(SettledMineLingerSmoke, ASpectatorShowsAThrownMineUntilItsDespawnOrTheLinger) {
    Thrower j;
    j.link.client().send(encodeHello());
    for (int t = 0; t < 200 && j.id == k_unspawned_agent_id; ++t) j.step();
    ASSERT_NE(j.id, k_unspawned_agent_id);
    ASSERT_TRUE(hasAgent(j.host.state(), j.id));

    std::size_t const first = j.deliveries.size();
    j.throwAndWait(400);
    std::optional<std::uint64_t> const round = j.mineId();
    ASSERT_TRUE(round.has_value()) << "the thrown mine never reached the wire";

    std::optional<std::size_t> end_arrival;
    for (std::size_t k = first; k < j.deliveries.size() && !end_arrival; ++k) {
        for (NetGameEvent const& e : j.deliveries[k].events) {
            if (isEnd(e, *round)) end_arrival = k;
        }
    }
    ASSERT_TRUE(end_arrival.has_value()) << "the host never ended the mine round (settle despawn)";

    // The settle tick the reconstructor reaches without the end event; with every event the end
    // can arrive on that very tick, before the reconstructor shows the mine settled.
    ReplayRun const withheld = replay(j, *round, /*withhold_end=*/true);
    ASSERT_TRUE(withheld.settled_at.has_value());

    // With every event: shown from its first appearance until the end event arrives (or the
    // linger runs out first), never after.
    ReplayRun const full = replay(j, *round, /*withhold_end=*/false);
    bool appeared = false;
    for (std::size_t k = 0; k < j.deliveries.size(); ++k) {
        TickPoint const now = j.deliveries[k].now;
        if (k >= *end_arrival) {
            EXPECT_FALSE(full.shown[k]) << "shown after its despawn arrived, step " << k;
        } else if (appeared && !pastLinger(now, *withheld.settled_at)) {
            EXPECT_TRUE(full.shown[k]) << "dropped before its despawn arrived, step " << k;
        }
        appeared = appeared || full.shown[k];
    }
    EXPECT_TRUE(appeared) << "the spectator never showed the mine";

    // Without the end event: still gone once the linger is past its settle tick.
    ASSERT_TRUE(pastLinger(j.deliveries.back().now, *withheld.settled_at))
        << "test setup: the run must reach the linger's end";
    bool shown_settled = false;
    for (std::size_t k = 0; k < j.deliveries.size(); ++k) {
        TickPoint const now = j.deliveries[k].now;
        if (pastLinger(now, *withheld.settled_at)) {
            EXPECT_FALSE(withheld.shown[k]) << "shown past the linger, step " << k;
        } else if (now >= *withheld.settled_at) {
            shown_settled = shown_settled || withheld.shown[k];
        }
    }
    EXPECT_TRUE(shown_settled) << "the settled mine was never shown without its despawn";
}

}  // namespace
}  // namespace unbound
