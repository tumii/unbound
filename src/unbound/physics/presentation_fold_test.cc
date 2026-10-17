// The presentation a world step reports (WorldStepEvents::presentation), folded with
// foldWorldPresentation (kinematics/presentation_fold.hpp) over a two-agent scenario: a dash, a
// shield block, a slot switch, a chaingun spin and a grapple miss.

#include "unbound/kinematics/presentation_fold.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr int k_ticks = 700;
constexpr std::uint64_t k_runner = 0;
constexpr std::uint64_t k_gunner = 1;
constexpr int k_dash_tick = 30;
constexpr int k_switch_tick = 100;
constexpr int k_switch_back_tick = 420;
constexpr int k_spin_from_tick = 200;
constexpr int k_spin_until_tick = 330;
constexpr int k_gunner_fire_from_tick = 50;
constexpr int k_gunner_fire_until_tick = 90;
constexpr int k_grapple_hold_from_tick = 450;
constexpr int k_grapple_hold_until_tick = 520;

constexpr std::size_t k_chaingun_slot = static_cast<std::size_t>(InventorySlot::k_weapon_2);

/// \brief The two agents: the runner (light, team 1, grapple arm) at x = -2500 mm and the gunner
///   (medium, team 2) at x = 2500 mm, both 1 m above the floor with the chaingun of `makeAgent` in
///   weapon slot 2 and the melee slot selected.
WorldState makeWorld() {
    WorldState world;
    world.tick = tickFromNanos(0);
    PlayerState runner = makeAgent(-2500.0, 1000.0, k_runner, suit::SuitType::k_light);
    runner.spawn.team_id = 1;
    runner.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_grapple;
    runner.spawn.arm_weapon = weapon::WeaponType::k_grapple;
    runner.live.arm.item = armItemForWeapon(runner.spawn.arm_weapon);
    runner.live.arm.items_ready = armCapacity(runner.spawn.suit_type, runner.live.arm.item);
    PlayerState gunner = makeAgent(2500.0, 1000.0, k_gunner, suit::SuitType::k_medium);
    gunner.spawn.team_id = 2;
    world.agents = {runner, gunner};
    return world;
}

/// \brief The feet of `agent_id` in `world` plus `lift_mm` in z; the origin when it is absent.
Vec3Point<ExactLength> liftedFeet(WorldState const& world, std::uint64_t agent_id,
                                  std::int64_t lift_mm) {
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id != agent_id) continue;
        Vec3Point<ExactLength> point = agent.live.body.position;
        point.z += exactLengthFromMm(lift_mm);
        return point;
    }
    return Vec3Point<ExactLength>{};
}

/// \brief The runner's input at tick `t`: a dash at `k_dash_tick`, a switch to the chaingun at
///   `k_switch_tick` and back to melee at `k_switch_back_tick`, fire held over
///   [`k_spin_from_tick`, `k_spin_until_tick`), the throw key held over the grapple window and
///   released on its last tick, aiming straight up over both (a miss), otherwise aiming at the
///   gunner; it walks and skis on cycles.
PlayerInputState runnerInput(int t, WorldState const& world) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t + 1) * k_test_tick_ns);
    in.controls.move_right = (t / 60) % 2 == 0;
    in.controls.move_left = !in.controls.move_right;
    in.controls.ski_held = (t / 45) % 3 == 1;
    in.intents.jump_pressed = t % 90 == 40;
    in.intents.dash_pressed = t == k_dash_tick;
    if (t == k_switch_tick) in.intents.select_slot = static_cast<std::uint8_t>(k_chaingun_slot);
    if (t == k_switch_back_tick) {
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
    }
    in.controls.fire_held = t >= k_spin_from_tick && t < k_spin_until_tick;
    bool const grappling = t >= k_grapple_hold_from_tick && t < k_grapple_hold_until_tick;
    bool const aiming_up = t >= k_grapple_hold_from_tick && t <= k_grapple_hold_until_tick;
    in.intents.throw_held = grappling;
    in.controls.aim_target =
        aiming_up ? liftedFeet(world, k_runner, 40000) : liftedFeet(world, k_gunner, 900);
    return in;
}

/// \brief The gunner's input at tick `t`: its chaingun selected at once, fire held over
///   [`k_gunner_fire_from_tick`, `k_gunner_fire_until_tick`) at the runner's chest.
PlayerInputState gunnerInput(int t, WorldState const& world) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t + 1) * k_test_tick_ns);
    if (t == 0) in.intents.select_slot = static_cast<std::uint8_t>(k_chaingun_slot);
    in.controls.fire_held = t >= k_gunner_fire_from_tick && t < k_gunner_fire_until_tick;
    in.intents.fire_pressed = t == k_gunner_fire_from_tick;
    in.controls.aim_target = liftedFeet(world, k_runner, 900);
    return in;
}

/// \brief The presentation the old in-state fields of `agent` describe.
AgentPresentation fromStateFields(PlayerState const& agent) {
    AgentPresentation p;
    p.ski_axis = agent.live.body.ski_axis;
    p.ski_preparing = agent.live.body.ski_preparing;
    p.ski_lock_assisting = agent.live.body.ski_lock_assisting;
    p.structure_supported = agent.live.body.structure_supported;
    p.last_dash_at = agent.live.body.last_dash_at;
    p.last_shield_block = agent.live.vitals.last_shield_block;
    p.last_damage_yaw = agent.live.vitals.last_damage_yaw;
    p.previous_slot = agent.live.slots.previous;
    p.spin_rising = agent.live.slots.spin_rising;
    p.grapple_miss = agent.live.grapple.miss;
    p.grapple_cast_origin = agent.live.grapple.cast_origin;
    return p;
}

/// \brief Whether `a` and `b` are equal component by component.
bool sameVec(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

/// \brief Whether `a` and `b` are the same point.
bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

/// \brief Which scenario moments were observed at least once.
struct Observed {
    bool dashed = false;
    bool shield_blocked = false;
    bool damaged_with_yaw = false;
    bool switched = false;
    bool spin_rising = false;
    bool spin_falling = false;
    bool grapple_missed = false;
};

TEST(PresentationFoldScenarioTest, FoldedPresentationEqualsTheInStateFieldsEveryTick) {
    GameMap const map = flatFloor();
    WorldState world = makeWorld();
    WorldPresentation presentation;
    for (PlayerState const& agent : world.agents) {
        presentation.agents[agent.spawn.agent_id] = fromStateFields(agent);
    }
    Observed observed;
    for (int t = 0; t < k_ticks; ++t) {
        WorldInput input;
        for (PlayerState const& agent : world.agents) {
            input.agent_inputs.emplace_back(
                agent.spawn.agent_id == k_runner ? runnerInput(t, world) : gunnerInput(t, world));
        }
        WorldStepEvents events;
        WorldState const next = stepWorld(world, input, map, nullptr, &events);
        presentation = foldWorldPresentation(presentation, world, next, events);
        ASSERT_EQ(events.presentation.size(), next.agents.size()) << "tick " << t;
        for (PresentationSample const& sample : events.presentation) {
            observed.dashed = observed.dashed || sample.dashed;
            observed.shield_blocked = observed.shield_blocked || sample.shield_blocked;
            observed.damaged_with_yaw = observed.damaged_with_yaw || sample.damage_yaw.has_value();
            observed.grapple_missed =
                observed.grapple_missed || sample.grapple_miss == GrappleMissKind::k_flying_off;
        }
        for (PlayerState const& agent : next.agents) {
            AgentPresentation const expected = fromStateFields(agent);
            AgentPresentation const folded = presentationOf(presentation, agent.spawn.agent_id);
            SCOPED_TRACE(testing::Message() << "tick " << t << " agent " << agent.spawn.agent_id);
            EXPECT_TRUE(sameVec(folded.ski_axis, expected.ski_axis));
            EXPECT_EQ(folded.ski_preparing, expected.ski_preparing);
            EXPECT_EQ(folded.ski_lock_assisting, expected.ski_lock_assisting);
            EXPECT_EQ(folded.structure_supported, expected.structure_supported);
            EXPECT_EQ(folded.last_dash_at, expected.last_dash_at);
            EXPECT_EQ(folded.last_shield_block, expected.last_shield_block);
            EXPECT_EQ(folded.last_damage_yaw, expected.last_damage_yaw);
            EXPECT_EQ(folded.previous_slot, expected.previous_slot);
            EXPECT_EQ(folded.spin_rising, expected.spin_rising);
            EXPECT_EQ(folded.grapple_miss, expected.grapple_miss);
            if (expected.grapple_miss != GrappleMissKind::k_none) {
                EXPECT_TRUE(samePoint(folded.grapple_cast_origin, expected.grapple_cast_origin));
            }
            if (agent.spawn.agent_id == k_runner) {
                observed.switched = observed.switched || folded.previous_slot != 0;
                if (agent.live.slots.spin_ns > 0 * ns) {
                    observed.spin_rising = observed.spin_rising || folded.spin_rising;
                    observed.spin_falling = observed.spin_falling || !folded.spin_rising;
                }
            }
        }
        world = next;
    }
    EXPECT_TRUE(observed.dashed);
    EXPECT_TRUE(observed.shield_blocked);
    EXPECT_TRUE(observed.damaged_with_yaw);
    EXPECT_TRUE(observed.switched);
    EXPECT_TRUE(observed.spin_rising);
    EXPECT_TRUE(observed.spin_falling);
    EXPECT_TRUE(observed.grapple_missed);
}

}  // namespace
}  // namespace unbound
