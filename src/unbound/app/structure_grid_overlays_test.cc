/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The preview overlays on katabatic_t2 with two deployables on its highest base roof: the ego's
// path, a tracked enemy, a lasered agent and another agent's wrist beam, built over the map and
// over a copy whose structure grid is cleared, give the same tubes and beams.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/app/world_overlays.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/structure_fixtures.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

constexpr RenderColor k_effect{0.2f, 0.6f, 0.9f, 1.0f};
constexpr RenderColor k_player{0.8f, 0.3f, 0.5f, 1.0f};
ColorPalette const k_palette{};

FrameScene egoColorScene() {
    FrameScene scene;
    scene.ego_colors = RenderAgentColors{RenderColor{}, k_player, k_effect};
    return scene;
}

Vec3Point<ExactLength> pointMm(double x, double y, double z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                  exactLengthFromMm(std::llround(y)),
                                  exactLengthFromMm(std::llround(z))};
}

PlayerState agentAt(std::uint64_t id, double x, double y, double z) {
    PlayerState p = makeAgent(x, z, id, suit::SuitType::k_light);
    p.live.body.position = pointMm(x, y, z);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

void setLaser(PlayerState* agent) {
    agent->live.look.laser_on = true;
    agent->live.look.laser_warmup_ns = k_laser_warmup_ns;
}

TeamKnowledge tracking(TickPoint tick, std::uint64_t id) {
    TeamKnowledge knowledge;
    knowledge.side = KnowledgeSide{0, 0};
    knowledge.updated_at = tick;
    AgentKnowledge entry;
    entry.agent_id = id;
    entry.gathered = k_info_gathered_max;
    entry.tracked_until = tick + k_laser_track_duration;
    knowledge.agents.push_back(entry);
    return knowledge;
}

bool sameVec(Vec3d const& a, Vec3d const& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

bool sameCenters(std::vector<Vec3d> const& a, std::vector<Vec3d> const& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (!sameVec(a[i], b[i])) return false;
    }
    return true;
}

bool sameBeam(MarkerBeam const& a, MarkerBeam const& b) {
    return sameVec(a.start_mm, b.start_mm) && sameVec(a.end_mm, b.end_mm) &&
           a.color.r == b.color.r && a.color.g == b.color.g && a.color.b == b.color.b &&
           a.color.a == b.color.a && a.wrist_agent == b.wrist_agent && a.hit == b.hit;
}

bool sameGeometryBeam(OverlayBeamGeometry const& a, OverlayBeamGeometry const& b) {
    return sameVec(a.start_mm, b.start_mm) && sameVec(a.end_mm, b.end_mm) &&
           a.owner_id == b.owner_id && a.team_id == b.team_id && a.hit == b.hit;
}

bool sameGeometryTube(OverlayTubeGeometry const& a, OverlayTubeGeometry const& b) {
    return a.agent_id == b.agent_id && a.team_id == b.team_id &&
           sameCenters(a.centers_mm, b.centers_mm) && a.radius_mm == b.radius_mm;
}

/// \brief katabatic_t2 and its grid-cleared copy, a box and a mine on the highest base roof, the
///   ego (0) on that roof jetting, an airborne enemy (1, team 2) beside the base wall, and agent 2
///   (team 1) beside the base with its wrist laser on.
struct Scene {
    GameMap map;
    GameMap cleared;
    WorldState world;
    TeamKnowledge knowledge;
    Scene() {
        map = loadMap("maps/katabatic_t2.map.ubd");
        cleared = map;
        cleared.structure_grid = StructureGrid{};
        std::optional<std::size_t> const roof = testing::highestPlainBox(map);
        EXPECT_TRUE(roof.has_value());
        StructurePrimitive const& b = map.structures[roof.value_or(0)];
        double const cx = b.center_x_mm;
        double const cy = b.center_y_mm;
        double const top = b.center_z_mm + b.half_z_mm;
        double const quarter = std::min(b.half_x_mm, b.half_y_mm) / 4.0;

        world.tick = tickFromNanos(2'000'000'000);
        world.rules.constraint = freeHeading();
        PlayerState ego = agentAt(0, cx, cy, top);
        PlayerState enemy = agentAt(1, cx + b.half_x_mm + 1500.0, cy, b.center_z_mm);
        enemy.spawn.team_id = 2;
        enemy.live.body.grounded = false;
        enemy.live.body.velocity =
            Vec3<ExactSpeed>{-6000 * (mm / s), 0 * (mm / s), 8000 * (mm / s)};
        PlayerState lasering = agentAt(2, cx + b.half_x_mm + 5000.0, cy + 2000.0, top);
        lasering.spawn.team_id = 1;
        lasering.live.look.view_yaw = 0x8000;
        setLaser(&lasering);
        world.agents = {ego, enemy, lasering};

        DeployableState box;
        box.spawn.id = world.next_deployable_id++;
        box.spawn.kind = DeployableKind::k_box;
        box.live.center = pointMm(cx + quarter, cy, top + 500.0);
        box.spawn.half_extents = Vec3<ExactLength>{exactLengthFromMm(500), exactLengthFromMm(500),
                                                   exactLengthFromMm(500)};
        box.live.hitpoints = 400;
        box.spawn.hitpoints_max = 400;
        world.deployables.push_back(box);
        world.deployables.push_back(placedDeployable(DeployableKind::k_mine, ego, 0,
                                                     pointMm(cx - quarter, cy, top + 50.0),
                                                     world.next_deployable_id++));
        knowledge = tracking(world.tick, 1);
    }
    PreviewOverlayInputs previewInputs(GameMap const& m) const {
        PreviewOverlayInputs in;
        in.world = &world;
        in.map = &m;
        in.constraint = freeHeading();
        in.ego_has_body = true;
        in.ego = world.agents[0];
        in.held.jet_held = true;
        in.held.thrust_z = 1;
        in.held.move_forward = true;
        in.path_subject = world.agents[0];
        in.show_path = true;
        in.knowledge = &knowledge;
        return in;
    }
    WorldOverlayInputs worldInputs(GameMap const& m) const {
        WorldOverlayInputs in;
        in.world = &world;
        in.map = &m;
        in.constraint = freeHeading();
        in.ego_has_body = true;
        in.ego_id = 0;
        in.knowledge = &knowledge;
        in.lasered_agent = 2;
        return in;
    }
};

TEST(StructureGridOverlaysTest, TheSceneMapHasACoveringGridAndTheCopyHasNone) {
    Scene const sc;
    EXPECT_TRUE(structureGridCovers(sc.map.structure_grid, sc.map.structures.size()));
    EXPECT_FALSE(structureGridCovers(sc.cleared.structure_grid, sc.cleared.structures.size()));
}

TEST(StructureGridOverlaysTest,
     BuildPreviewOverlaysGivesTheSameTubesAndBeamsWithAndWithoutTheGrid) {
    Scene const sc;
    PreviewOverlays const gridded =
        buildPreviewOverlays(sc.previewInputs(sc.map), egoColorScene(), k_palette);
    PreviewOverlays const plain =
        buildPreviewOverlays(sc.previewInputs(sc.cleared), egoColorScene(), k_palette);
    ASSERT_FALSE(gridded.tubes.empty()) << "the own path is shown";
    ASSERT_EQ(gridded.tubes.size(), plain.tubes.size());
    for (std::size_t t = 0; t < gridded.tubes.size(); ++t) {
        EXPECT_TRUE(sameCenters(gridded.tubes[t].centers_mm, plain.tubes[t].centers_mm))
            << "tube " << t;
        EXPECT_EQ(gridded.tubes[t].radius_mm, plain.tubes[t].radius_mm);
    }
    ASSERT_EQ(gridded.beam.has_value(), plain.beam.has_value());
    if (gridded.beam) EXPECT_TRUE(sameBeam(*gridded.beam, *plain.beam));
    EXPECT_EQ(gridded.lasered_agent, plain.lasered_agent);
    ASSERT_EQ(gridded.agent_beams.size(), plain.agent_beams.size());
    for (std::size_t i = 0; i < gridded.agent_beams.size(); ++i) {
        EXPECT_TRUE(sameBeam(gridded.agent_beams[i], plain.agent_beams[i])) << "beam " << i;
    }
    ASSERT_EQ(gridded.turret_beams.size(), plain.turret_beams.size());
}

TEST(StructureGridOverlaysTest,
     BuildWorldOverlayPartsGivesTheSameTubesAndBeamsWithAndWithoutTheGrid) {
    Scene const sc;
    WorldOverlayParts const gridded = buildWorldOverlayParts(sc.worldInputs(sc.map));
    WorldOverlayParts const plain = buildWorldOverlayParts(sc.worldInputs(sc.cleared));
    ASSERT_TRUE(gridded.lasered_tube.has_value()) << "agent 2 is in the world";
    EXPECT_FALSE(gridded.agent_beams.empty()) << "agent 2's laser is shown";
    EXPECT_FALSE(gridded.tracked_tubes.empty()) << "the airborne enemy leaves its body";
    ASSERT_EQ(gridded.agent_beams.size(), plain.agent_beams.size());
    for (std::size_t i = 0; i < gridded.agent_beams.size(); ++i) {
        EXPECT_TRUE(sameGeometryBeam(gridded.agent_beams[i], plain.agent_beams[i])) << i;
    }
    ASSERT_EQ(gridded.turret_beams.size(), plain.turret_beams.size());
    ASSERT_EQ(gridded.tracked_tubes.size(), plain.tracked_tubes.size());
    for (std::size_t i = 0; i < gridded.tracked_tubes.size(); ++i) {
        EXPECT_TRUE(sameGeometryTube(gridded.tracked_tubes[i], plain.tracked_tubes[i])) << i;
    }
    ASSERT_TRUE(plain.lasered_tube.has_value());
    EXPECT_TRUE(sameGeometryTube(*gridded.lasered_tube, *plain.lasered_tube));
}

}  // namespace
}  // namespace unbound::app
