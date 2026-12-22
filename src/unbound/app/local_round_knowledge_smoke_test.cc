/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: a bodiless team-1 watcher's round knowledge stepped every tick from the published view of
// a GameServer world in which an enemy, unseen, fires a disc at the ground beside a teammate.

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "src/unbound/app/local_round_knowledge.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/round_knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {
namespace {

constexpr auto k_w2 = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr std::uint64_t k_mate = 1;
constexpr std::uint64_t k_far_mate = 2;
constexpr std::uint64_t k_enemy = 3;
constexpr std::uint64_t k_watcher = 9;

SessionView publishedView(WorldState const& world) {
    SessionView view;
    view.world_tick = world.tick;
    view.others = std::make_shared<std::vector<PlayerState> const>(world.agents);
    view.projectiles = std::make_shared<std::vector<ProjectileState> const>(world.projectiles);
    view.explosions = std::make_shared<std::vector<Explosion> const>(world.explosions);
    view.deployables = std::make_shared<std::vector<DeployableState> const>(world.deployables);
    view.flags = std::make_shared<std::vector<FlagState> const>(world.flags);
    return view;
}

PlayerInputState aimAt(int t, Vec3Point<ExactLength> target) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(t * k_test_tick_ns);
    in.controls.aim_target = target;
    return in;
}

bool insideASphere(WorldState const& world, KnowledgeSide side, Vec3Point<ExactLength> point) {
    Vec3<double> const at{static_cast<double>(toMillimeters(point.x)),
                          static_cast<double>(toMillimeters(point.y)),
                          static_cast<double>(toMillimeters(point.z))};
    return visibility::segmentMeetsDetection(visibility::detectionSpheres(world, side), at, at);
}

TEST(LocalRoundKnowledgeSmokeTest, AnUnseenEnemysDiscIsShownFromTheSphereOnAndItsBlastAtOnce) {
    double const r = k_agent_detection.sparse_range.numerical_value_in(mm);
    WorldState initial;
    initial.agents = {makeAgent(0.0, 0.0, k_mate), makeAgent(8.0 * r, 0.0, k_far_mate),
                      makeAgent(-2.0 * r, 0.0, k_enemy)};
    initial.agents[0].spawn.team_id = 1;
    initial.agents[1].spawn.team_id = 1;
    PlayerState& shooter = initial.agents[2];
    shooter.spawn.team_id = 2;
    shooter.spawn.loadout.weapons[k_w2] = weapon::WeaponType::k_disc_launcher_s;
    shooter.live.slots.current = k_w2;
    shooter.live.slots.magazine_rounds[k_w2] =
        magazineRounds(weapon::WeaponType::k_disc_launcher_s);
    GameServer server(makeFlatMap(), initial, 64);

    // Both teammates look away from the enemy, who aims at the ground short of the near one.
    Vec3Point<ExactLength> const away{1'000'000 * mm, 0 * mm, 1500 * mm};
    Vec3Point<ExactLength> const ground{-6'000 * mm, 0 * mm, 0 * mm};

    KnowledgeSide const side{1, k_watcher};
    visibility::KnowledgeTracker tracker;
    LocalRoundKnowledge state;
    std::optional<std::uint64_t> disc;
    bool hidden_in_flight = false;
    bool shown_in_flight = false;
    bool exploded = false;
    for (int t = 1; t <= 600 && !exploded; ++t) {
        server.setInput(k_mate, aimAt(t, away));
        server.setInput(k_far_mate, aimAt(t, away));
        PlayerInputState fire = aimAt(t, ground);
        fire.controls.fire_held = t == 20;
        fire.intents.fire_pressed = t == 20;
        server.setInput(k_enemy, fire);
        server.tick();

        WorldState const& world = server.state();
        SessionView const view = publishedView(world);
        TeamKnowledge const& agents = tracker.update(world, server.map(), side);
        for (PlayerState const& agent : world.agents) {
            if (agent.spawn.agent_id != k_enemy) continue;
            ASSERT_EQ(infoFor(agents, agent)->quarters, 0) << "test setup: the enemy stays unseen";
        }
        RoundKnowledge const* const known = updateLocalRoundKnowledge(&state, view, &agents);
        ASSERT_NE(known, nullptr);

        for (ProjectileState const& round : world.projectiles) {
            disc = round.spawn.id;
            bool const inside = insideASphere(world, side, round.live.position);
            EXPECT_EQ(roundShown(*known, round), inside) << "tick " << t;
            (inside ? shown_in_flight : hidden_in_flight) = true;
        }
        if (!world.explosions.empty()) {
            exploded = true;
            ASSERT_TRUE(disc.has_value());
            EXPECT_EQ(world.explosions.front().projectile_id, *disc);
            EXPECT_TRUE(explosionShown(*known, *disc)) << "on the tick the blast appears";
        }
    }
    EXPECT_TRUE(hidden_in_flight) << "test setup: the disc starts outside every sphere";
    EXPECT_TRUE(shown_in_flight) << "test setup: the disc enters the near teammate's sphere";
    EXPECT_TRUE(exploded) << "test setup: the disc explodes";
}

}  // namespace
}  // namespace unbound::app
