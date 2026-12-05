/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"

// stepWorld's marker pass: each agent's look.laser_mark after a tick.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)
using weapon::WeaponType;

constexpr std::uint64_t k_owner = 3;
constexpr std::uint64_t k_target = 7;
constexpr double k_near_mm = 6'000.0;
constexpr double k_far_mm = 150'000.0;
constexpr int k_max_warm_ticks = 1000;

std::vector<suit::SuitType> const k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                          suit::SuitType::k_heavy};

// A 400 m flat floor: room for the 150 m case.
GameMap wideFloor() {
    constexpr std::uint32_t k_n = 201;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

PlayerState agentAt(std::uint64_t id, std::uint8_t team, suit::SuitType suit, double x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = team;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    Vec3Point<ExactLength> const feet{static_cast<std::int64_t>(x_mm) * mm, 0 * mm, 0 * mm};
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.grounded = true;
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        p.spawn.loadout.weapons[static_cast<std::size_t>(s)] = WeaponType::k_none;
    }
    return p;
}

Vec3<Length> capsuleCentre(PlayerState const& p) {
    Vec3<Length> c{p.live.body.position.x, p.live.body.position.y, p.live.body.position.z};
    c.z = c.z + suitCapsule(p.spawn.suit_type).heightMm() / 2.0;
    return c;
}

// Points `owner`'s view at `point` (the eye moves with the look, so refine a few times).
void aimAt(PlayerState* owner, Vec3<Length> const& point) {
    for (int i = 0; i < 4; ++i) {
        Vec3<Length> const d = point - eyePoint(*owner);
        double const dx = d.x.numerical_value_in(mm);
        double const dy = d.y.numerical_value_in(mm);
        double const dz = d.z.numerical_value_in(mm);
        owner->live.look.view_yaw = yawToQuantum(std::atan2(dy, dx));
        owner->live.look.view_pitch = pitchToQuantum(std::atan2(dz, std::hypot(dx, dy)));
    }
}

PlayerState const* find(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

// Every agent keeps its view; the owner holds the laser key when `laser`.
WorldState stepOnce(WorldState const& w, GameMap const& map, bool laser) {
    WorldInput wi;
    for (PlayerState const& a : w.agents) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        in.controls.view_yaw = a.live.look.view_yaw;
        in.controls.view_pitch = a.live.look.view_pitch;
        in.controls.laser_held = laser && a.spawn.agent_id == k_owner;
        wi.agent_inputs.push_back(AgentInput(in));
    }
    return stepWorld(w, wi, map);
}

// Steps from a cold laser until the owner's laser is shown; every tick before that must carry no
// mark. Returns the first warm world.
WorldState stepUntilWarm(WorldState w, GameMap const& map, bool laser = true) {
    for (int t = 0; t < k_max_warm_ticks; ++t) {
        w = stepOnce(w, map, laser);
        PlayerState const* owner = find(w, k_owner);
        if (owner == nullptr) {
            ADD_FAILURE() << "owner gone";
            return w;
        }
        if (laserShown(*owner)) return w;
        EXPECT_FALSE(owner->live.look.laser_mark.has_value()) << "cold laser, tick " << t;
    }
    ADD_FAILURE() << "laser never warmed";
    return w;
}

struct Scene {
    GameMap map = wideFloor();
    WorldState world;
    Scene(suit::SuitType owner_suit, suit::SuitType target_suit, double distance_mm,
          std::uint8_t target_team = 2) {
        PlayerState owner = agentAt(k_owner, 1, owner_suit, -distance_mm / 2.0);
        PlayerState const target = agentAt(k_target, target_team, target_suit, distance_mm / 2.0);
        aimAt(&owner, capsuleCentre(target));
        world.agents = {owner, target};
    }
    std::optional<std::uint64_t> warmMark() {
        WorldState const w = stepUntilWarm(world, map);
        PlayerState const* owner = find(w, k_owner);
        return owner != nullptr ? owner->live.look.laser_mark : std::nullopt;
    }
};

TEST(LaserMarkTest, EverySuitMarksEverySuitNearAndFar) {
    for (suit::SuitType const owner : k_suits) {
        for (suit::SuitType const target : k_suits) {
            for (double const distance : {k_near_mm, k_far_mm}) {
                Scene scene(owner, target, distance);
                EXPECT_EQ(scene.warmMark(), std::optional<std::uint64_t>{k_target})
                    << "owner " << static_cast<int>(owner) << " target " << static_cast<int>(target)
                    << " at " << distance << " mm";
            }
        }
    }
}

TEST(LaserMarkTest, OnlyTheShownLaserCarriesAMarkAndTheTargetHasNone) {
    Scene scene(suit::SuitType::k_medium, suit::SuitType::k_medium, k_near_mm);
    WorldState const w = stepUntilWarm(scene.world, scene.map);
    ASSERT_NE(find(w, k_target), nullptr);
    EXPECT_FALSE(find(w, k_target)->live.look.laser_mark.has_value());
    EXPECT_EQ(find(w, k_owner)->live.look.laser_mark, std::optional<std::uint64_t>{k_target});
}

TEST(LaserMarkTest, ReleasingTheKeyClearsTheMark) {
    Scene scene(suit::SuitType::k_medium, suit::SuitType::k_medium, k_near_mm);
    WorldState w = stepUntilWarm(scene.world, scene.map);
    ASSERT_TRUE(find(w, k_owner)->live.look.laser_mark.has_value());
    w = stepOnce(w, scene.map, false);
    ASSERT_FALSE(laserShown(*find(w, k_owner)));
    EXPECT_FALSE(find(w, k_owner)->live.look.laser_mark.has_value());
}

TEST(LaserMarkTest, ABoxBetweenGivesNoMark) {
    Scene scene(suit::SuitType::k_medium, suit::SuitType::k_medium, k_near_mm);
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_z_mm = 2500.0;
    box.half_x_mm = 300.0;
    box.half_y_mm = 3000.0;
    box.half_z_mm = 2500.0;
    scene.map.structures.push_back(box);
    EXPECT_FALSE(scene.warmMark().has_value());
}

TEST(LaserMarkTest, OpenSkyGivesNoMark) {
    Scene scene(suit::SuitType::k_medium, suit::SuitType::k_medium, k_near_mm);
    scene.world.agents[0].live.look.view_pitch = pitchToQuantum(1.2);
    EXPECT_FALSE(scene.warmMark().has_value());
}

// The marker pass runs before the death prune: a target already dead at the tick's start is still
// on the ray, and the owner's mark names it although it is gone from the returned world.
TEST(LaserMarkTest, AMarkMayNameAnAgentPrunedThisTick) {
    Scene scene(suit::SuitType::k_medium, suit::SuitType::k_medium, k_near_mm);
    WorldState w = stepUntilWarm(scene.world, scene.map);
    ASSERT_EQ(find(w, k_owner)->live.look.laser_mark, std::optional<std::uint64_t>{k_target});
    for (PlayerState& a : w.agents) {
        if (a.spawn.agent_id == k_target) a.live.vitals.armor = 0;
    }
    WorldState const next = stepOnce(w, scene.map, true);
    ASSERT_EQ(find(next, k_target), nullptr) << "test setup: the dead target is pruned";
    ASSERT_NE(find(next, k_owner), nullptr);
    EXPECT_EQ(find(next, k_owner)->live.look.laser_mark, std::optional<std::uint64_t>{k_target});
}

TEST(LaserMarkTest, ATeammateIsMarkedToo) {
    Scene scene(suit::SuitType::k_medium, suit::SuitType::k_medium, k_near_mm, 1);
    EXPECT_EQ(scene.warmMark(), std::optional<std::uint64_t>{k_target});
}

TEST(LaserMarkTest, TheAgentOrderDoesNotChangeTheMarks) {
    // Two owners lasering each other plus a bystander behind one of them: swapped order, same
    // marks.
    PlayerState a = agentAt(k_owner, 1, suit::SuitType::k_light, -3000.0);
    PlayerState b = agentAt(k_target, 2, suit::SuitType::k_heavy, 3000.0);
    PlayerState const c = agentAt(11, 2, suit::SuitType::k_medium, 20'000.0);
    aimAt(&a, capsuleCentre(b));
    aimAt(&b, capsuleCentre(a));
    a.live.look.laser_warmup_ns = k_laser_warmup_ns;
    a.live.look.laser_on = true;
    b.live.look.laser_warmup_ns = k_laser_warmup_ns;
    b.live.look.laser_on = true;
    GameMap const map = wideFloor();
    auto step_all_lasers = [&](std::vector<PlayerState> agents) {
        WorldState w;
        w.agents = std::move(agents);
        WorldInput wi;
        for (PlayerState const& p : w.agents) {
            PlayerInputState in;
            in.controls.tick = w.tick + k_physics_tick_ns * ns;
            in.controls.view_yaw = p.live.look.view_yaw;
            in.controls.view_pitch = p.live.look.view_pitch;
            in.controls.laser_held = p.spawn.agent_id != 11;
            wi.agent_inputs.push_back(AgentInput(in));
        }
        return stepWorld(w, wi, map);
    };
    WorldState const forward = step_all_lasers({a, b, c});
    WorldState const backward = step_all_lasers({c, b, a});
    for (std::uint64_t const id : {k_owner, k_target, std::uint64_t{11}}) {
        ASSERT_NE(find(forward, id), nullptr);
        ASSERT_NE(find(backward, id), nullptr);
        EXPECT_EQ(find(forward, id)->live.look.laser_mark, find(backward, id)->live.look.laser_mark)
            << "agent " << id;
    }
    EXPECT_EQ(find(forward, k_owner)->live.look.laser_mark, std::optional<std::uint64_t>{k_target});
    EXPECT_EQ(find(forward, k_target)->live.look.laser_mark, std::optional<std::uint64_t>{k_owner});
    EXPECT_FALSE(find(forward, 11)->live.look.laser_mark.has_value());
}

TEST(LaserMarkTest, TheLargeCarriersAlwaysOnLaserMarksWithoutTheKey) {
    Scene scene(suit::SuitType::k_heavy, suit::SuitType::k_medium, k_near_mm);
    PlayerState& owner = scene.world.agents[0];
    auto const slot = InventorySlot::k_weapon_4;
    owner.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = WeaponType::k_mortar;
    owner.live.slots.current = static_cast<std::uint8_t>(slot);
    ASSERT_TRUE(largeCarrierCurrent(owner));
    ASSERT_FALSE(owner.live.look.large_laser_off);
    WorldState const w = stepUntilWarm(scene.world, scene.map, false);
    EXPECT_EQ(find(w, k_owner)->live.look.laser_mark, std::optional<std::uint64_t>{k_target});
}

}  // namespace
}  // namespace unbound
