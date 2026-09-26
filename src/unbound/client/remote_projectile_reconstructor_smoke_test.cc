#include <cstdint>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_events.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/weapon/projectile_type.hpp"

// PLAN-rail-beam-visibility smoke test: the whole production pipeline for a remote railgun shot --
// GameServer fires it, the reliable event channel carries it across a LATENCY-BEARING LoopbackLink
// exactly like a real session, and RemoteProjectileReconstructor -- fed only the decoded events,
// the same way app/session.cpp's client thread feeds it -- must still surface a k_rail_slug round
// at some point despite the delay. This is the plan's whole point: before it, a remote railgun
// shot showed no beam at all on a joined client.
namespace unbound {
namespace {

TEST(RemoteProjectileReconstructorSmoke,
     RemoteRailgunShotUnderLatencyReachesTheReconstructorAsARailSlug) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 64);

    // A remote shooter wielding the railgun on its arm slot (arm-exclusive, PLAN-arm-alternatives)
    // -- current_slot/arm_item set directly at spawn, same construction the physics layer's own
    // fixture uses (render/visuals_test.cc's BeamSegmentTest), no loadout-switch tick needed.
    PlayerState shooter = makeAgent(0.0, 5000.0);
    shooter.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    shooter.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    shooter.arm.item = ArmItem::k_weapon;
    std::uint64_t const shooter_id = server.addAgent(shooter);

    LinkConditions cond;
    cond.latency_ticks = 15;  // 150ms one-way at the fixed 10ms/tick sim rate (k_test_tick_ns)
    LoopbackLink link(cond);

    ReliableEventSender sender;
    ReliableEventReceiver receiver;
    RemoteProjectileReconstructor reconstructor(/*local_agent_id=*/0);  // shooter_id != 0
    MovementConstraint const constraint;

    bool saw_rail_slug = false;
    int total_events_pushed = 0;
    constexpr int k_ticks = 100;
    for (int t = 1; t <= k_ticks; ++t) {
        link.advance();

        // Client side: drain delivered event batches straight into the reconstructor -- exactly
        // what app/session.cpp's client thread does with a decoded k_events datagram.
        for (auto const& [from, dg] : link.client().receive()) {
            if (dg.empty()) continue;
            if (static_cast<std::uint8_t>(dg[0]) ==
                static_cast<std::uint8_t>(MessageType::k_events)) {
                std::vector<NetGameEvent> const delivered = decodeDeliveredEvents(dg, &receiver);
                reconstructor.ingest(delivered, constraint);
                link.client().send(encodeEventAck(receiver.ackSeq()));
            }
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
        fire.intents.aim_target =
            shooter.body.position + Vec3<ExactLength>{50'000 * mm, 0 * mm, 0 * mm};
        fire.intents.fire_held = true;
        fire.intents.fire_pressed = (t == 1);  // the mapper's own rising edge of fire_held
        server.setInput(shooter_id, fire);
        server.tick();

        std::vector<NetGameEvent> net = toNetEvents(server.events());
        total_events_pushed += static_cast<int>(net.size());
        for (auto& ev : net) sender.push(std::move(ev));
        std::vector<std::pair<std::uint64_t, NetGameEvent>> const batch = sender.unacked(64);
        if (!batch.empty()) {
            std::vector<std::byte> const payload = encodeEvents(batch);
            std::vector<std::byte> event_dg;
            event_dg.push_back(static_cast<std::byte>(MessageType::k_events));
            event_dg.insert(event_dg.end(), payload.begin(), payload.end());
            link.server().send(event_dg);
        }
        for (auto const& [from, dg] : link.server().receive()) {
            if (dg.empty()) continue;
            if (static_cast<std::uint8_t>(dg[0]) ==
                static_cast<std::uint8_t>(MessageType::k_event_ack)) {
                sender.onAck(decodeEventAck(dg));
            }
        }
    }

    EXPECT_GT(total_events_pushed, 0) << "no events produced (test setup broken)";
    EXPECT_TRUE(saw_rail_slug)
        << "the client-side reconstructor never surfaced a k_rail_slug round despite the shot";
}

}  // namespace
}  // namespace unbound
