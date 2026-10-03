#include "src/unbound/render/entity_effects.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/visuals.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"

namespace unbound::render {
namespace {

constexpr double k_tol_mm = 1e-6;
constexpr std::int64_t k_pose_ns = 3'456'789'012;

// A body at (x, y) with its laser on, holding its default first weapon.
PlayerState laserAgent(std::uint64_t id, std::int64_t x_mm, std::int64_t y_mm) {
    PlayerState state;
    state.agent_id = id;
    state.suit_type = suit::SuitType::k_medium;
    state.loadout.weapons = defaultLoadout(state.suit_type).weapons;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.slots.previous = state.slots.current;
    state.look.laser_on = true;
    state.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, 0 * mm};
    state.body.prev_position = state.body.position;
    return state;
}

RenderAgent renderAgent(PlayerState const& state) {
    RenderAgent agent;
    agent.state = state;
    return agent;
}

// The ego (id 1, with a body) and two remote agents (ids 2 and 3).
FrameScene laserScene() {
    FrameScene scene;
    scene.pose_ns = k_pose_ns;
    scene.ego_has_body = true;
    scene.ego = laserAgent(1, 0, 0);
    scene.agents = {renderAgent(laserAgent(2, 4000, 1000)),
                    renderAgent(laserAgent(3, -3000, 2500))};
    return scene;
}

MarkerBeam fallbackBeam(std::optional<std::uint64_t> wrist_agent) {
    return MarkerBeam{.start_mm = {11.0, 22.0, 33.0},
                      .end_mm = {9000.0, -8000.0, 700.0},
                      .color = {0.25f, 0.5f, 0.75f, 1.0f},
                      .wrist_agent = wrist_agent};
}

// An ego aim that differs from weaponAimOf(ego), so the test sees which one is used.
WeaponAim egoAim(PlayerState const& ego) {
    Vec3<double> const view = aimDirFromYawPitch(1.1, 0.2);
    return weaponAim(ego, eyePoint(ego) + view * (10'000.0 * mm), view);
}

void expectStartAt(Vec3<Length> const& want, MarkerBeam const& beam) {
    EXPECT_NEAR(want.x.numerical_value_in(mm), beam.start_mm.x, k_tol_mm);
    EXPECT_NEAR(want.y.numerical_value_in(mm), beam.start_mm.y, k_tol_mm);
    EXPECT_NEAR(want.z.numerical_value_in(mm), beam.start_mm.z, k_tol_mm);
}

void expectSameStart(MarkerBeam const& want, MarkerBeam const& got) {
    EXPECT_EQ(want.start_mm.x, got.start_mm.x);
    EXPECT_EQ(want.start_mm.y, got.start_mm.y);
    EXPECT_EQ(want.start_mm.z, got.start_mm.z);
}

void expectEndAndColorKept(MarkerBeam const& want, MarkerBeam const& got) {
    EXPECT_EQ(want.end_mm.x, got.end_mm.x);
    EXPECT_EQ(want.end_mm.y, got.end_mm.y);
    EXPECT_EQ(want.end_mm.z, got.end_mm.z);
    EXPECT_EQ(want.color.r, got.color.r);
    EXPECT_EQ(want.color.g, got.color.g);
    EXPECT_EQ(want.color.b, got.color.b);
    EXPECT_EQ(want.color.a, got.color.a);
    EXPECT_EQ(want.wrist_agent, got.wrist_agent);
}

TEST(WristAnchoredBeamTest, ABeamNamingNoAgentIsUnchanged) {
    FrameScene const scene = laserScene();
    MarkerBeam const beam = fallbackBeam(std::nullopt);
    MarkerBeam const out = wristAnchoredBeam(beam, scene, egoAim(scene.ego), BodyMotionHold{});
    expectSameStart(beam, out);
    expectEndAndColorKept(beam, out);
}

TEST(WristAnchoredBeamTest, TheEgosBeamStartsAtItsWristPointWithTheDrawnAimAtThePoseTime) {
    FrameScene const scene = laserScene();
    WeaponAim const aim = egoAim(scene.ego);
    MarkerBeam const beam = fallbackBeam(scene.ego.agent_id);
    MarkerBeam const out = wristAnchoredBeam(beam, scene, aim, BodyMotionHold{});
    expectStartAt(wristLaserPoint(scene.ego, aim, tickFromNanos(k_pose_ns)), out);
    expectEndAndColorKept(beam, out);
}

TEST(WristAnchoredBeamTest, ARemoteAgentsBeamStartsAtItsWristPointWithItsOwnAim) {
    FrameScene const scene = laserScene();
    for (RenderAgent const& agent : scene.agents) {
        MarkerBeam const beam = fallbackBeam(agent.state.agent_id);
        MarkerBeam const out = wristAnchoredBeam(beam, scene, egoAim(scene.ego), BodyMotionHold{});
        SCOPED_TRACE(agent.state.agent_id);
        expectStartAt(
            wristLaserPoint(agent.state, weaponAimOf(agent.state), tickFromNanos(k_pose_ns)), out);
        expectEndAndColorKept(beam, out);
    }
}

// PLAN-body-motion: the beam starts on the wrist of the body as drawn, moved by the motion `hold`
// has for the named agent (ego and remote alike), and not moved when the hold has no entry.
TEST(WristAnchoredBeamTest, TheStartFollowsTheNamedAgentsHeldMotion) {
    FrameScene const scene = laserScene();
    WeaponAim const ego_aim = egoAim(scene.ego);
    BodyMotion const moved{.root_pitch = 0.2,
                           .root_roll = 0.1,
                           .torso_pitch = 0.3,
                           .head_pitch = 0.1,
                           .drop = 50.0 * mm};
    BodyMotionHold hold;
    hold[scene.ego.agent_id] = BodyMotionHoldEntry{.motion = moved};
    for (RenderAgent const& agent : scene.agents) {
        hold[agent.state.agent_id] = BodyMotionHoldEntry{.motion = moved};
    }
    TickPoint const tick = tickFromNanos(k_pose_ns);

    MarkerBeam const ego_out =
        wristAnchoredBeam(fallbackBeam(scene.ego.agent_id), scene, ego_aim, hold);
    expectStartAt(wristLaserPoint(scene.ego, ego_aim, tick, moved), ego_out);
    Vec3<Length> const upright = wristLaserPoint(scene.ego, ego_aim, tick);
    EXPECT_GT(magnitude(Vec3<Length>{ego_out.start_mm.x * mm, ego_out.start_mm.y * mm,
                                     ego_out.start_mm.z * mm} -
                        upright),
              1.0 * mm);
    for (RenderAgent const& agent : scene.agents) {
        SCOPED_TRACE(agent.state.agent_id);
        MarkerBeam const out =
            wristAnchoredBeam(fallbackBeam(agent.state.agent_id), scene, ego_aim, hold);
        expectStartAt(wristLaserPoint(agent.state, weaponAimOf(agent.state), tick, moved), out);
    }
}

TEST(WristAnchoredBeamTest, TheFirstAgentEntryWithTheIdWins) {
    FrameScene scene = laserScene();
    PlayerState duplicate = laserAgent(2, -6000, -6000);
    scene.agents.push_back(renderAgent(duplicate));
    MarkerBeam const out =
        wristAnchoredBeam(fallbackBeam(2), scene, egoAim(scene.ego), BodyMotionHold{});
    PlayerState const& first = scene.agents[0].state;
    expectStartAt(wristLaserPoint(first, weaponAimOf(first), tickFromNanos(k_pose_ns)), out);
}

TEST(WristAnchoredBeamTest, ABodilessEgosIdResolvesThroughTheAgentsOrFallsBack) {
    FrameScene scene = laserScene();
    scene.ego_has_body = false;
    MarkerBeam const beam = fallbackBeam(scene.ego.agent_id);
    MarkerBeam const out = wristAnchoredBeam(beam, scene, egoAim(scene.ego), BodyMotionHold{});
    expectSameStart(beam, out);
    expectEndAndColorKept(beam, out);

    PlayerState const listed = laserAgent(scene.ego.agent_id, 1500, -2000);
    scene.agents.push_back(renderAgent(listed));
    MarkerBeam const via_agents =
        wristAnchoredBeam(beam, scene, egoAim(scene.ego), BodyMotionHold{});
    expectStartAt(wristLaserPoint(listed, weaponAimOf(listed), tickFromNanos(k_pose_ns)),
                  via_agents);
    expectEndAndColorKept(beam, via_agents);
}

// With a body, the ego's id resolves to the ego even when an agents entry carries it too.
TEST(WristAnchoredBeamTest, ABodiedEgosIdResolvesToTheEgoEvenWhenAnAgentSharesIt) {
    FrameScene scene = laserScene();
    ASSERT_TRUE(scene.ego_has_body);
    PlayerState const listed = laserAgent(scene.ego.agent_id, 1500, -2000);
    scene.agents.insert(scene.agents.begin(), renderAgent(listed));
    WeaponAim const aim = egoAim(scene.ego);
    MarkerBeam const beam = fallbackBeam(scene.ego.agent_id);
    MarkerBeam const out = wristAnchoredBeam(beam, scene, aim, BodyMotionHold{});
    expectStartAt(wristLaserPoint(scene.ego, aim, tickFromNanos(k_pose_ns)), out);
    expectEndAndColorKept(beam, out);
}

TEST(WristAnchoredBeamTest, AnIdMatchingNoDrawnAgentKeepsTheFallbackStart) {
    FrameScene const scene = laserScene();
    MarkerBeam const beam = fallbackBeam(99);
    MarkerBeam const out = wristAnchoredBeam(beam, scene, egoAim(scene.ego), BodyMotionHold{});
    expectSameStart(beam, out);
    expectEndAndColorKept(beam, out);
}

// markerBeamStartOffsetMm: a beam along +x from `start`, `length` long, `wrist_agent` as given.
MarkerBeam straightBeam(double length, std::optional<std::uint64_t> wrist_agent) {
    return MarkerBeam{.start_mm = {100.0, 200.0, 300.0},
                      .end_mm = {100.0 + length, 200.0, 300.0},
                      .color = {1.0f, 0.0f, 0.0f, 1.0f},
                      .wrist_agent = wrist_agent};
}

// A camera `d` mm from the beam's start, behind it (off the beam's line).
render3d::Vec3 cameraAt(MarkerBeam const& beam, double d) {
    return render3d::Vec3{beam.start_mm.x, beam.start_mm.y - d, beam.start_mm.z};
}

constexpr double k_min_mm = k_grapple_line_min_camera_distance_mm;

TEST(MarkerBeamStartOffsetTest, AWristBeamStartsAtItsStartAtAnyCameraDistance) {
    MarkerBeam const beam = straightBeam(50'000.0, 7);
    for (double const d : {0.0, 1.0, k_min_mm / 2.0, k_min_mm, 10.0 * k_min_mm}) {
        EXPECT_EQ(0.0, markerBeamStartOffsetMm(beam, cameraAt(beam, d))) << d;
    }
}

TEST(MarkerBeamStartOffsetTest, ALongTurretBeamNearTheCameraStartsTheMinimumDistanceAlong) {
    MarkerBeam const beam = straightBeam(10.0 * k_min_mm, std::nullopt);
    for (double const d : {0.0, 1.0, k_min_mm / 2.0, k_min_mm - 1.0}) {
        EXPECT_NEAR(k_min_mm, markerBeamStartOffsetMm(beam, cameraAt(beam, d)), k_tol_mm) << d;
    }
}

TEST(MarkerBeamStartOffsetTest, AShortTurretBeamNearTheCameraStartsHalfwayAlong) {
    double const length = k_min_mm;  // shorter than twice the minimum distance
    MarkerBeam const beam = straightBeam(length, std::nullopt);
    EXPECT_NEAR(length / 2.0, markerBeamStartOffsetMm(beam, cameraAt(beam, 10.0)), k_tol_mm);
}

TEST(MarkerBeamStartOffsetTest, ATurretBeamFarFromTheCameraIsNotPushedOut) {
    MarkerBeam const beam = straightBeam(10.0 * k_min_mm, std::nullopt);
    EXPECT_EQ(0.0, markerBeamStartOffsetMm(beam, cameraAt(beam, 5.0 * k_min_mm)));
}

TEST(MarkerBeamStartOffsetTest, AStartExactlyAtTheMinimumDistanceIsNotPushedOut) {
    MarkerBeam const beam = straightBeam(10.0 * k_min_mm, std::nullopt);
    EXPECT_EQ(0.0, markerBeamStartOffsetMm(beam, cameraAt(beam, k_min_mm)));
}

TEST(MarkerBeamStartOffsetTest, AZeroLengthBeamGivesZero) {
    MarkerBeam const beam = straightBeam(0.0, std::nullopt);
    EXPECT_EQ(0.0, markerBeamStartOffsetMm(beam, cameraAt(beam, 0.0)));
    EXPECT_EQ(0.0, markerBeamStartOffsetMm(beam, cameraAt(beam, 10.0)));
}

// Smoke: the ego's wrist beam in a first-person camera (at its eye) starts on its wrist box.
TEST(MarkerBeamStartOffsetTest, TheEgosWristBeamInFirstPersonStartsAtItsWristPoint) {
    FrameScene const scene = laserScene();
    WeaponAim const aim = egoAim(scene.ego);
    MarkerBeam const out =
        wristAnchoredBeam(fallbackBeam(scene.ego.agent_id), scene, aim, BodyMotionHold{});
    Vec3<Length> const eye = eyePoint(scene.ego);
    render3d::Vec3 const camera{eye.x.numerical_value_in(mm), eye.y.numerical_value_in(mm),
                                eye.z.numerical_value_in(mm)};
    EXPECT_EQ(0.0, markerBeamStartOffsetMm(out, camera));
    expectStartAt(wristLaserPoint(scene.ego, aim, tickFromNanos(k_pose_ns)), out);
}

// --- deployableShieldShellBox (PLAN-marker-compact) ---

DeployableState shellDeployable(DeployableKind kind) {
    DeployableState d;
    d.kind = kind;
    d.center = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 890 * mm};
    d.half_extents = kind == DeployableKind::k_box ? Vec3<ExactLength>{400 * mm, 250 * mm, 600 * mm}
                                                   : deployableHalfExtents(kind);
    d.yaw = 12'345;
    return d;
}

double mmOf(ExactLength v) { return Length{v}.numerical_value_in(mm); }

double emitterRadiusMm() { return k_marker_emitter_radius_mm.numerical_value_in(mm); }

// Strictly inside the unrotated shell box, in its own (right, forward, up) frame.
void expectStrictlyInside(ShieldShellBox const& shell, render3d::Vec3 p) {
    EXPECT_LT(std::abs(p.x - shell.center_mm.x), shell.half_extents_mm.x) << p.x;
    EXPECT_LT(std::abs(p.y - shell.center_mm.y), shell.half_extents_mm.y) << p.y;
    EXPECT_LT(std::abs(p.z - shell.center_mm.z), shell.half_extents_mm.z) << p.z;
}

void expectSolidCornersInside(DeployableState const& d, ShieldShellBox const& shell) {
    for (int sx : {-1, 1}) {
        for (int sy : {-1, 1}) {
            for (int sz : {-1, 1}) {
                expectStrictlyInside(shell, {mmOf(d.center.x) + sx * mmOf(d.half_extents.x),
                                             mmOf(d.center.y) + sy * mmOf(d.half_extents.y),
                                             mmOf(d.center.z) + sz * mmOf(d.half_extents.z)});
            }
        }
    }
}

// Box and mine: centred on the deployable, the same inflate on every axis.
TEST(DeployableShieldShellBoxTest, BoxAndMineShellsAreCentredAndUniformlyInflated) {
    for (DeployableKind kind : {DeployableKind::k_box, DeployableKind::k_mine}) {
        DeployableState const d = shellDeployable(kind);
        ShieldShellBox const shell = deployableShieldShellBox(d);
        EXPECT_NEAR(mmOf(d.center.x), shell.center_mm.x, k_tol_mm);
        EXPECT_NEAR(mmOf(d.center.y), shell.center_mm.y, k_tol_mm);
        EXPECT_NEAR(mmOf(d.center.z), shell.center_mm.z, k_tol_mm);
        double const ix = shell.half_extents_mm.x - mmOf(d.half_extents.x);
        EXPECT_GT(ix, 0.0);
        EXPECT_NEAR(ix, shell.half_extents_mm.y - mmOf(d.half_extents.y), k_tol_mm);
        EXPECT_NEAR(ix, shell.half_extents_mm.z - mmOf(d.half_extents.z), k_tol_mm);
        expectSolidCornersInside(d, shell);
    }
}

TEST(DeployableShieldShellBoxTest, MarkerShellEnclosesTheSolidsEightCorners) {
    DeployableState const d = shellDeployable(DeployableKind::k_marker_turret);
    expectSolidCornersInside(d, deployableShieldShellBox(d));
}

TEST(DeployableShieldShellBoxTest, MarkerShellEnclosesTheWholeEmitterBall) {
    DeployableState const d = shellDeployable(DeployableKind::k_marker_turret);
    ShieldShellBox const shell = deployableShieldShellBox(d);
    Vec3<Length> const e = markerEmitterPoint(d);
    render3d::Vec3 const c{e.x.numerical_value_in(mm), e.y.numerical_value_in(mm),
                           e.z.numerical_value_in(mm)};
    double const r = emitterRadiusMm();
    expectStrictlyInside(shell, {c.x, c.y, c.z + r});
    expectStrictlyInside(shell, {c.x, c.y, c.z - r});
    expectStrictlyInside(shell, {c.x + r, c.y, c.z});
    expectStrictlyInside(shell, {c.x - r, c.y, c.z});
    expectStrictlyInside(shell, {c.x, c.y + r, c.z});
    expectStrictlyInside(shell, {c.x, c.y - r, c.z});
}

// The marker's shell grows upward only: its bottom is where the box/mine rule would put it.
TEST(DeployableShieldShellBoxTest, MarkerShellBottomEqualsTheNonMarkerRulesBottom) {
    DeployableState const marker = shellDeployable(DeployableKind::k_marker_turret);
    DeployableState as_box = marker;
    as_box.kind = DeployableKind::k_box;
    ShieldShellBox const m = deployableShieldShellBox(marker);
    ShieldShellBox const b = deployableShieldShellBox(as_box);
    EXPECT_NEAR(b.center_mm.z - b.half_extents_mm.z, m.center_mm.z - m.half_extents_mm.z, k_tol_mm);
    EXPECT_NEAR(b.center_mm.x, m.center_mm.x, k_tol_mm);
    EXPECT_NEAR(b.center_mm.y, m.center_mm.y, k_tol_mm);
    EXPECT_NEAR(b.half_extents_mm.x, m.half_extents_mm.x, k_tol_mm);
    EXPECT_NEAR(b.half_extents_mm.y, m.half_extents_mm.y, k_tol_mm);
    EXPECT_GT(m.center_mm.z + m.half_extents_mm.z, b.center_mm.z + b.half_extents_mm.z);
}

// \detail: the centre only moves along world up, so yaw does not change it.
TEST(DeployableShieldShellBoxTest, YawDoesNotChangeTheShell) {
    for (DeployableKind kind :
         {DeployableKind::k_box, DeployableKind::k_mine, DeployableKind::k_marker_turret}) {
        DeployableState a = shellDeployable(kind);
        DeployableState b = a;
        a.yaw = 0;
        b.yaw = 40'000;
        ShieldShellBox const sa = deployableShieldShellBox(a);
        ShieldShellBox const sb = deployableShieldShellBox(b);
        EXPECT_EQ(sa.center_mm.x, sb.center_mm.x);
        EXPECT_EQ(sa.center_mm.y, sb.center_mm.y);
        EXPECT_EQ(sa.center_mm.z, sb.center_mm.z);
        EXPECT_EQ(sa.half_extents_mm.x, sb.half_extents_mm.x);
        EXPECT_EQ(sa.half_extents_mm.y, sb.half_extents_mm.y);
        EXPECT_EQ(sa.half_extents_mm.z, sb.half_extents_mm.z);
    }
}

// --- thrusterDemand (PLAN-ski-board-visuals) ---------------------------------

void expectDirNear(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_NEAR(a.x, b.x, 1e-12);
    EXPECT_NEAR(a.y, b.y, 1e-12);
    EXPECT_NEAR(a.z, b.z, 1e-12);
}

Vec3<double> const k_level_board{0.0, 0.0, 1.0};

TEST(ThrusterDemandTest, JettingWithThrustExhaustsAgainstIt) {
    PlayerState state;
    state.body.jetting = true;
    PlayerDebugInfo debug;
    debug.thrust_accel = Vec3d{3000.0, 0.0, 4000.0};
    ThrusterDemand const d = thrusterDemand(state, debug, k_level_board);
    EXPECT_TRUE(d.lit);
    expectDirNear(d.exhaust, Vec3<double>{-0.6, 0.0, -0.8});
}

TEST(ThrusterDemandTest, JettingWithTinyThrustExhaustsStraightDown) {
    PlayerState state;
    state.body.jetting = true;
    PlayerDebugInfo debug;
    debug.thrust_accel = Vec3d{k_thruster_min_thrust_mm_per_s2 / 2.0, 0.0, 0.0};
    ThrusterDemand const d = thrusterDemand(state, debug, k_level_board);
    EXPECT_TRUE(d.lit);
    expectDirNear(d.exhaust, Vec3<double>{0.0, 0.0, -1.0});
}

TEST(ThrusterDemandTest, ALockAssistExhaustsTheBoardUpWithItsVerticalNegatedAwayFromTheFace) {
    // The face is on +y (outward normal -y); the board's up leans 45 degrees away from it.
    double const s2 = std::sqrt(0.5);
    Vec3<double> const board{0.0, -s2, s2};
    PlayerState state;
    state.body.ski_locked = true;
    state.body.ski_lock_assisting = true;
    state.body.ski_normal = Vec3<double>{0.0, -1.0, 0.0};
    ThrusterDemand const d = thrusterDemand(state, PlayerDebugInfo{}, board);
    EXPECT_TRUE(d.lit);
    expectDirNear(d.exhaust, Vec3<double>{board.x, board.y, -board.z});
    EXPECT_LT(d.exhaust.z, 0.0);
    EXPECT_GT(dot(d.exhaust, state.body.ski_normal), 0.0);
    EXPECT_TRUE(d.exact_only);
}

TEST(ThrusterDemandTest, AWorldUpBoardGivesAStraightDownExactOnlySteadyingExhaust) {
    // body_motion off: the renderer passes world up as the board's up.
    PlayerState state;
    state.body.ski_locked = true;
    state.body.ski_lock_assisting = true;
    ThrusterDemand const d = thrusterDemand(state, PlayerDebugInfo{}, k_level_board);
    EXPECT_TRUE(d.lit);
    EXPECT_TRUE(d.exact_only);
    expectDirNear(d.exhaust, Vec3<double>{0.0, 0.0, -1.0});
}

TEST(ThrusterDemandTest, JettingTakesPrecedenceOverTheAssist) {
    double const s2 = std::sqrt(0.5);
    PlayerState state;
    state.body.jetting = true;
    state.body.ski_lock_assisting = true;
    PlayerDebugInfo debug;
    debug.thrust_accel = Vec3d{0.0, 0.0, 5000.0};
    ThrusterDemand const d = thrusterDemand(state, debug, Vec3<double>{0.0, s2, s2});
    EXPECT_TRUE(d.lit);
    expectDirNear(d.exhaust, Vec3<double>{0.0, 0.0, -1.0});
    EXPECT_FALSE(d.exact_only);
}

TEST(ThrusterDemandTest, PlainJettingIsNotExactOnly) {
    PlayerState state;
    state.body.jetting = true;
    PlayerDebugInfo debug;
    debug.thrust_accel = Vec3d{0.0, 0.0, 5000.0};
    EXPECT_FALSE(thrusterDemand(state, debug, k_level_board).exact_only);
}

TEST(ThrusterDemandTest, NeitherJettingNorAssistingIsUnlit) {
    PlayerState state;
    state.body.ski_locked = true;
    PlayerDebugInfo debug;
    debug.thrust_accel = Vec3d{0.0, 0.0, 5000.0};
    ThrusterDemand const d = thrusterDemand(state, debug, Vec3<double>{0.0, 1.0, 0.0});
    EXPECT_FALSE(d.lit);
    EXPECT_FALSE(d.exact_only);
    expectDirNear(d.exhaust, Vec3<double>{0.0, 0.0, -1.0});
}

}  // namespace
}  // namespace unbound::render
