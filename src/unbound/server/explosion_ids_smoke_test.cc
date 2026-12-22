/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: an agent of a local GameServer fires a disc into the ground; the blast in the world a
// snapshot carries names its shooter and answers the side's explosion lookup by its round id.
#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/round_knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr auto k_w2 = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

TEST(ExplosionIdsSmokeTest, ADiscsBlastInTheSnapshotNamesItsShooterAndIsShownToASideThatKnowsIt) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    (void)server.addAgent(makeAgent(40'000.0, 0.0));  // so the shooter is not the first agent
    PlayerState body = makeAgent(0.0, 0.0);
    body.spawn.loadout.weapons[k_w2] = weapon::WeaponType::k_disc_launcher_s;
    body.live.slots.current = k_w2;
    body.live.slots.magazine_rounds[k_w2] = magazineRounds(weapon::WeaponType::k_disc_launcher_s);
    std::uint64_t const shooter = server.addAgent(body);

    std::optional<ExplosionEvent> event;
    for (int t = 1; t <= 400 && !event; ++t) {
        PlayerInputState in;
        in.controls.tick = tickFromNanos(t * k_test_tick_ns);
        in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 0 * mm};
        in.controls.fire_held = t == 5;
        in.intents.fire_pressed = t == 5;
        server.setInput(shooter, in);
        server.tick();
        if (!server.events().explosions.empty()) event = server.events().explosions.front();
    }
    ASSERT_TRUE(event.has_value()) << "test setup: the disc explodes";

    WorldState const restored = deserializeWorldState(serializeWorldState(server.state()));
    ASSERT_EQ(restored.explosions.size(), 1U);
    Explosion const& blast = restored.explosions.front();
    EXPECT_EQ(blast.owner, shooter);

    RoundKnowledge knowledge{.side = KnowledgeSide{2, 0}};
    EXPECT_FALSE(explosionShown(knowledge, blast.projectile_id)) << "a blast the side never saw";
    knowledge.explosions = {
        ObjectKnowledge{.id = event->projectile_id, .owner = shooter, .subject = true}};
    EXPECT_FALSE(explosionShown(knowledge, blast.projectile_id)) << "an unknown blast";
    knowledge.explosions.front().known = true;
    EXPECT_TRUE(explosionShown(knowledge, blast.projectile_id));
}

}  // namespace
}  // namespace unbound
