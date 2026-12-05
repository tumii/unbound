/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke, through stepWorld as the app runs it: one agent per suit draws its
// arm gun, looks from -89 to +89 degrees and stows; the heavy also draws its large slot. Every
// frame's armMeshDraws for the utility and the large arm, against a table built from armMeshSet,
// falls back to no primitive and has finite, orthonormal frames. Lives outside //src so no render
// target depends on the simulation kernel.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <string>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/arm_mesh.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"

namespace unbound {
namespace {

using Category = weapon::WeaponCategoryType;

constexpr std::uint64_t k_agent = 5;
constexpr double k_deg = std::numbers::pi / 180.0;

render::SuitMeshTable armTable() {
    render::SuitMeshTable table;
    std::size_t next = 0;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        render3d::ArmMeshSet const set = render3d::armMeshSet(suit);
        render::ArmMeshIndices& arm = table.arm[static_cast<std::size_t>(suit)];
        for (auto const& s : set.segments) arm.segments.emplace_back(s.length_mm, next++);
        for (auto const& b : set.balls) arm.balls.emplace_back(b.radius_mm, next++);
        for (auto const& b : set.blocks) arm.blocks.emplace_back(b.half_mm, next++);
    }
    return table;
}

PlayerState armed(suit::SuitType suit) {
    PlayerState s;
    s.spawn.agent_id = k_agent;
    s.spawn.suit_type = suit;
    s.live.vitals.energy = suit::describe(suit).energy;
    s.live.vitals.armor = suit::describe(suit).armor;
    s.live.body.grounded = true;
    s.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    s.live.arm.item = ArmItem::k_weapon;
    s.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    return s;
}

std::optional<InventorySlot> largeSlot(PlayerState const& s) {
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (carrierClass(s.spawn.suit_type, s.spawn.loadout.weapons, slot) == Category::k_large)
            return slot;
    }
    return std::nullopt;
}

PlayerState const* agentIn(WorldState const& w) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == k_agent) return &a;
    }
    return nullptr;
}

double dot3(Vec3<double> const& a, Vec3<double> const& b) {
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

bool finiteFrame(render::SuitMeshDraw const& d) {
    double const o[3] = {d.origin.x.numerical_value_in(mm), d.origin.y.numerical_value_in(mm),
                         d.origin.z.numerical_value_in(mm)};
    for (double const v : o) {
        if (!std::isfinite(v)) return false;
    }
    for (Vec3<double> const* a : {&d.right, &d.up, &d.forward}) {
        if (!std::isfinite(a->x) || !std::isfinite(a->y) || !std::isfinite(a->z)) return false;
        if (std::abs(dot3(*a, *a) - 1.0) > 1e-9) return false;
    }
    return std::abs(dot3(d.right, d.up)) < 1e-9 && std::abs(dot3(d.right, d.forward)) < 1e-9 &&
           std::abs(dot3(d.up, d.forward)) < 1e-9;
}

struct Counts {
    int frames = 0;
    std::size_t draws = 0;
    std::size_t large_draws = 0;
};

void checkFrame(PlayerState const& s, AgentPresentation const& presentation, TickPoint now,
                render::SuitMeshTable const& table, Counts& counts, std::string const& what) {
    ++counts.frames;
    WeaponAim const aim = weaponAimOf(s);
    for (render::RobotArm const arm : {render::RobotArm::k_utility, render::RobotArm::k_large}) {
        render::ArmMeshDraws const got =
            render::armMeshDraws(s, presentation, aim, now, {}, {}, BodyMotion{}, table, arm);
        std::string const at = what + (arm == render::RobotArm::k_large ? " large" : " utility");
        EXPECT_TRUE(got.fallback_segments.empty()) << at;
        EXPECT_TRUE(got.fallback_balls.empty()) << at;
        EXPECT_TRUE(got.fallback_boxes.empty()) << at;
        for (render::SuitMeshDraw const& d : got.draws) EXPECT_TRUE(finiteFrame(d)) << at;
        (arm == render::RobotArm::k_large ? counts.large_draws : counts.draws) += got.draws.size();
    }
}

void run(WorldState& world, WorldPresentation& presentation, GameMap const& map,
         render::SuitMeshTable const& table, double from_deg, double to_deg,
         std::optional<InventorySlot> select, int ticks, Counts& counts, std::string const& what) {
    for (int t = 0; t < ticks; ++t) {
        double const pitch = from_deg + ((to_deg - from_deg) * t / std::max(1, ticks - 1));
        PlayerInputState in;
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        in.controls.view_pitch = pitchToQuantum(pitch * k_deg);
        if (t == 0 && select.has_value())
            in.intents.select_slot = static_cast<std::uint8_t>(*select);
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldState const before = world;
        WorldStepEvents events;
        world = stepWorld(world, wi, map, nullptr, &events);
        presentation = foldWorldPresentation(presentation, before, world, events);
        PlayerState const* agent = agentIn(world);
        if (agent == nullptr) {
            ADD_FAILURE() << what << " agent lost";
            return;
        }
        checkFrame(*agent, presentationOf(presentation, agent->spawn.agent_id), world.tick, table,
                   counts, what + " tick " + std::to_string(t));
        if (::testing::Test::HasFailure()) return;
    }
}

TEST(ArmMeshStepWorldTest, EverySuitsArmsDrawOnlyMeshesWhileDrawingLookingAndStowing) {
    GameMap const map = flatFloor();
    render::SuitMeshTable const table = armTable();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::string const name(suit::name(suit));
        PlayerState const start = armed(suit);
        WorldState world;
        world.agents.push_back(start);
        Counts counts;
        WorldPresentation presentation;
        run(world, presentation, map, table, 0.0, 0.0, std::nullopt, 10, counts, name + " settle");
        run(world, presentation, map, table, 0.0, -89.0, InventorySlot::k_arm, 60, counts,
            name + " arm draw");
        run(world, presentation, map, table, -89.0, 89.0, std::nullopt, 90, counts, name + " look");
        run(world, presentation, map, table, 89.0, 0.0, InventorySlot::k_melee, 60, counts,
            name + " arm stow");
        std::optional<InventorySlot> const large = largeSlot(start);
        if (large.has_value()) {
            run(world, presentation, map, table, 0.0, -89.0, *large, 60, counts,
                name + " large draw");
            run(world, presentation, map, table, -89.0, 89.0, std::nullopt, 90, counts,
                name + " large look");
            run(world, presentation, map, table, 89.0, 0.0, InventorySlot::k_melee, 60, counts,
                name + " large stow");
            EXPECT_GT(counts.large_draws, 0u) << name;
        } else {
            EXPECT_EQ(suit::describe(suit).capacity.large, 0) << name;
            EXPECT_EQ(counts.large_draws, 0u) << name;
        }
        EXPECT_GT(counts.draws, 0u) << name;
        std::printf("[smoke] %s: %d frames, %zu utility and %zu large arm mesh draws\n",
                    name.c_str(), counts.frames, counts.draws, counts.large_draws);
    }
}

}  // namespace
}  // namespace unbound
