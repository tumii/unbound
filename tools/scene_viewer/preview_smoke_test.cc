/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test: the scene runner steps a scripted world, the laser picks a jetting agent, and that
// agent's real path over the next second stays inside its tube.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <variant>

#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

double distanceToSegment(unbound::Vec3d const& p, unbound::Vec3d const& a,
                         unbound::Vec3d const& b) {
    unbound::Vec3d const ab = b - a;
    double const len2 = unbound::dot(ab, ab);
    double const t = len2 > 0.0 ? std::clamp(unbound::dot(p - a, ab) / len2, 0.0, 1.0) : 0.0;
    unbound::Vec3d const d = p - (a + ab * t);
    return std::sqrt(unbound::dot(d, d));
}

unbound::Vec3d toMm(unbound::Vec3Point<unbound::ExactLength> const& p) {
    unbound::Vec3<unbound::Length> const l = unbound::toLength(p);
    return {l.x.numerical_value_in(mm), l.y.numerical_value_in(mm), l.z.numerical_value_in(mm)};
}

TEST(TrajectoryPreviewSmokeTest, LaseredJettingAgentStaysInsideItsPredictedTube) {
    std::variant<unbound::tools::SceneScript, std::string> const parsed =
        unbound::tools::parseSceneArgs(
            {"--out", "/tmp/s", "--agent", "x=5000,yaw=180", "--laser", "--do", "1:jet:3000@0"});
    ASSERT_TRUE(std::holds_alternative<unbound::tools::SceneScript>(parsed))
        << std::get<std::string>(parsed);
    unbound::tools::SceneScript const& script = std::get<unbound::tools::SceneScript>(parsed);

    unbound::tools::SceneSetup const setup =
        unbound::tools::buildSceneSetup(script, unbound::flatFloor(), unbound::GameConfig{});
    unbound::WorldState world = setup.world;
    std::int64_t tick = 0;
    for (; tick < 50; ++tick) {
        world = unbound::tools::stepScene(script, world, setup.map, tick).world;
    }
    ASSERT_EQ(world.agents.size(), 2u);
    ASSERT_TRUE(world.agents[1].live.body.jetting);

    // Aim the ego's view at agent 1's capsule centre.
    unbound::PlayerState ego = world.agents[0];
    unbound::Vec3d const eye{unbound::eyePoint(ego).x.numerical_value_in(mm),
                             unbound::eyePoint(ego).y.numerical_value_in(mm),
                             unbound::eyePoint(ego).z.numerical_value_in(mm)};
    unbound::Vec3d const target = toMm(unbound::tools::agentCapsuleCentre(world.agents[1]));
    unbound::Vec3d const d = target - eye;
    ego.live.look.view_yaw = unbound::yawToQuantum(std::atan2(d.y, d.x));
    ego.live.look.view_pitch = unbound::pitchToQuantum(std::atan2(d.z, std::hypot(d.x, d.y)));

    unbound::app::PreviewOverlayInputs in;
    in.world = &world;
    in.map = &setup.map;
    in.constraint = unbound::effectiveConstraint(world);
    in.ego_has_body = true;
    in.ego = ego;
    unbound::app::PreviewOverlays const out =
        unbound::app::buildPreviewOverlays(in, unbound::FrameScene{}, unbound::ColorPalette{});

    ASSERT_TRUE(out.beam.has_value());
    ASSERT_TRUE(out.lasered_agent.has_value());
    EXPECT_EQ(*out.lasered_agent, world.agents[1].spawn.agent_id);
    ASSERT_EQ(out.tubes.size(), 1u);
    unbound::TrajectoryTube const& tube = out.tubes[0];
    ASSERT_GE(tube.centers_mm.size(), 2u);

    for (; tick < 150; ++tick) {
        world = unbound::tools::stepScene(script, world, setup.map, tick).world;
    }
    unbound::Vec3d const real = toMm(unbound::tools::agentCapsuleCentre(world.agents[1]));
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i + 1 < tube.centers_mm.size(); ++i) {
        nearest =
            std::min(nearest, distanceToSegment(real, tube.centers_mm[i], tube.centers_mm[i + 1]));
    }
    EXPECT_LE(nearest, tube.radius_mm);
}

}  // namespace
