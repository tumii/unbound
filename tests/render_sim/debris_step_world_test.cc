/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/debris.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"

// A DebrisField fed every tick of a real stepWorld in which one agent
// kills the other with an explosive round. Lives outside //src so no render target depends on the
// simulation kernel (scripts/check_structural_deps.sh assertion 5).
namespace unbound {
namespace {

constexpr std::uint64_t k_shooter_id = 1;
constexpr std::uint64_t k_victim_id = 2;
constexpr std::size_t k_pieces_per_suit = k_body_part_max;

PlayerState agentAt(std::uint64_t id, std::int64_t x_mm) {
    PlayerState state;
    state.spawn.agent_id = id;
    state.spawn.team_id = static_cast<std::uint8_t>(id);
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = suit::describe(state.spawn.suit_type).grenades;
    state.live.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    return state;
}

render::DebrisSuit drawnSuit(PlayerState const& state) {
    Vec3<double> const frame{state.spawn.agent_id == k_shooter_id ? 1.0 : -1.0, 0.0, 0.0};
    Vec3<Length> const target{MilliMeterF64{state.live.body.position.x} + frame.x * 10'000.0 * mm,
                              0.0 * mm, 1500.0 * mm};
    return render::DebrisSuit{.state = state,
                              .aim = WeaponAim{.frame = frame, .target = target},
                              .motion = BodyMotion{},
                              .body_color = RenderColor{0.3f, 0.3f, 0.8f, 1.0f},
                              .armor_color = RenderColor{0.25f, 0.25f, 0.3f, 1.0f},
                              .effect_color = RenderColor{1.0f, 0.5f, 0.0f, 1.0f}};
}

bool hasAgent(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == id) return true;
    }
    return false;
}

// The victim (no shield, 1 armor: any hit kills) gains its pieces the tick it leaves the world; at
// least one piece is thrown away from the blast faster than the scatter alone gives; the survivor
// never falls apart; after the life time the field is empty.
TEST(DebrisStepWorldTest, AnExplosiveKillBurstsTheVictimAwayFromTheBlastAndTheDebrisFades) {
    GameMap const map = flatFloor();

    PlayerState shooter = agentAt(k_shooter_id, -6000);
    shooter.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_disc_launcher_s;
    shooter.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    shooter.live.arm.item = ArmItem::k_weapon;
    PlayerState victim = agentAt(k_victim_id, 2000);
    victim.live.vitals.energy = 0;
    victim.live.vitals.shield = 0;
    victim.live.vitals.armor = 1;

    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents = {shooter, victim};

    render::DebrisField field;
    auto const feed = [&] {
        std::vector<render::DebrisSuit> suits;
        for (PlayerState const& a : world.agents) suits.push_back(drawnSuit(a));
        render::updateDebrisField(field, suits, world.explosions, map, toNanos(world.tick), 1);
    };
    feed();

    std::optional<PlayerState> victim_last;
    std::optional<std::int64_t> death_ns;
    for (int tick = 0; tick < 400 && !death_ns; ++tick) {
        for (PlayerState const& a : world.agents) {
            if (a.spawn.agent_id == k_victim_id) victim_last = a;
        }
        WorldInput input;
        for (PlayerState const& a : world.agents) {
            PlayerInputState in;
            if (a.spawn.agent_id == k_shooter_id) {
                in.intents.select_slot = a.live.slots.current;
                in.controls.aim_target = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};
                in.controls.fire_held = tick == 0;
                in.intents.fire_pressed = tick == 0;
            }
            input.agent_inputs.push_back(in);
        }
        std::size_t const before = field.pieces.size();
        world = stepWorld(world, input, map, nullptr, nullptr);
        feed();
        if (!hasAgent(world, k_victim_id)) {
            death_ns = toNanos(world.tick);
            ASSERT_EQ(field.pieces.size(), before + k_pieces_per_suit);
        } else {
            EXPECT_EQ(field.pieces.size(), before);
        }
    }
    ASSERT_TRUE(death_ns.has_value()) << "fixture: the explosive round should kill the victim";
    ASSERT_TRUE(hasAgent(world, k_shooter_id));
    ASSERT_FALSE(world.explosions.empty()) << "fixture: the kill should be an explosion's";

    Vec3<double> const body_v{
        static_cast<double>(victim_last->live.body.velocity.x.numerical_value_in(mm / s)),
        static_cast<double>(victim_last->live.body.velocity.y.numerical_value_in(mm / s)),
        static_cast<double>(victim_last->live.body.velocity.z.numerical_value_in(mm / s))};
    double const scatter = render::k_debris_scatter_speed.numerical_value_in(mm / s);
    double best = 0.0;
    for (render::DebrisPiece const& p : field.pieces) {
        Vec3<Length> const c = render::debrisCenter(p.part);
        for (Explosion const& e : world.explosions) {
            double const dx =
                c.x.numerical_value_in(mm) - static_cast<double>(toMillimeters(e.position.x));
            double const dy =
                c.y.numerical_value_in(mm) - static_cast<double>(toMillimeters(e.position.y));
            double const dz =
                c.z.numerical_value_in(mm) - static_cast<double>(toMillimeters(e.position.z));
            double const d = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (d < 1.0) continue;
            double const along = ((p.velocity.x - body_v.x) * dx + (p.velocity.y - body_v.y) * dy +
                                  (p.velocity.z - body_v.z) * dz) /
                                 d;
            best = std::max(best, along);
        }
    }
    EXPECT_GT(best, scatter);

    std::int64_t const end_ns = *death_ns + render::k_debris_life_ns;
    while (toNanos(world.tick) < end_ns) {
        WorldInput input;
        input.agent_inputs.resize(world.agents.size());
        world = stepWorld(world, input, map, nullptr, nullptr);
        feed();
        EXPECT_LE(field.pieces.size(), k_pieces_per_suit);
        for (render::DebrisPiece const& p : field.pieces) EXPECT_EQ(p.born_ns, *death_ns);
    }
    ASSERT_TRUE(hasAgent(world, k_shooter_id));
    EXPECT_TRUE(field.pieces.empty());
}

}  // namespace
}  // namespace unbound
