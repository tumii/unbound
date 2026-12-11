/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test: a remote disc fired at a standing agent, through an in-process server whose events
// reach a RemoteProjectileReconstructor and a RemoteExplosionFeed 120 ms late, the reconstructor
// stepped every tick with the server's agents as the predicted ones (the client session's entry
// points). The disc stops at its target on the client: listed at most once at the contact, never
// past the target, no client detonation; its one blast is drawn from its first frame.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/remote_explosion_feed.hpp"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint8_t k_gun_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr weapon::WeaponType k_disc = weapon::WeaponType::k_disc_launcher_s;
constexpr int k_delay_ticks = 12;
constexpr int k_settle_ticks = 300;  // a spawn falls about 1.5 s; wait until both stand
constexpr int k_run_ticks = 200;
constexpr double k_target_x_mm = 15'000.0;

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

TEST(RemoteCatchUpSmoke, ARemoteDiscStopsAtItsTargetAndItsBlastStartsFromItsFirstFrame) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 256);
    PlayerState shooter = makeAgent(0.0, 0.0, 0, suit::SuitType::k_light);
    shooter.spawn.loadout.weapons[k_gun_slot] = k_disc;
    shooter.live.slots.current = k_gun_slot;
    std::uint64_t const shooter_id = server.addAgent(shooter);
    std::uint64_t const target_id =
        server.addAgent(makeAgent(k_target_x_mm, 0.0, 0, suit::SuitType::k_light));

    PlayerInputState idle;
    idle.intents.select_slot = k_gun_slot;
    for (int t = 0; t < k_settle_ticks; ++t) {
        server.setInput(shooter_id, idle);
        server.tick();
    }
    PlayerState const* target = findAgent(server.state(), target_id);
    ASSERT_NE(target, nullptr);
    ASSERT_TRUE(target->live.body.grounded) << "test setup: the target stands";
    Vec3Point<ExactLength> const target_feet = target->live.body.position;
    double const centre_mm =
        suitCapsule(suit::SuitType::k_light).heightMm().numerical_value_in(mm) / 2.0;

    RemoteProjectileReconstructor reconstructor(/*local_agent_id=*/9'999);
    RemoteExplosionFeed feed;
    MovementConstraint const constraint;
    std::deque<std::pair<int, std::vector<NetGameEvent>>> in_flight;

    std::optional<std::uint64_t> disc_id;
    std::optional<TickPoint> server_blast_tick;
    int fires = 0;
    int contact_outputs = 0;
    bool presented_once = false;
    for (int i = 0; i < k_run_ticks; ++i) {
        PlayerInputState in = idle;
        in.controls.aim_target =
            target_feet + Vec3<ExactLength>{0 * mm, 0 * mm, std::llround(centre_mm) * mm};
        in.controls.fire_held = i == 0;
        in.intents.fire_pressed = i == 0;
        server.setInput(shooter_id, in);
        server.tick();
        std::vector<NetGameEvent> const events = toNetEvents(server.events());
        for (NetGameEvent const& e : events) {
            if (e.kind == NetEventKind::k_fire && e.owner == shooter_id) {
                ++fires;
                disc_id = e.projectile_id;
            }
            if (e.kind == NetEventKind::k_explosion && disc_id && e.projectile_id == *disc_id) {
                server_blast_tick = e.tick;
            }
        }
        in_flight.emplace_back(i + k_delay_ticks, events);
        while (!in_flight.empty() && in_flight.front().first <= i) {
            reconstructor.ingest(in_flight.front().second, constraint);
            feed.ingest(in_flight.front().second);
            in_flight.pop_front();
        }

        TickPoint const now = server.state().tick;
        reconstructor.step(now, map, constraint, {}, server.state().agents);
        EXPECT_TRUE(reconstructor.detonations().empty()) << "tick " << i;
        if (disc_id) {
            for (ProjectileState const& p : reconstructor.projectiles()) {
                if (p.spawn.id != *disc_id) continue;
                double const dx = static_cast<double>(toMillimeters(p.live.position.x)) -
                                  static_cast<double>(toMillimeters(target_feet.x));
                EXPECT_LE(dx, 0.0) << "never past the target, tick " << i;
                if (p.live.should_despawn) {
                    ++contact_outputs;
                    double const dy = static_cast<double>(toMillimeters(p.live.position.y)) -
                                      static_cast<double>(toMillimeters(target_feet.y));
                    EXPECT_LE(std::hypot(dx, dy), 2'000.0) << "at the target";
                }
            }
        }
        std::vector<Explosion> const drawn = feed.presented(now);
        if (!drawn.empty() && !presented_once) {
            presented_once = true;
            EXPECT_QUANTITY_EQ(now - drawn[0].spawn_timestamp, 0 * ns)
                << "a late blast is first drawn at age 0";
        }
        feed.prune(now);
    }

    ASSERT_EQ(fires, 1) << "test setup: one disc";
    ASSERT_TRUE(server_blast_tick.has_value()) << "test setup: the server stopped it on the target";
    EXPECT_LE(contact_outputs, 1);
    ASSERT_EQ(feed.explosions().size(), 1u);
    EXPECT_EQ(feed.explosions()[0].spawn_timestamp, *server_blast_tick);
    EXPECT_TRUE(presented_once);
}

}  // namespace
}  // namespace unbound
