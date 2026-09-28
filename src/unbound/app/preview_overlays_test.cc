#include "src/unbound/app/preview_overlays.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/preview/marker_laser.hpp"
#include "src/unbound/preview/trajectory.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

constexpr double k_tol_mm = 1e-6;
constexpr RenderColor k_effect{0.2f, 0.6f, 0.9f, 1.0f};

PlayerState agentAt(std::uint64_t id, std::int64_t x_mm) {
    PlayerState agent;
    agent.agent_id = id;
    agent.suit_type = suit::SuitType::k_light;
    agent.vitals.energy = suit::describe(agent.suit_type).energy;
    agent.vitals.armor = suit::describe(agent.suit_type).armor;
    agent.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    agent.body.prev_position = agent.body.position;
    agent.body.grounded = true;
    return agent;
}

// The ego (id 0) at the origin looking along +x at agent 1 standing 5 m away, on flatFloor.
struct Scene {
    GameMap map = flatFloor();
    WorldState world;
    Scene() {
        world.tick = tickFromNanos(2'000'000'000);
        world.agents = {agentAt(0, 0), agentAt(1, 5000)};
    }
    PreviewOverlayInputs inputs() const {
        PreviewOverlayInputs in;
        in.world = &world;
        in.map = &map;
        in.constraint = freeHeading();
        in.ego_has_body = true;
        in.ego = world.agents[0];
        in.path_subject = world.agents[0];
        in.effect_color = k_effect;
        return in;
    }
};

void expectTubeMatches(TrajectoryPreview const& expected, TrajectoryTube const& tube) {
    ASSERT_EQ(expected.centers.size(), tube.centers_mm.size());
    for (std::size_t i = 0; i < expected.centers.size(); ++i) {
        EXPECT_NEAR(expected.centers[i].x.numerical_value_in(mm), tube.centers_mm[i].x, k_tol_mm);
        EXPECT_NEAR(expected.centers[i].y.numerical_value_in(mm), tube.centers_mm[i].y, k_tol_mm);
        EXPECT_NEAR(expected.centers[i].z.numerical_value_in(mm), tube.centers_mm[i].z, k_tol_mm);
    }
    EXPECT_NEAR(expected.radius.numerical_value_in(mm), tube.radius_mm, k_tol_mm);
}

TrajectoryPreview predictFor(Scene const& scene, PlayerState const& subject,
                             PlayerControls const& held) {
    std::vector<StructurePrimitive> const solids = worldSolids(scene.map, scene.world.deployables);
    return predictTrajectory(subject, held, scene.world.tick, scene.map, freeHeading(), solids,
                             k_trajectory_preview_ticks, k_trajectory_sample_ticks);
}

TEST(BuildPreviewOverlaysTest, NothingIsShownWithPathAndLaserOff) {
    Scene const scene;
    PreviewOverlays const out = buildPreviewOverlays(scene.inputs());
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_FALSE(out.beam.has_value());
    EXPECT_FALSE(out.lasered_agent.has_value());
}

TEST(BuildPreviewOverlaysTest, ShowPathGivesOneTubeOfThePredictedCentres) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.show_path = true;
    in.held.jet_held = true;
    in.held.thrust_z = 1;
    PreviewOverlays const out = buildPreviewOverlays(in);
    ASSERT_EQ(out.tubes.size(), 1u);
    expectTubeMatches(predictFor(scene, *in.path_subject, in.held), out.tubes[0]);
    EXPECT_FALSE(out.beam.has_value());
}

TEST(BuildPreviewOverlaysTest, ShowPathWithoutASubjectGivesNoTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.show_path = true;
    in.path_subject.reset();
    EXPECT_TRUE(buildPreviewOverlays(in).tubes.empty());
}

TEST(BuildPreviewOverlaysTest, TheLaserWithoutABodyGivesNoBeamAndNoTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.laser_on = true;
    in.ego_has_body = false;
    PreviewOverlays const out = buildPreviewOverlays(in);
    EXPECT_FALSE(out.beam.has_value());
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_FALSE(out.lasered_agent.has_value());
}

TEST(BuildPreviewOverlaysTest, TheLaserAtAnAgentGivesABeamFromTheLaserOriginAndItsTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.laser_on = true;
    PreviewOverlays const out = buildPreviewOverlays(in);

    ASSERT_TRUE(out.beam.has_value());
    Vec3<Length> const origin = markerLaserOrigin(in.ego, aimDirFromViewAngles(in.ego));
    EXPECT_NEAR(origin.x.numerical_value_in(mm), out.beam->start_mm.x, k_tol_mm);
    EXPECT_NEAR(origin.y.numerical_value_in(mm), out.beam->start_mm.y, k_tol_mm);
    EXPECT_NEAR(origin.z.numerical_value_in(mm), out.beam->start_mm.z, k_tol_mm);
    MarkerLaserHit const hit =
        castMarkerLaser(scene.world, scene.map, 0, eyePoint(in.ego), aimDirFromViewAngles(in.ego),
                        k_marker_laser_range_mm);
    EXPECT_NEAR(hit.end.x.numerical_value_in(mm), out.beam->end_mm.x, k_tol_mm);
    EXPECT_NEAR(hit.end.z.numerical_value_in(mm), out.beam->end_mm.z, k_tol_mm);

    ASSERT_TRUE(out.lasered_agent.has_value());
    EXPECT_EQ(*out.lasered_agent, 1u);
    ASSERT_EQ(out.tubes.size(), 1u);  // show_path is off: the only tube is agent 1's
    PlayerState const& target = scene.world.agents[1];
    expectTubeMatches(predictFor(scene, target, inferHeldControls(target)), out.tubes[0]);
}

TEST(BuildPreviewOverlaysTest, OwnPathComesFirstThenTheLaseredAgentsTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.laser_on = true;
    in.show_path = true;
    PreviewOverlays const out = buildPreviewOverlays(in);
    ASSERT_EQ(out.tubes.size(), 2u);
    expectTubeMatches(predictFor(scene, *in.path_subject, in.held), out.tubes[0]);
    PlayerState const& target = scene.world.agents[1];
    expectTubeMatches(predictFor(scene, target, inferHeldControls(target)), out.tubes[1]);
}

TEST(BuildPreviewOverlaysTest, TheLaserAtTheGroundGivesABeamAndNoAgentTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.laser_on = true;
    in.ego.look.view_pitch = pitchToQuantum(-0.6);
    PreviewOverlays const out = buildPreviewOverlays(in);
    ASSERT_TRUE(out.beam.has_value());
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_FALSE(out.lasered_agent.has_value());
    // It ends on the flat floor ahead, short of agent 1.
    EXPECT_LT(out.beam->end_mm.x, 5000.0);
    EXPECT_NEAR(out.beam->end_mm.z, 0.0, k_marker_laser_solid_step_mm);
}

TEST(BuildPreviewOverlaysTest, TubesAreTranslucentAndTheBeamOpaqueInTheEffectRgb) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.laser_on = true;
    in.show_path = true;
    PreviewOverlays const out = buildPreviewOverlays(in);
    ASSERT_FALSE(out.tubes.empty());
    for (TrajectoryTube const& tube : out.tubes) {
        EXPECT_EQ(tube.color.r, k_effect.r);
        EXPECT_EQ(tube.color.g, k_effect.g);
        EXPECT_EQ(tube.color.b, k_effect.b);
        EXPECT_LT(tube.color.a, 1.0f);
        EXPECT_GT(tube.color.a, 0.0f);
    }
    ASSERT_TRUE(out.beam.has_value());
    EXPECT_EQ(out.beam->color.r, k_effect.r);
    EXPECT_EQ(out.beam->color.g, k_effect.g);
    EXPECT_EQ(out.beam->color.b, k_effect.b);
    EXPECT_EQ(out.beam->color.a, 1.0f);
}

TEST(BuildPreviewOverlaysTest, ALaseredAgentThatIsAlsoThePathSubjectGetsItsOwnTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.path_subject = scene.world.agents[1];
    in.show_path = true;
    in.laser_on = true;
    PreviewOverlays const out = buildPreviewOverlays(in);
    ASSERT_TRUE(out.lasered_agent.has_value());
    EXPECT_EQ(*out.lasered_agent, 1u);
    ASSERT_EQ(out.tubes.size(), 2u);
    PlayerState const& target = scene.world.agents[1];
    expectTubeMatches(predictFor(scene, target, in.held), out.tubes[0]);
    expectTubeMatches(predictFor(scene, target, inferHeldControls(target)), out.tubes[1]);
}

// --- previewWorld ---

TEST(PreviewWorldTest, PutsTheEgoFirstThenTheOthersAtTheFramesTick) {
    std::vector<PlayerState> const others{agentAt(4, 3000), agentAt(2, 6000)};
    std::vector<DeployableState> const deployables(1);
    std::vector<FlagState> const flags;
    PreviewFrame frame;
    frame.tick = tickFromNanos(7'000'000'000);
    frame.ego_has_body = true;
    frame.ego = agentAt(9, 0);
    frame.others = &others;
    frame.deployables = &deployables;
    frame.flags = &flags;
    WorldState const world = previewWorld(frame);
    EXPECT_EQ(world.tick, frame.tick);
    ASSERT_EQ(world.agents.size(), 3u);
    EXPECT_EQ(world.agents[0].agent_id, 9u);
    EXPECT_EQ(world.agents[1].agent_id, 4u);
    EXPECT_EQ(world.agents[2].agent_id, 2u);
    EXPECT_EQ(world.deployables.size(), 1u);
}

TEST(PreviewWorldTest, LeavesTheEgoOutWithoutABody) {
    std::vector<PlayerState> const others{agentAt(4, 3000)};
    std::vector<DeployableState> const deployables;
    std::vector<FlagState> const flags;
    PreviewFrame frame;
    frame.ego_has_body = false;
    frame.ego = agentAt(9, 0);
    frame.others = &others;
    frame.deployables = &deployables;
    frame.flags = &flags;
    WorldState const world = previewWorld(frame);
    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents[0].agent_id, 4u);
}

// --- PreviewOverlayCache ---

// The ego (id 0) at the origin looking along +x at agent 1 standing 5 m away, as a play frame.
struct CacheScene {
    GameMap map = flatFloor();
    std::vector<PlayerState> others{agentAt(1, 5000)};
    std::vector<DeployableState> deployables;
    std::vector<FlagState> flags;
    PreviewFrame frame() const {
        PreviewFrame f;
        f.tick = tickFromNanos(2'000'000'000);
        f.map = &map;
        f.constraint = freeHeading();
        f.ego_has_body = true;
        f.ego = agentAt(0, 0);
        f.others = &others;
        f.deployables = &deployables;
        f.flags = &flags;
        f.effect_color = k_effect;
        return f;
    }
};

TickPoint nextTick(TickPoint t) { return t + std::int64_t{10'000'000} * ns; }

void expectOverlaysEqual(PreviewOverlays const& expected, PreviewOverlays const& actual) {
    ASSERT_EQ(expected.tubes.size(), actual.tubes.size());
    for (std::size_t t = 0; t < expected.tubes.size(); ++t) {
        ASSERT_EQ(expected.tubes[t].centers_mm.size(), actual.tubes[t].centers_mm.size());
        for (std::size_t i = 0; i < expected.tubes[t].centers_mm.size(); ++i) {
            EXPECT_NEAR(expected.tubes[t].centers_mm[i].x, actual.tubes[t].centers_mm[i].x,
                        k_tol_mm);
            EXPECT_NEAR(expected.tubes[t].centers_mm[i].y, actual.tubes[t].centers_mm[i].y,
                        k_tol_mm);
            EXPECT_NEAR(expected.tubes[t].centers_mm[i].z, actual.tubes[t].centers_mm[i].z,
                        k_tol_mm);
        }
        EXPECT_NEAR(expected.tubes[t].radius_mm, actual.tubes[t].radius_mm, k_tol_mm);
    }
    ASSERT_EQ(expected.beam.has_value(), actual.beam.has_value());
    if (expected.beam) {
        EXPECT_NEAR(expected.beam->end_mm.x, actual.beam->end_mm.x, k_tol_mm);
        EXPECT_NEAR(expected.beam->start_mm.x, actual.beam->start_mm.x, k_tol_mm);
    }
    EXPECT_EQ(expected.lasered_agent, actual.lasered_agent);
}

TEST(PreviewOverlayCacheTest, AnswersWhatBuildPreviewOverlaysWouldForTheSameFrame) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    f.laser_on = true;
    f.held.jet_held = true;
    f.held.thrust_z = 1;
    WorldState const world = previewWorld(f);
    PreviewOverlayInputs in;
    in.world = &world;
    in.map = f.map;
    in.constraint = f.constraint;
    in.ego_has_body = f.ego_has_body;
    in.ego = f.ego;
    in.held = f.held;
    in.path_subject = f.ego;
    in.show_path = f.show_path;
    in.laser_on = f.laser_on;
    in.effect_color = f.effect_color;
    PreviewOverlayCache cache;
    PreviewOverlays const& cached = cache.update(f);
    ASSERT_EQ(cached.tubes.size(), 2u);
    expectOverlaysEqual(buildPreviewOverlays(in), cached);
}

TEST(PreviewOverlayCacheTest, RepeatedFramesOfOneTickBuildEachPartOnce) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    f.laser_on = true;
    PreviewOverlayCache cache;
    for (int i = 0; i < 5; ++i) (void)cache.update(f);
    EXPECT_EQ(cache.pathBuilds(), 1u);
    EXPECT_EQ(cache.laserBuilds(), 1u);
}

TEST(PreviewOverlayCacheTest, ANewTickRebuildsBothParts) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    f.laser_on = true;
    PreviewOverlayCache cache;
    (void)cache.update(f);
    f.tick = nextTick(f.tick);
    (void)cache.update(f);
    EXPECT_EQ(cache.pathBuilds(), 2u);
    EXPECT_EQ(cache.laserBuilds(), 2u);
}

TEST(PreviewOverlayCacheTest, AnEffectRgbChangeRebuildsBothPartsButAnAlphaChangeDoesNot) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    f.laser_on = true;
    PreviewOverlayCache cache;
    (void)cache.update(f);
    f.effect_color.a = 0.5f;
    (void)cache.update(f);
    EXPECT_EQ(cache.pathBuilds(), 1u);
    EXPECT_EQ(cache.laserBuilds(), 1u);
    f.effect_color.r = 0.7f;
    PreviewOverlays const& out = cache.update(f);
    EXPECT_EQ(cache.pathBuilds(), 2u);
    EXPECT_EQ(cache.laserBuilds(), 2u);
    ASSERT_FALSE(out.tubes.empty());
    EXPECT_EQ(out.tubes[0].color.r, 0.7f);
}

TEST(PreviewOverlayCacheTest, EachHeldMovementKeyRebuildsThePathButNeverTheLaser) {
    CacheScene const scene;
    PreviewFrame const base = [&] {
        PreviewFrame f = scene.frame();
        f.show_path = true;
        f.laser_on = true;
        return f;
    }();
    auto const changes = std::vector<void (*)(PlayerControls*)>{
        [](PlayerControls* c) { c->move_left = true; },
        [](PlayerControls* c) { c->move_right = true; },
        [](PlayerControls* c) { c->move_forward = true; },
        [](PlayerControls* c) { c->move_back = true; },
        [](PlayerControls* c) { c->jet_held = true; },
        [](PlayerControls* c) { c->thrust_z = 1; },
        [](PlayerControls* c) { c->ski_held = true; },
        [](PlayerControls* c) { c->attach_held = true; },
    };
    for (std::size_t i = 0; i < changes.size(); ++i) {
        PreviewOverlayCache cache;
        (void)cache.update(base);
        PreviewFrame changed = base;
        changes[i](&changed.held);
        (void)cache.update(changed);
        EXPECT_EQ(cache.pathBuilds(), 2u) << "change " << i;
        EXPECT_EQ(cache.laserBuilds(), 1u) << "change " << i;
    }
}

TEST(PreviewOverlayCacheTest, ViewAnglesAimPointAndControlsTickDoNotRebuildThePath) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    PreviewOverlayCache cache;
    (void)cache.update(f);
    f.held.view_yaw = 12000;
    f.held.view_pitch = -3000;
    f.held.aim_target = Vec3Point<ExactLength>{1 * mm, 2 * mm, 3 * mm};
    f.held.tick = nextTick(f.tick);
    (void)cache.update(f);
    EXPECT_EQ(cache.pathBuilds(), 1u);
}

TEST(PreviewOverlayCacheTest, AHiddenPartIsNeitherBuiltNorDrawn) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    PreviewOverlayCache cache;
    PreviewOverlays const& out = cache.update(f);
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_FALSE(out.beam.has_value());
    EXPECT_FALSE(out.lasered_agent.has_value());
    EXPECT_EQ(cache.pathBuilds(), 0u);
    EXPECT_EQ(cache.laserBuilds(), 0u);
}

TEST(PreviewOverlayCacheTest, HidingOnePartDropsItFromTheOutputAndKeepsTheOther) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    f.laser_on = true;
    PreviewOverlayCache cache;
    (void)cache.update(f);
    f.laser_on = false;
    PreviewOverlays const& path_only = cache.update(f);
    EXPECT_EQ(path_only.tubes.size(), 1u);
    EXPECT_FALSE(path_only.beam.has_value());
    EXPECT_FALSE(path_only.lasered_agent.has_value());
    f.laser_on = true;
    f.show_path = false;
    PreviewOverlays const& laser_only = cache.update(f);
    EXPECT_TRUE(laser_only.beam.has_value());
    EXPECT_EQ(laser_only.tubes.size(), 1u);
    EXPECT_EQ(laser_only.lasered_agent, std::optional<std::uint64_t>{1u});
}

TEST(PreviewOverlayCacheTest, WithoutABodyNothingIsBuiltOrDrawn) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    f.laser_on = true;
    f.ego_has_body = false;
    PreviewOverlayCache cache;
    PreviewOverlays const& out = cache.update(f);
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_FALSE(out.beam.has_value());
    EXPECT_EQ(cache.pathBuilds(), 0u);
    EXPECT_EQ(cache.laserBuilds(), 0u);
}

TEST(PreviewOverlayCacheTest, ResetForcesARebuildAndKeepsTheCounters) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    f.laser_on = true;
    PreviewOverlayCache cache;
    (void)cache.update(f);
    cache.reset();
    EXPECT_EQ(cache.pathBuilds(), 1u);
    EXPECT_EQ(cache.laserBuilds(), 1u);
    (void)cache.update(f);
    EXPECT_EQ(cache.pathBuilds(), 2u);
    EXPECT_EQ(cache.laserBuilds(), 2u);
}

}  // namespace
}  // namespace unbound::app
