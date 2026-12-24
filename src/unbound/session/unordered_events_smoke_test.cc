/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A joined client's reliable stream and round reconstructor against a GameHost over a link that
// loses datagrams: the events a lost datagram does not carry are used on arrival, so a round's end
// may come before its fire.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/joiner_link.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_bot_a = 100;
constexpr std::uint64_t k_bot_b = 101;

// The chaingun held down, aimed at (`aim_x_mm`, 0, `aim_z_mm`).
PlayerInputState fireAt(std::int64_t aim_x_mm, std::int64_t aim_z_mm = 1'000) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    in.controls.aim_target =
        Vec3Point<ExactLength>{exactLengthFromMm(aim_x_mm), 0 * mm, exactLengthFromMm(aim_z_mm)};
    return in;
}

using FireKey = std::tuple<std::uint64_t, std::uint64_t, std::int64_t>;  // owner, round, tick

FireKey keyOf(NetGameEvent const& e) { return {e.owner, e.projectile_id, toNanos(e.tick)}; }

TEST(UnorderedEventsSmokeTest, EveryFireArrivesOnceAndNoRoundFliesOnAfterItsEnd) {
    // A resend takes longer than a round's flight between the two bots.
    LoopbackLink link(LinkConditions{.latency_ticks = 6, .drop_probability = 0.1, .seed = 7});
    GameMap const map = makeFlatMap();
    WorldState world;
    // Above the ground they land on, so no muzzle is in it.
    world.agents = {makeAgent(-20'000.0, 2'000.0, k_ego_agent_id), makeAgent(0.0, 2'000.0, k_bot_a),
                    makeAgent(20'000.0, 2'000.0, k_bot_b)};
    GameHost host(
        map, world, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 10);
    Channel& channel = link.client();
    ReliableStream stream(joinedClientReliableConfig());
    RemoteProjectileReconstructor rounds(k_unspawned_agent_id);
    MovementConstraint const constraint;
    channel.send(encodeHello());

    std::map<FireKey, int> produced;
    std::map<FireKey, int> received;
    std::map<std::uint64_t, TickPoint> ends;  // the first end received of each round
    int ends_before_their_fire = 0;
    std::int64_t now_ticks = 0;
    auto const receive = [&] {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, datagram] : channel.receive()) {
            stream.unwrap(std::move(datagram), &inner);
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_game_events) continue;
            std::vector<NetGameEvent> const events = decodeGameEvents(dg);
            rounds.ingest(events, constraint);
            for (NetGameEvent const& e : events) {
                if (e.kind == NetEventKind::k_fire) {
                    ++received[keyOf(e)];
                    if (ends.contains(e.projectile_id)) ++ends_before_their_fire;
                } else if (e.kind == NetEventKind::k_despawn ||
                           e.kind == NetEventKind::k_explosion) {
                    ends.emplace(e.projectile_id, e.tick);
                }
            }
        }
        for (auto& out : stream.drainOutgoing(++now_ticks)) channel.send(std::move(out));
        channel.send(encodePing(0));  // keeps a Hello-only joiner alive
    };
    auto const run = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            link.advance();
            host.poll();
            host.tick();
            for (NetGameEvent const& e : toNetEvents(host.events())) {
                if (e.kind == NetEventKind::k_fire) ++produced[keyOf(e)];
            }
            receive();
            TickPoint const now = host.state().tick;
            rounds.step(now, map, constraint, {}, host.state().agents);
            for (ProjectileState const& p : rounds.projectiles()) {
                auto const end = ends.find(p.spawn.id);
                EXPECT_TRUE(end == ends.end() || end->second > now)
                    << "round " << p.spawn.id << " flies on after its end";
            }
        }
    };

    run(100);
    // At the ground between them, so both live and fire on; then at each other.
    host.setBotInput(k_bot_a, fireAt(10'000, 0));
    host.setBotInput(k_bot_b, fireAt(10'000, 0));
    run(1'500);
    host.setBotInput(k_bot_a, fireAt(20'000));
    host.setBotInput(k_bot_b, fireAt(0));
    run(300);
    host.setBotInput(k_bot_a, PlayerInputState{});
    host.setBotInput(k_bot_b, PlayerInputState{});
    // Every resend lands, then one linger passes.
    run(300 + static_cast<int>(toNanos(k_remote_beam_linger) / k_physics_tick_ns));

    ASSERT_GE(produced.size(), 10U) << "test setup: the bots hardly fired";
    ASSERT_GT(stream.earlyDeliveredCount(), 0U) << "test setup: the loss made no gap";
    ASSERT_GT(ends_before_their_fire, 0)
        << "test setup: no end overtook its fire; " << produced.size() << " fires, " << ends.size()
        << " ends, " << stream.earlyDeliveredCount() << " early payloads";
    EXPECT_EQ(received, produced);
    EXPECT_TRUE(std::ranges::all_of(produced, [](auto const& entry) { return entry.second == 1; }));
    EXPECT_TRUE(rounds.projectiles().empty());
}

}  // namespace
}  // namespace unbound
