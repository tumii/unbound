/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The previews on katabatic_t2 with two deployables on its highest base roof: a SolidSet built from
// the map with its structure grid and one built from a copy whose grid is cleared give the same
// trajectory and the same grapple aim.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/preview/grapple_aim.hpp"
#include "src/unbound/preview/trajectory.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/structure_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

Vec3Point<ExactLength> pointMm(double x, double y, double z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                  exactLengthFromMm(std::llround(y)),
                                  exactLengthFromMm(std::llround(z))};
}

Vec3<ExactSpeed> speedMmS(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3<ExactSpeed>{ExactSpeed{x * mm / s}, ExactSpeed{y * mm / s}, ExactSpeed{z * mm / s}};
}

/// \brief katabatic_t2 (gridded), a copy with its grid cleared, the highest plain box and a world
///   holding a box and a mine on that box's roof.
struct Scene {
    GameMap map;
    GameMap cleared;
    double cx = 0.0;
    double cy = 0.0;
    double top = 0.0;
    double mid_z = 0.0;
    double half_x = 0.0;
    double footprint = 0.0;
    WorldState world;
};

Scene const& scene() {
    static Scene const k_scene = [] {
        Scene sc;
        sc.map = loadMap("maps/katabatic_t2.map.ubd");
        sc.cleared = sc.map;
        sc.cleared.structure_grid = StructureGrid{};
        std::optional<std::size_t> const roof = testing::highestPlainBox(sc.map);
        EXPECT_TRUE(roof.has_value());
        StructurePrimitive const& b = sc.map.structures[roof.value_or(0)];
        sc.cx = b.center_x_mm;
        sc.cy = b.center_y_mm;
        sc.top = b.center_z_mm + b.half_z_mm;
        sc.mid_z = b.center_z_mm;
        sc.half_x = b.half_x_mm;
        sc.footprint = std::min(b.half_x_mm, b.half_y_mm);
        sc.world.rules.constraint = freeHeading();
        sc.world.tick = tickFromNanos(0);
        PlayerState placer = makeAgent(sc.cx, sc.top, 0, suit::SuitType::k_medium);
        DeployableState box;
        box.spawn.id = sc.world.next_deployable_id++;
        box.spawn.kind = DeployableKind::k_box;
        box.live.center = pointMm(sc.cx + sc.footprint / 4.0, sc.cy, sc.top + 500.0);
        box.spawn.half_extents = Vec3<ExactLength>{exactLengthFromMm(500), exactLengthFromMm(500),
                                                   exactLengthFromMm(500)};
        box.live.hitpoints = 400;
        box.spawn.hitpoints_max = 400;
        sc.world.deployables.push_back(box);
        sc.world.deployables.push_back(
            placedDeployable(DeployableKind::k_mine, placer, 0,
                             pointMm(sc.cx - sc.footprint / 4.0, sc.cy, sc.top + 50.0),
                             sc.world.next_deployable_id++));
        return sc;
    }();
    return k_scene;
}

TEST(StructureGridPreviewSceneTest, TheMapHasACoveringGridAndThePlainCopyHasNone) {
    Scene const& sc = scene();
    ASSERT_TRUE(testing::highestPlainBox(sc.map).has_value());
    EXPECT_TRUE(structureGridCovers(sc.map.structure_grid, sc.map.structures.size()));
    EXPECT_FALSE(structureGridCovers(sc.cleared.structure_grid, sc.cleared.structures.size()));
}

PlayerState agentAt(double x, double y, double z) {
    PlayerState p = makeAgent(x, z, 1, suit::SuitType::k_light);
    p.live.body.position = pointMm(x, y, z);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

void expectSamePreview(PlayerState const& start, PlayerControls const& held,
                       std::string const& label) {
    SCOPED_TRACE(label);
    Scene const& sc = scene();
    std::vector<StructurePrimitive> const deployable_solids =
        deployableSolids(sc.world.deployables);
    TickPoint const start_tick = tickFromNanos(0);
    TrajectoryPreview const gridded =
        predictTrajectory(start, held, start_tick, sc.map, freeHeading(),
                          SolidSet{sc.map, deployable_solids}, 200, 10);
    TrajectoryPreview const plain =
        predictTrajectory(start, held, start_tick, sc.cleared, freeHeading(),
                          SolidSet{sc.cleared, deployable_solids}, 200, 10);
    EXPECT_TRUE(gridded.radius == plain.radius);
    ASSERT_EQ(gridded.centers.size(), plain.centers.size());
    for (std::size_t i = 0; i < gridded.centers.size(); ++i) {
        EXPECT_TRUE(gridded.centers[i].x == plain.centers[i].x &&
                    gridded.centers[i].y == plain.centers[i].y &&
                    gridded.centers[i].z == plain.centers[i].z)
            << "sample " << i;
    }
}

TEST(StructureGridPreviewTest, PredictTrajectoryIsTheSameWithAndWithoutTheGrid) {
    Scene const& sc = scene();
    PlayerControls idle;

    expectSamePreview(agentAt(sc.cx, sc.cy, sc.top), idle, "standing on the roof");

    PlayerControls run;
    run.move_forward = true;
    run.view_yaw = 0;
    expectSamePreview(agentAt(sc.cx + sc.half_x - 300.0, sc.cy, sc.top), run,
                      "running off the roof's edge");

    PlayerControls jet;
    jet.jet_held = true;
    jet.thrust_z = 1;
    jet.move_forward = true;
    jet.view_yaw = 0x8000;
    expectSamePreview(agentAt(sc.cx + sc.half_x + 1500.0, sc.cy, sc.mid_z), jet,
                      "beside the wall jetting into it");

    PlayerControls ski;
    ski.ski_held = true;
    PlayerState skier = agentAt(sc.cx + sc.half_x + 6000.0, sc.cy, sc.top + 2000.0);
    skier.live.body.velocity = speedMmS(-12000, 0, -2000);
    expectSamePreview(skier, ski, "skiing down toward it");

    PlayerState faller = agentAt(sc.cx, sc.cy, sc.top + 4000.0);
    faller.live.body.velocity = speedMmS(0, 0, -5000);
    expectSamePreview(faller, idle, "falling onto the roof");
}

void expectSameAim(Vec3Point<ExactLength> const& aim, std::string const& label) {
    SCOPED_TRACE(label);
    Scene const& sc = scene();
    WorldState world = sc.world;
    PlayerState ego = agentAt(sc.cx, sc.cy, sc.top);
    ego.live.arm.item = ArmItem::k_grapple;
    ego.spawn.arm_weapon = weapon::WeaponType::k_grapple;
    ego.live.arm.items_ready = armCapacity(ego.spawn.suit_type, ArmItem::k_grapple);
    ego.live.arm.charge_ns = 500 * ms;
    world.agents.push_back(ego);

    std::optional<GrappleAimPreview> const gridded = previewGrappleAim(world, sc.map, ego, aim);
    std::optional<GrappleAimPreview> const plain = previewGrappleAim(world, sc.cleared, ego, aim);
    ASSERT_TRUE(gridded.has_value());
    ASSERT_TRUE(plain.has_value());
    EXPECT_TRUE(gridded->origin.x == plain->origin.x && gridded->origin.y == plain->origin.y &&
                gridded->origin.z == plain->origin.z);
    EXPECT_TRUE(gridded->range == plain->range);
    EXPECT_TRUE(gridded->hit.anchor.x == plain->hit.anchor.x &&
                gridded->hit.anchor.y == plain->hit.anchor.y &&
                gridded->hit.anchor.z == plain->hit.anchor.z);
    EXPECT_EQ(gridded->hit.kind, plain->hit.kind);
    EXPECT_EQ(gridded->hit.target_id, plain->hit.target_id);
    EXPECT_EQ(gridded->hit.outcome, plain->hit.outcome);
    ASSERT_EQ(gridded->path.size(), plain->path.size());
    for (std::size_t i = 0; i < gridded->path.size(); ++i) {
        EXPECT_TRUE(gridded->path[i].x == plain->path[i].x &&
                    gridded->path[i].y == plain->path[i].y &&
                    gridded->path[i].z == plain->path[i].z)
            << "point " << i;
    }
}

TEST(StructureGridPreviewTest, PreviewGrappleAimIsTheSameWithAndWithoutTheGrid) {
    Scene const& sc = scene();
    expectSameAim(pointMm(sc.cx + sc.half_x, sc.cy, sc.mid_z), "at the base wall");
    expectSameAim(pointMm(sc.cx - sc.half_x, sc.cy, sc.top), "at the roof's far edge");
    expectSameAim(pointMm(sc.cx, sc.cy, sc.top + 50000.0), "into open sky");
}

}  // namespace
}  // namespace unbound
