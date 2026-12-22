/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/preview_overlays.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/app/world_overlays.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/preview/grapple_aim.hpp"
#include "src/unbound/preview/marker_laser.hpp"
#include "src/unbound/preview/trajectory.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

constexpr double k_tol_mm = 1e-6;
constexpr RenderColor k_effect{0.2f, 0.6f, 0.9f, 1.0f};
constexpr RenderColor k_player{0.8f, 0.3f, 0.5f, 1.0f};

// A frame scene whose ego draws in `player` and `effect` (the colours the ego's beam and tubes
// take), with no other agents.
FrameScene egoColorScene(RenderColor player = k_player, RenderColor effect = k_effect) {
    FrameScene scene;
    scene.ego_colors = RenderAgentColors{RenderColor{}, player, effect};
    return scene;
}

ColorPalette const k_palette{};

PlayerState agentAt(std::uint64_t id, std::int64_t x_mm) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.vitals.energy = suit::describe(agent.spawn.suit_type).energy;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    agent.live.body.grounded = true;
    return agent;
}

// Holds `ego`'s V laser key (`look.laser_on`) for the whole warm-up when `on`, else releases it.
void setLaser(PlayerState* ego, bool on) {
    ego->live.look.laser_on = on;
    ego->live.look.laser_warmup_ns = on ? k_laser_warmup_ns : NanosecondI64{0 * ns};
    ego->live.look.guided = on;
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
    PreviewOverlays const out = buildPreviewOverlays(scene.inputs(), egoColorScene(), k_palette);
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
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.tubes.size(), 1u);
    expectTubeMatches(predictFor(scene, *in.path_subject, in.held), out.tubes[0]);
    EXPECT_FALSE(out.beam.has_value());
}

TEST(BuildPreviewOverlaysTest, ShowPathWithoutASubjectGivesNoTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.show_path = true;
    in.path_subject.reset();
    EXPECT_TRUE(buildPreviewOverlays(in, egoColorScene(), k_palette).tubes.empty());
}

TEST(BuildPreviewOverlaysTest, AnUnwarmedLaserKeyGivesNoBeamAndNoTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.ego.live.look.laser_on = true;
    in.ego.live.look.laser_warmup_ns = k_laser_warmup_ns - std::int64_t{1} * ns;
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    EXPECT_FALSE(out.beam.has_value());
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_FALSE(out.lasered_agent.has_value());
}

TEST(BuildPreviewOverlaysTest, TheLaserWithoutABodyGivesNoBeamAndNoTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    setLaser(&in.ego, true);
    in.ego_has_body = false;
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    EXPECT_FALSE(out.beam.has_value());
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_FALSE(out.lasered_agent.has_value());
}

TEST(BuildPreviewOverlaysTest, TheLaserAtAnAgentGivesABeamFromTheWristLaserPointAndItsTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    setLaser(&in.ego, true);
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);

    ASSERT_TRUE(out.beam.has_value());
    Vec3<Length> const origin = wristLaserPoint(in.ego, weaponAimOf(in.ego), scene.world.tick);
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
    expectTubeMatches(
        predictFor(scene, target, inferHeldControls(target, scene.inputs().constraint)),
        out.tubes[0]);
}

TEST(BuildPreviewOverlaysTest, OwnPathComesFirstThenTheLaseredAgentsTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    setLaser(&in.ego, true);
    in.show_path = true;
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.tubes.size(), 2u);
    expectTubeMatches(predictFor(scene, *in.path_subject, in.held), out.tubes[0]);
    PlayerState const& target = scene.world.agents[1];
    expectTubeMatches(
        predictFor(scene, target, inferHeldControls(target, scene.inputs().constraint)),
        out.tubes[1]);
}

TEST(BuildPreviewOverlaysTest, TheLaserAtTheGroundGivesABeamAndNoAgentTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    setLaser(&in.ego, true);
    in.ego.live.look.view_pitch = pitchToQuantum(-0.6);
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_TRUE(out.beam.has_value());
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_FALSE(out.lasered_agent.has_value());
    // It ends on the flat floor ahead, short of agent 1.
    EXPECT_LT(out.beam->end_mm.x, 5000.0);
    EXPECT_NEAR(out.beam->end_mm.z, 0.0, k_marker_laser_solid_step_mm);
}

TEST(BuildPreviewOverlaysTest, TubesAreTranslucentInTheEffectRgbAndTheBeamOpaqueInThePlayerRgb) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    setLaser(&in.ego, true);
    in.show_path = true;
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_FALSE(out.tubes.empty());
    for (TrajectoryTube const& tube : out.tubes) {
        EXPECT_EQ(tube.color.r, k_effect.r);
        EXPECT_EQ(tube.color.g, k_effect.g);
        EXPECT_EQ(tube.color.b, k_effect.b);
        EXPECT_LT(tube.color.a, 1.0f);
        EXPECT_GT(tube.color.a, 0.0f);
    }
    ASSERT_TRUE(out.beam.has_value());
    EXPECT_EQ(out.beam->color.r, k_player.r);
    EXPECT_EQ(out.beam->color.g, k_player.g);
    EXPECT_EQ(out.beam->color.b, k_player.b);
    EXPECT_EQ(out.beam->color.a, 1.0f);
}

TEST(BuildPreviewOverlaysTest, ALaseredAgentThatIsAlsoThePathSubjectGetsItsOwnTube) {
    Scene const scene;
    PreviewOverlayInputs in = scene.inputs();
    in.path_subject = scene.world.agents[1];
    in.show_path = true;
    setLaser(&in.ego, true);
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_TRUE(out.lasered_agent.has_value());
    EXPECT_EQ(*out.lasered_agent, 1u);
    ASSERT_EQ(out.tubes.size(), 2u);
    PlayerState const& target = scene.world.agents[1];
    expectTubeMatches(predictFor(scene, target, in.held), out.tubes[0]);
    expectTubeMatches(
        predictFor(scene, target, inferHeldControls(target, scene.inputs().constraint)),
        out.tubes[1]);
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
    EXPECT_EQ(world.agents[0].spawn.agent_id, 9u);
    EXPECT_EQ(world.agents[1].spawn.agent_id, 4u);
    EXPECT_EQ(world.agents[2].spawn.agent_id, 2u);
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
    EXPECT_EQ(world.agents[0].spawn.agent_id, 4u);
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
        return f;
    }
};

TickPoint nextTick(TickPoint t) { return t + std::int64_t{10'000'000} * ns; }

void expectBeamEqual(MarkerBeam const& expected, MarkerBeam const& actual) {
    EXPECT_NEAR(expected.start_mm.x, actual.start_mm.x, k_tol_mm);
    EXPECT_NEAR(expected.start_mm.y, actual.start_mm.y, k_tol_mm);
    EXPECT_NEAR(expected.start_mm.z, actual.start_mm.z, k_tol_mm);
    EXPECT_NEAR(expected.end_mm.x, actual.end_mm.x, k_tol_mm);
    EXPECT_NEAR(expected.end_mm.y, actual.end_mm.y, k_tol_mm);
    EXPECT_NEAR(expected.end_mm.z, actual.end_mm.z, k_tol_mm);
    EXPECT_EQ(expected.color.r, actual.color.r);
    EXPECT_EQ(expected.color.g, actual.color.g);
    EXPECT_EQ(expected.color.b, actual.color.b);
    EXPECT_EQ(expected.color.a, actual.color.a);
    EXPECT_EQ(expected.wrist_agent, actual.wrist_agent);
}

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
    if (expected.beam) expectBeamEqual(*expected.beam, *actual.beam);
    EXPECT_EQ(expected.lasered_agent, actual.lasered_agent);
    ASSERT_EQ(expected.agent_beams.size(), actual.agent_beams.size());
    for (std::size_t i = 0; i < expected.agent_beams.size(); ++i) {
        expectBeamEqual(expected.agent_beams[i], actual.agent_beams[i]);
    }
}

// The buildPreviewOverlays inputs PreviewOverlayCache::update documents for `f` over `world`.
PreviewOverlayInputs inputsFor(PreviewFrame const& f, WorldState const& world) {
    PreviewOverlayInputs in;
    in.world = &world;
    in.map = f.map;
    in.constraint = f.constraint;
    in.ego_has_body = f.ego_has_body;
    in.ego = f.ego;
    in.held = f.held;
    in.path_subject = f.ego;
    in.show_path = f.show_path;
    in.knowledge = f.knowledge;
    return in;
}

// The cache's frame part for `f` completed with buildWorldOverlayParts over the same world, as
// main.cpp assembles them.
PreviewOverlays assembledFor(PreviewOverlayCache& cache, PreviewFrame const& f,
                             FrameScene const& scene, ColorPalette const& palette) {
    PreviewOverlays const frame_part = cache.update(f, scene, palette);
    WorldState const world = previewWorld(f);
    WorldOverlayInputs in;
    in.world = &world;
    in.map = f.map;
    in.constraint = f.constraint;
    in.ego_has_body = f.ego_has_body;
    in.ego_id = f.ego.spawn.agent_id;
    in.presentation = f.presentation;
    in.knowledge = f.knowledge;
    in.lasered_agent = frame_part.lasered_agent;
    WorldOverlayParts const parts = buildWorldOverlayParts(in);
    return assembleOverlays(frame_part, &parts, scene, palette, false);
}

TEST(PreviewOverlayCacheTest, AnswersWhatBuildPreviewOverlaysWouldForTheSameFrame) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    setLaser(&f.ego, true);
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
    PreviewOverlayCache cache;
    PreviewOverlays const cached = assembledFor(cache, f, egoColorScene(), k_palette);
    ASSERT_EQ(cached.tubes.size(), 2u);
    expectOverlaysEqual(buildPreviewOverlays(in, egoColorScene(), k_palette), cached);
}

TEST(PreviewOverlayCacheTest, TheOwnBeamsHitIsTheCastsOnTheHeldLook) {
    CacheScene const scene;
    for (double const pitch : {0.0, 1.2}) {
        PreviewFrame f = scene.frame();
        setLaser(&f.ego, true);
        f.held.view_pitch = pitchToQuantum(pitch);
        double const yaw = yawFromQuantum(f.held.view_yaw);
        double const look_pitch = pitchFromQuantum(f.held.view_pitch);
        MarkerLaserHit const cast = castMarkerLaser(
            previewWorld(f), *f.map, f.ego.spawn.agent_id, eyePointForLook(f.ego, yaw, look_pitch),
            aimDirFromYawPitch(yaw, look_pitch), k_marker_laser_range_mm);
        EXPECT_EQ(cast.hit, pitch == 0.0) << "fixture: level hits agent 1, steep is open sky";
        PreviewOverlayCache cache;
        PreviewOverlays const out = cache.update(f, egoColorScene(), k_palette);
        ASSERT_TRUE(out.beam.has_value());
        EXPECT_EQ(out.beam->hit, cast.hit) << "pitch " << pitch;
    }
}

TEST(PreviewOverlayCacheTest, RepeatedFramesOfOneTickBuildThePathOnceAndCastTheBeamEachTime) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    setLaser(&f.ego, true);
    PreviewOverlayCache cache;
    for (int i = 0; i < 5; ++i) (void)cache.update(f, egoColorScene(), k_palette);
    EXPECT_EQ(cache.pathBuilds(), 1u);
    EXPECT_EQ(cache.laserCasts(), 5u);
}

TEST(PreviewOverlayCacheTest, ANewTickRebuildsThePath) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    setLaser(&f.ego, true);
    PreviewOverlayCache cache;
    (void)cache.update(f, egoColorScene(), k_palette);
    f.tick = nextTick(f.tick);
    (void)cache.update(f, egoColorScene(), k_palette);
    EXPECT_EQ(cache.pathBuilds(), 2u);
    EXPECT_EQ(cache.laserCasts(), 2u);
}

TEST(PreviewOverlayCacheTest, AnEffectRgbChangeRebuildsThePathButAnAlphaChangeDoesNot) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    setLaser(&f.ego, true);
    PreviewOverlayCache cache;
    RenderColor effect = k_effect;
    (void)cache.update(f, egoColorScene(k_player, effect), k_palette);
    effect.a = 0.5f;
    (void)cache.update(f, egoColorScene(k_player, effect), k_palette);
    EXPECT_EQ(cache.pathBuilds(), 1u);
    effect.r = 0.7f;
    PreviewOverlays const& out = cache.update(f, egoColorScene(k_player, effect), k_palette);
    EXPECT_EQ(cache.pathBuilds(), 2u);
    ASSERT_FALSE(out.tubes.empty());
    EXPECT_EQ(out.tubes[0].color.r, 0.7f);
}

TEST(PreviewOverlayCacheTest, TheSameFrameWithADifferentPaletteRebuildsThePath) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    setLaser(&f.ego, true);
    PreviewOverlayCache cache;
    (void)cache.update(f, egoColorScene(), k_palette);
    (void)cache.update(f, egoColorScene(), k_palette);
    EXPECT_EQ(cache.pathBuilds(), 1u);
    ColorSettings changed;
    changed.scheme = ColorScheme::k_override;
    changed.enemy.player = ColorOverride{Color{255, 0, 255, 255}, 100};
    ColorPalette const other = buildColorPalette(changed, ColorViewer{0, 1});
    ASSERT_NE(other, k_palette);
    PreviewOverlays const out = assembledFor(cache, f, egoColorScene(), other);
    EXPECT_EQ(cache.pathBuilds(), 2u);
    WorldState const world = previewWorld(f);
    expectOverlaysEqual(buildPreviewOverlays(inputsFor(f, world), egoColorScene(), other), out);
}

TEST(PreviewOverlayCacheTest, EachHeldMovementKeyRebuildsThePath) {
    CacheScene const scene;
    PreviewFrame const base = [&] {
        PreviewFrame f = scene.frame();
        f.show_path = true;
        setLaser(&f.ego, true);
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
        (void)cache.update(base, egoColorScene(), k_palette);
        PreviewFrame changed = base;
        changes[i](&changed.held);
        (void)cache.update(changed, egoColorScene(), k_palette);
        EXPECT_EQ(cache.pathBuilds(), 2u) << "change " << i;
    }
}

TEST(PreviewOverlayCacheTest, ViewAnglesAimPointAndControlsTickDoNotRebuildThePath) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    PreviewOverlayCache cache;
    (void)cache.update(f, egoColorScene(), k_palette);
    f.held.view_yaw = 12000;
    f.held.view_pitch = -3000;
    f.held.aim_target = Vec3Point<ExactLength>{1 * mm, 2 * mm, 3 * mm};
    f.held.tick = nextTick(f.tick);
    (void)cache.update(f, egoColorScene(), k_palette);
    EXPECT_EQ(cache.pathBuilds(), 1u);
}

TEST(PreviewOverlayCacheTest, AHiddenPartIsNeitherBuiltNorDrawn) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    PreviewOverlayCache cache;
    PreviewOverlays const& out = cache.update(f, egoColorScene(), k_palette);
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_FALSE(out.beam.has_value());
    EXPECT_FALSE(out.lasered_agent.has_value());
    EXPECT_EQ(cache.pathBuilds(), 0u);
    EXPECT_EQ(cache.laserCasts(), 0u);
}

TEST(PreviewOverlayCacheTest, AHiddenPathSurvivesOnlyWithinItsTick) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    PreviewOverlayCache cache;
    f.show_path = true;
    (void)cache.update(f, egoColorScene(), k_palette);
    f.show_path = false;
    EXPECT_TRUE(cache.update(f, egoColorScene(), k_palette).tubes.empty());
    f.show_path = true;
    EXPECT_EQ(cache.update(f, egoColorScene(), k_palette).tubes.size(), 1u);
    EXPECT_EQ(cache.pathBuilds(), 1u) << "re-shown within the same tick";

    f.show_path = false;
    (void)cache.update(f, egoColorScene(), k_palette);
    f.tick = nextTick(f.tick);
    (void)cache.update(f, egoColorScene(), k_palette);
    f.show_path = true;
    EXPECT_EQ(cache.update(f, egoColorScene(), k_palette).tubes.size(), 1u);
    EXPECT_EQ(cache.pathBuilds(), 2u) << "re-shown after the tick advanced while hidden";
}

TEST(PreviewOverlayCacheTest, HidingOnePartDropsItFromTheOutputAndKeepsTheOther) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    setLaser(&f.ego, true);
    PreviewOverlayCache cache;
    (void)cache.update(f, egoColorScene(), k_palette);
    setLaser(&f.ego, false);
    PreviewOverlays const& path_only = cache.update(f, egoColorScene(), k_palette);
    EXPECT_EQ(path_only.tubes.size(), 1u);
    EXPECT_FALSE(path_only.beam.has_value());
    EXPECT_FALSE(path_only.lasered_agent.has_value());
    setLaser(&f.ego, true);
    f.show_path = false;
    PreviewOverlays const& laser_only = cache.update(f, egoColorScene(), k_palette);
    EXPECT_TRUE(laser_only.beam.has_value());
    EXPECT_TRUE(laser_only.tubes.empty());
    EXPECT_EQ(laser_only.lasered_agent, std::optional<std::uint64_t>{1u});
}

TEST(PreviewOverlayCacheTest, WithoutABodyNothingIsBuiltOrDrawn) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    setLaser(&f.ego, true);
    f.ego_has_body = false;
    PreviewOverlayCache cache;
    PreviewOverlays const& out = cache.update(f, egoColorScene(), k_palette);
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_FALSE(out.beam.has_value());
    EXPECT_EQ(cache.pathBuilds(), 0u);
    EXPECT_EQ(cache.laserCasts(), 0u);
}

TEST(PreviewOverlayCacheTest, ResetForcesARebuildAndKeepsTheCounters) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.show_path = true;
    setLaser(&f.ego, true);
    PreviewOverlayCache cache;
    (void)cache.update(f, egoColorScene(), k_palette);
    cache.reset();
    EXPECT_EQ(cache.pathBuilds(), 1u);
    EXPECT_EQ(cache.laserCasts(), 1u);
    (void)cache.update(f, egoColorScene(), k_palette);
    EXPECT_EQ(cache.pathBuilds(), 2u);
    EXPECT_EQ(cache.laserCasts(), 2u);
}

// --- the grapple aim part ---

PlayerState chargingGrappler(PlayerState ego) {
    ego.live.arm.item = ArmItem::k_grapple;
    ego.spawn.arm_weapon = weapon::WeaponType::k_grapple;
    ego.live.arm.charge_ns = 100'000'000 * ns;
    return ego;
}

void expectRgb(float r, float g, float b, RenderColor const& c) {
    EXPECT_EQ(c.r, r);
    EXPECT_EQ(c.g, g);
    EXPECT_EQ(c.b, b);
}

// The documented path rule: path_mm is the preview's path point by point in mm, path_color the
// rope's RGB at alpha 1.
void expectPathIsThePreviews(GrappleAimOverlay const& aim, GrappleAimPreview const& preview) {
    ASSERT_EQ(aim.path_mm.size(), preview.path.size());
    for (std::size_t i = 0; i < preview.path.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_NEAR(aim.path_mm[i].x, preview.path[i].x.numerical_value_in(mm), k_tol_mm);
        EXPECT_NEAR(aim.path_mm[i].y, preview.path[i].y.numerical_value_in(mm), k_tol_mm);
        EXPECT_NEAR(aim.path_mm[i].z, preview.path[i].z.numerical_value_in(mm), k_tol_mm);
    }
    expectRgb(k_grapple_line_color.r, k_grapple_line_color.g, k_grapple_line_color.b,
              aim.path_color);
    EXPECT_EQ(aim.path_color.a, 1.0f);
}

// Charging with the aim on agent 1: the preview's path in the rope colour, an opaque
// grapple-coloured orb at the preview's anchor, sized by grappleAimOrbRadiusMm of its distance.
TEST(BuildPreviewOverlaysGrappleTest, AnAttachingCastGivesAnOpaqueGrappleColouredOrb) {
    Scene scene;
    scene.world.agents[0] = chargingGrappler(scene.world.agents[0]);
    PreviewOverlayInputs in = scene.inputs();
    in.held.aim_target = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 900 * mm};
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    std::optional<GrappleAimPreview> const expected =
        previewGrappleAim(scene.world, scene.map, in.ego, in.held.aim_target);
    ASSERT_TRUE(expected.has_value());
    ASSERT_EQ(expected->hit.outcome, GrappleCastOutcome::k_attached);

    ASSERT_TRUE(out.grapple_aim.has_value());
    expectPathIsThePreviews(*out.grapple_aim, *expected);

    ASSERT_TRUE(out.grapple_aim->orb.has_value());
    GrappleAimOverlay::Orb const& orb = *out.grapple_aim->orb;
    double const ax = static_cast<double>(toMillimeters(expected->hit.anchor.x));
    double const ay = static_cast<double>(toMillimeters(expected->hit.anchor.y));
    double const az = static_cast<double>(toMillimeters(expected->hit.anchor.z));
    EXPECT_NEAR(orb.center_mm.x, ax, k_tol_mm);
    EXPECT_NEAR(orb.center_mm.y, ay, k_tol_mm);
    EXPECT_NEAR(orb.center_mm.z, az, k_tol_mm);
    Vec3<Length> const delta =
        Vec3<Length>{expected->hit.anchor.x, expected->hit.anchor.y, expected->hit.anchor.z} -
        expected->origin;
    EXPECT_NEAR(orb.radius_mm, grappleAimOrbRadiusMm(magnitude(delta).numerical_value_in(mm)),
                1e-3);
    expectRgb(k_grapple_line_color.r, k_grapple_line_color.g, k_grapple_line_color.b, orb.color);
    EXPECT_EQ(orb.color.a, 1.0f);
    EXPECT_TRUE(orb.opaque);
}

TEST(BuildPreviewOverlaysGrappleTest, AGroundCastGivesThePathWithoutAnOrb) {
    Scene scene;
    scene.world.agents[0] = chargingGrappler(scene.world.agents[0]);
    PreviewOverlayInputs in = scene.inputs();
    in.held.aim_target = Vec3Point<ExactLength>{2000 * mm, 2000 * mm, 0 * mm};
    std::optional<GrappleAimPreview> const expected =
        previewGrappleAim(scene.world, scene.map, in.ego, in.held.aim_target);
    ASSERT_TRUE(expected.has_value());
    ASSERT_EQ(expected->hit.outcome, GrappleCastOutcome::k_ground);
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_TRUE(out.grapple_aim.has_value());
    expectPathIsThePreviews(*out.grapple_aim, *expected);
    EXPECT_FALSE(out.grapple_aim->orb.has_value());
}

TEST(BuildPreviewOverlaysGrappleTest, AMissGivesThePathWithoutAnOrb) {
    Scene scene;
    scene.world.agents[0] = chargingGrappler(scene.world.agents[0]);
    PreviewOverlayInputs in = scene.inputs();
    in.held.aim_target = Vec3Point<ExactLength>{0 * mm, 1000 * mm, 100'000 * mm};
    std::optional<GrappleAimPreview> const expected =
        previewGrappleAim(scene.world, scene.map, in.ego, in.held.aim_target);
    ASSERT_TRUE(expected.has_value());
    ASSERT_EQ(expected->hit.outcome, GrappleCastOutcome::k_miss);
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_TRUE(out.grapple_aim.has_value());
    expectPathIsThePreviews(*out.grapple_aim, *expected);
    EXPECT_FALSE(out.grapple_aim->orb.has_value());
}

// `path_held` steers the path tube alone: the grapple help keeps reading `held`.
TEST(BuildPreviewOverlaysGrappleTest, PathHeldMovesTheTubeAndLeavesTheGrappleAimOnHeld) {
    Scene scene;
    scene.world.agents[0] = chargingGrappler(scene.world.agents[0]);
    PreviewOverlayInputs in = scene.inputs();
    in.show_path = true;
    in.held.aim_target = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 900 * mm};
    PlayerControls path_held = in.held;
    path_held.aim_target = Vec3Point<ExactLength>{2000 * mm, 2000 * mm, 0 * mm};
    path_held.move_forward = true;

    PreviewOverlays const held_only = buildPreviewOverlays(in, egoColorScene(), k_palette);
    PreviewOverlayInputs as_path = in;
    as_path.held = path_held;
    PreviewOverlays const path_as_held = buildPreviewOverlays(as_path, egoColorScene(), k_palette);
    in.path_held = path_held;
    PreviewOverlays const both = buildPreviewOverlays(in, egoColorScene(), k_palette);

    ASSERT_TRUE(both.grapple_aim.has_value());
    ASSERT_TRUE(held_only.grapple_aim.has_value());
    ASSERT_TRUE(both.grapple_aim->orb.has_value());
    ASSERT_TRUE(held_only.grapple_aim->orb.has_value());
    EXPECT_EQ(both.grapple_aim->orb->center_mm.x, held_only.grapple_aim->orb->center_mm.x);
    EXPECT_EQ(both.grapple_aim->orb->center_mm.y, held_only.grapple_aim->orb->center_mm.y);
    EXPECT_EQ(both.grapple_aim->orb->center_mm.z, held_only.grapple_aim->orb->center_mm.z);

    ASSERT_EQ(both.tubes.size(), 1U);
    ASSERT_EQ(path_as_held.tubes.size(), 1U);
    ASSERT_EQ(held_only.tubes.size(), 1U);
    ASSERT_EQ(both.tubes[0].centers_mm.size(), path_as_held.tubes[0].centers_mm.size());
    for (std::size_t i = 0; i < both.tubes[0].centers_mm.size(); ++i) {
        EXPECT_EQ(both.tubes[0].centers_mm[i].x, path_as_held.tubes[0].centers_mm[i].x);
        EXPECT_EQ(both.tubes[0].centers_mm[i].y, path_as_held.tubes[0].centers_mm[i].y);
    }
    EXPECT_NE(both.tubes[0].centers_mm.back().x, held_only.tubes[0].centers_mm.back().x);
}

TEST(BuildPreviewOverlaysGrappleTest, AbsentWhenNotChargingOrWithoutABody) {
    Scene scene;
    PreviewOverlayInputs idle = scene.inputs();
    idle.ego.live.arm.item = ArmItem::k_grapple;
    idle.ego.live.arm.charge_ns = 0 * ns;
    EXPECT_FALSE(buildPreviewOverlays(idle, egoColorScene(), k_palette).grapple_aim.has_value());

    scene.world.agents[0] = chargingGrappler(scene.world.agents[0]);
    PreviewOverlayInputs bodiless = scene.inputs();
    bodiless.ego_has_body = false;
    EXPECT_FALSE(
        buildPreviewOverlays(bodiless, egoColorScene(), k_palette).grapple_aim.has_value());

    PreviewOverlayInputs charging = scene.inputs();
    EXPECT_TRUE(buildPreviewOverlays(charging, egoColorScene(), k_palette).grapple_aim.has_value())
        << "independent of show_path and laser_on, both off here";
}

// The cache's own entry follows the same orb rule as buildPreviewOverlays: an orb iff the cast
// attaches, the preview's path for every outcome.
TEST(PreviewOverlayCacheTest, TheGrappleAimHasAnOrbOnlyForAnAttachingCastAndAlwaysThePath) {
    struct Case {
        Vec3Point<ExactLength> aim;
        GrappleCastOutcome outcome;
    };
    std::array<Case, 3> const cases{{
        {Vec3Point<ExactLength>{5000 * mm, 0 * mm, 900 * mm}, GrappleCastOutcome::k_attached},
        {Vec3Point<ExactLength>{2000 * mm, 2000 * mm, 0 * mm}, GrappleCastOutcome::k_ground},
        {Vec3Point<ExactLength>{0 * mm, 1000 * mm, 100'000 * mm}, GrappleCastOutcome::k_miss},
    }};
    CacheScene const scene;
    for (Case const& c : cases) {
        SCOPED_TRACE(static_cast<int>(c.outcome));
        PreviewFrame f = scene.frame();
        f.ego = chargingGrappler(f.ego);
        f.held.aim_target = c.aim;
        WorldState const world = previewWorld(f);
        std::optional<GrappleAimPreview> const expected =
            previewGrappleAim(world, *f.map, f.ego, f.held.aim_target);
        ASSERT_TRUE(expected.has_value());
        ASSERT_EQ(expected->hit.outcome, c.outcome);

        PreviewOverlayCache cache;
        PreviewOverlays const out = cache.update(f, egoColorScene(), k_palette);
        ASSERT_TRUE(out.grapple_aim.has_value());
        expectPathIsThePreviews(*out.grapple_aim, *expected);
        EXPECT_EQ(out.grapple_aim->orb.has_value(), c.outcome == GrappleCastOutcome::k_attached);
    }
}

// --- the grapple aim of a first-person follow ---

void expectGrappleAimEqual(std::optional<GrappleAimOverlay> const& expected,
                           std::optional<GrappleAimOverlay> const& actual) {
    ASSERT_EQ(expected.has_value(), actual.has_value());
    if (!expected) return;
    ASSERT_EQ(expected->path_mm.size(), actual->path_mm.size());
    for (std::size_t i = 0; i < expected->path_mm.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_NEAR(expected->path_mm[i].x, actual->path_mm[i].x, k_tol_mm);
        EXPECT_NEAR(expected->path_mm[i].y, actual->path_mm[i].y, k_tol_mm);
        EXPECT_NEAR(expected->path_mm[i].z, actual->path_mm[i].z, k_tol_mm);
    }
    expectRgb(expected->path_color.r, expected->path_color.g, expected->path_color.b,
              actual->path_color);
    EXPECT_EQ(expected->path_color.a, actual->path_color.a);
    ASSERT_EQ(expected->orb.has_value(), actual->orb.has_value());
    if (!expected->orb) return;
    EXPECT_NEAR(expected->orb->center_mm.x, actual->orb->center_mm.x, k_tol_mm);
    EXPECT_NEAR(expected->orb->center_mm.y, actual->orb->center_mm.y, k_tol_mm);
    EXPECT_NEAR(expected->orb->center_mm.z, actual->orb->center_mm.z, k_tol_mm);
    EXPECT_NEAR(expected->orb->radius_mm, actual->orb->radius_mm, k_tol_mm);
}

// The documented follow relation: buildPreviewOverlays' grapple_aim with the followed agent as a
// bodied ego holding default controls aimed at its own look's aim target.
std::optional<GrappleAimOverlay> followedGrappleAim(PreviewFrame const& f,
                                                    PlayerState const& followed) {
    WorldState const world = previewWorld(f);
    PreviewOverlayInputs in;
    in.world = &world;
    in.map = f.map;
    in.constraint = f.constraint;
    in.ego_has_body = true;
    in.ego = followed;
    in.held.aim_target = followed.live.look.aim_target;
    return buildPreviewOverlays(in, egoColorScene(), k_palette).grapple_aim;
}

// A play frame of a bodiless spectator following agent 1 (5 m ahead), which charges a grapple
// with its look aimed at `aim`.
PreviewFrame followFrame(CacheScene& scene, std::optional<Vec3Point<ExactLength>> aim) {
    scene.others[0] = chargingGrappler(scene.others[0]);
    scene.others[0].live.look.aim_target = aim;
    PreviewFrame f = scene.frame();
    f.ego_has_body = false;
    f.first_person_follow = 1;
    return f;
}

TEST(PreviewOverlayCacheFollowTest, TheFollowedChargingAgentsAimIsShownForABodilessViewer) {
    for (std::optional<Vec3Point<ExactLength>> const aim :
         {std::optional{Vec3Point<ExactLength>{0 * mm, 3000 * mm, 900 * mm}},
          std::optional<Vec3Point<ExactLength>>{}}) {
        SCOPED_TRACE(aim.has_value() ? "aim target set" : "view-ray fallback");
        CacheScene scene;
        PreviewFrame const f = followFrame(scene, aim);
        std::optional<GrappleAimOverlay> const expected = followedGrappleAim(f, scene.others[0]);
        ASSERT_TRUE(expected.has_value()) << "fixture: the followed agent charges";
        PreviewOverlayCache cache;
        expectGrappleAimEqual(expected, cache.update(f, egoColorScene(), k_palette).grapple_aim);
    }
}

TEST(PreviewOverlayCacheFollowTest, TheFollowedAgentsAimWinsOverAChargingBodiedEgo) {
    CacheScene scene;
    PreviewFrame f = followFrame(scene, Vec3Point<ExactLength>{0 * mm, 3000 * mm, 900 * mm});
    f.ego_has_body = true;
    f.ego = chargingGrappler(f.ego);
    f.held.aim_target = Vec3Point<ExactLength>{2000 * mm, -2000 * mm, 0 * mm};
    f.ego.live.look.aim_target = f.held.aim_target;
    PreviewOverlayCache cache;
    PreviewOverlays const out = cache.update(f, egoColorScene(), k_palette);
    expectGrappleAimEqual(followedGrappleAim(f, scene.others[0]), out.grapple_aim);

    PreviewFrame own = f;
    own.first_person_follow.reset();
    PreviewOverlayCache own_cache;
    std::optional<GrappleAimOverlay> const ego_aim =
        own_cache.update(own, egoColorScene(), k_palette).grapple_aim;
    ASSERT_TRUE(ego_aim.has_value() && out.grapple_aim.has_value());
    EXPECT_NE(ego_aim->path_mm.back().x, out.grapple_aim->path_mm.back().x)
        << "fixture: the two aims differ, so the result is not the ego's";
}

TEST(PreviewOverlayCacheFollowTest, ANonChargingFollowedAgentShowsNothingEvenIfTheEgoCharges) {
    CacheScene scene;
    PreviewFrame f = followFrame(scene, Vec3Point<ExactLength>{0 * mm, 3000 * mm, 900 * mm});
    f.ego_has_body = true;
    f.ego = chargingGrappler(f.ego);
    f.held.aim_target = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 900 * mm};

    scene.others[0].live.arm.item = ArmItem::k_grenade;
    PreviewOverlayCache cache;
    EXPECT_FALSE(cache.update(f, egoColorScene(), k_palette).grapple_aim.has_value())
        << "item not grapple";

    scene.others[0].live.arm.item = ArmItem::k_grapple;
    scene.others[0].live.arm.charge_ns = 0 * ns;
    EXPECT_FALSE(cache.update(f, egoColorScene(), k_palette).grapple_aim.has_value())
        << "grapple with no charge";
}

TEST(PreviewOverlayCacheFollowTest, AFollowedIdNoAgentHasShowsNothing) {
    CacheScene scene;
    PreviewFrame f = followFrame(scene, Vec3Point<ExactLength>{0 * mm, 3000 * mm, 900 * mm});
    f.ego_has_body = true;
    f.ego = chargingGrappler(f.ego);
    f.first_person_follow = 42;
    PreviewOverlayCache cache;
    EXPECT_FALSE(cache.update(f, egoColorScene(), k_palette).grapple_aim.has_value());
}

// A third-person follow passes no id: a bodiless viewer shows nothing even while the watched agent
// charges, and a bodied ego keeps its own aim as buildPreviewOverlays computes it.
TEST(PreviewOverlayCacheFollowTest, WithoutAFollowIdTheEgoPathIsUnchanged) {
    CacheScene scene;
    PreviewFrame f = followFrame(scene, Vec3Point<ExactLength>{0 * mm, 3000 * mm, 900 * mm});
    f.first_person_follow.reset();
    PreviewOverlayCache cache;
    EXPECT_FALSE(cache.update(f, egoColorScene(), k_palette).grapple_aim.has_value());

    f.ego_has_body = true;
    f.ego = chargingGrappler(f.ego);
    f.held.aim_target = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 900 * mm};
    WorldState const world = previewWorld(f);
    std::optional<GrappleAimOverlay> const expected =
        buildPreviewOverlays(inputsFor(f, world), egoColorScene(), k_palette).grapple_aim;
    ASSERT_TRUE(expected.has_value());
    expectGrappleAimEqual(expected, cache.update(f, egoColorScene(), k_palette).grapple_aim);
}

TEST(PreviewOverlayCacheFollowTest, AFollowIdChangesNothingButTheGrappleAim) {
    CacheScene scene;
    PreviewFrame with = followFrame(scene, Vec3Point<ExactLength>{0 * mm, 3000 * mm, 900 * mm});
    with.ego_has_body = true;
    with.show_path = true;
    setLaser(&with.ego, true);
    PreviewFrame without = with;
    without.first_person_follow.reset();

    PreviewOverlayCache followed;
    PreviewOverlayCache own;
    PreviewOverlays const a = followed.update(with, egoColorScene(), k_palette);
    PreviewOverlays const b = own.update(without, egoColorScene(), k_palette);
    ASSERT_TRUE(b.beam.has_value()) << "fixture: the beam shows";
    ASSERT_EQ(b.tubes.size(), 1u) << "fixture: the path shows";
    expectOverlaysEqual(b, a);
    EXPECT_EQ(followed.pathBuilds(), own.pathBuilds());
    EXPECT_EQ(followed.laserCasts(), own.laserCasts());
}

// End to end by relation: a spectator following a charging agent in first person sees a rope
// path that starts where that agent's grapple preview starts.
TEST(PreviewOverlayCacheFollowTest, TheFollowedRopeStartsAtTheFollowedAgentsPreviewOrigin) {
    CacheScene scene;
    PreviewFrame const f = followFrame(scene, Vec3Point<ExactLength>{0 * mm, 3000 * mm, 900 * mm});
    PlayerState const& followed = scene.others[0];
    std::optional<GrappleAimPreview> const preview =
        previewGrappleAim(previewWorld(f), *f.map, followed, followed.live.look.aim_target);
    ASSERT_TRUE(preview.has_value());
    PreviewOverlayCache cache;
    PreviewOverlays const out = cache.update(f, egoColorScene(), k_palette);
    ASSERT_TRUE(out.grapple_aim.has_value());
    ASSERT_GE(out.grapple_aim->path_mm.size(), 2u);
    EXPECT_NEAR(out.grapple_aim->path_mm.front().x, preview->origin.x.numerical_value_in(mm),
                k_tol_mm);
    EXPECT_NEAR(out.grapple_aim->path_mm.front().y, preview->origin.y.numerical_value_in(mm),
                k_tol_mm);
    EXPECT_NEAR(out.grapple_aim->path_mm.front().z, preview->origin.z.numerical_value_in(mm),
                k_tol_mm);
}

// --- markerBeamColor ---

DeployableState markerTurret(std::uint64_t id, std::uint8_t team, std::uint64_t owner,
                             std::int64_t x_mm, std::int64_t y_mm) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.kind = DeployableKind::k_marker_turret;
    d.spawn.team_id = team;
    d.spawn.owner = owner;
    d.spawn.half_extents = deployableHalfExtents(DeployableKind::k_marker_turret);
    d.live.center = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, d.spawn.half_extents.z};
    d.live.hitpoints = 100;
    d.spawn.hitpoints_max = 100;
    d.live.tracked_agent = 99;
    return d;
}

// The teamless side of the ego (agent 0) at `tick`, holding agent `id` tracked (`tracked` true) or
// fully known but not tracked.
TeamKnowledge knowledgeOf(TickPoint tick, std::uint64_t id, bool tracked = true) {
    TeamKnowledge knowledge;
    knowledge.side = KnowledgeSide{0, 0};
    knowledge.updated_at = tick;
    AgentKnowledge entry;
    entry.agent_id = id;
    entry.gathered = k_info_gathered_max;
    if (tracked) entry.tracked_until = tick + k_laser_track_duration;
    knowledge.agents.push_back(entry);
    return knowledge;
}

// The colour a tracked tube of agent `id` (team 0) takes in `egoColorScene()` under `palette`.
RenderColor trackedTubeColor(std::uint64_t id, ColorPalette const& palette = k_palette) {
    return sceneAgentColors(egoColorScene(), palette, id, 0).effect;
}

TEST(MarkerBeamColorTest, AnAbsentOwnersTurretTakesItsTeamsPalettePlayerColour) {
    FrameScene const scene = egoColorScene();
    RenderColor const team = markerBeamColor(markerTurret(1, 1, 7, 0, 0), scene, k_palette);
    RenderColor const expected_team = renderColorOf(paletteTeam(k_palette, 1).player);
    expectRgb(expected_team.r, expected_team.g, expected_team.b, team);
    EXPECT_EQ(team.a, 1.0f);
    RenderColor const teamless = markerBeamColor(markerTurret(1, 0, 7, 0, 0), scene, k_palette);
    RenderColor const expected_teamless = renderColorOf(paletteTeam(k_palette, 0).player);
    expectRgb(expected_teamless.r, expected_teamless.g, expected_teamless.b, teamless);
    EXPECT_EQ(teamless.a, 1.0f);
}

// --- the marker part of buildPreviewOverlays ---

TEST(BuildPreviewOverlaysMarkerTest, OneBeamPerLiveMarkerInOrderFromItsEmitterToItsRayEnd) {
    Scene scene;
    DeployableState dead = markerTurret(3, 1, 7, 2000, 2000);
    dead.live.hitpoints = 0;
    DeployableState protector = markerTurret(4, 1, 7, 2000, -2000);
    protector.spawn.kind = DeployableKind::k_protector_turret;
    DeployableState a = markerTurret(1, 1, 7, -3000, 0);
    DeployableState b = markerTurret(2, 2, 8, 0, -4000);
    b.live.aim_yaw = yawToQuantum(1.2);
    scene.world.deployables = {a, dead, protector, b};
    PreviewOverlayInputs in = scene.inputs();
    // Beams show for every viewer, with or without a body.
    in.ego_has_body = false;
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.turret_beams.size(), 2u);
    double const range_mm =
        extension<weapon::Marker>(weapon::WeaponType::k_marker)->range.numerical_value_in(mm);
    DeployableState const* expected[] = {&a, &b};
    for (std::size_t i = 0; i < 2; ++i) {
        DeployableState const& d = *expected[i];
        Vec3<Length> const start = markerEmitterPoint(d);
        LaserRayHit const hit =
            castLaserRay(scene.world.agents, scene.map, std::nullopt, start, markerAimDirection(d),
                         range_mm, k_marker_laser_solid_step_mm);
        MarkerBeam const& beam = out.turret_beams[i];
        EXPECT_NEAR(beam.start_mm.x, start.x.numerical_value_in(mm), k_tol_mm) << i;
        EXPECT_NEAR(beam.start_mm.z, start.z.numerical_value_in(mm), k_tol_mm) << i;
        EXPECT_NEAR(beam.end_mm.x, hit.end.x.numerical_value_in(mm), k_tol_mm) << i;
        EXPECT_NEAR(beam.end_mm.y, hit.end.y.numerical_value_in(mm), k_tol_mm) << i;
        EXPECT_NEAR(beam.end_mm.z, hit.end.z.numerical_value_in(mm), k_tol_mm) << i;
        RenderColor const color = markerBeamColor(d, egoColorScene(), k_palette);
        expectRgb(color.r, color.g, color.b, beam.color);
    }
}

// A live marker draws its beam only while it tracks a target.
TEST(BuildPreviewOverlaysMarkerTest, AMarkerWithoutATrackedAgentDrawsNoBeamOneWithItDrawsOne) {
    Scene scene;
    DeployableState idle = markerTurret(1, 1, 7, -3000, 0);
    idle.live.tracked_agent = std::nullopt;
    scene.world.deployables = {idle};
    EXPECT_TRUE(
        buildPreviewOverlays(scene.inputs(), egoColorScene(), k_palette).turret_beams.empty());

    DeployableState tracking = idle;
    tracking.live.tracked_agent = 1;
    scene.world.deployables = {idle, tracking};
    PreviewOverlays const out = buildPreviewOverlays(scene.inputs(), egoColorScene(), k_palette);
    ASSERT_EQ(out.turret_beams.size(), 1u);
    Vec3<Length> const start = markerEmitterPoint(tracking);
    EXPECT_NEAR(out.turret_beams[0].start_mm.x, start.x.numerical_value_in(mm), k_tol_mm);
}

// A marked agent launched straight up (airborne, +10 m/s): its predicted path leaves its own
// body, so a marker tube exists once the leading centres inside the body are dropped.
void launch(PlayerState& agent) {
    agent.live.body.grounded = false;
    agent.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 10'000 * (mm / s)};
}

// `path` without its leading centres closer than the agent's half height plus the tube radius to
// its first centre -- the marker tube's documented start rule.
TrajectoryPreview withoutBodyCentres(TrajectoryPreview path, PlayerState const& agent) {
    Length const clearance = suit::describe(agent.spawn.suit_type).height * 0.5 + path.radius;
    Vec3<Length> const start = path.centers.front();
    std::size_t first = 0;
    while (first < path.centers.size() && magnitude(path.centers[first] - start) < clearance) {
        ++first;
    }
    path.centers.erase(path.centers.begin(),
                       path.centers.begin() + static_cast<std::ptrdiff_t>(first));
    return path;
}

TEST(BuildPreviewOverlaysMarkerTest, ATrackedAgentsTubeShowsInItsEffectColourOnlyWithKnowledge) {
    Scene scene;
    launch(scene.world.agents[1]);
    DeployableState turret = markerTurret(1, 1, 7, -3000, 0);
    turret.live.marked_agent = 1;
    scene.world.deployables = {turret};
    PreviewOverlayInputs in = scene.inputs();
    TeamKnowledge const tracked = knowledgeOf(scene.world.tick, 1);

    in.knowledge = &tracked;
    PreviewOverlays const own = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(own.tubes.size(), 1u);
    PlayerState const& target = scene.world.agents[1];
    expectTubeMatches(
        withoutBodyCentres(
            predictFor(scene, target, inferHeldControls(target, scene.inputs().constraint)),
            target),
        own.tubes[0]);
    RenderColor const color = trackedTubeColor(1);
    expectRgb(color.r, color.g, color.b, own.tubes[0].color);
    EXPECT_GT(own.tubes[0].color.a, 0.0f);
    EXPECT_LT(own.tubes[0].color.a, 1.0f);

    TeamKnowledge const untracked = knowledgeOf(scene.world.tick, 1, false);
    in.knowledge = &untracked;
    EXPECT_TRUE(buildPreviewOverlays(in, egoColorScene(), k_palette).tubes.empty())
        << "known but not tracked";
    in.knowledge = nullptr;
    PreviewOverlays const spectator = buildPreviewOverlays(in, egoColorScene(), k_palette);
    EXPECT_TRUE(spectator.tubes.empty()) << "no knowledge";
    EXPECT_EQ(spectator.turret_beams.size(), 1u) << "the beam shows without knowledge";
}

TEST(BuildPreviewOverlaysMarkerTest, ATrackedIdMissingFromTheWorldGivesNoTube) {
    Scene scene;
    PreviewOverlayInputs in = scene.inputs();
    TeamKnowledge const ghost = knowledgeOf(scene.world.tick, 42);
    in.knowledge = &ghost;
    EXPECT_TRUE(buildPreviewOverlays(in, egoColorScene(), k_palette).tubes.empty());
}

// A teammate is never a subject of the side, so even an entry reading as tracked gives no tube.
TEST(BuildPreviewOverlaysMarkerTest, ATeammateWithATrackedEntryGetsNoTube) {
    Scene scene;
    scene.world.agents[0].spawn.team_id = 1;
    scene.world.agents[1].spawn.team_id = 1;
    launch(scene.world.agents[1]);
    PreviewOverlayInputs in = scene.inputs();
    TeamKnowledge knowledge = knowledgeOf(scene.world.tick, 1);
    knowledge.side = KnowledgeSide{1, 0};
    in.knowledge = &knowledge;
    EXPECT_TRUE(buildPreviewOverlays(in, egoColorScene(), k_palette).tubes.empty());

    // The same agent on another team gets its tube: the teammate case is what removed it.
    scene.world.agents[1].spawn.team_id = 2;
    in = scene.inputs();
    in.knowledge = &knowledge;
    EXPECT_EQ(buildPreviewOverlays(in, egoColorScene(), k_palette).tubes.size(), 1u);
}

// Two tracked enemies give one tube each, in world order.
TEST(BuildPreviewOverlaysMarkerTest, EachTrackedEnemyGetsItsOwnTubeInWorldOrder) {
    Scene scene;
    launch(scene.world.agents[1]);
    PlayerState other = agentAt(2, -6000);
    launch(other);
    scene.world.agents.push_back(other);
    PreviewOverlayInputs in = scene.inputs();
    TeamKnowledge knowledge = knowledgeOf(scene.world.tick, 1);
    knowledge.agents.push_back(knowledgeOf(scene.world.tick, 2).agents[0]);
    in.knowledge = &knowledge;
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.tubes.size(), 2u);
    for (std::size_t i = 0; i < 2; ++i) {
        PlayerState const& target = scene.world.agents[i + 1];
        expectTubeMatches(
            withoutBodyCentres(predictFor(scene, target, inferHeldControls(target, in.constraint)),
                               target),
            out.tubes[i]);
    }
}

TEST(BuildPreviewOverlaysMarkerTest, AStandingTrackedEnemyGetsNoTubeButATurretStillBeams) {
    Scene scene;
    DeployableState turret = markerTurret(1, 1, 7, -3000, 0);
    turret.live.marked_agent = 1;
    scene.world.deployables = {turret};
    PreviewOverlayInputs in = scene.inputs();
    TeamKnowledge const tracked = knowledgeOf(scene.world.tick, 1);
    in.knowledge = &tracked;
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    EXPECT_TRUE(out.tubes.empty());
    EXPECT_EQ(out.turret_beams.size(), 1u);
}

// A grounded runner along the slice in a clamped session: its tracked tube is predicted with the
// keys inferHeldControls gives under that clamped constraint (move_right along +x), not the
// free-heading keys.
TEST(BuildPreviewOverlaysMarkerTest, ATrackedRunnerInAClampedSessionIsPredictedWithTheSliceKeys) {
    Scene scene;
    PlayerState& runner = scene.world.agents[1];
    runner.live.body.velocity = Vec3<ExactSpeed>{3000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    MovementConstraint const clamped = clampedTo(Slice{});
    PlayerControls const slice_keys = inferHeldControls(runner, clamped);
    ASSERT_TRUE(slice_keys.move_right);
    ASSERT_FALSE(slice_keys.move_forward);
    ASSERT_TRUE(inferHeldControls(runner, freeHeading()).move_forward);

    PreviewOverlayInputs in = scene.inputs();
    in.constraint = clamped;
    TeamKnowledge const tracked = knowledgeOf(scene.world.tick, 1);
    in.knowledge = &tracked;
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.tubes.size(), 1u);
    std::vector<StructurePrimitive> const solids = worldSolids(scene.map, scene.world.deployables);
    TrajectoryPreview const expected =
        predictTrajectory(runner, slice_keys, scene.world.tick, scene.map, clamped, solids,
                          k_trajectory_preview_ticks, k_trajectory_sample_ticks);
    expectTubeMatches(withoutBodyCentres(expected, runner), out.tubes[0]);
}

TEST(BuildPreviewOverlaysMarkerTest, TheAgentTheVLaserAlreadyTubesGetsNoTrackedTube) {
    Scene scene;
    launch(scene.world.agents[1]);
    PreviewOverlayInputs in = scene.inputs();
    TeamKnowledge const tracked = knowledgeOf(scene.world.tick, 1);
    in.knowledge = &tracked;
    setLaser(&in.ego, true);
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.lasered_agent, std::optional<std::uint64_t>{1u});
    ASSERT_EQ(out.tubes.size(), 1u);
    expectRgb(k_effect.r, k_effect.g, k_effect.b, out.tubes[0].color);
}

// --- the world's overlays leave the cache ---

TEST(PreviewOverlayCacheTest, TheCacheDrawsNoTurretBeamsAgentBeamsOrTrackedTubes) {
    CacheScene scene;
    launch(scene.others[0]);
    setLaser(&scene.others[0], true);
    DeployableState turret = markerTurret(1, 1, 7, -3000, 0);
    scene.deployables = {turret};
    PreviewFrame f = scene.frame();
    TeamKnowledge const tracked = knowledgeOf(f.tick, 1);
    f.knowledge = &tracked;
    PreviewOverlayCache cache;
    PreviewOverlays const& out = cache.update(f, egoColorScene(), k_palette);
    EXPECT_TRUE(out.turret_beams.empty());
    EXPECT_TRUE(out.agent_beams.empty());
    EXPECT_TRUE(out.tubes.empty());
    PreviewOverlays const assembled = assembledFor(cache, f, egoColorScene(), k_palette);
    EXPECT_EQ(assembled.turret_beams.size(), 1u);
    EXPECT_EQ(assembled.tubes.size(), 1u);
}

// An absent owner's team-2 turret and a tracked launched agent: a palette that recolours team 2
// recolours the assembled world overlays (beam and tube).
TEST(PreviewOverlayCacheTest, ADifferentPaletteRecoloursTheWorldOverlaysInTheNewOwnerColours) {
    CacheScene scene;
    launch(scene.others[0]);
    DeployableState turret = markerTurret(1, 2, 7, -3000, 0);
    scene.deployables = {turret};
    PreviewFrame f = scene.frame();
    TeamKnowledge const tracked = knowledgeOf(f.tick, 1);
    f.knowledge = &tracked;
    PreviewOverlayCache cache;
    (void)assembledFor(cache, f, egoColorScene(), k_palette);
    ColorSettings changed;
    changed.scheme = ColorScheme::k_override;
    changed.enemy.player = ColorOverride{Color{255, 0, 255, 255}, 100};
    changed.enemy.effect = ColorOverride{Color{0, 255, 0, 255}, 100};
    ColorPalette const other = buildColorPalette(changed, ColorViewer{0, 1});
    ASSERT_NE(paletteTeam(other, 2).player, paletteTeam(k_palette, 2).player);
    PreviewOverlays const out = assembledFor(cache, f, egoColorScene(), other);
    ASSERT_EQ(out.turret_beams.size(), 1u);
    RenderColor const expected = markerBeamColor(turret, egoColorScene(), other);
    expectRgb(expected.r, expected.g, expected.b, out.turret_beams[0].color);
    ASSERT_EQ(out.tubes.size(), 1u);
    WorldState const world = previewWorld(f);
    expectOverlaysEqual(buildPreviewOverlays(inputsFor(f, world), egoColorScene(), other), out);
}

TEST(PreviewOverlayCacheTest, TheGrappleAimIsComputedEveryUpdate) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.ego = chargingGrappler(f.ego);
    PreviewOverlayCache cache;
    EXPECT_TRUE(cache.update(f, egoColorScene(), k_palette).grapple_aim.has_value());
    f.ego.live.arm.charge_ns = 0 * ns;
    EXPECT_FALSE(cache.update(f, egoColorScene(), k_palette).grapple_aim.has_value())
        << "released within the same tick";
}

// --- agent_beams ---

// `agent` in the heavy suit holding a large disc launcher in weapon slot 4, the large carrier's
// weapon (carrierClass: large weapons take their own carrier first), drawn long enough for its
// always-on laser to have warmed up.
PlayerState heavyOnItsLargeWeapon(PlayerState agent) {
    agent.spawn.suit_type = suit::SuitType::k_heavy;
    agent.spawn.loadout.weapons = defaultLoadout(agent.spawn.suit_type).weapons;
    agent.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_disc_launcher_l;
    agent.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    agent.live.look.laser_warmup_ns = k_laser_warmup_ns;
    agent.live.look.guided = true;
    EXPECT_EQ(
        carrierClass(agent.spawn.suit_type, agent.spawn.loadout.weapons, InventorySlot::k_weapon_4),
        weapon::WeaponCategoryType::k_large);
    return agent;
}

void expectAgentBeam(Scene const& scene, PlayerState const& agent, MarkerBeam const& beam) {
    Vec3<Length> const start = wristLaserPoint(agent, weaponAimOf(agent), scene.world.tick);
    EXPECT_NEAR(start.x.numerical_value_in(mm), beam.start_mm.x, k_tol_mm);
    EXPECT_NEAR(start.y.numerical_value_in(mm), beam.start_mm.y, k_tol_mm);
    EXPECT_NEAR(start.z.numerical_value_in(mm), beam.start_mm.z, k_tol_mm);
    MarkerLaserHit const hit =
        castMarkerLaser(scene.world, scene.map, agent.spawn.agent_id, eyePoint(agent),
                        aimDirFromViewAngles(agent), k_marker_laser_range_mm);
    EXPECT_NEAR(hit.end.x.numerical_value_in(mm), beam.end_mm.x, k_tol_mm);
    EXPECT_NEAR(hit.end.y.numerical_value_in(mm), beam.end_mm.y, k_tol_mm);
    EXPECT_NEAR(hit.end.z.numerical_value_in(mm), beam.end_mm.z, k_tol_mm);
    RenderColor const team =
        sceneAgentColors(egoColorScene(), k_palette, agent.spawn.agent_id, agent.spawn.team_id)
            .player;
    EXPECT_EQ(beam.color.r, team.r);
    EXPECT_EQ(beam.color.g, team.g);
    EXPECT_EQ(beam.color.b, team.b);
    EXPECT_EQ(beam.color.a, 1.0f);
}

// The ego and three others: one with V held, one heavy on its large weapon, one plain. The two
// shown lasers give one beam each, in world order; the plain agent and the ego give none.
struct LaserScene : Scene {
    LaserScene() {
        PlayerState lasering = agentAt(2, -4000);
        lasering.spawn.team_id = 1;
        setLaser(&lasering, true);
        PlayerState heavy = heavyOnItsLargeWeapon(agentAt(3, 0));
        heavy.live.body.position = Vec3Point<ExactLength>{0 * mm, 6000 * mm, 0 * mm};
        heavy.live.body.prev_position = heavy.live.body.position;
        heavy.spawn.team_id = 2;
        world.agents.push_back(lasering);
        world.agents.push_back(heavy);
    }
};

TEST(BuildPreviewOverlaysTest, EveryOtherAgentWithItsLaserShownGivesOneBeamInWorldOrder) {
    LaserScene scene;
    // The ego's own laser is `beam`, not an agent beam.
    setLaser(&scene.world.agents[0], true);
    PreviewOverlayInputs const in = scene.inputs();
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.agent_beams.size(), 2u);
    expectAgentBeam(scene, scene.world.agents[2], out.agent_beams[0]);
    expectAgentBeam(scene, scene.world.agents[3], out.agent_beams[1]);
}

// Each shown laser names its agent in `wrist_agent` (the ego's `beam` too); turret beams name none.
TEST(BuildPreviewOverlaysTest, WristBeamsNameTheirAgentAndTurretBeamsNone) {
    LaserScene scene;
    setLaser(&scene.world.agents[0], true);
    scene.world.deployables = {markerTurret(1, 1, 7, -3000, 0)};
    PreviewOverlays const out = buildPreviewOverlays(scene.inputs(), egoColorScene(), k_palette);
    ASSERT_TRUE(out.beam.has_value());
    EXPECT_EQ(out.beam->wrist_agent,
              std::optional<std::uint64_t>{scene.world.agents[0].spawn.agent_id});
    ASSERT_EQ(out.agent_beams.size(), 2u);
    EXPECT_EQ(out.agent_beams[0].wrist_agent,
              std::optional<std::uint64_t>{scene.world.agents[2].spawn.agent_id});
    EXPECT_EQ(out.agent_beams[1].wrist_agent,
              std::optional<std::uint64_t>{scene.world.agents[3].spawn.agent_id});
    ASSERT_EQ(out.turret_beams.size(), 1u);
    EXPECT_FALSE(out.turret_beams[0].wrist_agent.has_value());
}

TEST(BuildPreviewOverlaysTest, ABodilessViewerSeesTheEgosLaserAsAnAgentBeamToo) {
    LaserScene scene;
    setLaser(&scene.world.agents[0], true);
    PreviewOverlayInputs in = scene.inputs();
    in.ego_has_body = false;
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.agent_beams.size(), 3u);
    expectAgentBeam(scene, scene.world.agents[0], out.agent_beams[0]);
    expectAgentBeam(scene, scene.world.agents[2], out.agent_beams[1]);
    expectAgentBeam(scene, scene.world.agents[3], out.agent_beams[2]);
    EXPECT_FALSE(out.beam.has_value());
}

TEST(BuildPreviewOverlaysTest, NoAgentBeamsWhenNoLaserIsShown) {
    Scene const scene;
    EXPECT_TRUE(
        buildPreviewOverlays(scene.inputs(), egoColorScene(), k_palette).agent_beams.empty());
}

// The ego on its large weapon without V still shows its laser: the beam from the wrist laser
// point, and the tube of the agent it ends on.
TEST(BuildPreviewOverlaysTest, TheEgoOnItsLargeWeaponGetsTheBeamAndTheLaseredTubeWithoutV) {
    Scene scene;
    scene.world.agents[0] = heavyOnItsLargeWeapon(scene.world.agents[0]);
    // Tall enough for the level cast.
    scene.world.agents[1].spawn.suit_type = suit::SuitType::k_heavy;
    PreviewOverlayInputs const in = scene.inputs();
    ASSERT_GE(in.ego.live.look.laser_warmup_ns, k_laser_warmup_ns);
    ASSERT_FALSE(in.ego.live.look.laser_on);
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_TRUE(out.beam.has_value());
    Vec3<Length> const origin = wristLaserPoint(in.ego, weaponAimOf(in.ego), scene.world.tick);
    EXPECT_NEAR(origin.x.numerical_value_in(mm), out.beam->start_mm.x, k_tol_mm);
    EXPECT_NEAR(origin.y.numerical_value_in(mm), out.beam->start_mm.y, k_tol_mm);
    EXPECT_NEAR(origin.z.numerical_value_in(mm), out.beam->start_mm.z, k_tol_mm);
    MarkerLaserHit const hit =
        castMarkerLaser(scene.world, scene.map, 0, eyePoint(in.ego), aimDirFromViewAngles(in.ego),
                        k_marker_laser_range_mm);
    ASSERT_TRUE(hit.agent_id.has_value());
    ASSERT_TRUE(out.lasered_agent.has_value());
    EXPECT_EQ(*out.lasered_agent, *hit.agent_id);
    ASSERT_EQ(out.tubes.size(), 1u);
    EXPECT_TRUE(out.agent_beams.empty());
}

// --- the cache's agent beams and wrist agents ---

TEST(PreviewOverlayCacheTest, AgentBeamsAndWristAgentsMatchBuildPreviewOverlays) {
    CacheScene scene;
    PlayerState lasering = agentAt(2, -4000);
    lasering.spawn.team_id = 1;
    setLaser(&lasering, true);
    PlayerState heavy = heavyOnItsLargeWeapon(agentAt(3, 0));
    heavy.live.body.position = Vec3Point<ExactLength>{0 * mm, 6000 * mm, 0 * mm};
    heavy.live.body.prev_position = heavy.live.body.position;
    heavy.spawn.team_id = 2;
    scene.others.push_back(lasering);
    scene.others.push_back(heavy);
    PreviewFrame f = scene.frame();
    setLaser(&f.ego, true);
    WorldState const world = previewWorld(f);
    PreviewOverlayCache cache;
    PreviewOverlays const cached = assembledFor(cache, f, egoColorScene(), k_palette);
    ASSERT_EQ(cached.agent_beams.size(), 2u);
    ASSERT_TRUE(cached.beam.has_value());
    EXPECT_EQ(cached.beam->wrist_agent, std::optional<std::uint64_t>{f.ego.spawn.agent_id});
    expectOverlaysEqual(buildPreviewOverlays(inputsFor(f, world), egoColorScene(), k_palette),
                        cached);
}

TEST(PreviewOverlayCacheTest, TheEgoOnItsLargeWeaponWithoutVMatchesBuildPreviewOverlays) {
    CacheScene scene;
    // Tall enough for the level cast.
    scene.others[0].spawn.suit_type = suit::SuitType::k_heavy;
    PreviewFrame f = scene.frame();
    f.ego = heavyOnItsLargeWeapon(f.ego);
    f.held.view_yaw = f.ego.live.look.view_yaw;
    f.held.view_pitch = f.ego.live.look.view_pitch;
    ASSERT_GE(f.ego.live.look.laser_warmup_ns, k_laser_warmup_ns);
    ASSERT_FALSE(f.ego.live.look.laser_on);
    WorldState const world = previewWorld(f);
    PreviewOverlayCache cache;
    PreviewOverlays const cached = assembledFor(cache, f, egoColorScene(), k_palette);
    ASSERT_TRUE(cached.beam.has_value());
    EXPECT_EQ(cache.laserCasts(), 1u);
    expectOverlaysEqual(buildPreviewOverlays(inputsFor(f, world), egoColorScene(), k_palette),
                        cached);
}

// --- anyLaserShown ---

TEST(AnyLaserShownTest, FalseForAWorldWithoutAgents) { EXPECT_FALSE(anyLaserShown(WorldState{})); }

TEST(AnyLaserShownTest, FalseWhenNoAgentShowsItsLaser) {
    Scene const scene;
    EXPECT_FALSE(anyLaserShown(scene.world));
}

TEST(AnyLaserShownTest, TrueWhenOneAgentHoldsV) {
    Scene scene;
    setLaser(&scene.world.agents[1], true);
    EXPECT_TRUE(anyLaserShown(scene.world));
}

TEST(AnyLaserShownTest, TrueWhenOneAgentHoldsItsLargeWeapon) {
    Scene scene;
    scene.world.agents[1] = heavyOnItsLargeWeapon(scene.world.agents[1]);
    ASSERT_FALSE(scene.world.agents[1].live.look.laser_on);
    EXPECT_TRUE(anyLaserShown(scene.world));
}

// --- grounded runners ---

// A grounded agent running along +y (sideways to the ego's +x view) well above walking pace.
void run(PlayerState& agent) {
    agent.live.body.grounded = true;
    agent.live.body.velocity = Vec3<ExactSpeed>{
        0 * (mm / s), std::llround(5.0 * k_infer_run_min_speed_mm_s) * (mm / s), 0 * (mm / s)};
}

double distanceMm(Vec3d const& a, Vec3d const& b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

constexpr suit::SuitType k_all_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                          suit::SuitType::k_heavy};

void expectLaseredRunnerTube(suit::SuitType suit) {
    Scene scene;
    scene.world.agents[1].spawn.suit_type = suit;
    run(scene.world.agents[1]);
    PreviewOverlayInputs in = scene.inputs();
    setLaser(&in.ego, true);
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.lasered_agent, std::optional<std::uint64_t>{1u});
    ASSERT_EQ(out.tubes.size(), 1u);
    PlayerState const& target = scene.world.agents[1];
    std::vector<Vec3d> const& c = out.tubes[0].centers_mm;
    ASSERT_GE(c.size(), 2u);
    double const height_mm =
        MilliMeterF64{suit::describe(target.spawn.suit_type).height}.numerical_value_in(mm);
    EXPECT_GT(distanceMm(c.front(), c.back()), height_mm);
    expectTubeMatches(predictFor(scene, target, inferHeldControls(target, in.constraint)),
                      out.tubes[0]);
}

TEST(BuildPreviewOverlaysTest, ALaseredGroundedRunnerGetsATubeLongerThanItsSuit) {
    for (suit::SuitType const suit : k_all_suits) {
        SCOPED_TRACE(suit::name(suit));
        expectLaseredRunnerTube(suit);
    }
}

void expectTrackedRunnerTube(suit::SuitType suit) {
    Scene scene;
    scene.world.agents[1].spawn.suit_type = suit;
    run(scene.world.agents[1]);
    PreviewOverlayInputs in = scene.inputs();
    TeamKnowledge const tracked = knowledgeOf(scene.world.tick, 1);
    in.knowledge = &tracked;
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.tubes.size(), 1u);
    EXPECT_GE(out.tubes[0].centers_mm.size(), 2u);
    PlayerState const& target = scene.world.agents[1];
    expectTubeMatches(
        withoutBodyCentres(predictFor(scene, target, inferHeldControls(target, in.constraint)),
                           target),
        out.tubes[0]);
}

TEST(BuildPreviewOverlaysMarkerTest, ATrackedGroundedRunnerGetsATube) {
    for (suit::SuitType const suit : k_all_suits) {
        SCOPED_TRACE(suit::name(suit));
        expectTrackedRunnerTube(suit);
    }
}

TEST(BuildPreviewOverlaysMarkerTest, ATrackedSlowWalkerGetsNoTube) {
    Scene scene;
    scene.world.agents[1].live.body.velocity = Vec3<ExactSpeed>{
        0 * (mm / s), std::llround(0.2 * k_infer_run_min_speed_mm_s) * (mm / s), 0 * (mm / s)};
    PreviewOverlayInputs in = scene.inputs();
    TeamKnowledge const tracked = knowledgeOf(scene.world.tick, 1);
    in.knowledge = &tracked;
    EXPECT_TRUE(buildPreviewOverlays(in, egoColorScene(), k_palette).tubes.empty());
}

// Smoke: the app's entry point over a frame where the side tracks a runner.
TEST(PreviewOverlayCacheTest, ATrackedRunnerGivesOneTrackedTube) {
    CacheScene scene;
    run(scene.others[0]);
    PreviewFrame f = scene.frame();
    TeamKnowledge const tracked = knowledgeOf(f.tick, 1);
    f.knowledge = &tracked;
    PreviewOverlayCache cache;
    PreviewOverlays const out = assembledFor(cache, f, egoColorScene(), k_palette);
    ASSERT_EQ(out.tubes.size(), 1u);
    EXPECT_GE(out.tubes[0].centers_mm.size(), 2u);
    RenderColor const color = trackedTubeColor(1);
    expectRgb(color.r, color.g, color.b, out.tubes[0].color);
}

// --- the cache's own beam on the live look ---

// The hit the cache documents for `f`'s held look.
MarkerLaserHit liveLookHit(PreviewFrame const& f) {
    double const yaw = yawFromQuantum(f.held.view_yaw);
    double const pitch = pitchFromQuantum(f.held.view_pitch);
    return castMarkerLaser(previewWorld(f), *f.map, f.ego.spawn.agent_id,
                           eyePointForLook(f.ego, yaw, pitch), aimDirFromYawPitch(yaw, pitch),
                           k_marker_laser_range_mm);
}

TEST(PreviewOverlayCacheTest, AHeldLookEqualToTheCommittedLookGivesBuildPreviewOverlaysBeam) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    setLaser(&f.ego, true);
    f.ego.live.look.view_yaw = yawToQuantum(0.05);
    f.ego.live.look.view_pitch = pitchToQuantum(-0.02);
    f.held.view_yaw = f.ego.live.look.view_yaw;
    f.held.view_pitch = f.ego.live.look.view_pitch;
    WorldState const world = previewWorld(f);
    PreviewOverlays const expected =
        buildPreviewOverlays(inputsFor(f, world), egoColorScene(), k_palette);
    PreviewOverlayCache cache;
    PreviewOverlays const& out = cache.update(f, egoColorScene(), k_palette);
    ASSERT_TRUE(expected.beam.has_value());
    ASSERT_TRUE(out.beam.has_value());
    expectBeamEqual(*expected.beam, *out.beam);
    EXPECT_EQ(out.lasered_agent, expected.lasered_agent);
    EXPECT_EQ(out.lasered_agent, std::optional<std::uint64_t>{1u});
}

TEST(PreviewOverlayCacheTest, ADifferentHeldYawMovesTheBeamEndWithinOneTick) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    setLaser(&f.ego, true);
    PreviewOverlayCache cache;
    MarkerBeam const first = *cache.update(f, egoColorScene(), k_palette).beam;
    EXPECT_EQ(cache.update(f, egoColorScene(), k_palette).lasered_agent,
              std::optional<std::uint64_t>{1u});

    f.held.view_yaw = yawToQuantum(1.0);  // away from agent 1, same tick, same committed look
    PreviewOverlays const& turned = cache.update(f, egoColorScene(), k_palette);
    ASSERT_TRUE(turned.beam.has_value());
    EXPECT_GT(distanceMm(first.end_mm, turned.beam->end_mm), 1.0);
    MarkerLaserHit const hit = liveLookHit(f);
    EXPECT_NEAR(hit.end.x.numerical_value_in(mm), turned.beam->end_mm.x, k_tol_mm);
    EXPECT_NEAR(hit.end.y.numerical_value_in(mm), turned.beam->end_mm.y, k_tol_mm);
    EXPECT_NEAR(hit.end.z.numerical_value_in(mm), turned.beam->end_mm.z, k_tol_mm);
    EXPECT_FALSE(turned.lasered_agent.has_value()) << "the live look misses agent 1";
    // The start stays the committed wrist laser point.
    EXPECT_NEAR(first.start_mm.x, turned.beam->start_mm.x, k_tol_mm);
    EXPECT_NEAR(first.start_mm.y, turned.beam->start_mm.y, k_tol_mm);
    EXPECT_NEAR(first.start_mm.z, turned.beam->start_mm.z, k_tol_mm);
    EXPECT_EQ(turned.beam->wrist_agent, std::optional<std::uint64_t>{f.ego.spawn.agent_id});
}

TEST(PreviewOverlayCacheTest, TheBeamIsInTheEgoPlayerRgbAtFullAlpha) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    setLaser(&f.ego, true);
    PreviewOverlayCache cache;
    PreviewOverlays const& out = cache.update(f, egoColorScene(), k_palette);
    ASSERT_TRUE(out.beam.has_value());
    expectRgb(k_player.r, k_player.g, k_player.b, out.beam->color);
    EXPECT_EQ(out.beam->color.a, 1.0f);
}

TEST(PreviewOverlayCacheTest, LaserCastsCountOnlyCallsWithTheBeamShown) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    setLaser(&f.ego, true);
    PreviewOverlayCache cache;
    (void)cache.update(f, egoColorScene(), k_palette);
    (void)cache.update(f, egoColorScene(), k_palette);
    EXPECT_EQ(cache.laserCasts(), 2u);
    setLaser(&f.ego, false);
    (void)cache.update(f, egoColorScene(), k_palette);
    (void)cache.update(f, egoColorScene(), k_palette);
    EXPECT_EQ(cache.laserCasts(), 2u);
}

TEST(PreviewOverlayCacheTest, BelowTheWarmupThereIsNoBeamWhateverTheHeldLook) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    f.ego.live.look.laser_on = true;
    f.ego.live.look.laser_warmup_ns = k_laser_warmup_ns - std::int64_t{1} * ns;
    PreviewOverlayCache cache;
    for (double const yaw : {0.0, 0.5, -1.0}) {
        f.held.view_yaw = yawToQuantum(yaw);
        PreviewOverlays const& out = cache.update(f, egoColorScene(), k_palette);
        EXPECT_FALSE(out.beam.has_value()) << yaw;
        EXPECT_FALSE(out.lasered_agent.has_value()) << yaw;
    }
    EXPECT_EQ(cache.laserCasts(), 0u);
}

TEST(PreviewOverlayCacheTest, OtherAgentsLasersAndTurretsNeverReachTheCacheOutput) {
    CacheScene scene;
    PlayerState lasering = agentAt(2, -4000);
    setLaser(&lasering, true);
    scene.others.push_back(lasering);
    scene.deployables = {markerTurret(1, 1, 7, -3000, 0)};
    PreviewFrame f = scene.frame();
    f.show_path = true;
    setLaser(&f.ego, true);
    PreviewOverlayCache cache;
    PreviewOverlays const& out = cache.update(f, egoColorScene(), k_palette);
    EXPECT_TRUE(out.agent_beams.empty());
    EXPECT_TRUE(out.turret_beams.empty());
    EXPECT_EQ(out.tubes.size(), 1u) << "only the own path, no lasered tube";
    EXPECT_TRUE(out.beam.has_value());
}

// --- wrist beam starts in a clamped world ---

// The clamp plane every agent of these scenes stands in: through the origin along +x.
Slice const k_plane{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};

// `agent` (in k_plane, looking along +x) aims at a point in the plane behind it, about 80 deg
// above its eye: the steep band where a clamp changes the aim frame.
void aimSteeplyBehind(PlayerState* agent) {
    Vec3Point<ExactLength> const p = agent->live.body.position;
    agent->live.look.aim_target = Vec3Point<ExactLength>{p.x - 1000 * mm, p.y, p.z + 7000 * mm};
}

Vec3d wristMm(PlayerState const& agent, std::optional<Slice> const& clamp, TickPoint tick) {
    Vec3<Length> const w = wristLaserPoint(agent, weaponAimOf(agent, clamp), tick);
    return Vec3d{w.x.numerical_value_in(mm), w.y.numerical_value_in(mm),
                 w.z.numerical_value_in(mm)};
}

void expectStartAt(Vec3d const& expected, Vec3d const& actual) {
    EXPECT_NEAR(expected.x, actual.x, k_tol_mm);
    EXPECT_NEAR(expected.y, actual.y, k_tol_mm);
    EXPECT_NEAR(expected.z, actual.z, k_tol_mm);
}

// The clamped and the free start of `agent` differ, so a start test can tell them apart.
void expectClampMatters(PlayerState const& agent, TickPoint tick) {
    Vec3d const clamped = wristMm(agent, k_plane, tick);
    Vec3d const free = wristMm(agent, std::nullopt, tick);
    ASSERT_GT(std::hypot(clamped.x - free.x, clamped.y - free.y, clamped.z - free.z), 1.0);
}

TEST(BuildPreviewOverlaysTest, AClampedAgentBeamStartsAtTheWristOfTheClampedAim) {
    LaserScene scene;
    aimSteeplyBehind(&scene.world.agents[2]);
    PlayerState const& agent = scene.world.agents[2];
    expectClampMatters(agent, scene.world.tick);
    PreviewOverlayInputs in = scene.inputs();
    in.constraint = clampedTo(k_plane);
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_EQ(out.agent_beams.size(), 2u);
    expectStartAt(wristMm(agent, k_plane, scene.world.tick), out.agent_beams[0].start_mm);
}

TEST(BuildPreviewOverlaysTest, AFreeHeadingAgentBeamStartsAtTheWristOfTheUnclampedAim) {
    LaserScene scene;
    aimSteeplyBehind(&scene.world.agents[2]);
    PlayerState const& agent = scene.world.agents[2];
    expectClampMatters(agent, scene.world.tick);
    PreviewOverlays const out = buildPreviewOverlays(scene.inputs(), egoColorScene(), k_palette);
    ASSERT_EQ(out.agent_beams.size(), 2u);
    expectStartAt(wristMm(agent, std::nullopt, scene.world.tick), out.agent_beams[0].start_mm);
}

TEST(BuildPreviewOverlaysTest, AClampedEgoBeamStartsAtTheWristOfTheClampedAim) {
    Scene scene;
    setLaser(&scene.world.agents[0], true);
    aimSteeplyBehind(&scene.world.agents[0]);
    PlayerState const& ego = scene.world.agents[0];
    expectClampMatters(ego, scene.world.tick);
    PreviewOverlayInputs in = scene.inputs();
    in.constraint = clampedTo(k_plane);
    PreviewOverlays const out = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_TRUE(out.beam.has_value());
    expectStartAt(wristMm(ego, k_plane, scene.world.tick), out.beam->start_mm);

    in.constraint = freeHeading();
    PreviewOverlays const free = buildPreviewOverlays(in, egoColorScene(), k_palette);
    ASSERT_TRUE(free.beam.has_value());
    expectStartAt(wristMm(ego, std::nullopt, scene.world.tick), free.beam->start_mm);
}

TEST(PreviewOverlayCacheTest, AClampedOwnBeamStartsAtTheWristOfTheClampedAim) {
    CacheScene const scene;
    PreviewFrame f = scene.frame();
    setLaser(&f.ego, true);
    aimSteeplyBehind(&f.ego);
    expectClampMatters(f.ego, f.tick);
    f.constraint = clampedTo(k_plane);
    PreviewOverlayCache cache;
    PreviewOverlays const& out = cache.update(f, egoColorScene(), k_palette);
    ASSERT_TRUE(out.beam.has_value());
    expectStartAt(wristMm(f.ego, k_plane, f.tick), out.beam->start_mm);

    f.constraint = freeHeading();
    PreviewOverlayCache free_cache;
    PreviewOverlays const& free = free_cache.update(f, egoColorScene(), k_palette);
    ASSERT_TRUE(free.beam.has_value());
    expectStartAt(wristMm(f.ego, std::nullopt, f.tick), free.beam->start_mm);
}

}  // namespace
}  // namespace unbound::app
