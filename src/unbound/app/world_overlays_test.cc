/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/world_overlays.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/app/agent_path_cache.hpp"
#include "src/unbound/app/overlay_geometry.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/preview/marker_laser.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// buildWorldOverlayParts against buildPreviewOverlays over the same world, and assembleOverlays'
// order, filtering and colouring of the parts.
namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

constexpr double k_tol_mm = 1e-6;
constexpr RenderColor k_effect{0.2f, 0.6f, 0.9f, 1.0f};
constexpr RenderColor k_player{0.8f, 0.3f, 0.5f, 1.0f};
ColorPalette const k_palette{};

FrameScene egoColorScene() {
    FrameScene scene;
    scene.ego_colors = RenderAgentColors{RenderColor{}, k_player, k_effect};
    return scene;
}

ColorPalette otherPalette() {
    ColorSettings changed;
    changed.scheme = ColorScheme::k_override;
    changed.enemy.player = ColorOverride{Color{255, 0, 255, 255}, 100};
    changed.enemy.effect = ColorOverride{Color{0, 255, 0, 255}, 100};
    return buildColorPalette(changed, ColorViewer{0, 1});
}

PlayerState agentAt(std::uint64_t id, std::int64_t x_mm, std::int64_t y_mm = 0) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.vitals.energy = suit::describe(agent.spawn.suit_type).energy;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    agent.live.body.grounded = true;
    return agent;
}

void setLaser(PlayerState* agent, bool on) {
    agent->live.look.laser_on = on;
    agent->live.look.laser_warmup_ns = on ? k_laser_warmup_ns : NanosecondI64{0 * ns};
}

// Airborne at +10 m/s up: its predicted path leaves its body, so a tracked tube survives trimming.
void launch(PlayerState* agent) {
    agent->live.body.grounded = false;
    agent->live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 10'000 * (mm / s)};
}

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

// The teamless side of agent 0 at `tick`, tracking each agent of `ids`.
TeamKnowledge tracking(TickPoint tick, std::vector<std::uint64_t> const& ids) {
    TeamKnowledge knowledge;
    knowledge.side = KnowledgeSide{0, 0};
    knowledge.updated_at = tick;
    for (std::uint64_t const id : ids) {
        AgentKnowledge entry;
        entry.agent_id = id;
        entry.gathered = k_info_gathered_max;
        entry.tracked_until = tick + k_laser_track_duration;
        knowledge.agents.push_back(entry);
    }
    return knowledge;
}

// The ego (0) at the origin facing agent 1 (launched, 5 m along +x); agent 2 (team 1) lasering
// from behind; agent 3 (team 2, launched) off to the side; two live tracking turrets of owners
// absent from the scene, between them a dead one and an idle one.
struct World {
    GameMap map = flatFloor();
    WorldState world;
    World() {
        world.tick = tickFromNanos(2'000'000'000);
        PlayerState target = agentAt(1, 5000);
        launch(&target);
        PlayerState lasering = agentAt(2, -4000);
        lasering.spawn.team_id = 1;
        setLaser(&lasering, true);
        PlayerState side = agentAt(3, 0, 6000);
        side.spawn.team_id = 2;
        launch(&side);
        world.agents = {agentAt(0, 0), target, lasering, side};
        DeployableState dead = markerTurret(3, 1, 7, 2000, 2000);
        dead.live.hitpoints = 0;
        DeployableState idle = markerTurret(4, 1, 7, 2000, -2000);
        idle.live.tracked_agent = std::nullopt;
        DeployableState b = markerTurret(2, 2, 8, 0, -4000);
        b.live.aim_yaw = yawToQuantum(1.2);
        world.deployables = {markerTurret(1, 1, 7, -3000, 0), dead, idle, b};
    }
    WorldOverlayInputs inputs(TeamKnowledge const* knowledge = nullptr) const {
        WorldOverlayInputs in;
        in.world = &world;
        in.map = &map;
        in.constraint = freeHeading();
        in.ego_has_body = true;
        in.ego_id = 0;
        in.knowledge = knowledge;
        return in;
    }
    PreviewOverlayInputs previewInputs(TeamKnowledge const* knowledge = nullptr) const {
        PreviewOverlayInputs in;
        in.world = &world;
        in.map = &map;
        in.constraint = freeHeading();
        in.ego_has_body = true;
        in.ego = world.agents[0];
        in.knowledge = knowledge;
        return in;
    }
};

void expectNear(Vec3d const& expected, Vec3d const& actual) {
    EXPECT_NEAR(expected.x, actual.x, k_tol_mm);
    EXPECT_NEAR(expected.y, actual.y, k_tol_mm);
    EXPECT_NEAR(expected.z, actual.z, k_tol_mm);
}

void expectSameCentres(std::vector<Vec3d> const& expected, std::vector<Vec3d> const& actual) {
    ASSERT_EQ(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) expectNear(expected[i], actual[i]);
}

void expectSameGeometry(MarkerBeam const& expected, OverlayBeamGeometry const& actual) {
    expectNear(expected.start_mm, actual.start_mm);
    expectNear(expected.end_mm, actual.end_mm);
}

void expectSameGeometry(TrajectoryTube const& expected, OverlayTubeGeometry const& actual) {
    ASSERT_EQ(expected.centers_mm.size(), actual.centers_mm.size());
    for (std::size_t i = 0; i < expected.centers_mm.size(); ++i) {
        expectNear(expected.centers_mm[i], actual.centers_mm[i]);
    }
    EXPECT_NEAR(expected.radius_mm, actual.radius_mm, k_tol_mm);
}

void expectRgb(RenderColor const& expected, RenderColor const& actual) {
    EXPECT_EQ(expected.r, actual.r);
    EXPECT_EQ(expected.g, actual.g);
    EXPECT_EQ(expected.b, actual.b);
}

// --- buildWorldOverlayParts ---

TEST(BuildWorldOverlayPartsTest, GeometryMatchesBuildPreviewOverlaysPositionForPosition) {
    World const w;
    TeamKnowledge const knowledge = tracking(w.world.tick, {1, 3});
    WorldOverlayParts const parts = buildWorldOverlayParts(w.inputs(&knowledge));
    PreviewOverlays const preview =
        buildPreviewOverlays(w.previewInputs(&knowledge), egoColorScene(), k_palette);

    EXPECT_EQ(parts.tick, w.world.tick);
    ASSERT_EQ(parts.agent_beams.size(), preview.agent_beams.size());
    ASSERT_EQ(parts.agent_beams.size(), 1u);
    expectSameGeometry(preview.agent_beams[0], parts.agent_beams[0]);
    EXPECT_EQ(parts.agent_beams[0].owner_id, 2u);
    EXPECT_EQ(parts.agent_beams[0].team_id, 1u);

    ASSERT_EQ(parts.turret_beams.size(), preview.turret_beams.size());
    ASSERT_EQ(parts.turret_beams.size(), 2u) << "the dead and the idle turret give none";
    for (std::size_t i = 0; i < 2; ++i) {
        expectSameGeometry(preview.turret_beams[i], parts.turret_beams[i]);
    }
    EXPECT_EQ(parts.turret_beams[0].owner_id, 7u);
    EXPECT_EQ(parts.turret_beams[0].team_id, 1u);
    EXPECT_EQ(parts.turret_beams[1].owner_id, 8u);
    EXPECT_EQ(parts.turret_beams[1].team_id, 2u);

    // The ego's laser is off, so every preview tube is a tracked one.
    ASSERT_EQ(parts.tracked_tubes.size(), preview.tubes.size());
    ASSERT_EQ(parts.tracked_tubes.size(), 2u);
    for (std::size_t i = 0; i < 2; ++i) {
        expectSameGeometry(preview.tubes[i], parts.tracked_tubes[i]);
    }
    EXPECT_EQ(parts.tracked_tubes[0].agent_id, 1u);
    EXPECT_EQ(parts.tracked_tubes[1].agent_id, 3u);
    EXPECT_EQ(parts.tracked_tubes[1].team_id, 2u);
    EXPECT_FALSE(parts.lasered_tube.has_value());
}

// The World with a second lasering agent (5) looking steeply up into open sky, next to agent 2
// whose laser runs along +x into the ego.
World withSkyLaser() {
    World w;
    PlayerState sky = agentAt(5, 3000, 3000);
    sky.live.look.view_pitch = pitchToQuantum(1.2);
    setLaser(&sky, true);
    w.world.agents.push_back(sky);
    return w;
}

bool castHit(World const& w, std::uint64_t agent_id) {
    for (PlayerState const& agent : w.world.agents) {
        if (agent.spawn.agent_id != agent_id) continue;
        return castMarkerLaser(w.world, w.map, agent_id, eyePoint(agent),
                               aimDirFromViewAngles(agent), k_marker_laser_range_mm)
            .hit;
    }
    ADD_FAILURE() << "no agent " << agent_id;
    return false;
}

TEST(BuildWorldOverlayPartsTest, AnAgentBeamsHitEqualsItsCastsAndTurretBeamsNever) {
    World const w = withSkyLaser();
    ASSERT_TRUE(castHit(w, 2)) << "fixture: agent 2's laser should end on something";
    ASSERT_FALSE(castHit(w, 5)) << "fixture: agent 5's laser should run out at range";
    WorldOverlayParts const parts = buildWorldOverlayParts(w.inputs());
    ASSERT_EQ(parts.agent_beams.size(), 2u);
    for (OverlayBeamGeometry const& beam : parts.agent_beams) {
        EXPECT_EQ(beam.hit, castHit(w, beam.owner_id)) << "owner " << beam.owner_id;
    }
    ASSERT_FALSE(parts.turret_beams.empty());
    for (OverlayBeamGeometry const& beam : parts.turret_beams) EXPECT_FALSE(beam.hit);
}

TEST(BuildPreviewOverlaysHitTest, AnAgentBeamsHitEqualsItsCastsAndTurretBeamsNever) {
    World const w = withSkyLaser();
    PreviewOverlays const preview =
        buildPreviewOverlays(w.previewInputs(), egoColorScene(), k_palette);
    ASSERT_EQ(preview.agent_beams.size(), 2u);
    for (MarkerBeam const& beam : preview.agent_beams) {
        ASSERT_TRUE(beam.wrist_agent.has_value());
        EXPECT_EQ(beam.hit, castHit(w, *beam.wrist_agent)) << "agent " << *beam.wrist_agent;
    }
    ASSERT_FALSE(preview.turret_beams.empty());
    for (MarkerBeam const& beam : preview.turret_beams) EXPECT_FALSE(beam.hit);
}

TEST(BuildPreviewOverlaysHitTest, TheEgosBeamHitEqualsItsCast) {
    for (double const pitch : {0.0, 1.2}) {
        World w;
        w.world.agents[0].live.look.view_pitch = pitchToQuantum(pitch);
        setLaser(&w.world.agents[0], true);
        PreviewOverlays const preview =
            buildPreviewOverlays(w.previewInputs(), egoColorScene(), k_palette);
        ASSERT_TRUE(preview.beam.has_value());
        EXPECT_EQ(preview.beam->hit, castHit(w, 0)) << "pitch " << pitch;
        EXPECT_EQ(preview.beam->hit, pitch == 0.0) << "level: on agent 1; steep: open sky";
    }
}

TEST(BuildWorldOverlayPartsTest, TheEgoIsSkippedOnlyWithABody) {
    World w;
    setLaser(&w.world.agents[0], true);
    WorldOverlayInputs in = w.inputs();
    WorldOverlayParts const embodied = buildWorldOverlayParts(in);
    ASSERT_EQ(embodied.agent_beams.size(), 1u);
    EXPECT_EQ(embodied.agent_beams[0].owner_id, 2u);

    in.ego_has_body = false;
    WorldOverlayParts const bodiless = buildWorldOverlayParts(in);
    ASSERT_EQ(bodiless.agent_beams.size(), 2u);
    EXPECT_EQ(bodiless.agent_beams[0].owner_id, 0u);
    EXPECT_EQ(bodiless.agent_beams[1].owner_id, 2u);
    PreviewOverlayInputs preview_in = w.previewInputs();
    preview_in.ego_has_body = false;
    PreviewOverlays const preview = buildPreviewOverlays(preview_in, egoColorScene(), k_palette);
    ASSERT_EQ(preview.agent_beams.size(), 2u);
    expectSameGeometry(preview.agent_beams[0], bodiless.agent_beams[0]);
}

TEST(BuildWorldOverlayPartsTest, NullKnowledgeGivesNoTrackedTubes) {
    World const w;
    WorldOverlayParts const parts = buildWorldOverlayParts(w.inputs(nullptr));
    EXPECT_TRUE(parts.tracked_tubes.empty());
    EXPECT_EQ(parts.turret_beams.size(), 2u) << "turret beams need no knowledge";
}

TEST(BuildWorldOverlayPartsTest, TheLaseredAgentTrackedTubeIsKeptForAssemblyToDrop) {
    World const w;
    TeamKnowledge const knowledge = tracking(w.world.tick, {1});
    WorldOverlayInputs in = w.inputs(&knowledge);
    in.lasered_agent = 1;
    WorldOverlayParts const parts = buildWorldOverlayParts(in);
    ASSERT_EQ(parts.tracked_tubes.size(), 1u);
    EXPECT_EQ(parts.tracked_tubes[0].agent_id, 1u);
    EXPECT_TRUE(parts.lasered_tube.has_value());
}

TEST(BuildWorldOverlayPartsTest, ANamedLaseredAgentGivesBuildPreviewOverlaysSecondTube) {
    World w;
    WorldOverlayInputs in = w.inputs();
    in.lasered_agent = 1;
    WorldOverlayParts const parts = buildWorldOverlayParts(in);

    // The preview's own laser on agent 1 gives the same agent's tube (2), untrimmed.
    PreviewOverlayInputs preview_in = w.previewInputs();
    setLaser(&preview_in.ego, true);
    w.world.agents[0] = preview_in.ego;
    PreviewOverlays const preview = buildPreviewOverlays(preview_in, egoColorScene(), k_palette);
    ASSERT_EQ(preview.lasered_agent, std::optional<std::uint64_t>{1u});
    ASSERT_EQ(preview.tubes.size(), 1u);

    ASSERT_TRUE(parts.lasered_tube.has_value());
    EXPECT_EQ(parts.lasered_tube->agent_id, 1u);
    EXPECT_EQ(parts.lasered_tube->team_id, 0u);
    expectSameGeometry(preview.tubes[0], *parts.lasered_tube);
}

TEST(BuildWorldOverlayPartsTest, ALaseredAgentNamingNoAgentOrEmptyGivesNoTube) {
    World const w;
    WorldOverlayInputs in = w.inputs();
    EXPECT_FALSE(buildWorldOverlayParts(in).lasered_tube.has_value());
    in.lasered_agent = 42;
    EXPECT_FALSE(buildWorldOverlayParts(in).lasered_tube.has_value());
}

TEST(BuildWorldOverlayPartsTest, ADeadTurretOrOneWithoutATargetGivesNoBeam) {
    World w;
    DeployableState dead = markerTurret(1, 1, 7, -3000, 0);
    dead.live.hitpoints = 0;
    DeployableState idle = markerTurret(2, 1, 7, -3000, 0);
    idle.live.tracked_agent = std::nullopt;
    w.world.deployables = {dead, idle};
    EXPECT_TRUE(buildWorldOverlayParts(w.inputs()).turret_beams.empty());
    w.world.deployables.push_back(markerTurret(3, 1, 7, -3000, 0));
    EXPECT_EQ(buildWorldOverlayParts(w.inputs()).turret_beams.size(), 1u);
}

TEST(TurretBeamGeometryTest, EachBeamNamesItsTurretAndAgentBeamsNameNone) {
    World const w;  // turrets 1 and 2 are live with a target, 3 is dead and 4 idle
    std::vector<OverlayBeamGeometry> const beams = turretBeamGeometry(w.world, w.map);
    ASSERT_EQ(beams.size(), 2u);
    EXPECT_EQ(beams[0].deployable_id, 1u);
    EXPECT_EQ(beams[1].deployable_id, 2u);

    WorldOverlayParts const parts = buildWorldOverlayParts(w.inputs());
    ASSERT_EQ(parts.turret_beams.size(), 2u);
    EXPECT_EQ(parts.turret_beams[0].deployable_id, 1u);
    EXPECT_EQ(parts.turret_beams[1].deployable_id, 2u);
    ASSERT_EQ(parts.agent_beams.size(), 1u);
    EXPECT_EQ(parts.agent_beams[0].deployable_id, 0u);
}

TEST(BuildWorldOverlayPartsTest, TiltsAreAlwaysEmpty) {
    World const w;
    TeamKnowledge const knowledge = tracking(w.world.tick, {1, 3});
    WorldOverlayInputs in = w.inputs(&knowledge);
    in.lasered_agent = 1;
    EXPECT_TRUE(buildWorldOverlayParts(in).tilts.empty());
}

// --- buildWorldOverlayParts with an AgentPathCache ---

// Distance (mm) from `c` to `agent`'s current capsule centre (feet plus half the suit height).
double fromCapsuleCentre(Vec3d const& c, PlayerState const& agent) {
    auto const& p = agent.live.body.position;
    double const half_mm = suit::describe(agent.spawn.suit_type).height.numerical_value_in(mm) / 2;
    double const dx = c.x - static_cast<double>(p.x.numerical_value_in(mm));
    double const dy = c.y - static_cast<double>(p.y.numerical_value_in(mm));
    double const dz = c.z - (static_cast<double>(p.z.numerical_value_in(mm)) + half_mm);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

double trimDistanceMm(PlayerState const& agent, OverlayTubeGeometry const& tube) {
    return suit::describe(agent.spawn.suit_type).height.numerical_value_in(mm) / 2 + tube.radius_mm;
}

TEST(BuildWorldOverlayPartsTest, ACacheRebuildsEachPathOncePerRefreshWindow) {
    World w;
    AgentPathCache cache;
    TickPoint const t0 = w.world.tick;
    for (std::int64_t a = 0; a < k_agent_path_refresh_ticks; ++a) {
        w.world.tick = t0 + a * k_physics_tick_ns * ns;
        TeamKnowledge const knowledge = tracking(w.world.tick, {1, 3});
        (void)buildWorldOverlayParts(w.inputs(&knowledge), &cache);
    }
    EXPECT_EQ(cache.predictions(), 2u) << "agents 1 and 3, once each";
    w.world.tick = t0 + k_agent_path_refresh_ticks * k_physics_tick_ns * ns;
    TeamKnowledge const knowledge = tracking(w.world.tick, {1, 3});
    (void)buildWorldOverlayParts(w.inputs(&knowledge), &cache);
    EXPECT_EQ(cache.predictions(), 4u);
}

TEST(BuildWorldOverlayPartsTest, AFirstCachedCallEqualsTheNullCacheResult) {
    World const w;
    TeamKnowledge const knowledge = tracking(w.world.tick, {1, 3});
    AgentPathCache cache;
    WorldOverlayParts const cached = buildWorldOverlayParts(w.inputs(&knowledge), &cache);
    WorldOverlayParts const plain = buildWorldOverlayParts(w.inputs(&knowledge));
    ASSERT_EQ(cached.tracked_tubes.size(), plain.tracked_tubes.size());
    for (std::size_t i = 0; i < plain.tracked_tubes.size(); ++i) {
        expectSameCentres(plain.tracked_tubes[i].centers_mm, cached.tracked_tubes[i].centers_mm);
    }
}

TEST(BuildWorldOverlayPartsTest, ACachedTrackedTubeStartsClearOfTheAgentsCurrentBody) {
    World w;
    AgentPathCache cache;
    TeamKnowledge const k0 = tracking(w.world.tick, {1});
    WorldOverlayParts const first = buildWorldOverlayParts(w.inputs(&k0), &cache);
    ASSERT_EQ(first.tracked_tubes.size(), 1u);
    auto const before = cache.predictions();

    // Agent 1 rose 30 cm since: within the divergence band, so the stored path is reused.
    w.world.tick = w.world.tick + 3 * k_physics_tick_ns * ns;
    w.world.agents[1].live.body.position.z = w.world.agents[1].live.body.position.z + 300 * mm;
    TeamKnowledge const k1 = tracking(w.world.tick, {1});
    WorldOverlayParts const later = buildWorldOverlayParts(w.inputs(&k1), &cache);
    ASSERT_EQ(cache.predictions(), before) << "the scenario must exercise a reused path";
    ASSERT_EQ(later.tracked_tubes.size(), 1u);
    OverlayTubeGeometry const& tube = later.tracked_tubes[0];
    ASSERT_GE(tube.centers_mm.size(), 2u);
    PlayerState const& agent = w.world.agents[1];
    EXPECT_GE(fromCapsuleCentre(tube.centers_mm.front(), agent), trimDistanceMm(agent, tube));
}

TEST(BuildWorldOverlayPartsTest, ATrackedTubeStartsClearOfTheAgentsBody) {
    World const w;
    TeamKnowledge const knowledge = tracking(w.world.tick, {1, 3});
    WorldOverlayParts const parts = buildWorldOverlayParts(w.inputs(&knowledge));
    ASSERT_FALSE(parts.tracked_tubes.empty());
    for (OverlayTubeGeometry const& tube : parts.tracked_tubes) {
        PlayerState const& agent = w.world.agents[tube.agent_id];  // ids equal indices here
        ASSERT_GE(tube.centers_mm.size(), 2u);
        EXPECT_GE(fromCapsuleCentre(tube.centers_mm.front(), agent), trimDistanceMm(agent, tube));
    }
}

TEST(BuildWorldOverlayPartsTest, AReusedTubeDoesNotStartBehindAFastAgent) {
    // Agent 1 flies fast along +x high above the floor, so the stored path's first segment is
    // longer than the clearance trim; three ticks later it stands at the interpolated point, past
    // the middle of that segment, nearer the second centre than the first.
    World w;
    PlayerState& flyer = w.world.agents[1];
    flyer.live.body.grounded = false;
    flyer.live.body.position.z = 20'000 * mm;
    flyer.live.body.prev_position = flyer.live.body.position;
    flyer.live.body.velocity = Vec3<ExactSpeed>{80'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    AgentPathCache cache;
    TeamKnowledge const k0 = tracking(w.world.tick, {1});
    WorldOverlayInputs in0 = w.inputs(&k0);
    in0.lasered_agent = 1;
    WorldOverlayParts const first = buildWorldOverlayParts(in0, &cache);
    ASSERT_TRUE(first.lasered_tube.has_value());
    ASSERT_GE(first.lasered_tube->centers_mm.size(), 2u);
    Vec3d const c0 = first.lasered_tube->centers_mm[0];
    Vec3d const c1 = first.lasered_tube->centers_mm[1];
    auto const before = cache.predictions();

    std::int64_t const age = 3;
    double const f = static_cast<double>(age) / static_cast<double>(k_agent_path_refresh_ticks);
    ASSERT_GT(f, 0.5) << "the agent must be past the middle of the first segment";
    double const half_mm = suit::describe(flyer.spawn.suit_type).height.numerical_value_in(mm) / 2;
    w.world.tick = w.world.tick + age * k_physics_tick_ns * ns;
    flyer.live.body.position = Vec3Point<ExactLength>{
        std::llround(c0.x + (c1.x - c0.x) * f) * mm, std::llround(c0.y + (c1.y - c0.y) * f) * mm,
        std::llround(c0.z + (c1.z - c0.z) * f - half_mm) * mm};
    flyer.live.body.prev_position = flyer.live.body.position;
    ASSERT_GT(fromCapsuleCentre(c0, flyer), trimDistanceMm(flyer, *first.lasered_tube))
        << "the scenario must leave the first centre outside the clearance trim";
    TeamKnowledge const k1 = tracking(w.world.tick, {1});
    WorldOverlayParts const later = buildWorldOverlayParts(w.inputs(&k1), &cache);
    ASSERT_EQ(cache.predictions(), before) << "the scenario must exercise a reused path";
    ASSERT_EQ(later.tracked_tubes.size(), 1u);
    Vec3d const start = later.tracked_tubes[0].centers_mm.front();
    double const moved = std::hypot(start.x - c0.x, start.y - c0.y, start.z - c0.z);
    EXPECT_GT(moved, 1.0) << "the tube still starts at the stored first centre, behind the agent";
}

TEST(BuildWorldOverlayPartsTest, SteppedStandingAgentsArePredictedOncePerRefreshWindow) {
    constexpr std::int64_t k_ticks = 50;
    static_assert(k_ticks % k_agent_path_refresh_ticks == 0);
    WorldState world;
    world.tick = tickFromNanos(2'000'000'000);
    world.rules.constraint = freeHeading();
    world.agents = {agentAt(1, 0), agentAt(2, 5000), agentAt(3, 0, 6000)};
    std::uint64_t const n = world.agents.size();
    GameMap const map = flatFloor();
    AgentPathCache cache;
    for (std::int64_t t = 0; t < k_ticks; ++t) {
        TeamKnowledge const knowledge = tracking(world.tick, {1, 2, 3});
        WorldOverlayInputs in;
        in.world = &world;
        in.map = &map;
        in.constraint = freeHeading();
        in.knowledge = &knowledge;
        (void)buildWorldOverlayParts(in, &cache);
        world = stepWorld(world, WorldInput{}, map);
        ASSERT_EQ(world.agents.size(), n);
    }
    EXPECT_EQ(cache.predictions(), n * k_ticks / k_agent_path_refresh_ticks);
}

// --- assembleOverlays ---

OverlayTubeGeometry tubeOf(std::uint64_t agent, std::uint8_t team, double radius_mm) {
    return OverlayTubeGeometry{agent, team, {Vec3d{0, 0, 0}, Vec3d{100, 0, 0}}, radius_mm};
}

// A frame part with the own path (radius 10), the beam on agent 1 and nothing else.
PreviewOverlays framePart() {
    PreviewOverlays part;
    part.tubes.push_back(TrajectoryTube{{Vec3d{0, 0, 0}, Vec3d{0, 0, 100}}, 10.0, k_effect});
    part.beam = MarkerBeam{Vec3d{0, 0, 1000}, Vec3d{5000, 0, 1000}, k_player, 0};
    part.lasered_agent = 1;
    return part;
}

// Lasered tube of agent 1 (radius 20) and tracked tubes of 2 (radius 30), 1 (40) and 3 (50).
WorldOverlayParts sampleParts() {
    WorldOverlayParts parts;
    parts.lasered_tube = tubeOf(1, 0, 20.0);
    parts.tracked_tubes = {tubeOf(2, 1, 30.0), tubeOf(1, 0, 40.0), tubeOf(3, 2, 50.0)};
    parts.agent_beams = {OverlayBeamGeometry{Vec3d{1, 2, 3}, Vec3d{4, 5, 6}, 2, 1}};
    parts.turret_beams = {OverlayBeamGeometry{Vec3d{7, 8, 9}, Vec3d{10, 11, 12}, 7, 2}};
    return parts;
}

std::vector<double> radii(PreviewOverlays const& o) {
    std::vector<double> r;
    for (TrajectoryTube const& t : o.tubes) r.push_back(t.radius_mm);
    return r;
}

TEST(AssembleOverlaysTest, NullPartsReturnTheFramePartUnchanged) {
    PreviewOverlays part = framePart();
    part.grapple_aim = GrappleAimOverlay{};
    PreviewOverlays const out = assembleOverlays(part, nullptr, egoColorScene(), k_palette, false);
    EXPECT_EQ(radii(out), radii(part));
    ASSERT_TRUE(out.beam.has_value());
    expectNear(part.beam->end_mm, out.beam->end_mm);
    EXPECT_EQ(out.lasered_agent, part.lasered_agent);
    EXPECT_TRUE(out.grapple_aim.has_value());
    EXPECT_TRUE(out.agent_beams.empty());
    EXPECT_TRUE(out.turret_beams.empty());
}

TEST(AssembleOverlaysTest, AgentBeamsCopyTheirHitAndTurretBeamsNeverHit) {
    WorldOverlayParts parts;
    parts.tick = tickFromNanos(2'000'000'000);
    OverlayBeamGeometry hitting{Vec3d{1, 2, 3}, Vec3d{4, 5, 6}, 2, 1};
    hitting.hit = true;
    OverlayBeamGeometry const missing{Vec3d{1, 2, 3}, Vec3d{4, 5, 6}, 3, 1};
    OverlayBeamGeometry turret{Vec3d{7, 8, 9}, Vec3d{10, 11, 12}, 7, 2};
    turret.hit = true;
    parts.agent_beams = {hitting, missing};
    parts.turret_beams = {turret};
    PreviewOverlays const out =
        assembleOverlays(PreviewOverlays{}, &parts, egoColorScene(), k_palette, false);
    ASSERT_EQ(out.agent_beams.size(), 2u);
    EXPECT_TRUE(out.agent_beams[0].hit);
    EXPECT_FALSE(out.agent_beams[1].hit);
    ASSERT_EQ(out.turret_beams.size(), 1u);
    EXPECT_FALSE(out.turret_beams[0].hit);
}

TEST(AssembleOverlaysTest, TubesArePathThenLaseredThenTrackedWithoutTheLaseredAgents) {
    WorldOverlayParts const parts = sampleParts();
    PreviewOverlays const out =
        assembleOverlays(framePart(), &parts, egoColorScene(), k_palette, false);
    EXPECT_EQ(radii(out), (std::vector<double>{10.0, 20.0, 30.0, 50.0}));
    ASSERT_TRUE(out.beam.has_value());
    EXPECT_EQ(out.lasered_agent, std::optional<std::uint64_t>{1u});
    ASSERT_EQ(out.tubes.size(), 4u);
    expectSameCentres(parts.lasered_tube->centers_mm, out.tubes[1].centers_mm);
}

TEST(AssembleOverlaysTest, TheLaseredTubeShowsOnlyForTheFramesLaseredAgent) {
    WorldOverlayParts parts = sampleParts();
    parts.lasered_tube = tubeOf(3, 2, 20.0);  // of an earlier frame's target
    PreviewOverlays const other =
        assembleOverlays(framePart(), &parts, egoColorScene(), k_palette, false);
    EXPECT_EQ(radii(other), (std::vector<double>{10.0, 30.0, 50.0}));

    PreviewOverlays unlasered = framePart();
    unlasered.lasered_agent.reset();
    parts.lasered_tube = tubeOf(1, 0, 20.0);
    PreviewOverlays const none =
        assembleOverlays(unlasered, &parts, egoColorScene(), k_palette, false);
    EXPECT_EQ(radii(none), (std::vector<double>{10.0, 30.0, 40.0, 50.0}))
        << "no lasered tube, and agent 1's tracked tube is back";
}

TEST(AssembleOverlaysTest, TubeColoursFollowTheEgoEffectAndTheAgentsSceneColours) {
    WorldOverlayParts const parts = sampleParts();
    FrameScene const scene = egoColorScene();
    PreviewOverlays const out = assembleOverlays(framePart(), &parts, scene, k_palette, false);
    ASSERT_EQ(out.tubes.size(), 4u);
    expectRgb(k_effect, out.tubes[1].color);
    EXPECT_EQ(out.tubes[1].color.a, render::k_trajectory_tube_alpha);
    expectRgb(sceneAgentColors(scene, k_palette, 2, 1).effect, out.tubes[2].color);
    EXPECT_EQ(out.tubes[2].color.a, render::k_trajectory_tube_alpha);
    expectRgb(sceneAgentColors(scene, k_palette, 3, 2).effect, out.tubes[3].color);
    EXPECT_EQ(out.tubes[3].color.a, render::k_trajectory_tube_alpha);
}

TEST(AssembleOverlaysTest, AgentBeamsCarryTheirWristAgentAndTurretBeamsNone) {
    WorldOverlayParts const parts = sampleParts();
    FrameScene const scene = egoColorScene();
    PreviewOverlays const out = assembleOverlays(framePart(), &parts, scene, k_palette, false);
    ASSERT_EQ(out.agent_beams.size(), 1u);
    EXPECT_EQ(out.agent_beams[0].wrist_agent, std::optional<std::uint64_t>{2u});
    expectNear(parts.agent_beams[0].start_mm, out.agent_beams[0].start_mm);
    expectNear(parts.agent_beams[0].end_mm, out.agent_beams[0].end_mm);
    expectRgb(sceneAgentColors(scene, k_palette, 2, 1).player, out.agent_beams[0].color);
    EXPECT_EQ(out.agent_beams[0].color.a, 1.0f);

    ASSERT_EQ(out.turret_beams.size(), 1u);
    EXPECT_FALSE(out.turret_beams[0].wrist_agent.has_value());
    expectNear(parts.turret_beams[0].end_mm, out.turret_beams[0].end_mm);
    RenderColor const turret = markerBeamColor(7, 2, scene, k_palette);
    expectRgb(turret, out.turret_beams[0].color);
    EXPECT_EQ(out.turret_beams[0].color.a, turret.a);
}

TEST(AssembleOverlaysTest, AnOwnerNotInTheSceneTakesItsTeamsPaletteTriple) {
    WorldOverlayParts const parts = sampleParts();
    PreviewOverlays const out =
        assembleOverlays(framePart(), &parts, egoColorScene(), k_palette, false);
    ASSERT_EQ(out.turret_beams.size(), 1u);
    expectRgb(renderColorOf(paletteTeam(k_palette, 2).player), out.turret_beams[0].color);
}

TEST(AssembleOverlaysTest, APaletteChangeRecoloursTheSameGeometry) {
    WorldOverlayParts const parts = sampleParts();
    ColorPalette const other = otherPalette();
    ASSERT_NE(paletteTeam(other, 2).player, paletteTeam(k_palette, 2).player);
    PreviewOverlays const a =
        assembleOverlays(framePart(), &parts, egoColorScene(), k_palette, false);
    PreviewOverlays const b = assembleOverlays(framePart(), &parts, egoColorScene(), other, false);
    ASSERT_EQ(a.turret_beams.size(), b.turret_beams.size());
    ASSERT_EQ(a.tubes.size(), b.tubes.size());
    expectNear(a.turret_beams[0].end_mm, b.turret_beams[0].end_mm);
    for (std::size_t i = 0; i < a.tubes.size(); ++i) {
        expectSameCentres(a.tubes[i].centers_mm, b.tubes[i].centers_mm);
    }
    expectRgb(markerBeamColor(7, 2, egoColorScene(), other), b.turret_beams[0].color);
    expectRgb(sceneAgentColors(egoColorScene(), other, 3, 2).effect, b.tubes[3].color);
    EXPECT_FALSE(a.turret_beams[0].color.r == b.turret_beams[0].color.r &&
                 a.turret_beams[0].color.g == b.turret_beams[0].color.g &&
                 a.turret_beams[0].color.b == b.turret_beams[0].color.b);
}

// Beams told apart by their start x: agents 2 and 3 (x 2, 3) and, of owner 2, the turrets 71 and 72
// (x 71, 72).
WorldOverlayParts beamParts() {
    WorldOverlayParts parts;
    for (std::uint64_t const owner : {2, 3}) {
        parts.agent_beams.push_back(OverlayBeamGeometry{Vec3d{static_cast<double>(owner), 0, 0},
                                                        Vec3d{0, 0, 500}, owner, 2});
    }
    for (std::uint64_t const turret : {71, 72}) {
        OverlayBeamGeometry beam{Vec3d{static_cast<double>(turret), 0, 0}, Vec3d{0, 0, 500}, 2, 2};
        beam.deployable_id = turret;
        parts.turret_beams.push_back(beam);
    }
    return parts;
}

std::vector<double> startXs(std::vector<MarkerBeam> const& beams) {
    std::vector<double> xs;
    for (MarkerBeam const& b : beams) xs.push_back(b.start_mm.x);
    return xs;
}

// A scene that draws the agents `agents` and marker turrets with the ids `deployables`.
FrameScene drawing(std::vector<std::uint64_t> const& agents,
                   std::vector<std::uint64_t> const& deployables) {
    FrameScene scene = egoColorScene();
    for (std::uint64_t const id : agents) {
        RenderAgent agent;
        agent.state = agentAt(id, 0);
        scene.agents.push_back(agent);
    }
    for (std::uint64_t const id : deployables) {
        DeployableState turret = markerTurret(1, 2, 2, 0, 0);
        turret.spawn.id = id;
        scene.deployables.push_back(turret);
    }
    return scene;
}

TEST(AssembleOverlaysTest, ForAWatcherAnUndrawnAgentsBeamIsLeftOutAndItsDrawnTurretsStay) {
    WorldOverlayParts const parts = beamParts();
    PreviewOverlays const out =
        assembleOverlays(PreviewOverlays{}, &parts, drawing({3}, {71, 72}), k_palette, true);
    EXPECT_EQ(startXs(out.agent_beams), (std::vector<double>{3}));
    EXPECT_EQ(startXs(out.turret_beams), (std::vector<double>{71, 72}));
}

TEST(AssembleOverlaysTest, ForAWatcherOfOneOwnersTurretsOnlyTheUndrawnOnesBeamIsLeftOut) {
    WorldOverlayParts const parts = beamParts();
    PreviewOverlays const out =
        assembleOverlays(PreviewOverlays{}, &parts, drawing({2, 3}, {72}), k_palette, true);
    EXPECT_EQ(startXs(out.turret_beams), (std::vector<double>{72}));
    EXPECT_EQ(startXs(out.agent_beams), (std::vector<double>{2, 3}));
}

TEST(AssembleOverlaysTest, ForAWatcherTheFramePartsOwnBeamsAreNeverLeftOut) {
    PreviewOverlays frame_part = framePart();
    frame_part.agent_beams = {MarkerBeam{Vec3d{900, 0, 0}, Vec3d{0, 0, 500}, k_player, 2}};
    frame_part.turret_beams = {MarkerBeam{Vec3d{901, 0, 0}, Vec3d{0, 0, 500}, k_player, {}}};
    WorldOverlayParts const parts = beamParts();
    PreviewOverlays const out =
        assembleOverlays(frame_part, &parts, drawing({}, {}), k_palette, true);
    EXPECT_TRUE(out.beam.has_value());
    EXPECT_EQ(startXs(out.agent_beams), (std::vector<double>{900}));
    EXPECT_EQ(startXs(out.turret_beams), (std::vector<double>{901}));
}

// Agent 2 and turret 71 are not drawn: gone from the world since the parts were built, so in no
// list of the scene, or withheld from the frame.
TEST(AssembleOverlaysTest, ForAWatcherAWithheldOwnersBeamIsLeftOutLikeAGoneOnes) {
    WorldOverlayParts const parts = beamParts();
    FrameScene const gone = drawing({3}, {72});
    FrameScene withheld = gone;
    withheld.withheld_agents = {agentAt(2, 0)};
    withheld.withheld_deployables = {71};
    for (FrameScene const& scene : {gone, withheld}) {
        PreviewOverlays const watched =
            assembleOverlays(PreviewOverlays{}, &parts, scene, k_palette, true);
        EXPECT_EQ(startXs(watched.agent_beams), (std::vector<double>{3}));
        EXPECT_EQ(startXs(watched.turret_beams), (std::vector<double>{72}));
        PreviewOverlays const played =
            assembleOverlays(PreviewOverlays{}, &parts, scene, k_palette, false);
        EXPECT_EQ(startXs(played.agent_beams), (std::vector<double>{2, 3}));
        EXPECT_EQ(startXs(played.turret_beams), (std::vector<double>{71, 72}));
    }
}

// Ids are matched per kind: an agent beam only against agents, a turret beam only against
// deployables.
TEST(AssembleOverlaysTest, OnlyAWatchersBeamsDependOnWhatTheSceneDraws) {
    WorldOverlayParts const parts = beamParts();
    for (FrameScene const& scene : {drawing({}, {}), drawing({99}, {98}), drawing({71}, {2, 3})}) {
        PreviewOverlays const out = assembleOverlays(framePart(), &parts, scene, k_palette, false);
        EXPECT_EQ(startXs(out.agent_beams), (std::vector<double>{2, 3}));
        EXPECT_EQ(startXs(out.turret_beams), (std::vector<double>{71, 72}));
        PreviewOverlays const watched =
            assembleOverlays(framePart(), &parts, scene, k_palette, true);
        EXPECT_TRUE(watched.agent_beams.empty());
        EXPECT_TRUE(watched.turret_beams.empty());
    }
}

// --- markerBeamColor ---

TEST(MarkerBeamColorTest, TheIdFormEqualsTheDeployableForm) {
    FrameScene const scene = egoColorScene();
    for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        DeployableState const turret = markerTurret(1, team, 7, 0, 0);
        RenderColor const a = markerBeamColor(turret, scene, k_palette);
        RenderColor const b = markerBeamColor(7, team, scene, k_palette);
        expectRgb(a, b);
        EXPECT_EQ(a.a, b.a);
        EXPECT_EQ(b.a, 1.0f);
    }
}

// Smoke: the parts of a world, assembled with the frame's own beam, give buildPreviewOverlays'
// tracked tubes and beams.
TEST(AssembleOverlaysTest, PartsOfAWorldAssembleToBuildPreviewOverlaysWorldOverlays) {
    World const w;
    TeamKnowledge const knowledge = tracking(w.world.tick, {1, 3});
    WorldOverlayParts const parts = buildWorldOverlayParts(w.inputs(&knowledge));
    PreviewOverlays const preview =
        buildPreviewOverlays(w.previewInputs(&knowledge), egoColorScene(), k_palette);
    PreviewOverlays const out =
        assembleOverlays(PreviewOverlays{}, &parts, egoColorScene(), k_palette, false);
    ASSERT_EQ(out.tubes.size(), preview.tubes.size());
    for (std::size_t i = 0; i < out.tubes.size(); ++i) {
        expectRgb(preview.tubes[i].color, out.tubes[i].color);
        EXPECT_EQ(preview.tubes[i].color.a, out.tubes[i].color.a);
    }
    ASSERT_EQ(out.turret_beams.size(), preview.turret_beams.size());
    for (std::size_t i = 0; i < out.turret_beams.size(); ++i) {
        expectRgb(preview.turret_beams[i].color, out.turret_beams[i].color);
    }
    ASSERT_EQ(out.agent_beams.size(), preview.agent_beams.size());
    expectRgb(preview.agent_beams[0].color, out.agent_beams[0].color);
    EXPECT_EQ(preview.agent_beams[0].wrist_agent, out.agent_beams[0].wrist_agent);
}

// --- agent beam starts in a clamped world ---

// An agent in the clamp plane aiming at a point in the plane behind it at about 80 deg: the
// parts' beam start follows `buildPreviewOverlays`, the wrist of `weaponAimOf(agent, plane)`.
TEST(BuildWorldOverlayPartsTest, AClampedAgentBeamStartsAtTheWristOfTheClampedAim) {
    Slice const plane{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    World w;
    PlayerState& agent = w.world.agents[2];
    agent.live.look.aim_target =
        Vec3Point<ExactLength>{agent.live.body.position.x - 1000 * mm, agent.live.body.position.y,
                               agent.live.body.position.z + 7000 * mm};
    auto wrist = [&](std::optional<Slice> const& clamp) {
        Vec3<Length> const p = wristLaserPoint(agent, weaponAimOf(agent, clamp), w.world.tick);
        return Vec3d{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                     p.z.numerical_value_in(mm)};
    };
    Vec3d const clamped = wrist(plane);
    Vec3d const free = wrist(std::nullopt);
    ASSERT_GT(std::hypot(clamped.x - free.x, clamped.y - free.y, clamped.z - free.z), 1.0);

    WorldOverlayInputs in = w.inputs();
    in.constraint = clampedTo(plane);
    WorldOverlayParts const parts = buildWorldOverlayParts(in);
    ASSERT_EQ(parts.agent_beams.size(), 1u);
    expectNear(clamped, parts.agent_beams[0].start_mm);

    WorldOverlayParts const free_parts = buildWorldOverlayParts(w.inputs());
    ASSERT_EQ(free_parts.agent_beams.size(), 1u);
    expectNear(free, free_parts.agent_beams[0].start_mm);
}

}  // namespace
}  // namespace unbound::app
