/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/drawn_ropes.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/physics/grapple_step.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/testing/agent_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/rope.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/structure/structure_primitive.hpp"

// drawRopesFromLaunchers: which agents of a scene get the bends of a rope from their launcher.
namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;

Vec3<double> mmDoubles(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

Vec3Point<ExactLength> pointAt(Vec3<double> const& v) {
    return {exactLengthFromMm(std::llround(v.x)), exactLengthFromMm(std::llround(v.y)),
            exactLengthFromMm(std::llround(v.z))};
}

// Agents with a hook out at right angles to the side their launcher stands on, on a flat map where
// each has an upright corner in the launcher's line that clears the centre's: no stored bend, one
// from the launcher.
struct RopeScene {
    GameMap map;
    int agents = 0;

    RopeScene() {
        map.width_m = 100.0;
        map.depth_m = 100.0;
        map.cell_size_m = 50.0;
        MapLayer layer;
        layer.grid_width = 2;
        layer.grid_height = 2;
        layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
        layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
        map.layers.push_back(layer);
    }

    PlayerState addAgent() {
        PlayerState p = freshAgent();
        p.spawn.agent_id = static_cast<std::uint64_t>(++agents);
        p.live.body.position = pointAt({-40'000.0 + 12'000.0 * agents, 0.0, 0.0});
        p.live.body.prev_position = p.live.body.position;
        Vec3<double> const centre = mmDoubles(ropeOwnerEnd(p));
        Vec3<double> const off = mmDoubles(grappleOwnerEnd(p, std::nullopt)) - centre;
        Vec3<double> const side = normalized(Vec3<double>{off.x, off.y, 0.0});
        Vec3<double> const ahead = cross(Vec3<double>{0.0, 0.0, 1.0}, side);
        p.live.grapple.phase = GrapplePhase::k_attached;
        p.live.grapple.target = GrappleTargetKind::k_world;
        p.live.grapple.target_id = 999;
        p.live.grapple.attach_length_mm = 8000;
        p.live.grapple.anchor = pointAt(centre + ahead * 8000.0);
        double const half = 1000.0;
        Vec3<double> const block =
            centre + ahead * 2000.0 +
            side * (0.375 * std::hypot(off.x, off.y) + half * std::numbers::sqrt2);
        StructurePrimitive corner;
        corner.kind = StructureKind::k_box;
        corner.center_x_mm = block.x;
        corner.center_y_mm = block.y;
        corner.center_z_mm = block.z;
        corner.half_x_mm = half;
        corner.half_y_mm = half;
        corner.half_z_mm = 20'000.0;
        corner.yaw_rad = std::atan2(side.y, side.x) + std::numbers::pi / 4.0;
        map.structures.push_back(corner);
        return p;
    }
};

// `drawn` is `stored` with exactly the bends launcherGrapple gives it, one more than it stored.
void expectBentFromTheLauncher(PlayerState const& drawn, PlayerState const& stored,
                               std::optional<Slice> const& clamp, GameMap const& map) {
    AgentGrapple const expected = launcherGrapple(stored, clamp, map);
    ASSERT_EQ(expected.pivot_count, 1) << "test setup: the launcher's rope bends";
    EXPECT_EQ(drawn.live.grapple.pivot_count, expected.pivot_count);
    EXPECT_EQ(drawn.live.grapple.pivots, expected.pivots);
    EXPECT_EQ(drawn.live.grapple.phase, stored.live.grapple.phase);
    EXPECT_EQ(drawn.live.grapple.attach_length_mm, stored.live.grapple.attach_length_mm);
    EXPECT_EQ(drawn.spawn.agent_id, stored.spawn.agent_id);
    EXPECT_EQ(drawn.live.body.position.x, stored.live.body.position.x);
}

void expectStoredBends(PlayerState const& drawn) {
    EXPECT_EQ(drawn.live.grapple.phase, GrapplePhase::k_attached);
    EXPECT_EQ(drawn.live.grapple.pivot_count, 0);
}

TEST(DrawRopesFromLaunchersTest, TheEgoTheFollowedAgentAndTheOthersGetTheLaunchersBends) {
    RopeScene ropes;
    PlayerState const ego = ropes.addAgent();
    PlayerState const followed = ropes.addAgent();
    PlayerState const other = ropes.addAgent();
    FrameScene scene;
    scene.ego_has_body = true;
    scene.ego = ego;
    scene.follow_active = true;
    scene.follow_state = followed;
    scene.agents.resize(2);
    scene.agents[0].state = followed;
    scene.agents[1].state = other;

    drawRopesFromLaunchers(&scene, ropes.map);

    expectBentFromTheLauncher(scene.ego, ego, std::nullopt, ropes.map);
    expectBentFromTheLauncher(scene.follow_state, followed, std::nullopt, ropes.map);
    ASSERT_EQ(scene.agents.size(), 2U);
    expectBentFromTheLauncher(scene.agents[0].state, followed, std::nullopt, ropes.map);
    expectBentFromTheLauncher(scene.agents[1].state, other, std::nullopt, ropes.map);
}

TEST(DrawRopesFromLaunchersTest, AnInactiveFollowStateAndTheWithheldAgentsStayAsTheyAre) {
    RopeScene ropes;
    PlayerState const ego = ropes.addAgent();
    PlayerState const followed = ropes.addAgent();
    PlayerState const withheld = ropes.addAgent();
    ASSERT_EQ(launcherGrapple(followed, std::nullopt, ropes.map).pivot_count, 1);
    ASSERT_EQ(launcherGrapple(withheld, std::nullopt, ropes.map).pivot_count, 1);
    FrameScene scene;
    scene.ego_has_body = true;
    scene.ego = ego;
    scene.follow_active = false;
    scene.follow_state = followed;
    scene.withheld_agents = {withheld};

    drawRopesFromLaunchers(&scene, ropes.map);

    expectStoredBends(scene.follow_state);
    ASSERT_EQ(scene.withheld_agents.size(), 1U);
    expectStoredBends(scene.withheld_agents[0]);
    expectBentFromTheLauncher(scene.ego, ego, std::nullopt, ropes.map);
}

// A steep aim behind the view holds the launcher elsewhere under a plane, so the bends differ.
TEST(DrawRopesFromLaunchersTest, TheScenesAimClampPlacesTheLauncher) {
    RopeScene ropes;
    PlayerState ego = ropes.addAgent();
    Vec3<double> const centre = mmDoubles(ropeOwnerEnd(ego));
    ego.live.look.aim_target = pointAt(centre + Vec3<double>{-100.0, 0.0, 4000.0});
    ego.live.grapple.anchor = pointAt(centre + Vec3<double>{0.0, 0.0, 9000.0});
    ropes.map.structures.clear();
    StructurePrimitive beam;
    beam.kind = StructureKind::k_box;
    beam.center_z_mm = centre.z + 4000.0;
    beam.half_y_mm = 5000.0;
    beam.half_x_mm = 100.0;
    beam.half_z_mm = 100.0;
    int differ = 0;
    for (double dx = -600.0; dx <= 600.0; dx += 25.0) {
        beam.center_x_mm = centre.x + dx;
        ropes.map.structures = {beam};
        for (std::optional<Slice> const& clamp :
             {std::optional<Slice>{Slice{}}, std::optional<Slice>{}}) {
            FrameScene scene;
            scene.ego_has_body = true;
            scene.ego = ego;
            scene.aim_clamp = clamp;
            drawRopesFromLaunchers(&scene, ropes.map);
            AgentGrapple const expected = launcherGrapple(ego, clamp, ropes.map);
            EXPECT_EQ(scene.ego.live.grapple.pivot_count, expected.pivot_count) << dx;
            EXPECT_EQ(scene.ego.live.grapple.pivots, expected.pivots) << dx;
        }
        if (launcherGrapple(ego, Slice{}, ropes.map).pivots !=
            launcherGrapple(ego, std::nullopt, ropes.map).pivots) {
            ++differ;
        }
    }
    EXPECT_GT(differ, 0) << "the clamp makes no difference anywhere";
}

}  // namespace
}  // namespace unbound::app
