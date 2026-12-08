/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdint>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"

// Smoke test: the whole production pipeline for a remote railgun shot --
// GameServer fires it, k_game_events over a reliable stream carries it across a LATENCY-BEARING
// LoopbackLink exactly like a real session, and RemoteProjectileReconstructor -- fed only the
// decoded events, the same way session/client_session.cpp's client thread feeds it -- must still
// surface a k_rail_slug round at some point despite the delay. A remote railgun shot must show a
// beam on a joined client.
namespace unbound {
namespace {

TEST(RemoteProjectileReconstructorSmoke,
     RemoteRailgunShotUnderLatencyReachesTheReconstructorAsARailSlug) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 64);

    // A remote shooter wielding the railgun on its arm slot (arm-exclusive)
    // -- current_slot/arm_item set directly at spawn, same construction the physics layer's own
    // fixture uses (tests/render_sim/beam_segment_step_world_test.cc), no loadout-switch tick
    // needed.
    PlayerState shooter = makeAgent(0.0, 5000.0);
    shooter.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    shooter.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    shooter.live.arm.item = ArmItem::k_weapon;
    std::uint64_t const shooter_id = server.addAgent(shooter);

    LinkConditions cond;
    cond.latency_ticks = 15;  // 150ms one-way at the fixed 10ms/tick sim rate (k_test_tick_ns)
    LoopbackLink link(cond);

    ReliableStream server_stream;
    ReliableStream client_stream;
    RemoteProjectileReconstructor reconstructor(/*local_agent_id=*/0);  // shooter_id != 0
    MovementConstraint const constraint;

    bool saw_rail_slug = false;
    int total_events_pushed = 0;
    constexpr int k_ticks = 100;
    for (int t = 1; t <= k_ticks; ++t) {
        link.advance();

        // Client side: unwrap the reliable stream and drain delivered event batches straight into
        // the reconstructor -- exactly what session/client_session.cpp's client thread does with a
        // k_game_events datagram; the stream owes the acks.
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive())
            client_stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_game_events) continue;
            reconstructor.ingest(decodeGameEvents(dg), constraint);
        }
        for (std::vector<std::byte>& out : client_stream.drainOutgoing(t)) {
            link.client().send(std::move(out));
        }

        TickPoint const client_now = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
        reconstructor.step(client_now, map, constraint, {}, {});
        for (ProjectileState const& p : reconstructor.projectiles()) {
            if (projectileBody(p) == weapon::ProjectileType::k_rail_slug) saw_rail_slug = true;
        }

        // Server side: hold the fire key down (the railgun's own cooldown throttles repeats), tick,
        // and publish this tick's events over the reliable channel.
        PlayerInputState fire;
        fire.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
        fire.controls.aim_target =
            shooter.live.body.position + Vec3<ExactLength>{50'000 * mm, 0 * mm, 0 * mm};
        fire.controls.fire_held = true;
        fire.intents.fire_pressed = (t == 1);  // the mapper's own rising edge of fire_held
        server.setInput(shooter_id, fire);
        server.tick();

        std::vector<NetGameEvent> const net = toNetEvents(server.events());
        total_events_pushed += static_cast<int>(net.size());
        if (!net.empty()) server_stream.send(encodeGameEvents(net));
        for (std::vector<std::byte>& out : server_stream.drainOutgoing(t)) {
            link.server().send(std::move(out));
        }
        std::vector<std::vector<std::byte>> acks;
        for (auto& [from, dg] : link.server().receive()) server_stream.unwrap(std::move(dg), &acks);
    }

    EXPECT_GT(total_events_pushed, 0) << "no events produced (test setup broken)";
    EXPECT_TRUE(saw_rail_slug)
        << "the client-side reconstructor never surfaced a k_rail_slug round despite the shot";
}

}  // namespace
}  // namespace unbound
