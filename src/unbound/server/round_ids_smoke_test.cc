/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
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
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// Smoke test: a joiner over the loopback link fires, suicides, gets its death-respawn body, sends
// a spawn request and fires again. Its two lives' rounds carry different ids on the wire, and a
// reconstructor fed both lives' events ends both rounds.
namespace unbound {
namespace {

constexpr auto k_w2 = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

struct Joiner {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    ReliableStream stream;
    std::int64_t stream_ticks = 0;
    GameHost host;
    std::uint64_t id = k_unspawned_agent_id;
    std::vector<NetGameEvent> events;  // every k_game_events event received, in order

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
                  p.spawn.loadout.weapons[k_w2] = weapon::WeaponType::k_disc_launcher_s;
                  p.live.slots.current = k_w2;
                  return p;
              },
              256, 5) {}

    // Delivers the host's datagrams to the joiner: Welcomes go to `on_welcome`, game events are
    // collected; the stream's acks go back out.
    template <typename OnWelcome>
    void receive(OnWelcome on_welcome) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_welcome) on_welcome(decodeWelcomeAgentId(dg));
            if (messageType(dg) != MessageType::k_game_events) continue;
            for (NetGameEvent const& e : decodeGameEvents(dg)) events.push_back(e);
        }
        for (std::vector<std::byte>& out : stream.drainOutgoing(++stream_ticks)) {
            link.client().send(std::move(out));
        }
    }

    void step() {
        host.poll();
        host.tick();
        link.advance();
        receive([this](std::uint64_t welcome_id) {
            if (welcome_id == k_unspawned_agent_id) {
                link.client().send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            } else {
                id = welcome_id;
            }
        });
    }

    [[nodiscard]] bool hasBody() const { return hasAgent(host.state(), id); }

    std::vector<std::uint64_t> myFires() const {
        std::vector<std::uint64_t> ids;
        for (NetGameEvent const& e : events) {
            if (e.kind == NetEventKind::k_fire && e.owner == id) ids.push_back(e.projectile_id);
        }
        return ids;
    }

    [[nodiscard]] bool ended(std::uint64_t projectile_id) const {
        return std::any_of(events.begin(), events.end(), [&](NetGameEvent const& e) {
            return e.projectile_id == projectile_id &&
                   (e.kind == NetEventKind::k_despawn || e.kind == NetEventKind::k_explosion);
        });
    }

    // One life: predicts from the host's current world (what a fresh Welcome hands a joiner),
    // presses fire until one round of this joiner is on the wire, then lets it end. Returns the
    // round ids this life fired.
    std::vector<std::uint64_t> fireOneLife() {
        std::size_t const before = myFires().size();
        GameClient client(map, id, host.state(), 256);
        std::int64_t const base_ns = toNanos(host.state().tick);
        bool fired = false;
        for (int t = 1; t <= 600; ++t) {
            PlayerInputState in;
            in.controls.tick =
                tickFromNanos(base_ns + static_cast<std::int64_t>(t) * k_test_tick_ns);
            in.controls.fire_held = !fired;
            in.intents.fire_pressed = !fired && t % 10 == 1;
            in.intents.select_slot = k_w2;
            in.controls.aim_target = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 0 * mm};
            PredictedTick const predicted = client.predict(in);
            link.client().send(encodeInputs({predicted.controls}, predicted.actions));
            step();
            std::vector<std::uint64_t> const all = myFires();
            fired = all.size() > before;
            if (fired && std::all_of(all.begin() + static_cast<std::ptrdiff_t>(before), all.end(),
                                     [&](std::uint64_t r) { return ended(r); })) {
                return {all.begin() + static_cast<std::ptrdiff_t>(before), all.end()};
            }
        }
        std::vector<std::uint64_t> const all = myFires();
        return {all.begin() + static_cast<std::ptrdiff_t>(before), all.end()};
    }
};

TEST(RoundIdsSmoke, AJoinersRoundsBeforeAndAfterARespawnCarryDifferentIdsAndBothEnd) {
    Joiner j;
    j.link.client().send(encodeHello());
    for (int t = 0; t < 200 && j.id == k_unspawned_agent_id; ++t) j.step();
    ASSERT_NE(j.id, k_unspawned_agent_id);
    ASSERT_TRUE(j.hasBody());

    std::vector<std::uint64_t> const first = j.fireOneLife();
    ASSERT_FALSE(first.empty()) << "the first life's round never reached the joiner";

    j.stream.send(encodeSuicideRequest());
    bool died = false;
    for (int t = 0; t < 50 && !died; ++t) {
        j.step();
        died = std::ranges::any_of(j.host.events().deaths,
                                   [&](DeathEvent const& d) { return d.victim == j.id; });
    }
    ASSERT_TRUE(died) << "the suicide never took the body";

    j.link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 1000, 0}));
    // The death respawn re-bodies the joiner at once, so a wait on the body alone ends before the
    // spawn request is ever read. Wait instead on the request's documented effect: the joiner's
    // spawn marker moves to the requested point.
    auto const applied = [&j] {
        std::vector<SpawnMarkerEntryData> const markers = j.host.spawnMarkers();
        return std::ranges::any_of(markers, [&j](SpawnMarkerEntryData const& e) {
            return e.agent_id == j.id && e.marker.x_mm == 1000 && e.marker.y_mm == 0;
        });
    };
    bool request_applied = applied();
    for (int t = 0; t < 50 && !request_applied; ++t) {
        j.step();
        request_applied = applied();
    }
    ASSERT_TRUE(request_applied) << "the spawn request never reached the host's spawn marker";
    ASSERT_TRUE(j.hasBody()) << "neither the death respawn nor the spawn request gave a body";

    std::vector<std::uint64_t> const second = j.fireOneLife();
    ASSERT_FALSE(second.empty()) << "the second life's round never reached the joiner";

    std::set<std::uint64_t> const firsts(first.begin(), first.end());
    for (std::uint64_t const r : second) {
        EXPECT_EQ(firsts.count(r), 0U) << "round id " << r << " reused across the respawn";
    }
    for (std::uint64_t const r : first) EXPECT_TRUE(j.ended(r)) << "no end event for " << r;
    for (std::uint64_t const r : second) EXPECT_TRUE(j.ended(r)) << "no end event for " << r;

    // A spectator's reconstructor (it predicts none of these rounds) fed every event of both
    // lives: once the last end event's tick is reached, none of the joiner's rounds is tracked.
    RemoteProjectileReconstructor reconstructor(/*local_agent_id=*/k_ego_agent_id);
    MovementConstraint const constraint;
    TickPoint last = tickFromNanos(0);
    for (NetGameEvent const& e : j.events) last = std::max(last, e.tick);
    reconstructor.ingest(j.events, constraint);
    reconstructor.step(last, j.map, constraint, {}, {});
    reconstructor.step(last + k_test_tick_ns * ns, j.map, constraint, {}, {});
    for (ProjectileState const& p : reconstructor.projectiles()) {
        EXPECT_NE(p.spawn.owner, j.id) << "round " << p.spawn.id << " still flies";
    }
}

}  // namespace
}  // namespace unbound
