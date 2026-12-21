/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/entity_effects.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/buckler_pose.hpp"
#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/sidearm_hand.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_hover_fan.hpp"
#include "src/unbound/animation/thruster_slew.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/render/buckler_flash.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/hemisphere_mesh.hpp"
#include "src/unbound/render/jet_trail.hpp"
#include "src/unbound/render/mail_pattern.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/seat_carry.hpp"
#include "src/unbound/render/thruster_root.hpp"
#include "src/unbound/render/thruster_stalk.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "src/unbound/render/tube_skin.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/slot_path.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/forearm_mounts.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/thruster_slide.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/held_controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::render {
namespace {

constexpr double k_tol_mm = 1e-6;
constexpr std::int64_t k_pose_ns = 3'456'789'012;

// A body at (x, y) with its laser on, holding its default first weapon.
PlayerState laserAgent(std::uint64_t id, std::int64_t x_mm, std::int64_t y_mm) {
    PlayerState state;
    state.spawn.agent_id = id;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.spawn.loadout.weapons = defaultLoadout(state.spawn.suit_type).weapons;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.live.look.laser_on = true;
    state.live.look.laser_warmup_ns = k_laser_warmup_ns;
    state.live.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, 0 * mm};
    state.live.body.prev_position = state.live.body.position;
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
    MarkerBeam const beam = fallbackBeam(scene.ego.spawn.agent_id);
    MarkerBeam const out = wristAnchoredBeam(beam, scene, aim, BodyMotionHold{});
    expectStartAt(wristLaserPoint(scene.ego, aim, tickFromNanos(k_pose_ns)), out);
    expectEndAndColorKept(beam, out);
}

TEST(WristAnchoredBeamTest, ARemoteAgentsBeamStartsAtItsWristPointWithItsOwnAim) {
    FrameScene const scene = laserScene();
    for (RenderAgent const& agent : scene.agents) {
        MarkerBeam const beam = fallbackBeam(agent.state.spawn.agent_id);
        MarkerBeam const out = wristAnchoredBeam(beam, scene, egoAim(scene.ego), BodyMotionHold{});
        SCOPED_TRACE(agent.state.spawn.agent_id);
        expectStartAt(
            wristLaserPoint(agent.state, weaponAimOf(agent.state), tickFromNanos(k_pose_ns)), out);
        expectEndAndColorKept(beam, out);
    }
}

// The beam starts on the wrist of the body as drawn, moved by the motion `hold` has for the named
// agent (ego and remote alike), and not moved when the hold has no entry.
TEST(WristAnchoredBeamTest, TheStartFollowsTheNamedAgentsHeldMotion) {
    FrameScene const scene = laserScene();
    WeaponAim const ego_aim = egoAim(scene.ego);
    BodyMotion const moved{.root_pitch = 0.2,
                           .root_roll = 0.1,
                           .torso_pitch = 0.3,
                           .head_pitch = 0.1,
                           .drop = 50.0 * mm};
    BodyMotionHold hold;
    hold[scene.ego.spawn.agent_id] = BodyMotionHoldEntry{.motion = moved};
    for (RenderAgent const& agent : scene.agents) {
        hold[agent.state.spawn.agent_id] = BodyMotionHoldEntry{.motion = moved};
    }
    TickPoint const tick = tickFromNanos(k_pose_ns);

    MarkerBeam const ego_out =
        wristAnchoredBeam(fallbackBeam(scene.ego.spawn.agent_id), scene, ego_aim, hold);
    expectStartAt(wristLaserPoint(scene.ego, ego_aim, tick, moved), ego_out);
    Vec3<Length> const upright = wristLaserPoint(scene.ego, ego_aim, tick);
    EXPECT_GT(magnitude(Vec3<Length>{ego_out.start_mm.x * mm, ego_out.start_mm.y * mm,
                                     ego_out.start_mm.z * mm} -
                        upright),
              1.0 * mm);
    for (RenderAgent const& agent : scene.agents) {
        SCOPED_TRACE(agent.state.spawn.agent_id);
        MarkerBeam const out =
            wristAnchoredBeam(fallbackBeam(agent.state.spawn.agent_id), scene, ego_aim, hold);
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
    MarkerBeam const beam = fallbackBeam(scene.ego.spawn.agent_id);
    MarkerBeam const out = wristAnchoredBeam(beam, scene, egoAim(scene.ego), BodyMotionHold{});
    expectSameStart(beam, out);
    expectEndAndColorKept(beam, out);

    PlayerState const listed = laserAgent(scene.ego.spawn.agent_id, 1500, -2000);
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
    PlayerState const listed = laserAgent(scene.ego.spawn.agent_id, 1500, -2000);
    scene.agents.insert(scene.agents.begin(), renderAgent(listed));
    WeaponAim const aim = egoAim(scene.ego);
    MarkerBeam const beam = fallbackBeam(scene.ego.spawn.agent_id);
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
        wristAnchoredBeam(fallbackBeam(scene.ego.spawn.agent_id), scene, aim, BodyMotionHold{});
    Vec3<Length> const eye = eyePoint(scene.ego);
    render3d::Vec3 const camera{eye.x.numerical_value_in(mm), eye.y.numerical_value_in(mm),
                                eye.z.numerical_value_in(mm)};
    EXPECT_EQ(0.0, markerBeamStartOffsetMm(out, camera));
    expectStartAt(wristLaserPoint(scene.ego, aim, tickFromNanos(k_pose_ns)), out);
}

// --- grappleLauncherFront ---

PlayerState grappler(suit::SuitType suit) {
    PlayerState state;
    state.spawn.agent_id = 1;
    state.spawn.suit_type = suit;
    state.spawn.arm_weapon = weapon::WeaponType::k_grapple;
    state.live.arm.item = ArmItem::k_grapple;
    return state;
}

// Mid-charge: the launcher is between its hang and its held pose.
PlayerState chargingGrappler(suit::SuitType suit) {
    PlayerState state = grappler(suit);
    state.live.arm.charge_ns = 50'000'000 * ns;
    return state;
}

// The hook in flight: ready weight 1, the launcher in its held pose.
PlayerState flyingHookGrappler(suit::SuitType suit) {
    PlayerState state = grappler(suit);
    state.live.grapple.phase = GrapplePhase::k_flying;
    return state;
}

constexpr std::array<suit::SuitType, 3> k_grapple_suits{
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

void expectIsTheBoxFront(PlayerState const& state, WeaponAim const& aim, TickPoint now) {
    WeaponBoxPose const pose = armWeaponBoxPose(state, aim, now, BodyMotion{}, AgentPresentation{});
    Vec3<Length> const front = pose.center + pose.forward * pose.half_extents.z;
    render3d::Vec3 const got =
        grappleLauncherFront(state, AgentPresentation{}, aim, now, BodyMotion{});
    EXPECT_NEAR(got.x, front.x.numerical_value_in(mm), k_tol_mm);
    EXPECT_NEAR(got.y, front.y.numerical_value_in(mm), k_tol_mm);
    EXPECT_NEAR(got.z, front.z.numerical_value_in(mm), k_tol_mm);
}

TEST(GrappleLauncherFrontTest, IsTheDrawnBoxsFrontFaceCentreWhileCharging) {
    for (suit::SuitType const suit : k_grapple_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        PlayerState const state = chargingGrappler(suit);
        expectIsTheBoxFront(state, egoAim(state), tickFromNanos(k_pose_ns));
    }
}

TEST(GrappleLauncherFrontTest, IsTheDrawnBoxsFrontFaceCentreWhileTheHookFlies) {
    for (suit::SuitType const suit : k_grapple_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        PlayerState const state = flyingHookGrappler(suit);
        expectIsTheBoxFront(state, egoAim(state), tickFromNanos(k_pose_ns));
    }
}

TEST(GrappleLauncherFrontTest, LiesOnTheMuzzlePointWhileTheHookFlies) {
    for (suit::SuitType const suit : k_grapple_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        PlayerState const state = flyingHookGrappler(suit);
        WeaponAim const aim = egoAim(state);
        render3d::Vec3 const got = grappleLauncherFront(state, AgentPresentation{}, aim,
                                                        tickFromNanos(k_pose_ns), BodyMotion{});
        Vec3<Length> const muzzle = grappleMuzzlePoint(state, aim.frame);
        EXPECT_NEAR(got.x, muzzle.x.numerical_value_in(mm), 1.0);
        EXPECT_NEAR(got.y, muzzle.y.numerical_value_in(mm), 1.0);
        EXPECT_NEAR(got.z, muzzle.z.numerical_value_in(mm), 1.0);
    }
}

// --- grappleHookHead ---

PlayerState hookOutGrappler(GrapplePhase phase) {
    PlayerState state = grappler(suit::SuitType::k_medium);
    state.live.grapple.phase = phase;
    state.live.grapple.anchor = Vec3Point<ExactLength>{20'000 * mm, 3'000 * mm, 2'500 * mm};
    return state;
}

constexpr double k_hook_px_per_radian = 600.0;

double hookBodyRadiusMm() {
    return weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
}

std::optional<GrappleHookHead> hookHeadSeenFrom(PlayerState const& state,
                                                render3d::Vec3 const& camera) {
    return grappleHookHead(state, GameMap{}, AgentPresentation{}, egoAim(state),
                           tickFromNanos(k_pose_ns), BodyMotion{}, camera, k_hook_px_per_radian);
}

TEST(GrappleHookHeadTest, SitsOnTheAnchorWhileTheHookFliesOrHolds) {
    for (GrapplePhase const phase : {GrapplePhase::k_flying, GrapplePhase::k_attached}) {
        SCOPED_TRACE(static_cast<int>(phase));
        std::optional<GrappleHookHead> const head =
            hookHeadSeenFrom(hookOutGrappler(phase), render3d::Vec3{0.0, 0.0, 2'000.0});
        ASSERT_TRUE(head.has_value());
        EXPECT_NEAR(head->center_mm.x, 20'000.0, k_tol_mm);
        EXPECT_NEAR(head->center_mm.y, 3'000.0, k_tol_mm);
        EXPECT_NEAR(head->center_mm.z, 2'500.0, k_tol_mm);
    }
}

TEST(GrappleHookHeadTest, NoHeadWhileIdleOrRetracting) {
    render3d::Vec3 const camera{0.0, 0.0, 2'000.0};
    EXPECT_FALSE(hookHeadSeenFrom(hookOutGrappler(GrapplePhase::k_idle), camera).has_value());
    EXPECT_FALSE(hookHeadSeenFrom(hookOutGrappler(GrapplePhase::k_retracting), camera).has_value());
}

TEST(GrappleHookHeadTest, IsTheHookBodyUpCloseAndAFixedScreenWidthFarAway) {
    PlayerState const state = hookOutGrappler(GrapplePhase::k_flying);
    std::optional<GrappleHookHead> const near =
        hookHeadSeenFrom(state, render3d::Vec3{20'000.0, 3'000.0, 2'600.0});
    ASSERT_TRUE(near.has_value());
    EXPECT_NEAR(near->radius_mm, hookBodyRadiusMm(), k_tol_mm);

    double const far_distance_mm = 2'000'000.0;
    std::optional<GrappleHookHead> const far =
        hookHeadSeenFrom(state, render3d::Vec3{20'000.0, 3'000.0, 2'500.0 + far_distance_mm});
    ASSERT_TRUE(far.has_value());
    double const screen_radius_mm =
        far_distance_mm * (k_grapple_hook_target_px * 0.5) / k_hook_px_per_radian;
    ASSERT_GT(screen_radius_mm, hookBodyRadiusMm());
    EXPECT_NEAR(far->radius_mm, screen_radius_mm, 1e-6 * screen_radius_mm);
}

// --- deployableShieldShellBox ---

DeployableState shellDeployable(DeployableKind kind) {
    DeployableState d;
    d.spawn.kind = kind;
    d.live.center = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 890 * mm};
    d.spawn.half_extents = kind == DeployableKind::k_box
                               ? Vec3<ExactLength>{400 * mm, 250 * mm, 600 * mm}
                               : deployableHalfExtents(kind);
    d.spawn.yaw = 12'345;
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
                expectStrictlyInside(shell,
                                     {mmOf(d.live.center.x) + sx * mmOf(d.spawn.half_extents.x),
                                      mmOf(d.live.center.y) + sy * mmOf(d.spawn.half_extents.y),
                                      mmOf(d.live.center.z) + sz * mmOf(d.spawn.half_extents.z)});
            }
        }
    }
}

// Box and mine: centred on the deployable, the same inflate on every axis.
TEST(DeployableShieldShellBoxTest, BoxAndMineShellsAreCentredAndUniformlyInflated) {
    for (DeployableKind kind : {DeployableKind::k_box, DeployableKind::k_mine}) {
        DeployableState const d = shellDeployable(kind);
        ShieldShellBox const shell = deployableShieldShellBox(d);
        EXPECT_NEAR(mmOf(d.live.center.x), shell.center_mm.x, k_tol_mm);
        EXPECT_NEAR(mmOf(d.live.center.y), shell.center_mm.y, k_tol_mm);
        EXPECT_NEAR(mmOf(d.live.center.z), shell.center_mm.z, k_tol_mm);
        double const ix = shell.half_extents_mm.x - mmOf(d.spawn.half_extents.x);
        EXPECT_GT(ix, 0.0);
        EXPECT_NEAR(ix, shell.half_extents_mm.y - mmOf(d.spawn.half_extents.y), k_tol_mm);
        EXPECT_NEAR(ix, shell.half_extents_mm.z - mmOf(d.spawn.half_extents.z), k_tol_mm);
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
    as_box.spawn.kind = DeployableKind::k_box;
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
        a.spawn.yaw = 0;
        b.spawn.yaw = 40'000;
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

// --- thrusterDemand ---------------------------------

void expectDirNear(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_NEAR(a.x, b.x, 1e-12);
    EXPECT_NEAR(a.y, b.y, 1e-12);
    EXPECT_NEAR(a.z, b.z, 1e-12);
}

Vec3<double> const k_level_board{0.0, 0.0, 1.0};

// Unit directions (horizontal, straight up, straight down, vectored) and grid-stored ones a hair
// off unit length: the exhaust is -normalized(jet_thrust_dir), so always unit.
TEST(ThrusterDemandTest, JettingExhaustsAgainstEveryStoredDirection) {
    for (Vec3<double> const dir :
         {Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, -1.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0},
          Vec3<double>{0.0, 0.0, -1.0}, Vec3<double>{0.7071, 0.7071, 0.0},
          Vec3<double>{-0.5774, 0.5774, 0.5774}}) {
        PlayerState state;
        state.live.body.jetting = true;
        state.live.look.held.thrust_z = 1;
        state.live.body.jet_thrust_dir = dir;
        ThrusterDemand const d = thrusterDemand(state, AgentPresentation{}, k_level_board);
        EXPECT_TRUE(d.lit);
        expectDirNear(d.exhaust, normalized(dir) * -1.0);
        EXPECT_NEAR(
            d.exhaust.x * d.exhaust.x + d.exhaust.y * d.exhaust.y + d.exhaust.z * d.exhaust.z, 1.0,
            1e-12);
    }
}

TEST(ThrusterDemandTest, JettingWithZeroThrustDirectionExhaustsStraightDown) {
    PlayerState state;
    state.live.body.jetting = true;
    state.live.look.held.thrust_z = 1;
    ThrusterDemand const d = thrusterDemand(state, AgentPresentation{}, k_level_board);
    EXPECT_TRUE(d.lit);
    expectDirNear(d.exhaust, Vec3<double>{0.0, 0.0, -1.0});
}

TEST(ThrusterDemandTest, ALockAssistExhaustsTheBoardUpWithItsVerticalNegatedAwayFromTheFace) {
    // The face is on +y (outward normal -y); the board's up leans 45 degrees away from it.
    double const s2 = std::sqrt(0.5);
    Vec3<double> const board{0.0, -s2, s2};
    PlayerState state;
    state.live.body.ski_locked = true;
    AgentPresentation presentation;
    presentation.ski_lock_assisting = true;
    state.live.body.ski_normal = Vec3<double>{0.0, -1.0, 0.0};
    ThrusterDemand const d = thrusterDemand(state, presentation, board);
    EXPECT_TRUE(d.lit);
    expectDirNear(d.exhaust, Vec3<double>{board.x, board.y, -board.z});
    EXPECT_LT(d.exhaust.z, 0.0);
    EXPECT_GT(dot(d.exhaust, state.live.body.ski_normal), 0.0);
}

TEST(ThrusterDemandTest, AWorldUpBoardGivesAStraightDownSteadyingExhaust) {
    // body_motion off: the renderer passes world up as the board's up.
    PlayerState state;
    state.live.body.ski_locked = true;
    AgentPresentation presentation;
    presentation.ski_lock_assisting = true;
    ThrusterDemand const d = thrusterDemand(state, presentation, k_level_board);
    EXPECT_TRUE(d.lit);
    expectDirNear(d.exhaust, Vec3<double>{0.0, 0.0, -1.0});
}

TEST(ThrusterDemandTest, JettingTakesPrecedenceOverTheAssist) {
    double const s2 = std::sqrt(0.5);
    PlayerState state;
    state.live.body.jetting = true;
    state.live.look.held.thrust_z = 1;
    AgentPresentation presentation;
    presentation.ski_lock_assisting = true;
    state.live.body.jet_thrust_dir = Vec3<double>{0.0, 0.0, 1.0};
    ThrusterDemand const d = thrusterDemand(state, presentation, Vec3<double>{0.0, s2, s2});
    EXPECT_TRUE(d.lit);
    expectDirNear(d.exhaust, Vec3<double>{0.0, 0.0, -1.0});
}

TEST(ThrusterDemandTest, NeitherJettingNorAssistingIsUnlit) {
    PlayerState state;
    state.live.body.ski_locked = true;
    state.live.body.jet_thrust_dir = Vec3<double>{0.0, 0.0, 1.0};
    ThrusterDemand const d =
        thrusterDemand(state, AgentPresentation{}, Vec3<double>{0.0, 1.0, 0.0});
    EXPECT_FALSE(d.lit);
    expectDirNear(d.exhaust, Vec3<double>{0.0, 0.0, -1.0});
}

// --- thrusterPodPoses -------------------------------

constexpr std::array<suit::SuitType, 3> k_pod_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

Vec3<double> mmPoint(Vec3<Length> const& p) {
    return {p.x.numerical_value_in(mm), p.y.numerical_value_in(mm), p.z.numerical_value_in(mm)};
}

PlayerState podState(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -800 * mm, 450 * mm};
    state.live.body.prev_position = state.live.body.position;
    return state;
}

WeaponAim aimAt(double heading_deg, double pitch_deg) {
    double const k = std::numbers::pi / 180.0;
    return WeaponAim{aimDirFromYawPitch(heading_deg * k, pitch_deg * k), {}};
}

std::vector<BodyMotion> podMotions() {
    BodyMotion leaning;
    leaning.root_pitch = 0.2;
    leaning.root_roll = -0.15;
    leaning.torso_pitch = 0.3;
    BodyMotion striding = leaning;
    striding.right_foot = {.right = 30.0 * mm, .forward = 120.0 * mm, .lift = 40.0 * mm};
    striding.drop = 60.0 * mm;
    return {BodyMotion{}, leaning, striding};
}

// One pod demand: the state and its presentation.
struct PodDemand {
    PlayerState state;
    AgentPresentation presentation;
};

// Idle (no demand), jetting up and forward, and the ski-lock steadying assist.
std::vector<PodDemand> podDemands(suit::SuitType suit) {
    PlayerState const idle = podState(suit);
    PlayerState jetting = idle;
    jetting.live.body.jetting = true;
    jetting.live.look.held.thrust_z = 1;
    Vec3<double> const up_forward = normalized(Vec3<double>{0.0, 2000.0, 9000.0});
    auto grid = [](double v) { return std::round(v * 10000.0) / 10000.0; };
    jetting.live.body.jet_thrust_dir =
        Vec3<double>{grid(up_forward.x), grid(up_forward.y), grid(up_forward.z)};
    PlayerState steadying = idle;
    steadying.live.body.ski_locked = true;
    AgentPresentation assisting;
    assisting.ski_lock_assisting = true;
    return {{idle, AgentPresentation{}}, {jetting, AgentPresentation{}}, {steadying, assisting}};
}

// The pod's centre in the frame of the posed part it rides: k_backpack for a chest pod, the
// shin on its side for a shin pod.
Vec3<double> podInItsPart(PlayerState const& state, WeaponAim const& aim, BodyMotion const& motion,
                          ThrusterPodPose const& pod, ThrusterGeometry const& spec) {
    BodyPartPoses const parts = posedBodyPartPoses(state, aim, TickPoint{}, motion);
    Bone const bone = thrusterBone(spec);
    BodyPartKind const kind =
        bone == Bone::k_chest ? BodyPartKind::k_backpack : BodyPartKind::k_foot;
    BodySide const side = bone == Bone::k_left_foot ? BodySide::k_left : BodySide::k_right;
    for (std::size_t i = 0; i < parts.count; ++i) {
        BodyPartPose const& part = parts.parts[i];
        if (part.kind != kind || (bone != Bone::k_chest && part.side != side)) continue;
        Vec3<double> const d = pod.center_mm - mmPoint(part.frame_origin);
        return {dot(d, part.frame_right), dot(d, part.frame_forward), dot(d, part.frame_up)};
    }
    ADD_FAILURE() << "no part for bone " << static_cast<int>(bone);
    return {};
}

TEST(ThrusterPodPosesTest, CountIsTheSuitsPodCountAndTheRestIsValueInitialised) {
    for (suit::SuitType const suit : k_pod_suits) {
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        ThrusterPodPoses const poses =
            thrusterPodPoses(podState(suit), AgentPresentation{}, aimAt(0, 0), BodyMotion{}, table);
        EXPECT_EQ(poses.count, suitThrusters(suit).size());
        for (std::size_t i = poses.count; i < poses.pods.size(); ++i) {
            EXPECT_FALSE(poses.pods[i].firing);
            EXPECT_EQ(poses.pods[i].center_mm.x, 0.0);
            EXPECT_EQ(poses.pods[i].axis.z, 0.0);
        }
    }
}

// Criterion 2: every pod rides its part rigidly, whatever the aim, motion and demand.
TEST(ThrusterPodPosesTest, EveryPodRidesItsPartRigidlyForAnyAimMotionAndDemand) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        std::vector<Vec3<double>> reference;
        for (auto const& [state, presentation] : podDemands(suit)) {
            for (BodyMotion const& motion : podMotions()) {
                for (double const heading : {0.0, 90.0, 225.0}) {
                    for (double const pitch : {0.0, 60.0, -60.0}) {
                        WeaponAim const aim = aimAt(heading, pitch);
                        ThrusterPodPoses const poses =
                            thrusterPodPoses(state, presentation, aim, motion, table);
                        ASSERT_EQ(poses.count, specs.size());
                        for (std::size_t i = 0; i < specs.size(); ++i) {
                            Vec3<double> const local =
                                podInItsPart(state, aim, motion, poses.pods[i], specs[i]);
                            if (reference.size() <= i) {
                                reference.push_back(local);
                                continue;
                            }
                            SCOPED_TRACE(::testing::Message() << "pod " << i << " heading "
                                                              << heading << " pitch " << pitch);
                            EXPECT_NEAR(local.x, reference[i].x, 1e-6);
                            EXPECT_NEAR(local.y, reference[i].y, 1e-6);
                            EXPECT_NEAR(local.z, reference[i].z, 1e-6);
                        }
                    }
                }
            }
        }
    }
}

// Smoke: a medium and a heavy agent standing, then mid-stride with both feet moved; each heel
// orb keeps its centre in its posed foot's frame.
TEST(ThrusterPodPosesTest, HeelOrbsStayFixedInTheirFootStandingAndWalking) {
    BodyMotion const standing{};
    BodyMotion walking{};
    walking.right_foot = {.right = 20.0 * mm, .forward = 180.0 * mm, .lift = 60.0 * mm};
    walking.left_foot = {.right = -10.0 * mm, .forward = -150.0 * mm, .lift = 0.0 * mm};
    walking.drop = 40.0 * mm;
    walking.root_pitch = 0.1;
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        PlayerState const state = podState(suit);
        WeaponAim const aim = aimAt(30, 0);
        ThrusterPodPoses const at_rest =
            thrusterPodPoses(state, AgentPresentation{}, aim, standing, table);
        ThrusterPodPoses const striding =
            thrusterPodPoses(state, AgentPresentation{}, aim, walking, table);
        int heels = 0;
        for (std::size_t i = 0; i < specs.size(); ++i) {
            if (!isHeelThruster(specs[i].role)) continue;
            ++heels;
            Vec3<double> const a = podInItsPart(state, aim, standing, at_rest.pods[i], specs[i]);
            Vec3<double> const b = podInItsPart(state, aim, walking, striding.pods[i], specs[i]);
            EXPECT_NEAR(a.x, b.x, 1e-6) << "pod " << i;
            EXPECT_NEAR(a.y, b.y, 1e-6) << "pod " << i;
            EXPECT_NEAR(a.z, b.z, 1e-6) << "pod " << i;
            // The walk does move the orb in the world, so the check is not vacuous.
            EXPECT_GT(magnitude(at_rest.pods[i].center_mm - striding.pods[i].center_mm), 1.0)
                << "pod " << i;
        }
        EXPECT_GT(heels, 0);
    }
}

// The documented composition, at the zero motion.
TEST(ThrusterPodPosesTest, AtZeroMotionEachPodIsTheDocumentedCompositionOnTheTorso) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        for (auto const& [state, presentation] : podDemands(suit)) {
            for (double const heading : {0.0, 90.0, 225.0}) {
                WeaponAim const aim = aimAt(heading, 0.0);
                ThrusterPodPoses const poses =
                    thrusterPodPoses(state, presentation, aim, BodyMotion{}, table);
                SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, BodyMotion{});
                ThrusterDemand const demand = thrusterDemand(
                    state, presentation, torso.bones[toUnderlying(Bone::k_right_foot)].up);
                std::vector<ThrusterPodInput> inputs;
                for (std::size_t i = 0; i < specs.size(); ++i) {
                    Bone const bone = thrusterBone(specs[i]);
                    BoneFrame const& f = torso.bones[toUnderlying(bone)];
                    inputs.push_back(
                        {.center_mm = mmPoint(restPointOn(suit, torso, bone, specs[i].center)),
                         .right = f.right,
                         .forward = f.forward,
                         .up = f.up});
                }
                std::array<ThrusterFire, k_max_thrusters> const fires =
                    thrusterFiring(suit, table, inputs, detail::headingBasis(aim.frame).horizontal,
                                   demand.exhaust, demand.lit, k_thruster_flame_length_mm * mm);
                for (std::size_t i = 0; i < specs.size(); ++i) {
                    SCOPED_TRACE(i);
                    EXPECT_NEAR(poses.pods[i].center_mm.x, inputs[i].center_mm.x, 1e-6);
                    EXPECT_NEAR(poses.pods[i].center_mm.y, inputs[i].center_mm.y, 1e-6);
                    EXPECT_NEAR(poses.pods[i].center_mm.z, inputs[i].center_mm.z, 1e-6);
                    EXPECT_EQ(poses.pods[i].firing, fires[i].firing);
                    if (!fires[i].firing && demand.lit) continue;
                    EXPECT_NEAR(poses.pods[i].axis.x, fires[i].axis.x, 1e-9);
                    EXPECT_NEAR(poses.pods[i].axis.y, fires[i].axis.y, 1e-9);
                    EXPECT_NEAR(poses.pods[i].axis.z, fires[i].axis.z, 1e-9);
                }
            }
        }
    }
}

// Jetting lights some pod; without a demand none fires.
TEST(ThrusterPodPosesTest, AJettingAgentFiresSomePodAndAnIdleOneNone) {
    for (suit::SuitType const suit : k_pod_suits) {
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        auto const demands = podDemands(suit);
        ThrusterPodPoses const idle = thrusterPodPoses(demands[0].state, demands[0].presentation,
                                                       aimAt(90, 0), BodyMotion{}, table);
        ThrusterPodPoses const jet = thrusterPodPoses(demands[1].state, demands[1].presentation,
                                                      aimAt(90, 0), BodyMotion{}, table);
        int lit = 0;
        for (std::size_t i = 0; i < idle.count; ++i) {
            EXPECT_FALSE(idle.pods[i].firing);
            lit += jet.pods[i].firing ? 1 : 0;
        }
        EXPECT_GT(lit, 0) << suit::name(suit);
    }
}

// The rest direction `k_thruster_idle_axis` expressed in a pod's bone frame.
Vec3<double> restDirectionOn(ThrusterPodPoses const& poses, ThrusterGeometry const& spec) {
    BoneFrame const& f = poses.torso.bones[toUnderlying(thrusterBone(spec))];
    return f.right * k_thruster_idle_axis.x + f.forward * k_thruster_idle_axis.y +
           f.up * k_thruster_idle_axis.z;
}

void expectPodVecNear(Vec3<double> const& got, Vec3<double> const& want) {
    EXPECT_NEAR(got.x, want.x, 1e-9);
    EXPECT_NEAR(got.y, want.y, 1e-9);
    EXPECT_NEAR(got.z, want.z, 1e-9);
}

PlayerState jettingUpState(suit::SuitType suit) {
    PlayerState state = podState(suit);
    state.live.body.jetting = true;
    state.live.look.held.thrust_z = 1;
    state.live.body.jet_thrust_dir = Vec3<double>{0.0, 0.0, 1.0};
    return state;
}

TEST(ThrusterPodPosesTest, NotJettingEveryPodRestsAlongTheIdleAxisOfItsBone) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        for (BodyMotion const& motion : podMotions()) {
            for (double const heading : {0.0, 90.0, 225.0}) {
                ThrusterPodPoses const poses = thrusterPodPoses(podState(suit), AgentPresentation{},
                                                                aimAt(heading, 0.0), motion, table);
                for (std::size_t i = 0; i < poses.count; ++i) {
                    SCOPED_TRACE(i);
                    ThrusterPodPose const& pod = poses.pods[i];
                    EXPECT_NEAR(dot(pod.idle_axis, pod.idle_axis), 1.0, 1e-9);
                    expectPodVecNear(pod.axis, pod.idle_axis);
                    expectPodVecNear(pod.idle_axis, restDirectionOn(poses, specs[i]));
                }
            }
        }
    }
}

TEST(ThrusterPodPosesTest, JettingUpTurnsThePodsButNotTheirRestDirections) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        ThrusterPodPoses const idle = thrusterPodPoses(podState(suit), AgentPresentation{},
                                                       aimAt(90, 0), BodyMotion{}, table);
        ThrusterPodPoses const jet = thrusterPodPoses(jettingUpState(suit), AgentPresentation{},
                                                      aimAt(90, 0), BodyMotion{}, table);
        bool turned = false;
        for (std::size_t i = 0; i < jet.count; ++i) {
            SCOPED_TRACE(i);
            expectPodVecNear(jet.pods[i].idle_axis, idle.pods[i].idle_axis);
            expectPodVecNear(jet.pods[i].idle_axis, restDirectionOn(jet, specs[i]));
            turned = turned || dot(jet.pods[i].axis, jet.pods[i].idle_axis) < 1.0 - 1e-6;
        }
        EXPECT_TRUE(turned);
    }
}

// --- the flight tuck frees the mains ---

bool isMainRole(ThrusterRole r) {
    return r == ThrusterRole::k_main_lower || r == ThrusterRole::k_main_upper ||
           r == ThrusterRole::k_main_lower_outer || r == ThrusterRole::k_main_rear;
}

// The mains of `suit` (pod indices) that do not allow straight world-down when the body leans
// forward by `motion.root_pitch` with `motion`'s feet, posed by `thrusterPodPoses` with `table`.
std::vector<std::size_t> mainsBlockedDown(suit::SuitType suit, BodyMotion const& motion,
                                          ThrusterClearance const& table) {
    PlayerState const state = jettingUpState(suit);
    ThrusterPodPoses const poses =
        thrusterPodPoses(state, AgentPresentation{}, aimAt(90, 0), motion, table);
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    std::vector<ThrusterPodInput> inputs;
    for (std::size_t i = 0; i < poses.count; ++i) {
        BoneFrame const& f = poses.torso.bones[toUnderlying(thrusterBone(specs[i]))];
        inputs.push_back({.center_mm = poses.pods[i].center_mm,
                          .right = f.right,
                          .forward = f.forward,
                          .up = f.up});
    }
    std::vector<std::size_t> blocked;
    for (std::size_t i = 0; i < specs.size(); ++i) {
        if (!isMainRole(specs[i].role)) continue;
        if (!thrusterPodAllows(suit, table, inputs, i, Vec3<double>{0.0, 0.0, -1.0},
                               k_thruster_flame_length_mm * mm)) {
            blocked.push_back(i);
        }
    }
    return blocked;
}

BodyMotion flightPose(suit::SuitType suit, double lean) {
    BodyMotion m;
    m.root_pitch = lean;
    m.left_foot = flightTuckStep(suit, flightTuck(lean));
    m.right_foot = m.left_foot;
    return m;
}

// Every lean from level to the largest in half degrees, the feet seated at its tuck and the table
// of that tuck's step: every main may fire straight down (`k_flight_tuck_gain`).
TEST(FlightTuckFiringTest, AtEveryForwardLeanEveryMainFiresStraightDown) {
    for (suit::SuitType const suit : k_pod_suits) {
        std::vector<ThrusterClearance> tables;
        for (std::size_t n = 0; n < k_thruster_tuck_steps; ++n) {
            tables.push_back(buildThrusterClearance(suit, n, k_thruster_flame_length_mm * mm));
        }
        double const max_deg = k_air_lean_max / (std::numbers::pi / 180.0);
        for (double deg = 0.0; deg <= max_deg + 1e-9; deg += 0.5) {
            double const lean = deg * std::numbers::pi / 180.0;
            BodyMotion const motion = flightPose(suit, lean);
            std::size_t const step = thrusterTuckStep(flightTuck(lean));
            ASSERT_EQ(step, thrusterTuckStep(flightTuckOf(suit, motion)));
            std::vector<std::size_t> const blocked = mainsBlockedDown(suit, motion, tables[step]);
            EXPECT_TRUE(blocked.empty())
                << suit::name(suit) << " lean " << deg << " deg: " << blocked.size()
                << " mains blocked, first pod " << (blocked.empty() ? 0 : blocked.front());
        }
    }
}

// The firing rule over the posed pods agrees: jetting straight up seated, level and at the full
// lean, every main fires.
TEST(FlightTuckFiringTest, ThrusterPodPosesFiresEveryMainSeated) {
    for (suit::SuitType const suit : k_pod_suits) {
        for (double const lean : {0.0, k_air_lean_max}) {
            BodyMotion const motion = flightPose(suit, lean);
            ThrusterClearance const table =
                buildThrusterClearance(suit, thrusterTuckStep(flightTuckOf(suit, motion)),
                                       k_thruster_flame_length_mm * mm);
            ThrusterPodPoses const poses = thrusterPodPoses(
                jettingUpState(suit), AgentPresentation{}, aimAt(90, 0), motion, table);
            std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
            for (std::size_t i = 0; i < poses.count; ++i) {
                if (isMainRole(specs[i].role)) {
                    EXPECT_TRUE(poses.pods[i].firing)
                        << suit::name(suit) << " lean " << lean << " pod " << i;
                }
            }
        }
    }
}

TEST(ThrusterPodPosesTest, EntriesPastTheCountHaveNoRestDirection) {
    for (suit::SuitType const suit : k_pod_suits) {
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        ThrusterPodPoses const poses =
            thrusterPodPoses(podState(suit), AgentPresentation{}, aimAt(0, 0), BodyMotion{}, table);
        for (std::size_t i = poses.count; i < poses.pods.size(); ++i) {
            EXPECT_EQ(dot(poses.pods[i].idle_axis, poses.pods[i].idle_axis), 0.0);
        }
    }
}

// The pod's root in the frame of the bone it rides.
Vec3<double> rootInItsBone(ThrusterPodPoses const& poses, std::size_t index, Bone bone) {
    BoneFrame const& f = poses.torso.bones[toUnderlying(bone)];
    Vec3<double> const d = poses.pods[index].root_mm - mmPoint(f.origin);
    return {dot(d, f.right), dot(d, f.forward), dot(d, f.up)};
}

TEST(ThrusterPodPosesTest, EveryRootStaysFixedInItsBoneForAnyAimAndMotion) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        ThrusterPodPoses const still =
            thrusterPodPoses(podState(suit), AgentPresentation{}, aimAt(0, 0), BodyMotion{}, table);
        for (BodyMotion const& motion : podMotions()) {
            for (double const heading : {-70.0, 0.0, 130.0}) {
                ThrusterPodPoses const posed = thrusterPodPoses(podState(suit), AgentPresentation{},
                                                                aimAt(heading, 25), motion, table);
                for (std::size_t i = 0; i < roots.size(); ++i) {
                    Vec3<double> const want = rootInItsBone(still, i, roots[i].bone);
                    Vec3<double> const got = rootInItsBone(posed, i, roots[i].bone);
                    EXPECT_NEAR(got.x, want.x, 1e-6);
                    EXPECT_NEAR(got.y, want.y, 1e-6);
                    EXPECT_NEAR(got.z, want.z, 1e-6);
                }
            }
        }
    }
}

TEST(ThrusterPodPosesTest, EveryRootIsItsTableEntryOnThePosedBone) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        for (BodyMotion const& motion : podMotions()) {
            ThrusterPodPoses const poses = thrusterPodPoses(podState(suit), AgentPresentation{},
                                                            aimAt(40, -10), motion, table);
            for (std::size_t i = 0; i < roots.size(); ++i) {
                BoneFrame const& g = poses.torso.bones[toUnderlying(roots[i].bone)];
                Vec3<double> const t = roots[i].tangent;
                expectPodVecNear(
                    poses.pods[i].root_mm,
                    mmPoint(restPointOn(suit, poses.torso, roots[i].bone, roots[i].point)));
                expectPodVecNear(poses.pods[i].root_tangent,
                                 g.right * t.x + g.forward * t.y + g.up * t.z);
                EXPECT_NEAR(dot(poses.pods[i].root_tangent, poses.pods[i].root_tangent), 1.0, 1e-9);
            }
        }
    }
}

TEST(ThrusterPodPosesTest, EveryPodsArrivalReachIsItsRoots) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        for (BodyMotion const& motion : podMotions()) {
            ThrusterPodPoses const poses = thrusterPodPoses(podState(suit), AgentPresentation{},
                                                            aimAt(40, -10), motion, table);
            for (std::size_t i = 0; i < roots.size(); ++i) {
                SCOPED_TRACE(i);
                EXPECT_EQ(poses.pods[i].arrival_reach_mm, roots[i].arrival_reach_mm);
            }
        }
    }
}

TEST(SlewedThrusterPodPosesTest, ArrivalReachFollowsTheDrawnAxis) {
    for (suit::SuitType const suit : k_pod_suits) {
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        for (PodDemand const& demand : podDemands(suit)) {
            ThrusterPodPoses const poses = thrusterPodPoses(demand.state, demand.presentation,
                                                            aimAt(30, 0), podMotions()[1], table);
            ThrusterAimHold hold;
            for (std::int64_t const pose_ns : {std::int64_t{0}, std::int64_t{40'000'000}}) {
                ThrusterPodPoses const slewed =
                    slewedThrusterPodPoses(hold, demand.state, poses, pose_ns);
                for (std::size_t i = 0; i < poses.count; ++i) {
                    SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit)
                                                      << " pod " << i << " ns " << pose_ns);
                    BoneFrame const& frame = poses.torso.bones[toUnderlying(
                        thrusterBone(suitThrusters(demand.state.spawn.suit_type)[i]))];
                    Vec3<double> const& axis = slewed.pods[i].axis;
                    ThrusterRoot const caps{
                        .arrival_reach_mm = poses.pods[i].arrival_reach_mm,
                        .arrival_reach_long_mm = poses.pods[i].arrival_reach_long_mm};
                    double const expected = thrusterArrivalReachMm(
                        caps, Vec3<double>{dot(frame.right, axis), dot(frame.forward, axis),
                                           dot(frame.up, axis)});
                    if (std::isfinite(expected)) {
                        EXPECT_NEAR(slewed.pods[i].arrival_reach_mm, expected, 1e-6);
                    } else {
                        EXPECT_EQ(slewed.pods[i].arrival_reach_mm, expected);
                    }
                    EXPECT_EQ(slewed.pods[i].arrival_reach_long_mm,
                              poses.pods[i].arrival_reach_long_mm);
                }
            }
        }
    }
}

// --- slewedThrusterPodPoses: the drawn centre slides with the drawn axis ---

constexpr std::int64_t k_slew_frame_ns = 16'666'667;
constexpr int k_slew_settle_frames = 30;  // 500 ms, past 180 degrees at the slew rate

// A jetting state of `suit` thrusting along `thrust` (any length).
PlayerState slewJetState(suit::SuitType suit, Vec3<double> const& thrust) {
    PlayerState state = podState(suit);
    state.spawn.agent_id = 7;
    state.live.body.jetting = true;
    state.live.look.held.thrust_z = 1;
    Vec3<double> const d = normalized(thrust);
    auto grid = [](double v) { return std::round(v * 10000.0) / 10000.0; };
    state.live.body.jet_thrust_dir = Vec3<double>{grid(d.x), grid(d.y), grid(d.z)};
    return state;
}

// Thrusts held one after another: up, diving forward and down (exhaust back and up), up and
// forward, diving to either side, straight sideways, and not jetting.
std::vector<PlayerState> slewDemandSequence(suit::SuitType suit) {
    PlayerState idle = podState(suit);
    idle.spawn.agent_id = 7;
    return {slewJetState(suit, {0.0, 0.0, 1.0}),
            slewJetState(suit, {0.0, 1.0, -1.0}),
            slewJetState(suit, {0.0, 0.2, 1.0}),
            slewJetState(suit, {1.0, 1.0, -1.0}),
            slewJetState(suit, {-1.0, 1.0, -1.0}),
            slewJetState(suit, {1.0, 0.0, 0.0}),
            idle};
}

BoneFrame const& podBone(ThrusterPodPoses const& p, suit::SuitType suit, std::size_t i) {
    return p.torso.bones[static_cast<std::size_t>(thrusterBone(suitThrusters(suit)[i]))];
}

// `world` in the axes of pod `i`'s bone.
Vec3<double> inPodBone(ThrusterPodPoses const& p, suit::SuitType suit, std::size_t i,
                       Vec3<double> const& world) {
    BoneFrame const& f = podBone(p, suit, i);
    return {dot(f.right, world), dot(f.forward, world), dot(f.up, world)};
}

// Pod `i`'s slide (world, mm) for the exhaust `axis_in_bone`, mapped through its bone.
Vec3<double> podSlideWorld(ThrusterPodPoses const& p, suit::SuitType suit, std::size_t i,
                           Vec3<double> const& axis_in_bone) {
    ThrusterGeometry const& spec = suitThrusters(suit)[i];
    Vec3<double> const s = thrusterSlideMm(suit, spec.role, spec.side, axis_in_bone);
    BoneFrame const& f = podBone(p, suit, i);
    return (f.right * s.x) + (f.forward * s.y) + (f.up * s.z);
}

void expectNearVec(Vec3<double> const& want, Vec3<double> const& got, double tol) {
    EXPECT_NEAR(want.x, got.x, tol);
    EXPECT_NEAR(want.y, got.y, tol);
    EXPECT_NEAR(want.z, got.z, tol);
}

// One frame of the sequence: the input poses and the slewed ones.
struct SlewFrame {
    ThrusterPodPoses in;
    ThrusterPodPoses out;
};

// Every frame of `slewDemandSequence(suit)`, each demand held `k_slew_settle_frames` frames, one
// hold carried through.
std::vector<SlewFrame> slewRun(suit::SuitType suit) {
    ThrusterClearance const table = buildThrusterClearance(suit, k_thruster_flame_length_mm * mm);
    ThrusterAimHold hold;
    std::vector<SlewFrame> frames;
    std::int64_t pose_ns = k_pose_ns;
    for (PlayerState const& state : slewDemandSequence(suit)) {
        for (int f = 0; f < k_slew_settle_frames; ++f) {
            ThrusterPodPoses const in =
                thrusterPodPoses(state, AgentPresentation{}, aimAt(30, 0), BodyMotion{}, table);
            frames.push_back({in, slewedThrusterPodPoses(hold, state, in, pose_ns)});
            pose_ns += k_slew_frame_ns;
        }
    }
    return frames;
}

TEST(SlewedThrusterPodPosesTest, EveryCentreIsTheInputsSlidForItsDrawnAxisInEveryFrame) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        int slid = 0;
        std::vector<SlewFrame> const frames = slewRun(suit);
        for (std::size_t n = 0; n < frames.size(); ++n) {
            SlewFrame const& fr = frames[n];
            ASSERT_EQ(fr.out.count, fr.in.count);
            for (std::size_t i = 0; i < fr.in.count; ++i) {
                SCOPED_TRACE(::testing::Message() << "frame " << n << " pod " << i);
                Vec3<double> const a = inPodBone(fr.in, suit, i, fr.out.pods[i].axis);
                Vec3<double> const slide = podSlideWorld(fr.in, suit, i, a);
                expectNearVec(fr.in.pods[i].center_mm + slide, fr.out.pods[i].center_mm, 1e-9);
                slid += magnitude(slide) > 1.0 ? 1 : 0;
            }
        }
        EXPECT_GT(slid, 0) << "no pod slid in the whole sequence";
    }
}

TEST(SlewedThrusterPodPosesTest, NotJettingAndSettledEveryCentreIsTheInputsExactly) {
    ThrusterAimHold hold;
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState state = podState(suit);
        state.spawn.agent_id = 11 + static_cast<std::uint64_t>(suit);
        ThrusterClearance const table =
            buildThrusterClearance(suit, k_thruster_flame_length_mm * mm);
        for (int f = 0; f < k_slew_settle_frames; ++f) {
            ThrusterPodPoses const in =
                thrusterPodPoses(state, AgentPresentation{}, aimAt(30, 0), BodyMotion{}, table);
            ThrusterPodPoses const out =
                slewedThrusterPodPoses(hold, state, in, k_pose_ns + f * k_slew_frame_ns);
            for (std::size_t i = 0; i < in.count; ++i) {
                SCOPED_TRACE(::testing::Message() << "frame " << f << " pod " << i);
                EXPECT_EQ(out.pods[i].center_mm.x, in.pods[i].center_mm.x);
                EXPECT_EQ(out.pods[i].center_mm.y, in.pods[i].center_mm.y);
                EXPECT_EQ(out.pods[i].center_mm.z, in.pods[i].center_mm.z);
            }
        }
    }
}

TEST(SlewedThrusterPodPosesTest, HeelAndWaistCentresNeverSlide) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        bool const has_heel_or_waist =
            std::any_of(specs.begin(), specs.end(), [](ThrusterGeometry const& g) {
                return !isMainThruster(g.role) && g.role != ThrusterRole::k_shoulder;
            });
        int checked = 0;
        std::vector<SlewFrame> const frames = slewRun(suit);
        for (std::size_t n = 0; n < frames.size(); ++n) {
            for (std::size_t i = 0; i < frames[n].in.count; ++i) {
                if (isMainThruster(specs[i].role) || specs[i].role == ThrusterRole::k_shoulder) {
                    continue;
                }
                ++checked;
                SCOPED_TRACE(::testing::Message() << "frame " << n << " pod " << i);
                EXPECT_EQ(frames[n].out.pods[i].center_mm.x, frames[n].in.pods[i].center_mm.x);
                EXPECT_EQ(frames[n].out.pods[i].center_mm.y, frames[n].in.pods[i].center_mm.y);
                EXPECT_EQ(frames[n].out.pods[i].center_mm.z, frames[n].in.pods[i].center_mm.z);
            }
        }
        if (has_heel_or_waist) EXPECT_GT(checked, 0);
    }
}

// A shoulder slides only while its drawn axis is forward and downward in its bone's axes with an
// out component that is not the largest.
TEST(SlewedThrusterPodPosesTest, AShoulderCentreStaysUnlessItsAxisIsForwardAndDown) {
    int checked = 0;
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        std::vector<SlewFrame> const frames = slewRun(suit);
        for (std::size_t n = 0; n < frames.size(); ++n) {
            for (std::size_t i = 0; i < frames[n].in.count; ++i) {
                if (specs[i].role != ThrusterRole::k_shoulder) continue;
                Vec3<double> const a = inPodBone(frames[n].in, suit, i, frames[n].out.pods[i].axis);
                if (a.y > 1e-9 && a.z < -1e-9 &&
                    std::abs(a.x) < std::max(std::abs(a.y), std::abs(a.z))) {
                    continue;
                }
                ++checked;
                SCOPED_TRACE(::testing::Message() << "frame " << n << " pod " << i);
                EXPECT_EQ(frames[n].out.pods[i].center_mm.x, frames[n].in.pods[i].center_mm.x);
                EXPECT_EQ(frames[n].out.pods[i].center_mm.y, frames[n].in.pods[i].center_mm.y);
                EXPECT_EQ(frames[n].out.pods[i].center_mm.z, frames[n].in.pods[i].center_mm.z);
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// Smoke: the medium's shoulders, settled on an exhaust along their bone's forward-down jet, are
// drawn out along the bone's right by the slide row's distance; back on the idle axis they are
// drawn at rest.
TEST(SlewedThrusterPodPosesSmoke, TheMediumsShouldersSlideOutOnTheirForwardDownJet) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    ThrusterClearance const table = buildThrusterClearance(suit, k_thruster_flame_length_mm * mm);
    PlayerState const jet0 = slewJetState(suit, {0.0, 0.0, 1.0});
    ThrusterPodPoses const in0 =
        thrusterPodPoses(jet0, AgentPresentation{}, aimAt(30, 0), BodyMotion{}, table);
    std::size_t s0 = 0;
    while (specs[s0].role != ThrusterRole::k_shoulder) ++s0;
    BoneFrame const& sb = podBone(in0, suit, s0);
    PlayerState const jet = slewJetState(suit, (sb.forward - sb.up) * -1.0);
    ThrusterPodPoses const in =
        thrusterPodPoses(jet, AgentPresentation{}, aimAt(30, 0), BodyMotion{}, table);
    // Every shoulder pod set on its bone's forward-down jet, as thrusterPodPoses gives a lit pod.
    // Settled on this demand, both shoulder pods' axes are their bone's forward-down jet (up to the
    // demand's 1e-4 grid).
    std::size_t shoulders = 0;
    for (std::size_t i = 0; i < in.count; ++i) {
        if (specs[i].role != ThrusterRole::k_shoulder) continue;
        ++shoulders;
        expectNearVec(normalized(Vec3<double>{0.0, 1.0, -1.0}),
                      inPodBone(in, suit, i, in.pods[i].axis), 1e-3);
    }
    ASSERT_EQ(shoulders, 2u);
    I32 distance = 0;
    for (JetSlide const& row : k_jet_slides) {
        if (row.suit == suit && row.role == ThrusterRole::k_shoulder &&
            row.jet == JetDirection{0, 1, -1}) {
            distance = row.distance_mm;
        }
    }
    ASSERT_GT(distance, 0);
    ThrusterAimHold hold;
    std::int64_t pose_ns = k_pose_ns;
    ThrusterPodPoses out;
    for (int f = 0; f < k_slew_settle_frames; ++f) {
        out = slewedThrusterPodPoses(hold, jet, in, pose_ns);
        pose_ns += k_slew_frame_ns;
    }
    for (std::size_t i = 0; i < in.count; ++i) {
        if (specs[i].role != ThrusterRole::k_shoulder) continue;
        SCOPED_TRACE(i);
        double const sigma = specs[i].side == ThrusterSide::k_left ? -1.0 : 1.0;
        Vec3<double> const right = podBone(in, suit, i).right;
        expectNearVec(in.pods[i].center_mm + (right * (sigma * distance)), out.pods[i].center_mm,
                      0.05);
    }
    PlayerState idle = podState(suit);
    idle.spawn.agent_id = jet.spawn.agent_id;
    ThrusterPodPoses back;
    ThrusterPodPoses rest;
    for (int f = 0; f < k_slew_settle_frames; ++f) {
        rest = thrusterPodPoses(idle, AgentPresentation{}, aimAt(30, 0), BodyMotion{}, table);
        back = slewedThrusterPodPoses(hold, idle, rest, pose_ns);
        pose_ns += k_slew_frame_ns;
    }
    for (std::size_t i = 0; i < rest.count; ++i) {
        if (specs[i].role != ThrusterRole::k_shoulder) continue;
        SCOPED_TRACE(i);
        expectNearVec(rest.pods[i].center_mm, back.pods[i].center_mm, 1e-9);
    }
}

TEST(SlewedThrusterPodPosesTest, AFiringPodOnItsTargetHasItsCentreSlidForItsTargetAxis) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        int firing = 0;
        std::vector<SlewFrame> const frames = slewRun(suit);
        for (std::size_t n = 0; n < frames.size(); ++n) {
            SlewFrame const& fr = frames[n];
            for (std::size_t i = 0; i < fr.in.count; ++i) {
                if (!fr.out.pods[i].firing) continue;
                if (magnitude(fr.out.pods[i].axis - fr.in.pods[i].axis) != 0.0) continue;
                ++firing;
                SCOPED_TRACE(::testing::Message() << "frame " << n << " pod " << i);
                Vec3<double> const t = inPodBone(fr.in, suit, i, fr.in.pods[i].axis);
                expectNearVec(fr.in.pods[i].center_mm + podSlideWorld(fr.in, suit, i, t),
                              fr.out.pods[i].center_mm, 1e-9);
            }
        }
        EXPECT_GT(firing, 0);
    }
}

TEST(SlewedThrusterPodPosesTest, MidSlewTheCentreFollowsTheDrawnAxisNotTheTarget) {
    int between = 0;
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table =
            buildThrusterClearance(suit, k_thruster_flame_length_mm * mm);
        PlayerState const up = slewJetState(suit, {0.0, 0.0, 1.0});
        PlayerState const dive = slewJetState(suit, {0.0, 1.0, -1.0});
        ThrusterAimHold hold;
        std::int64_t pose_ns = k_pose_ns;
        ThrusterPodPoses settled;
        for (int f = 0; f < k_slew_settle_frames; ++f) {
            settled = slewedThrusterPodPoses(
                hold, up,
                thrusterPodPoses(up, AgentPresentation{}, aimAt(30, 0), BodyMotion{}, table),
                pose_ns);
            pose_ns += k_slew_frame_ns;
        }
        // One short frame (1 ms) after the demand turns to a dive.
        ThrusterPodPoses const in =
            thrusterPodPoses(dive, AgentPresentation{}, aimAt(30, 0), BodyMotion{}, table);
        ThrusterPodPoses const out =
            slewedThrusterPodPoses(hold, dive, in, pose_ns - k_slew_frame_ns + 1'000'000);
        for (std::size_t i = 0; i < in.count; ++i) {
            SCOPED_TRACE(::testing::Message() << "pod " << i);
            Vec3<double> const from =
                podSlideWorld(in, suit, i, inPodBone(settled, suit, i, settled.pods[i].axis));
            Vec3<double> const to =
                podSlideWorld(in, suit, i, inPodBone(in, suit, i, in.pods[i].axis));
            if (magnitude(to - from) <= 1.0) continue;
            EXPECT_EQ(out.pods[i].firing, in.pods[i].firing && settled.pods[i].firing);
            Vec3<double> const slide = out.pods[i].center_mm - in.pods[i].center_mm;
            bool const differs = magnitude(slide - from) > 1e-6 && magnitude(slide - to) > 1e-6;
            between += differs ? 1 : 0;
            EXPECT_GT(magnitude(slide - to), 1e-6) << "the centre jumped to the target's slide";
        }
    }
    EXPECT_GT(between, 0) << "no pod's centre lay between its start and target slides";
}

// The light and the medium keep the short handle on every axis, so slewing never changes a cap.
TEST(SlewedThrusterPodPosesTest, OnTheLightAndMediumSlewingLeavesEveryArrivalReach) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<SlewFrame> const frames = slewRun(suit);
        for (std::size_t n = 0; n < frames.size(); ++n) {
            SlewFrame const& fr = frames[n];
            for (std::size_t i = 0; i < fr.in.count; ++i) {
                EXPECT_EQ(fr.out.pods[i].arrival_reach_mm, fr.in.pods[i].arrival_reach_mm)
                    << "frame " << n << " pod " << i;
            }
        }
    }
}

TEST(SlewedThrusterPodPosesTest, EveryFieldButCentreAxisAndFiringIsTheInputs) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<SlewFrame> const frames = slewRun(suit);
        for (std::size_t n = 0; n < frames.size(); ++n) {
            SlewFrame const& fr = frames[n];
            ASSERT_EQ(fr.out.count, fr.in.count);
            for (std::size_t i = 0; i < fr.in.count; ++i) {
                SCOPED_TRACE(::testing::Message() << "frame " << n << " pod " << i);
                ThrusterPodPose const& a = fr.in.pods[i];
                ThrusterPodPose const& b = fr.out.pods[i];
                EXPECT_TRUE(a.idle_axis.x == b.idle_axis.x && a.idle_axis.y == b.idle_axis.y &&
                            a.idle_axis.z == b.idle_axis.z);
                EXPECT_TRUE(a.root_mm.x == b.root_mm.x && a.root_mm.y == b.root_mm.y &&
                            a.root_mm.z == b.root_mm.z);
                EXPECT_TRUE(a.root_tangent.x == b.root_tangent.x &&
                            a.root_tangent.y == b.root_tangent.y &&
                            a.root_tangent.z == b.root_tangent.z);
                EXPECT_EQ(a.arrival_reach_long_mm, b.arrival_reach_long_mm);
                EXPECT_TRUE(!b.firing || a.firing);
            }
            for (std::size_t k = 0; k < fr.in.torso.bones.size(); ++k) {
                BoneFrame const& a = fr.in.torso.bones[k];
                BoneFrame const& b = fr.out.torso.bones[k];
                EXPECT_TRUE(a.right.x == b.right.x && a.right.y == b.right.y &&
                            a.right.z == b.right.z && a.forward.x == b.forward.x &&
                            a.forward.y == b.forward.y && a.forward.z == b.forward.z &&
                            a.up.x == b.up.x && a.up.y == b.up.y && a.up.z == b.up.z)
                    << "bone " << k;
            }
        }
    }
}

// Smoke: at rest every main pod's trunk carries the main reach cap, starts on its root, ends on its
// bell's back and arrives along the axis when the axis does not point back at the root.
TEST(ThrusterPodPosesTest, AtRestEveryMainTrunkIsCappedStartsOnItsRootAndEndsOnItsBell) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        ThrusterPodPoses const poses =
            thrusterPodPoses(podState(suit), AgentPresentation{}, aimAt(0, 0), BodyMotion{}, table);
        int mains = 0;
        for (std::size_t i = 0; i < specs.size(); ++i) {
            if (!isMainThruster(specs[i].role)) continue;
            ++mains;
            SCOPED_TRACE(i);
            ThrusterPodPose const& pod = poses.pods[i];
            EXPECT_EQ(pod.arrival_reach_mm, k_root_arrival_reach_mm);
            double const depth = k_pod_outlet_depth_share *
                                 static_cast<double>(specs[i].radius.numerical_value_in(mm));
            ThrusterStalk const stalk =
                thrusterStalk(pod.root_mm, pod.root_tangent, pod.center_mm, pod.axis, depth,
                              k_thruster_stalk_radius_mm, pod.arrival_reach_mm);
            expectPodVecNear(stalk.curve.control_mm[0], pod.root_mm);
            expectPodVecNear(stalk.curve.control_mm[3], stalk.bell_mm);
            if (dot(pod.axis, stalk.bell_mm - pod.root_mm) >= 0.0) {
                Vec3<double> const arrival =
                    normalized(stalk.curve.control_mm[3] - stalk.curve.control_mm[2]);
                expectPodVecNear(arrival, pod.axis);
            }
        }
        EXPECT_GT(mains, 0);
    }
}

// The DEEP antenna's rings start where its trunk `Q` clears every other non-heel trunk: from that
// arc on, every sample of `Q` keeps the ring clearance from every other trunk's samples.
TEST(ThrusterPodPosesTest, FromItsRingArcEveryTrunkClearsEveryOtherTrunk) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        for (PodDemand const& demand : podDemands(suit)) {
            ThrusterPodPoses const poses = thrusterPodPoses(demand.state, demand.presentation,
                                                            aimAt(0, 0), BodyMotion{}, table);
            std::vector<std::vector<TubeSample>> trunks(specs.size());
            for (std::size_t i = 0; i < specs.size(); ++i) {
                if (isHeelThruster(specs[i].role)) continue;
                ThrusterPodPose const& pod = poses.pods[i];
                double const depth = k_pod_outlet_depth_share *
                                     static_cast<double>(specs[i].radius.numerical_value_in(mm));
                std::vector<CubicSpan> const spans{
                    thrusterStalk(pod.root_mm, pod.root_tangent, pod.center_mm, pod.axis, depth,
                                  k_thruster_stalk_radius_mm, pod.arrival_reach_mm)
                        .curve};
                trunks[i] = sampleTube(spans, k_thruster_stalk_samples, k_thruster_stalk_radius_mm,
                                       k_thruster_stalk_radius_mm);
            }
            for (std::size_t i = 0; i < specs.size(); ++i) {
                if (trunks[i].empty()) continue;
                SCOPED_TRACE(i);
                std::vector<std::vector<TubeSample>> others;
                for (std::size_t j = 0; j < specs.size(); ++j) {
                    if (j != i && !trunks[j].empty()) others.push_back(trunks[j]);
                }
                double const from = thrusterRingClearArcMm(trunks[i], others);
                for (TubeSample const& s : trunks[i]) {
                    if (s.arc_mm < from) continue;
                    for (std::vector<TubeSample> const& other : others) {
                        for (TubeSample const& o : other) {
                            EXPECT_GE(magnitude(s.center_mm - o.center_mm),
                                      k_thruster_ring_clearance_mm)
                                << "arc " << s.arc_mm;
                        }
                    }
                }
            }
        }
    }
}

// Past its first sample a trunk stays ahead of its root, whichever way its pod fires.
void expectTrunkAheadOfItsRoot(ThrusterPodPose const& pod, ThrusterGeometry const& spec) {
    double const depth =
        k_pod_outlet_depth_share * static_cast<double>(spec.radius.numerical_value_in(mm));
    // The trunk as addThrusters composes it: one span from the root, its arrival handle capped.
    std::vector<CubicSpan> const spans{thrusterStalk(pod.root_mm, pod.root_tangent, pod.center_mm,
                                                     pod.axis, depth, k_thruster_stalk_radius_mm,
                                                     pod.arrival_reach_mm)
                                           .curve};
    std::vector<TubeSample> const trunk = sampleTube(
        spans, k_thruster_stalk_samples, k_thruster_stalk_radius_mm, k_thruster_stalk_radius_mm);
    for (std::size_t j = 1; j < trunk.size(); ++j) {
        EXPECT_GT(dot(trunk[j].center_mm - pod.root_mm, pod.root_tangent), 0.0) << "sample " << j;
    }
}

TEST(ThrusterPodPosesTest, EveryTrunkOfEveryAllowedJetStaysAheadOfItsRoot) {
    for (suit::SuitType const suit : k_pod_suits) {
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        ThrusterPodPoses const rest =
            thrusterPodPoses(podState(suit), AgentPresentation{}, aimAt(0, 0), BodyMotion{}, table);
        for (std::size_t i = 0; i < specs.size(); ++i) {
            U32 const forbidden = thrusterForbiddenMask(suit, specs[i].role);
            BoneFrame const& frame = rest.torso.bones[toUnderlying(thrusterBone(specs[i]))];
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if (((forbidden >> k) & 1U) != 0U) continue;
                SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " pod "
                                                  << i << " direction " << k);
                Vec3<double> const d = thrusterJetDirection(k, specs[i].side);
                ThrusterPodPose pod = rest.pods[i];
                pod.axis = frame.right * d.x + frame.forward * d.y + frame.up * d.z;
                expectTrunkAheadOfItsRoot(pod, specs[i]);
            }
        }
    }
}

// Calls `check(suit, spec, pod, poses, demand)` for every dark pod of a jetting agent over a sweep
// of thrusts, motions and headings.
template <typename Check>
void forEveryDarkPod(Check const& check) {
    double const k = std::numbers::pi / 180.0;
    for (suit::SuitType const suit : k_pod_suits) {
        ThrusterClearance const table = buildThrusterClearance(suit, 3000.0 * mm);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        for (BodyMotion const& motion : podMotions()) {
            for (double const heading : {0.0, 130.0}) {
                for (int yaw = 0; yaw < 360; yaw += 30) {
                    for (int pitch = -90; pitch <= 90; pitch += 30) {
                        SCOPED_TRACE(::testing::Message()
                                     << suit::name(suit) << " heading " << heading << " thrust "
                                     << yaw << " " << pitch);
                        PlayerState state = podState(suit);
                        state.live.body.jetting = true;
                        state.live.look.held.thrust_z = 1;
                        state.live.body.jet_thrust_dir = Vec3<double>{
                            std::cos(pitch * k) * std::cos(yaw * k),
                            std::cos(pitch * k) * std::sin(yaw * k), std::sin(pitch * k)};
                        ThrusterPodPoses const poses = thrusterPodPoses(
                            state, AgentPresentation{}, aimAt(heading, 0.0), motion, table);
                        ThrusterDemand const demand =
                            thrusterDemand(state, AgentPresentation{},
                                           poses.torso.bones[toUnderlying(Bone::k_right_foot)].up);
                        for (std::size_t i = 0; i < poses.count; ++i) {
                            if (poses.pods[i].firing) continue;
                            SCOPED_TRACE(i);
                            check(suit, specs[i], poses.pods[i], poses, demand);
                        }
                    }
                }
            }
        }
    }
}

Vec3<double> rootToCenter(ThrusterPodPose const& pod) {
    return normalized(pod.center_mm - pod.root_mm);
}

TEST(ThrusterPodPosesTest, ADarkPodUnderALitDemandHoldsTheDocumentedCalmAxis) {
    int on_exhaust = 0;
    int on_a_jet = 0;
    forEveryDarkPod([&](suit::SuitType suit, ThrusterGeometry const& spec,
                        ThrusterPodPose const& pod, ThrusterPodPoses const& poses,
                        ThrusterDemand const& demand) {
        ASSERT_TRUE(demand.lit);
        BoneFrame const& f = poses.torso.bones[toUnderlying(thrusterBone(spec))];
        Vec3<double> const e = demand.exhaust;
        Vec3<double> const u = rootToCenter(pod);
        Vec3<double> const in_bone{dot(e, f.right), dot(e, f.forward), dot(e, f.up)};
        if (!thrusterForbidden(suit, spec.role, spec.side, in_bone) && dot(e, u) >= 0.0) {
            ++on_exhaust;
            expectPodVecNear(pod.axis, e);
            return;
        }
        U32 const forbidden = thrusterForbiddenMask(suit, spec.role);
        std::vector<Vec3<double>> allowed;
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if (((forbidden >> k) & 1U) != 0U) continue;
            Vec3<double> const d = thrusterJetDirection(k, spec.side);
            Vec3<double> const world = f.right * d.x + f.forward * d.y + f.up * d.z;
            if (dot(world, u) >= 0.0) allowed.push_back(world);
        }
        if (allowed.empty()) {
            expectPodVecNear(pod.axis, pod.idle_axis);
            return;
        }
        ++on_a_jet;
        double nearest = -2.0;
        bool is_a_candidate = false;
        for (Vec3<double> const& d : allowed) {
            nearest = std::max(nearest, dot(d, e));
            is_a_candidate = is_a_candidate || magnitude(d - pod.axis) < 1e-9;
        }
        EXPECT_TRUE(is_a_candidate);
        EXPECT_NEAR(dot(pod.axis, e), nearest, 1e-9);
    });
    EXPECT_GT(on_exhaust, 0);
    EXPECT_GT(on_a_jet, 0);
}

TEST(ThrusterPodPosesTest, ADarkOutletNeverFacesItsRootUnderALitDemand) {
    forEveryDarkPod([](suit::SuitType, ThrusterGeometry const&, ThrusterPodPose const& pod,
                       ThrusterPodPoses const&, ThrusterDemand const&) {
        EXPECT_NEAR(dot(pod.axis, pod.axis), 1.0, 1e-9);
        EXPECT_GE(dot(pod.axis, rootToCenter(pod)), -1e-9);
    });
}

/// \brief A dark orb's dish colour is the effect colour dimmed: `k_thruster_dish_idle_scale` lies
///   strictly between 0 and 1 (addThrusters, entity_visual_tuning.hpp).
TEST(ThrusterDishTuningTest, TheIdleDishScaleDimsWithoutBlackingOut) {
    EXPECT_GT(k_thruster_dish_idle_scale, 0.0f);
    EXPECT_LT(k_thruster_dish_idle_scale, 1.0f);
}

// --- suitMeshDraws ---

// A table of distinct made-up mesh indices: base 1000 s + i, armour 1000 s + 100 + i on every other
// part, hands 1000 s + 200 + p.
SuitMeshTable madeUpSuitMeshTable() {
    SuitMeshTable table;
    for (std::size_t s = 0; s < SuitMeshTable::k_suits; ++s) {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            table.base_mesh[s][i] = (1000 * s) + i;
            if (i % 2 == 0) table.armor_mesh[s][i] = (1000 * s) + 100 + i;
        }
        for (std::size_t p = 0; p < k_hand_part_count; ++p) {
            table.hand_mesh[s][p] = (1000 * s) + 200 + p;
        }
    }
    return table;
}

PlayerState meshAgent(suit::SuitType suit) {
    PlayerState state = laserAgent(7, 1500, -700);
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    return state;
}

std::array<BodyMotion, 2> meshMotions() {
    BodyMotion bent;
    bent.torso_pitch = 0.2;
    bent.head_pitch = -0.3;
    bent.root_roll = 0.1;
    return {BodyMotion{}, bent};
}

void expectDrawOnFrame(SuitMeshDraw const& draw, std::size_t mesh, Vec3<Length> const& origin,
                       Vec3<double> const& right, Vec3<double> const& up,
                       Vec3<double> const& forward) {
    EXPECT_EQ(draw.mesh, mesh);
    EXPECT_NEAR(draw.origin.x.numerical_value_in(mm), origin.x.numerical_value_in(mm), k_tol_mm);
    EXPECT_NEAR(draw.origin.y.numerical_value_in(mm), origin.y.numerical_value_in(mm), k_tol_mm);
    EXPECT_NEAR(draw.origin.z.numerical_value_in(mm), origin.z.numerical_value_in(mm), k_tol_mm);
    for (auto const& [got, want] :
         {std::pair{draw.right, right}, std::pair{draw.up, up}, std::pair{draw.forward, forward}}) {
        EXPECT_NEAR(got.x, want.x, 1e-12);
        EXPECT_NEAR(got.y, want.y, 1e-12);
        EXPECT_NEAR(got.z, want.z, 1e-12);
    }
}

bool isArmPart(BodyPartKind kind) {
    return kind == BodyPartKind::k_shoulder_joint || kind == BodyPartKind::k_upper_arm ||
           kind == BodyPartKind::k_elbow_joint || kind == BodyPartKind::k_forearm;
}

// The documented draw sequence of `scope`, checked entry by entry against `draws`.
void expectDocumentedDraws(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                           BodyMotion const& motion, SuitMeshTable const& table,
                           SuitMeshScope scope, bool armor,
                           std::vector<SuitMeshDraw> const& draws) {
    auto const s = static_cast<std::size_t>(state.spawn.suit_type);
    BodyPartPoses const parts = posedBodyPartPoses(state, aim, now, motion);
    HumanHandPoses const hands = humanHandPoses(state, aim, now, motion);
    std::size_t at = 0;
    for (std::size_t i = 0; i < parts.count; ++i) {
        BodyPartPose const& part = parts.parts[i];
        if (part.kind == BodyPartKind::k_hand) continue;
        if (scope == SuitMeshScope::k_first_person_arms && !isArmPart(part.kind)) continue;
        if (scope == SuitMeshScope::k_first_person_body &&
            (part.kind == BodyPartKind::k_head || part.kind == BodyPartKind::k_jaw)) {
            continue;
        }
        SCOPED_TRACE(i);
        ASSERT_LT(at, draws.size());
        EXPECT_FALSE(draws[at].translucent);
        EXPECT_EQ(draws[at].glow_share, 1.0f);
        expectDrawOnFrame(draws[at++], table.base_mesh[s][i], part.frame_origin, part.frame_right,
                          part.frame_up, part.frame_forward);
        if (armor && table.armor_mesh[s][i].has_value()) {
            ASSERT_LT(at, draws.size());
            EXPECT_FALSE(draws[at].translucent);
            EXPECT_EQ(draws[at].glow_share, 1.0f);
            expectDrawOnFrame(draws[at++], *table.armor_mesh[s][i], part.frame_origin,
                              part.frame_right, part.frame_up, part.frame_forward);
        }
        if (armor && table.shell_mesh[s][i].has_value()) {
            ASSERT_LT(at, draws.size());
            EXPECT_TRUE(draws[at].translucent);
            EXPECT_EQ(draws[at].skin, render3d::SkinPattern::k_milk_shell);
            EXPECT_EQ(draws[at].glow_share, k_core_dome_glow_share);
            expectDrawOnFrame(draws[at++], *table.shell_mesh[s][i], part.frame_origin,
                              part.frame_right, part.frame_up, part.frame_forward);
        }
    }
    for (HandPose const* hand : {&hands.left, &hands.right}) {
        for (std::size_t p = 0; p < k_hand_part_count; ++p) {
            SCOPED_TRACE(p);
            ASSERT_LT(at, draws.size());
            EXPECT_FALSE(draws[at].translucent);
            EXPECT_EQ(draws[at].glow_share, 1.0f);
            WeaponBoxPose const& box = hand->parts[p];
            expectDrawOnFrame(draws[at++], table.hand_mesh[s][p], box.center, box.right, box.up,
                              box.forward);
        }
    }
    EXPECT_EQ(at, draws.size());
}

constexpr std::array<suit::SuitType, 3> k_mesh_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

TEST(SuitMeshDrawsTest, TheWholeSuitDrawsEveryPartButTheHandsThenItsArmourThenFourteenHandBoxes) {
    SuitMeshTable const table = madeUpSuitMeshTable();
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = meshAgent(suit);
        WeaponAim const aim = egoAim(state);
        TickPoint const now = tickFromNanos(k_pose_ns);
        for (BodyMotion const& motion : meshMotions()) {
            std::vector<SuitMeshDraw> const draws = suitMeshDraws(
                state, AgentPresentation{}, aim, now, motion, table, SuitMeshScope::k_whole, true);
            std::size_t armour = 0;
            for (std::size_t i = 0; i < k_body_part_max; ++i) {
                bool const hand = suitBody(suit)[i].kind == BodyPartKind::k_hand;
                if (!hand && table.armor_mesh[static_cast<std::size_t>(suit)][i]) ++armour;
            }
            EXPECT_EQ(draws.size(), (k_body_part_max - 2) + armour + (2 * k_hand_part_count));
            expectDocumentedDraws(state, aim, now, motion, table, SuitMeshScope::k_whole, true,
                                  draws);
        }
    }
}

void expectSameCarryFrame(render3d::CarryFrame const& got, render3d::CarryFrame const& want) {
    EXPECT_QUANTITY_NEAR(got.origin.x, want.origin.x, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(got.origin.y, want.origin.y, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(got.origin.z, want.origin.z, 1e-9 * mm);
    for (auto const& [g, w] : {std::pair{got.right, want.right}, std::pair{got.up, want.up},
                               std::pair{got.forward, want.forward}}) {
        EXPECT_NEAR(g.x, w.x, 1e-12);
        EXPECT_NEAR(g.y, w.y, 1e-12);
        EXPECT_NEAR(g.z, w.z, 1e-12);
    }
}

TEST(SuitMeshDrawsTest, ExactlyThePelvisDrawsCarryTheSeatCarryOfTheSamePoses) {
    SuitMeshTable table = madeUpSuitMeshTable();
    for (suit::SuitType const suit : k_mesh_suits) {
        auto const s = static_cast<std::size_t>(suit);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (suitBody(suit)[i].kind == BodyPartKind::k_pelvis) {
                table.armor_mesh[s][i] = (1000 * s) + 100 + i;
                table.shell_mesh[s][i] = (1000 * s) + 300 + i;
            }
        }
    }
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        auto const s = static_cast<std::size_t>(suit);
        PlayerState const state = meshAgent(suit);
        WeaponAim const aim = egoAim(state);
        TickPoint const now = tickFromNanos(k_pose_ns);
        for (BodyMotion const& motion : meshMotions()) {
            render3d::SeatCarry const want =
                render3d::seatCarryFrames(suit, posedBodyPartPoses(state, aim, now, motion));
            for (SuitMeshScope const scope :
                 {SuitMeshScope::k_whole, SuitMeshScope::k_first_person_body,
                  SuitMeshScope::k_first_person_arms}) {
                std::vector<SuitMeshDraw> const draws =
                    suitMeshDraws(state, AgentPresentation{}, aim, now, motion, table, scope, true);
                std::size_t pelvis_draws = 0;
                for (SuitMeshDraw const& draw : draws) {
                    std::size_t const local = draw.mesh - (1000 * s);
                    bool const hand = local >= 200 && local < 300;
                    bool const pelvis =
                        !hand && suitBody(suit)[local % 100].kind == BodyPartKind::k_pelvis;
                    SCOPED_TRACE(draw.mesh);
                    ASSERT_EQ(draw.carry.has_value(), pelvis);
                    if (!pelvis) continue;
                    ++pelvis_draws;
                    expectSameCarryFrame(draw.carry->right, want.right);
                    expectSameCarryFrame(draw.carry->left, want.left);
                }
                // Base, armour and shell of the pelvis wherever the scope draws the pelvis.
                EXPECT_EQ(pelvis_draws, scope == SuitMeshScope::k_first_person_arms ? 0u : 3u);
            }
        }
    }
}

TEST(SuitMeshDrawsTest, WithoutArmourNoArmourMeshIsDrawn) {
    SuitMeshTable const table = madeUpSuitMeshTable();
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = meshAgent(suit);
        WeaponAim const aim = egoAim(state);
        TickPoint const now = tickFromNanos(k_pose_ns);
        for (SuitMeshScope const scope :
             {SuitMeshScope::k_whole, SuitMeshScope::k_first_person_arms,
              SuitMeshScope::k_first_person_body}) {
            std::vector<SuitMeshDraw> const draws = suitMeshDraws(
                state, AgentPresentation{}, aim, now, BodyMotion{}, table, scope, false);
            for (SuitMeshDraw const& draw : draws) {
                for (auto const& row : table.armor_mesh) {
                    for (std::optional<std::size_t> const& armour : row) {
                        if (armour) EXPECT_NE(draw.mesh, *armour);
                    }
                }
            }
            expectDocumentedDraws(state, aim, now, BodyMotion{}, table, scope, false, draws);
        }
    }
}

// For each faction: with the armour layer drawn every base and armour draw carries the faction's
// pattern, without it none does; hand draws never do (the table's indices are disjoint).
TEST(SuitMeshDrawsTest, EveryNonHandDrawCarriesTheFactionsPatternExactlyWithArmour) {
    for (Faction const faction : {Faction::k_merc, Faction::k_core, Faction::k_deep}) {
        SCOPED_TRACE(factionIndex(faction));
        SuitMeshTable table = madeUpSuitMeshTable();
        table.faction = faction;
        render3d::SkinPattern const pattern =
            render3d::drawPatternOf(factionStyle(faction).mesh.skin);
        for (suit::SuitType const suit : k_mesh_suits) {
            SCOPED_TRACE(suit::name(suit));
            auto const s = static_cast<std::size_t>(suit);
            PlayerState const state = meshAgent(suit);
            for (SuitMeshScope const scope :
                 {SuitMeshScope::k_whole, SuitMeshScope::k_first_person_arms,
                  SuitMeshScope::k_first_person_body}) {
                for (bool const armor : {false, true}) {
                    std::vector<SuitMeshDraw> const draws =
                        suitMeshDraws(state, AgentPresentation{}, egoAim(state),
                                      tickFromNanos(k_pose_ns), BodyMotion{}, table, scope, armor);
                    std::size_t hands = 0;
                    std::size_t bases = 0;
                    std::size_t armours = 0;
                    for (SuitMeshDraw const& draw : draws) {
                        bool const hand = std::ranges::find(table.hand_mesh[s], draw.mesh) !=
                                          table.hand_mesh[s].end();
                        bool const armour = std::ranges::find(table.armor_mesh[s], draw.mesh) !=
                                            table.armor_mesh[s].end();
                        (hand ? hands : armour ? armours : bases) += 1;
                        render3d::SkinPattern const want =
                            armor && !hand ? pattern : render3d::SkinPattern::k_none;
                        EXPECT_EQ(draw.skin, want) << draw.mesh;
                    }
                    EXPECT_GT(hands, 0u);
                    EXPECT_GT(bases, 0u);
                    EXPECT_EQ(armours > 0, armor);
                }
            }
        }
    }
}

// The faction picks the pattern only: the draw list keeps its meshes, frames and order.
TEST(SuitMeshDrawsTest, TheDrawListIsTheDocumentedOneForEveryFaction) {
    for (Faction const faction : {Faction::k_merc, Faction::k_core, Faction::k_deep}) {
        SCOPED_TRACE(factionIndex(faction));
        SuitMeshTable table = madeUpSuitMeshTable();
        table.faction = faction;
        PlayerState const state = meshAgent(suit::SuitType::k_medium);
        WeaponAim const aim = egoAim(state);
        TickPoint const now = tickFromNanos(k_pose_ns);
        std::vector<SuitMeshDraw> const draws =
            suitMeshDraws(state, AgentPresentation{}, aim, now, BodyMotion{}, table,
                          SuitMeshScope::k_whole, true);
        expectDocumentedDraws(state, aim, now, BodyMotion{}, table, SuitMeshScope::k_whole, true,
                              draws);
    }
}

// --- helmetOpticsDraw ---

TEST(HelmetOpticsDrawTest, ATableWithoutAnOpticsMeshGivesNothing) {
    SuitMeshTable const table = madeUpSuitMeshTable();
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        PlayerState const state = meshAgent(suit);
        EXPECT_FALSE(helmetOpticsDraw(state, AgentPresentation{}, egoAim(state),
                                      tickFromNanos(k_pose_ns), BodyMotion{}, table)
                         .has_value());
    }
}

TEST(HelmetOpticsDrawTest, AnOpticsMeshOfAnotherSuitGivesNothing) {
    SuitMeshTable table = madeUpSuitMeshTable();
    table.optics_mesh[static_cast<std::size_t>(suit::SuitType::k_heavy)] = 4242;
    PlayerState const state = meshAgent(suit::SuitType::k_light);
    EXPECT_FALSE(helmetOpticsDraw(state, AgentPresentation{}, egoAim(state),
                                  tickFromNanos(k_pose_ns), BodyMotion{}, table)
                     .has_value());
}

// Standing and with the head pitched: the optics ride exactly the head's base draw.
TEST(HelmetOpticsDrawTest, TheOpticsMeshTakesTheFrameOfTheHeadsBaseDraw) {
    constexpr std::size_t k_optics = 4242;
    for (suit::SuitType const suit : k_mesh_suits) {
        for (BodyMotion const& motion : meshMotions()) {
            SCOPED_TRACE(static_cast<int>(suit));
            SuitMeshTable table = madeUpSuitMeshTable();
            auto const s = static_cast<std::size_t>(suit);
            table.optics_mesh[s] = k_optics;
            table.faction = Faction::k_core;
            PlayerState const state = meshAgent(suit);
            WeaponAim const aim = egoAim(state);
            TickPoint const now = tickFromNanos(k_pose_ns);
            std::optional<SuitMeshDraw> const optics =
                helmetOpticsDraw(state, AgentPresentation{}, aim, now, motion, table);
            ASSERT_TRUE(optics.has_value());
            EXPECT_EQ(optics->skin, render3d::SkinPattern::k_glass_orb);

            BodyPartPoses const parts = posedBodyPartPoses(state, aim, now, motion);
            std::size_t head = parts.count;
            for (std::size_t i = 0; i < parts.count; ++i) {
                if (parts.parts[i].kind == BodyPartKind::k_head) head = i;
            }
            ASSERT_LT(head, parts.count);
            std::vector<SuitMeshDraw> const draws = suitMeshDraws(
                state, AgentPresentation{}, aim, now, motion, table, SuitMeshScope::k_whole, true);
            auto const base = std::ranges::find_if(draws, [&](SuitMeshDraw const& draw) {
                return draw.mesh == table.base_mesh[s][head];
            });
            ASSERT_NE(base, draws.end());
            expectDrawOnFrame(*optics, k_optics, base->origin, base->right, base->up,
                              base->forward);
        }
    }
}

// The table as the backend fills it: each faction's own helmet, read from the suit data.
TEST(HelmetOpticsDrawTest, BuiltFromTheSuitDataOnlyTwinDomesEyesAreGlassOrbs) {
    constexpr std::size_t k_optics = 4242;
    for (Faction const faction : {Faction::k_merc, Faction::k_core, Faction::k_deep}) {
        SCOPED_TRACE(factionIndex(faction));
        HelmetStyle const helmet = factionStyle(faction).mesh.helmet;
        for (suit::SuitType const suit : k_mesh_suits) {
            SCOPED_TRACE(suit::name(suit));
            SuitMeshTable table = madeUpSuitMeshTable();
            table.faction = faction;
            bool const has_optics =
                !render3d::buildHelmetStyleMeshes(suit, helmet).optics.vertices.empty();
            if (has_optics) table.optics_mesh[static_cast<std::size_t>(suit)] = k_optics;
            PlayerState const state = meshAgent(suit);
            std::optional<SuitMeshDraw> const optics =
                helmetOpticsDraw(state, AgentPresentation{}, egoAim(state),
                                 tickFromNanos(k_pose_ns), BodyMotion{}, table);
            ASSERT_EQ(optics.has_value(), has_optics);
            EXPECT_EQ(has_optics, faction != Faction::k_deep);
            if (!has_optics) continue;
            EXPECT_EQ(optics->skin, faction == Faction::k_core ? render3d::SkinPattern::k_glass_orb
                                                               : render3d::SkinPattern::k_none);
        }
    }
}

// The helmet of the table's faction decides, not the mesh it happens to hold.
TEST(HelmetOpticsDrawTest, AnyOpticsMeshOnAnotherHelmetStaysPlain) {
    for (Faction const faction : {Faction::k_merc, Faction::k_deep}) {
        SCOPED_TRACE(factionIndex(faction));
        SuitMeshTable table = madeUpSuitMeshTable();
        table.faction = faction;
        table.optics_mesh[static_cast<std::size_t>(suit::SuitType::k_medium)] = 4242;
        PlayerState const state = meshAgent(suit::SuitType::k_medium);
        std::optional<SuitMeshDraw> const optics =
            helmetOpticsDraw(state, AgentPresentation{}, egoAim(state), tickFromNanos(k_pose_ns),
                             BodyMotion{}, table);
        ASSERT_TRUE(optics.has_value());
        EXPECT_EQ(optics->skin, render3d::SkinPattern::k_none);
    }
}

TEST(SuitMeshDrawsTest, NoDrawUsesAHandsBaseMesh) {
    SuitMeshTable const table = madeUpSuitMeshTable();
    for (suit::SuitType const suit : k_mesh_suits) {
        auto const s = static_cast<std::size_t>(suit);
        PlayerState const state = meshAgent(suit);
        for (SuitMeshScope const scope :
             {SuitMeshScope::k_whole, SuitMeshScope::k_first_person_arms,
              SuitMeshScope::k_first_person_body}) {
            for (bool const armor : {false, true}) {
                std::vector<SuitMeshDraw> const draws =
                    suitMeshDraws(state, AgentPresentation{}, egoAim(state),
                                  tickFromNanos(k_pose_ns), BodyMotion{}, table, scope, armor);
                for (std::size_t i = 0; i < k_body_part_max; ++i) {
                    if (suitBody(suit)[i].kind != BodyPartKind::k_hand) continue;
                    for (SuitMeshDraw const& draw : draws) {
                        EXPECT_NE(draw.mesh, table.base_mesh[s][i]) << suit::name(suit);
                    }
                }
            }
        }
    }
}

TEST(SuitMeshDrawsTest, FirstPersonArmsDrawTheFourArmPartKindsThenTheHands) {
    SuitMeshTable const table = madeUpSuitMeshTable();
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = meshAgent(suit);
        WeaponAim const aim = egoAim(state);
        TickPoint const now = tickFromNanos(k_pose_ns);
        for (bool const armor : {false, true}) {
            for (BodyMotion const& motion : meshMotions()) {
                std::vector<SuitMeshDraw> const draws =
                    suitMeshDraws(state, AgentPresentation{}, aim, now, motion, table,
                                  SuitMeshScope::k_first_person_arms, armor);
                expectDocumentedDraws(state, aim, now, motion, table,
                                      SuitMeshScope::k_first_person_arms, armor, draws);
            }
        }
    }
}

// `madeUpSuitMeshTable` with a shell on every part, the hands' too, on parts with and without
// armour: shell 1000 s + 400 + i.
SuitMeshTable shelledSuitMeshTable() {
    SuitMeshTable table = madeUpSuitMeshTable();
    for (std::size_t s = 0; s < SuitMeshTable::k_suits; ++s) {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            table.shell_mesh[s][i] = (1000 * s) + 400 + i;
        }
    }
    return table;
}

// The part kind of every draw of `state` in `scope` that uses a shell of `table`.
std::vector<BodyPartKind> shellDrawKinds(PlayerState const& state, SuitMeshTable const& table,
                                         SuitMeshScope scope, bool armor) {
    auto const s = static_cast<std::size_t>(state.spawn.suit_type);
    WeaponAim const aim = egoAim(state);
    TickPoint const now = tickFromNanos(k_pose_ns);
    BodyPartPoses const parts = posedBodyPartPoses(state, aim, now, BodyMotion{});
    std::vector<BodyPartKind> kinds;
    for (SuitMeshDraw const& draw :
         suitMeshDraws(state, AgentPresentation{}, aim, now, BodyMotion{}, table, scope, armor)) {
        for (std::size_t i = 0; i < parts.count; ++i) {
            if (table.shell_mesh[s][i] == draw.mesh) kinds.push_back(parts.parts[i].kind);
        }
    }
    return kinds;
}

constexpr std::array<SuitMeshScope, 3> k_mesh_scopes = {
    SuitMeshScope::k_whole, SuitMeshScope::k_first_person_arms, SuitMeshScope::k_first_person_body};

TEST(SuitMeshDrawsShellTest, AShellDrawFollowsItsPartsLayersTranslucentAndMilky) {
    SuitMeshTable const table = shelledSuitMeshTable();
    ASSERT_NE(render3d::drawPatternOf(factionStyle(table.faction).mesh.skin),
              render3d::SkinPattern::k_none);
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = meshAgent(suit);
        WeaponAim const aim = egoAim(state);
        TickPoint const now = tickFromNanos(k_pose_ns);
        for (BodyMotion const& motion : meshMotions()) {
            for (SuitMeshScope const scope : k_mesh_scopes) {
                expectDocumentedDraws(state, aim, now, motion, table, scope, true,
                                      suitMeshDraws(state, AgentPresentation{}, aim, now, motion,
                                                    table, scope, true));
            }
        }
    }
}

TEST(SuitMeshDrawsShellTest, WithoutArmourNoShellIsDrawnInAnyScope) {
    SuitMeshTable const table = shelledSuitMeshTable();
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = meshAgent(suit);
        for (SuitMeshScope const scope : k_mesh_scopes) {
            EXPECT_TRUE(shellDrawKinds(state, table, scope, false).empty());
            for (SuitMeshDraw const& draw :
                 suitMeshDraws(state, AgentPresentation{}, egoAim(state), tickFromNanos(k_pose_ns),
                               BodyMotion{}, table, scope, false)) {
                EXPECT_FALSE(draw.translucent);
            }
        }
    }
}

TEST(SuitMeshDrawsShellTest, ATableWithoutShellsMakesNoTranslucentDraw) {
    SuitMeshTable const table = madeUpSuitMeshTable();
    PlayerState const state = meshAgent(suit::SuitType::k_heavy);
    for (SuitMeshDraw const& draw :
         suitMeshDraws(state, AgentPresentation{}, egoAim(state), tickFromNanos(k_pose_ns),
                       BodyMotion{}, table, SuitMeshScope::k_whole, true)) {
        EXPECT_FALSE(draw.translucent);
    }
}

TEST(SuitMeshDrawsShellTest, TheFirstPersonBodyDrawsNoHeadOrJawShell) {
    SuitMeshTable const table = shelledSuitMeshTable();
    PlayerState const state = meshAgent(suit::SuitType::k_heavy);
    std::vector<BodyPartKind> const kinds =
        shellDrawKinds(state, table, SuitMeshScope::k_first_person_body, true);
    EXPECT_FALSE(kinds.empty());
    EXPECT_EQ(std::ranges::count(kinds, BodyPartKind::k_head), 0);
    EXPECT_EQ(std::ranges::count(kinds, BodyPartKind::k_jaw), 0);
    EXPECT_EQ(std::ranges::count(shellDrawKinds(state, table, SuitMeshScope::k_whole, true),
                                 BodyPartKind::k_head),
              1);
}

TEST(SuitMeshDrawsShellTest, TheFirstPersonArmsDrawBothShoulderShells) {
    SuitMeshTable const table = shelledSuitMeshTable();
    PlayerState const state = meshAgent(suit::SuitType::k_heavy);
    EXPECT_EQ(
        std::ranges::count(shellDrawKinds(state, table, SuitMeshScope::k_first_person_arms, true),
                           BodyPartKind::k_shoulder_joint),
        2);
}

// The upper arms are part of the first-person arms: some draw sits on a `k_upper_arm` frame.
TEST(SuitMeshDrawsTest, FirstPersonArmsIncludeAnUpperArmDraw) {
    SuitMeshTable const table = madeUpSuitMeshTable();
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        auto const s = static_cast<std::size_t>(suit);
        PlayerState const state = meshAgent(suit);
        WeaponAim const aim = egoAim(state);
        TickPoint const now = tickFromNanos(k_pose_ns);
        BodyPartPoses const parts = posedBodyPartPoses(state, aim, now, BodyMotion{});
        for (bool const armor : {false, true}) {
            std::vector<SuitMeshDraw> const draws =
                suitMeshDraws(state, AgentPresentation{}, aim, now, BodyMotion{}, table,
                              SuitMeshScope::k_first_person_arms, armor);
            bool found = false;
            for (std::size_t i = 0; i < parts.count; ++i) {
                if (parts.parts[i].kind != BodyPartKind::k_upper_arm) continue;
                for (SuitMeshDraw const& draw : draws) {
                    if (draw.mesh == table.base_mesh[s][i]) found = true;
                }
            }
            EXPECT_TRUE(found) << armor;
        }
    }
}

bool sameDraw(SuitMeshDraw const& a, SuitMeshDraw const& b) {
    return a.mesh == b.mesh && a.skin == b.skin &&
           std::abs((a.origin.x - b.origin.x).numerical_value_in(mm)) < k_tol_mm &&
           std::abs((a.origin.y - b.origin.y).numerical_value_in(mm)) < k_tol_mm &&
           std::abs((a.origin.z - b.origin.z).numerical_value_in(mm)) < k_tol_mm;
}

// The headless body is the whole list with the head and jaw draws removed, in the same order.
TEST(SuitMeshDrawsTest, FirstPersonBodyIsTheWholeSuitWithoutHeadAndJawDraws) {
    SuitMeshTable const table = madeUpSuitMeshTable();
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        auto const s = static_cast<std::size_t>(suit);
        PlayerState const state = meshAgent(suit);
        WeaponAim const aim = egoAim(state);
        TickPoint const now = tickFromNanos(k_pose_ns);
        for (bool const armor : {false, true}) {
            for (BodyMotion const& motion : meshMotions()) {
                BodyPartPoses const parts = posedBodyPartPoses(state, aim, now, motion);
                std::vector<std::size_t> dropped;
                for (std::size_t i = 0; i < parts.count; ++i) {
                    BodyPartKind const kind = parts.parts[i].kind;
                    if (kind != BodyPartKind::k_head && kind != BodyPartKind::k_jaw) continue;
                    dropped.push_back(table.base_mesh[s][i]);
                    if (table.armor_mesh[s][i]) dropped.push_back(*table.armor_mesh[s][i]);
                }
                ASSERT_FALSE(dropped.empty());
                std::vector<SuitMeshDraw> const whole =
                    suitMeshDraws(state, AgentPresentation{}, aim, now, motion, table,
                                  SuitMeshScope::k_whole, armor);
                std::vector<SuitMeshDraw> want;
                for (SuitMeshDraw const& draw : whole) {
                    if (std::ranges::find(dropped, draw.mesh) == dropped.end()) {
                        want.push_back(draw);
                    }
                }
                std::vector<SuitMeshDraw> const body =
                    suitMeshDraws(state, AgentPresentation{}, aim, now, motion, table,
                                  SuitMeshScope::k_first_person_body, armor);
                ASSERT_EQ(body.size(), want.size());
                for (std::size_t k = 0; k < body.size(); ++k) {
                    SCOPED_TRACE(k);
                    expectDrawOnFrame(body[k], want[k].mesh, want[k].origin, want[k].right,
                                      want[k].up, want[k].forward);
                    EXPECT_EQ(body[k].skin, want[k].skin);
                }
                expectDocumentedDraws(state, aim, now, motion, table,
                                      SuitMeshScope::k_first_person_body, armor, body);
            }
        }
    }
}

TEST(SuitMeshDrawsTest, FirstPersonBodyIsNonEmptyAndContainsEveryFirstPersonArmsDraw) {
    SuitMeshTable const table = madeUpSuitMeshTable();
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = meshAgent(suit);
        WeaponAim const aim = egoAim(state);
        TickPoint const now = tickFromNanos(k_pose_ns);
        for (bool const armor : {false, true}) {
            std::vector<SuitMeshDraw> const body =
                suitMeshDraws(state, AgentPresentation{}, aim, now, BodyMotion{}, table,
                              SuitMeshScope::k_first_person_body, armor);
            std::vector<SuitMeshDraw> const arms =
                suitMeshDraws(state, AgentPresentation{}, aim, now, BodyMotion{}, table,
                              SuitMeshScope::k_first_person_arms, armor);
            EXPECT_FALSE(body.empty());
            for (SuitMeshDraw const& arm : arms) {
                EXPECT_TRUE(std::ranges::any_of(body, [&](SuitMeshDraw const& d) {
                    return sameDraw(d, arm);
                })) << arm.mesh;
            }
        }
    }
}

// --- fullValueColor: same hue at full value, never lifted toward white, alpha kept.

TEST(FullValueColorTest, ScalesTheLargestChannelToOneAndKeepsTheRatiosAndAlpha) {
    SDL_FColor const c = fullValueColor(RenderColor{0.2f, 0.4f, 0.1f, 0.5f});
    EXPECT_FLOAT_EQ(c.g, 1.0f);
    EXPECT_FLOAT_EQ(c.r, 0.5f);
    EXPECT_FLOAT_EQ(c.b, 0.25f);
    EXPECT_FLOAT_EQ(c.a, 0.5f);
}

TEST(FullValueColorTest, AZeroChannelStaysZero) {
    SDL_FColor const c = fullValueColor(RenderColor{0.0f, 0.0f, 0.3f, 1.0f});
    EXPECT_FLOAT_EQ(c.r, 0.0f);
    EXPECT_FLOAT_EQ(c.g, 0.0f);
    EXPECT_FLOAT_EQ(c.b, 1.0f);
}

TEST(FullValueColorTest, AnAlreadyFullValueColourIsUnchanged) {
    SDL_FColor const c = fullValueColor(RenderColor{1.0f, 0.3f, 0.6f, 0.8f});
    EXPECT_FLOAT_EQ(c.r, 1.0f);
    EXPECT_FLOAT_EQ(c.g, 0.3f);
    EXPECT_FLOAT_EQ(c.b, 0.6f);
    EXPECT_FLOAT_EQ(c.a, 0.8f);
}

TEST(FullValueColorTest, BlackBecomesWhiteWithItsAlpha) {
    SDL_FColor const c = fullValueColor(RenderColor{0.0f, 0.0f, 0.0f, 0.25f});
    EXPECT_FLOAT_EQ(c.r, 1.0f);
    EXPECT_FLOAT_EQ(c.g, 1.0f);
    EXPECT_FLOAT_EQ(c.b, 1.0f);
    EXPECT_FLOAT_EQ(c.a, 0.25f);
}

// --- tubeDrawSegments (the drawn tubes of every suit model) ---

// Every suit's tubes at rest with its default loadout, aimed by `egoAim`.
std::vector<TubeCurve> restTubes(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    return tubeCurves(state, egoAim(state), tickFromNanos(k_pose_ns));
}

void expectPointNear(Vec3<double> const& want, Vec3<double> const& got, double tol) {
    EXPECT_NEAR(want.x, got.x, tol);
    EXPECT_NEAR(want.y, got.y, tol);
    EXPECT_NEAR(want.z, got.z, tol);
}

TEST(TubeDrawSegmentsTest, EverySuitHasTubesCutIntoAContinuousChainAlongTheCurve) {
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<TubeCurve> const tubes = restTubes(suit);
        EXPECT_FALSE(tubes.empty());
        for (TubeCurve const& curve : tubes) {
            for (bool const flatten : {false, true}) {
                std::vector<TubeDrawSegment> const pieces = tubeDrawSegments(curve, flatten);
                ASSERT_EQ(pieces.size(), k_tube_draw_segments + k_tube_bend_draw_segments);
                double const n = static_cast<double>(k_tube_draw_segments);
                double const m = static_cast<double>(k_tube_bend_draw_segments);
                double const share = curve.shape.leg_share;
                auto const at = [&](std::size_t k) {
                    double const i = static_cast<double>(k);
                    return k <= k_tube_draw_segments ? share * i / n
                                                     : share + ((1.0 - share) * (i - n) / m);
                };
                expectPointNear(tubeCurvePoint(curve, 0.0), pieces.front().start, 1e-9);
                expectPointNear(tubeCurvePoint(curve, 1.0), pieces.back().end, 1e-9);
                for (std::size_t i = 0; i < pieces.size(); ++i) {
                    expectPointNear(tubeCurvePoint(curve, at(i)), pieces[i].start, 1e-9);
                    expectPointNear(tubeCurvePoint(curve, at(i + 1)), pieces[i].end, 1e-9);
                    if (i > 0) expectPointNear(pieces[i - 1].end, pieces[i].start, 1e-9);
                }
            }
        }
    }
}

TEST(TubeDrawSegmentsTest, EachPiecesSectionFrameIsUnitAndOrthogonalAndTransportedSmoothly) {
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        for (TubeCurve const& curve : restTubes(suit)) {
            std::vector<TubeDrawSegment> const pieces = tubeDrawSegments(curve, true);
            for (std::size_t i = 0; i < pieces.size(); ++i) {
                TubeDrawSegment const& s = pieces[i];
                Vec3<double> const axis = normalized(s.end - s.start);
                EXPECT_NEAR(magnitude(s.across), 1.0, 1e-9);
                EXPECT_NEAR(magnitude(s.normal), 1.0, 1e-9);
                EXPECT_NEAR(dot(s.across, s.normal), 0.0, 1e-9);
                EXPECT_NEAR(dot(s.across, axis), 0.0, 1e-9);
                EXPECT_NEAR(dot(s.normal, axis), 0.0, 1e-9);
                // The normal is the previous one made orthogonal to this piece, so a stripe on
                // it never flips to the far side between two joints.
                if (i > 0) EXPECT_GT(dot(s.normal, pieces[i - 1].normal), 0.0) << i;
            }
        }
    }
}

TEST(TubeDrawSegmentsTest, TheRoundModelIsRoundAndTheMeshModelFlattensOnlyItsBase) {
    for (suit::SuitType const suit : k_mesh_suits) {
        SCOPED_TRACE(suit::name(suit));
        for (TubeCurve const& curve : restTubes(suit)) {
            double const r = curve.radius_mm;
            for (TubeDrawSegment const& s : tubeDrawSegments(curve, false)) {
                EXPECT_DOUBLE_EQ(s.half_width_mm, r);
                EXPECT_DOUBLE_EQ(s.half_depth_mm, r);
            }
            std::vector<TubeDrawSegment> const flat = tubeDrawSegments(curve, true);
            for (std::size_t i = 0; i < flat.size(); ++i) {
                TubeDrawSegment const& s = flat[i];
                // The same area as the round section.
                EXPECT_NEAR(s.half_width_mm * s.half_depth_mm, r * r, 1e-9 * r * r) << i;
                double const share =
                    std::min(1.0, static_cast<double>(i) / k_tube_flatten_segments);
                double const w = curve.base_flatten + ((1.0 - curve.base_flatten) * share);
                EXPECT_NEAR(s.half_width_mm / s.half_depth_mm, w, 1e-9) << i;
                if (i >= k_tube_flatten_segments) {
                    EXPECT_NEAR(s.half_width_mm, s.half_depth_mm, 1e-9) << i;
                }
            }
        }
    }
}

TEST(TubeDrawConstantsTest, TheFlattenedBaseIsShorterThanTheTube) {
    EXPECT_LT(k_tube_flatten_segments, k_tube_draw_segments);
}

// --- tubeArmSkinRings (the skin rings of a mesh-model striped tube) ---

Vec3<double> ringVec(render3d::Vec3 const& v) { return {v.x, v.y, v.z}; }

// A curved tube with a flattened base, built by hand.
TubeCurve curvedFlatTube() {
    TubeCurve curve{};
    Vec3<double> const end{200.0, 50.0, 20.0};
    curve.shape.leg_mm = {Vec3<double>{0.0, 0.0, 0.0}, Vec3<double>{60.0, 10.0, 40.0},
                          Vec3<double>{140.0, -30.0, 90.0}, end};
    curve.shape.bend_mm = {end, end, end, end};
    curve.shape.leg_share = 1.0;
    curve.shape.bend_rad = 0.0;
    curve.radius_mm = 12.0;
    curve.base_flatten = 0.5;
    return curve;
}

// A single hand-built piece along +x.
TubeDrawSegment handPiece() {
    return TubeDrawSegment{.start = {1.0, 2.0, 3.0},
                           .end = {11.0, 2.0, 3.0},
                           .across = {0.0, -1.0, 0.0},
                           .normal = {0.0, 0.0, 1.0},
                           .half_width_mm = 7.0,
                           .half_depth_mm = 3.0};
}

TEST(TubeArmSkinRingsTest, NoPiecesGiveNoRing) {
    EXPECT_TRUE(tubeArmSkinRings(std::span<TubeDrawSegment const>{}).empty());
}

TEST(TubeArmSkinRingsTest, OnePieceGivesTwoRingsAtItsStartAndEnd) {
    TubeDrawSegment const piece = handPiece();
    std::array<TubeDrawSegment, 1> const pieces = {piece};
    std::vector<render3d::TubeRing> const rings = tubeArmSkinRings(pieces);
    ASSERT_EQ(rings.size(), 2U);
    expectPointNear(piece.start, ringVec(rings[0].center_mm), 1e-12);
    expectPointNear(piece.end, ringVec(rings[1].center_mm), 1e-12);
    for (render3d::TubeRing const& ring : rings) {
        expectPointNear(piece.across * piece.half_width_mm, ringVec(ring.across_mm), 1e-12);
        expectPointNear(piece.normal * piece.half_depth_mm, ringVec(ring.normal_mm), 1e-12);
    }
}

TEST(TubeArmSkinRingsTest, AFullTubeGivesOneRingPerPieceStartAndOneAtTheEnd) {
    std::vector<TubeDrawSegment> const pieces = tubeDrawSegments(curvedFlatTube(), true);
    std::size_t const n = pieces.size();
    std::vector<render3d::TubeRing> const rings = tubeArmSkinRings(pieces);
    ASSERT_EQ(rings.size(), k_tube_draw_segments + k_tube_bend_draw_segments + 1);
    for (std::size_t j = 0; j <= n; ++j) {
        SCOPED_TRACE(j);
        TubeDrawSegment const& s = pieces[std::min(j, n - 1)];
        expectPointNear(j < n ? s.start : s.end, ringVec(rings[j].center_mm), 1e-9);
        expectPointNear(s.across * s.half_width_mm, ringVec(rings[j].across_mm), 1e-9);
        expectPointNear(s.normal * s.half_depth_mm, ringVec(rings[j].normal_mm), 1e-9);
        EXPECT_NEAR(magnitude(ringVec(rings[j].across_mm)), s.half_width_mm,
                    1e-9 * s.half_width_mm);
        EXPECT_NEAR(magnitude(ringVec(rings[j].normal_mm)), s.half_depth_mm,
                    1e-9 * s.half_depth_mm);
    }
}

TEST(TubeArmSkinRingsTest, RingsFaceAgainstTheNextRingAndHaveOrthogonalAxes) {
    std::vector<render3d::TubeRing> const rings =
        tubeArmSkinRings(tubeDrawSegments(curvedFlatTube(), true));
    ASSERT_FALSE(rings.empty());
    for (std::size_t j = 0; j < rings.size(); ++j) {
        SCOPED_TRACE(j);
        Vec3<double> const a = ringVec(rings[j].across_mm);
        Vec3<double> const b = ringVec(rings[j].normal_mm);
        EXPECT_NEAR(dot(a, b), 0.0, 1e-9 * magnitude(a) * magnitude(b));
        if (j + 1 < rings.size()) {
            Vec3<double> const step = ringVec(rings[j + 1].center_mm) - ringVec(rings[j].center_mm);
            if (magnitude(step) > 1e-9) EXPECT_LT(dot(cross(a, b), step), 0.0);
        }
    }
}

TEST(TubeArmSkinRingsTest, AFlattenedBaseRoundsOutByTheFlattenPiece) {
    std::vector<render3d::TubeRing> const rings =
        tubeArmSkinRings(tubeDrawSegments(curvedFlatTube(), true));
    ASSERT_EQ(rings.size(), k_tube_draw_segments + k_tube_bend_draw_segments + 1);
    double const w0 = magnitude(ringVec(rings[0].across_mm));
    double const d0 = magnitude(ringVec(rings[0].normal_mm));
    EXPECT_GT(std::abs(w0 - d0), 1e-6 * d0);
    for (std::size_t j = k_tube_flatten_segments; j < rings.size(); ++j) {
        double const w = magnitude(ringVec(rings[j].across_mm));
        double const d = magnitude(ringVec(rings[j].normal_mm));
        EXPECT_NEAR(w, d, 1e-9 * d) << j;
    }
}

TEST(TubeArmSkinRingsSmokeTest, MediumSuitTubesAtRestGiveFullRingsInsideTheirControlHull) {
    std::vector<TubeCurve> const tubes = restTubes(suit::SuitType::k_medium);
    ASSERT_FALSE(tubes.empty());
    for (TubeCurve const& curve : tubes) {
        std::vector<render3d::TubeRing> const rings =
            tubeArmSkinRings(tubeDrawSegments(curve, true));
        EXPECT_EQ(rings.size(), k_tube_draw_segments + k_tube_bend_draw_segments + 1);
        Vec3<double> lo = curve.shape.leg_mm[0];
        Vec3<double> hi = curve.shape.leg_mm[0];
        for (auto const& span : {curve.shape.leg_mm, curve.shape.bend_mm}) {
            for (Vec3<double> const& c : span) {
                lo = {std::min(lo.x, c.x), std::min(lo.y, c.y), std::min(lo.z, c.z)};
                hi = {std::max(hi.x, c.x), std::max(hi.y, c.y), std::max(hi.z, c.z)};
            }
        }
        for (render3d::TubeRing const& ring : rings) {
            Vec3<double> const p = ringVec(ring.center_mm);
            EXPECT_GE(p.x, lo.x - 1e-9);
            EXPECT_GE(p.y, lo.y - 1e-9);
            EXPECT_GE(p.z, lo.z - 1e-9);
            EXPECT_LE(p.x, hi.x + 1e-9);
            EXPECT_LE(p.y, hi.y + 1e-9);
            EXPECT_LE(p.z, hi.z + 1e-9);
        }
    }
}

// ---- roundedBoxSolids ------------------------------------------------------------------

// A rounded box on a turned basis, off the origin.
WeaponPartPose roundedPart() {
    double const c = std::cos(0.4);
    double const s = std::sin(0.4);
    WeaponPartPose part{};
    part.shape = WeaponPartShape::k_rounded_box;
    part.pose.center = Vec3<Length>{100.0 * mm, -250.0 * mm, 1300.0 * mm};
    part.pose.forward = Vec3<double>{c, s, 0.0};
    part.pose.right = Vec3<double>{s, -c, 0.0};
    part.pose.up = Vec3<double>{0.0, 0.0, 1.0};
    part.pose.half_extents = Vec3<Length>{180.0 * mm, 40.0 * mm, 300.0 * mm};
    part.corner_radius = 30.0 * mm;
    return part;
}

void expectSameBasis(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    for (auto [x, y] :
         {std::pair{a.forward, b.forward}, std::pair{a.right, b.right}, std::pair{a.up, b.up}}) {
        EXPECT_NEAR(x.x, y.x, 1e-12);
        EXPECT_NEAR(x.y, y.y, 1e-12);
        EXPECT_NEAR(x.z, y.z, 1e-12);
    }
}

void expectSamePoint(Vec3<Length> const& a, Vec3<Length> const& b) {
    EXPECT_QUANTITY_NEAR(a.x, b.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(a.y, b.y, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(a.z, b.z, 1e-6 * mm);
}

TEST(RoundedBoxSolidsTest, TwoBoxesInsetByTheRadiusOnOneAxisEach) {
    WeaponPartPose const part = roundedPart();
    Length const r = part.corner_radius;
    Vec3<Length> const h = part.pose.half_extents;
    RoundedBoxSolids const solids = roundedBoxSolids(part);
    expectSamePoint(solids.boxes[0].center, part.pose.center);
    expectSamePoint(solids.boxes[1].center, part.pose.center);
    expectSameBasis(solids.boxes[0], part.pose);
    expectSameBasis(solids.boxes[1], part.pose);
    expectSamePoint(solids.boxes[0].half_extents, Vec3<Length>{h.x - r, h.y, h.z});
    expectSamePoint(solids.boxes[1].half_extents, Vec3<Length>{h.x, h.y - r, h.z});
}

TEST(RoundedBoxSolidsTest, FourCylindersAlongForwardAtTheInsetCornersInOrder) {
    WeaponPartPose const part = roundedPart();
    Length const r = part.corner_radius;
    Vec3<Length> const h = part.pose.half_extents;
    RoundedBoxSolids const solids = roundedBoxSolids(part);
    std::array<std::pair<double, double>, 4> const signs{
        {{-1.0, -1.0}, {-1.0, 1.0}, {1.0, -1.0}, {1.0, 1.0}}};
    for (std::size_t k = 0; k < 4; ++k) {
        auto const [sx, sy] = signs[k];
        WeaponBoxPose const& cyl = solids.cylinders[k];
        Vec3<Length> const expected =
            part.pose.center + part.pose.right * (sx * (h.x - r)) + part.pose.up * (sy * (h.y - r));
        expectSamePoint(cyl.center, expected);
        expectSamePoint(cyl.half_extents, Vec3<Length>{r, r, h.z});
        EXPECT_NEAR(dot(cyl.forward, part.pose.forward), 1.0, 1e-12) << k;
    }
}

TEST(RoundedBoxSolidsTest, TheUnionsBoundingBoxIsThePartsBox) {
    WeaponPartPose const part = roundedPart();
    RoundedBoxSolids const solids = roundedBoxSolids(part);
    // Extent of each solid along the part's own right/up/forward axes, from the part's centre.
    Length max_right = 0.0 * mm;
    Length max_up = 0.0 * mm;
    Length max_forward = 0.0 * mm;
    auto grow = [&](WeaponBoxPose const& s, Length rad_right, Length rad_up, Length len) {
        Vec3<Length> const d = s.center - part.pose.center;
        max_right = std::max(max_right, abs(dot(d, part.pose.right)) + rad_right);
        max_up = std::max(max_up, abs(dot(d, part.pose.up)) + rad_up);
        max_forward = std::max(max_forward, abs(dot(d, part.pose.forward)) + len);
    };
    for (WeaponBoxPose const& b : solids.boxes) {
        grow(b, b.half_extents.x, b.half_extents.y, b.half_extents.z);
    }
    for (WeaponBoxPose const& c : solids.cylinders) {
        grow(c, c.half_extents.x, c.half_extents.x, c.half_extents.z);
    }
    EXPECT_QUANTITY_NEAR(part.pose.half_extents.x, max_right, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(part.pose.half_extents.y, max_up, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(part.pose.half_extents.z, max_forward, 1e-6 * mm);
}

// --- the side arm's link ---

void expectSameBox(WeaponBoxPose const& want, WeaponBoxPose const& got) {
    for (auto const& [w, g] :
         {std::pair{want.center, got.center}, std::pair{want.half_extents, got.half_extents}}) {
        EXPECT_NEAR(w.x.numerical_value_in(mm), g.x.numerical_value_in(mm), k_tol_mm);
        EXPECT_NEAR(w.y.numerical_value_in(mm), g.y.numerical_value_in(mm), k_tol_mm);
        EXPECT_NEAR(w.z.numerical_value_in(mm), g.z.numerical_value_in(mm), k_tol_mm);
    }
    for (auto const& [w, g] : {std::pair{want.forward, got.forward},
                               std::pair{want.right, got.right}, std::pair{want.up, got.up}}) {
        EXPECT_NEAR(w.x, g.x, 1e-12);
        EXPECT_NEAR(w.y, g.y, 1e-12);
        EXPECT_NEAR(w.z, g.z, 1e-12);
    }
}

// Engaged at rest and on the arc (hand share below 1), then the link of the snap pose; nullopt
// with the gun settled in the hand.
TEST(SidearmHarnessDrawTest, IsTheLinkOfTheSnapPoseOnTheDrawnRightArm) {
    TickPoint const now = tickFromNanos(k_pose_ns);
    int checked = 0;
    for (suit::SuitType const suit : k_mesh_suits) {
        PlayerState state = meshAgent(suit);
        std::optional<InventorySlot> const side = sidearmSlot(state);
        if (!side.has_value()) continue;
        for (InventorySlot const current : {*side, InventorySlot::k_melee}) {
            state.live.slots.current = static_cast<std::uint8_t>(current);
            AgentPresentation presentation;
            presentation.previous_slot = state.live.slots.current;
            WeaponAim const aim = egoAim(state);
            for (BodyMotion const& motion : meshMotions()) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " current " +
                             std::to_string(static_cast<int>(current)));
                std::optional<SidearmSnapPose> const p =
                    sidearmSnapPoseOf(state, aim, now, motion, presentation);
                ASSERT_TRUE(p.has_value());
                std::optional<SidearmHarnessDraw> const draw =
                    sidearmHarnessDraw(state, presentation, aim, now, motion);
                std::optional<double> const share = sidearmHandShare(state, presentation, now);
                ASSERT_TRUE(share.has_value());
                if (*share >= 1.0) {
                    EXPECT_FALSE(draw.has_value());
                    ++checked;
                    continue;
                }
                ASSERT_TRUE(draw.has_value());
                for (std::size_t i = 0; i < p->ring.points.size(); ++i) {
                    Vec3<Length> const& a = p->ring.points[i];
                    Vec3<Length> const& b = draw->ring.points[i];
                    EXPECT_NEAR(a.x.numerical_value_in(mm), b.x.numerical_value_in(mm), k_tol_mm);
                    EXPECT_NEAR(a.y.numerical_value_in(mm), b.y.numerical_value_in(mm), k_tol_mm);
                    EXPECT_NEAR(a.z.numerical_value_in(mm), b.z.numerical_value_in(mm), k_tol_mm);
                }
                EXPECT_QUANTITY_NEAR(draw->bar_radius, MilliMeterF64{k_sidearm_ring_bar_radius},
                                     1e-12 * mm);
                EXPECT_EQ(draw->color.r, k_forearm_mount_color.r);
                EXPECT_EQ(draw->color.g, k_forearm_mount_color.g);
                EXPECT_EQ(draw->color.b, k_forearm_mount_color.b);
                EXPECT_EQ(draw->color.a, k_forearm_mount_color.a);
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(SidearmHarnessDrawTest, IsNulloptWithoutASideArm) {
    TickPoint const now = tickFromNanos(k_pose_ns);
    for (suit::SuitType const suit : k_mesh_suits) {
        PlayerState state = meshAgent(suit);
        while (std::optional<InventorySlot> const side = sidearmSlot(state)) {
            state.spawn.loadout.weapons[static_cast<std::size_t>(*side)] =
                weapon::WeaponType::k_none;
        }
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
        EXPECT_FALSE(
            sidearmHarnessDraw(state, AgentPresentation{}, egoAim(state), now, BodyMotion{})
                .has_value())
            << suit::name(suit);
    }
}

// Mid-draw (t = 0.45) and mid-put-away (t_s = 0.2) the gun is on its arc: the link is drawn, the
// ring of the snap pose with the ring's bar radius and the mount colour. Settled on another slot
// it is drawn too; settled on the side arm (in the hand) it is not.
TEST(SidearmHarnessDrawTest, IsDrawnAtRestAndOnTheArcAndHiddenInTheHand) {
    TickPoint const now = tickFromNanos(k_pose_ns);
    int engaged = 0;
    for (suit::SuitType const suit : k_mesh_suits) {
        PlayerState const base = meshAgent(suit);
        std::optional<InventorySlot> const side = sidearmSlot(base);
        if (!side.has_value()) continue;
        auto const settled = [&](InventorySlot current) {
            PlayerState state = base;
            state.live.slots.current = static_cast<std::uint8_t>(current);
            AgentPresentation presentation;
            presentation.previous_slot = state.live.slots.current;
            return sidearmHarnessDraw(state, presentation, egoAim(state), now, BodyMotion{});
        };
        EXPECT_FALSE(settled(*side).has_value()) << suit::name(suit);
        EXPECT_TRUE(settled(InventorySlot::k_melee).has_value()) << suit::name(suit);
        for (bool const put_away : {false, true}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + (put_away ? " put-away" : " draw"));
            PlayerState state = base;
            AgentPresentation presentation;
            InventorySlot const current = put_away ? InventorySlot::k_melee : *side;
            state.live.slots.current = static_cast<std::uint8_t>(current);
            presentation.previous_slot =
                static_cast<std::uint8_t>(put_away ? *side : InventorySlot::k_melee);
            NanosecondI64 const d =
                put_away ? slotStowDuration(suit, state.spawn.loadout.weapons, *side)
                         : slotSwitchDuration(suit, state.spawn.loadout.weapons, current);
            double const t = put_away ? 0.2 : 0.45;
            state.live.slots.switched_at =
                now - std::llround(static_cast<double>(toNanos(d)) * t) * ns;
            WeaponAim const aim = egoAim(state);
            std::optional<double> const share = sidearmHandShare(state, presentation, now);
            ASSERT_TRUE(share.has_value());
            ASSERT_GT(*share, 0.0);
            ASSERT_LT(*share, 1.0);
            std::optional<SidearmSnapPose> const p =
                sidearmSnapPoseOf(state, aim, now, BodyMotion{}, presentation);
            std::optional<SidearmHarnessDraw> const draw =
                sidearmHarnessDraw(state, presentation, aim, now, BodyMotion{});
            ASSERT_TRUE(p.has_value());
            ASSERT_TRUE(draw.has_value());
            for (std::size_t i = 0; i < p->ring.points.size(); ++i) {
                EXPECT_QUANTITY_NEAR(p->ring.points[i].x, draw->ring.points[i].x, k_tol_mm * mm);
                EXPECT_QUANTITY_NEAR(p->ring.points[i].y, draw->ring.points[i].y, k_tol_mm * mm);
                EXPECT_QUANTITY_NEAR(p->ring.points[i].z, draw->ring.points[i].z, k_tol_mm * mm);
            }
            EXPECT_QUANTITY_NEAR(draw->bar_radius, MilliMeterF64{k_sidearm_ring_bar_radius},
                                 1e-12 * mm);
            EXPECT_EQ(draw->color.r, k_forearm_mount_color.r);
            EXPECT_EQ(draw->color.g, k_forearm_mount_color.g);
            EXPECT_EQ(draw->color.b, k_forearm_mount_color.b);
            EXPECT_EQ(draw->color.a, k_forearm_mount_color.a);
            ++engaged;
        }
    }
    EXPECT_GT(engaged, 0);
}

// --- meleeRailDraw ---

TEST(MeleeRailDrawTest, IsTheRailOnTheDrawnLeftForearm) {
    TickPoint const now = tickFromNanos(k_pose_ns);
    for (suit::SuitType const suit : k_mesh_suits) {
        PlayerState state = meshAgent(suit);
        for (weapon::WeaponType const w :
             {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton}) {
            state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = w;
            for (InventorySlot const current :
                 {InventorySlot::k_melee, InventorySlot::k_weapon_1}) {
                state.live.slots.current = static_cast<std::uint8_t>(current);
                AgentPresentation presentation;
                presentation.previous_slot = state.live.slots.current;
                WeaponAim const aim = egoAim(state);
                for (BodyMotion const& motion : meshMotions()) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " current " +
                                 std::to_string(static_cast<int>(current)));
                    std::optional<MeleeRailDraw> const draw =
                        meleeRailDraw(state, presentation, aim, now, motion);
                    ASSERT_TRUE(draw.has_value());
                    HumanArmPose const left =
                        humanArmPoses(state, aim, now, motion, presentation).left;
                    BoneFrame const bone = forearmBone(torsoSkeletonPose(state, aim.frame, motion),
                                                       left, BodySide::k_left);
                    expectSameBox(meleeRailBox(suit, bone), draw->rail);
                    EXPECT_EQ(draw->color.r, k_forearm_mount_color.r);
                    EXPECT_EQ(draw->color.g, k_forearm_mount_color.g);
                    EXPECT_EQ(draw->color.b, k_forearm_mount_color.b);
                    EXPECT_EQ(draw->color.a, k_forearm_mount_color.a);
                }
            }
        }
    }
}

TEST(MeleeRailDrawTest, IsNulloptWithAnEmptyMeleeSlot) {
    TickPoint const now = tickFromNanos(k_pose_ns);
    for (suit::SuitType const suit : k_mesh_suits) {
        PlayerState state = meshAgent(suit);
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
            weapon::WeaponType::k_none;
        EXPECT_FALSE(
            meleeRailDraw(state, AgentPresentation{}, egoAim(state), now, BodyMotion{}).has_value())
            << suit::name(suit);
    }
}

// --- smoke: the forearm mounts through the app's draw entry points ---

void expectNearMm(Vec3<Length> const& want, Vec3<Length> const& got, double tol_mm) {
    EXPECT_NEAR(want.x.numerical_value_in(mm), got.x.numerical_value_in(mm), tol_mm);
    EXPECT_NEAR(want.y.numerical_value_in(mm), got.y.numerical_value_in(mm), tol_mm);
    EXPECT_NEAR(want.z.numerical_value_in(mm), got.z.numerical_value_in(mm), tol_mm);
}

bool sameBox(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    return magnitude(a.center - b.center) < 1e-6 * mm && dot(a.forward, b.forward) > 1.0 - 1e-9 &&
           dot(a.up, b.up) > 1.0 - 1e-9 && magnitude(a.half_extents - b.half_extents) < 1e-6 * mm;
}

// Medium suit, loadout melee, pistol, chaingun S, settled on the chaingun: (1) the pistol rests on
// the posed right forearm and the rail rides the left; (2) the pistol's draw, sampled every 1 ms,
// starts at the rest, ends at the held pose, and while the gun is on its arc the ring's front end
// passes through the gun's attach point (no ring at rest or in the hand); (3) settled on the
// pistol, a committed melee swing and its put-back, sampled every 1 ms, take the melee box rest ->
// grip in hand -> blade -> grip in hand -> rest and end with the left arm back on its hold.
TEST(ForearmMountsSmokeTest, MediumPistolDrawAndMeleeSwingRideTheForearms) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    PlayerState state = meshAgent(suit);
    state.live.look.laser_on = false;
    state.spawn.loadout.weapons = {};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_sword;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    ASSERT_EQ(sidearmSlot(state), InventorySlot::k_weapon_1);
    auto const pistol = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    auto const melee = static_cast<std::size_t>(InventorySlot::k_melee);
    TickPoint const t0 = tickFromNanos(k_pose_ns);
    BodyMotion const motion{};

    // (1) Settled on the chaingun.
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    AgentPresentation presentation;
    presentation.previous_slot = state.live.slots.current;
    WeaponAim const aim = egoAim(state);
    {
        SkeletonPose const posed = posedSkeleton(state, aim, t0, motion, presentation);
        std::optional<WeaponBoxPose> const box =
            weaponBoxPoses(state, aim, t0, motion, presentation)[pistol];
        ASSERT_TRUE(box.has_value());
        expectSameBox(sidearmRestBox(suit, weapon::WeaponType::k_pistol,
                                     posed.bones[toUnderlying(Bone::k_right_forearm)]),
                      *box);
        std::optional<MeleeRailDraw> const rail =
            meleeRailDraw(state, presentation, aim, t0, motion);
        ASSERT_TRUE(rail.has_value());
        expectSameBox(meleeRailBox(suit, posed.bones[toUnderlying(Bone::k_left_forearm)]),
                      rail->rail);
    }

    // (2) The draw of the pistol from the chaingun.
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.live.slots.switched_at = t0;
    NanosecondI64 const draw_ns =
        slotSwitchDuration(suit, state.spawn.loadout.weapons, InventorySlot::k_weapon_1);
    int samples = 0;
    for (std::int64_t k = 0; k * 1'000'000 <= toNanos(draw_ns); ++k) {
        TickPoint const now = t0 + (k * 1'000'000) * ns;
        SCOPED_TRACE("draw " + std::to_string(k) + " ms");
        std::optional<WeaponBoxPose> const box =
            weaponBoxPoses(state, aim, now, motion, presentation)[pistol];
        ASSERT_TRUE(box.has_value());
        if (k == 0) {
            HumanArmPose const right = humanArmPoses(state, aim, now, motion, presentation).right;
            expectSameBox(sidearmRestBox(suit, weapon::WeaponType::k_pistol,
                                         forearmBone(torsoSkeletonPose(state, aim.frame, motion),
                                                     right, BodySide::k_right)),
                          *box);
        }
        if (slotSwitchProgress(state, now) >= 1.0) expectSameBox(heldWeaponPose(state, aim), *box);
        std::optional<SidearmHarnessDraw> const link =
            sidearmHarnessDraw(state, presentation, aim, now, motion);
        std::optional<double> const share = sidearmHandShare(state, presentation, now);
        ASSERT_TRUE(share.has_value());
        if (*share >= 1.0) {
            EXPECT_FALSE(link.has_value());
            continue;
        }
        ASSERT_TRUE(link.has_value());
        expectNearMm(sidearmAttachPoint(*box, weapon::WeaponType::k_pistol),
                     link->ring.points[3 + (k_sidearm_ring_arc_segments / 2)], 1e-4);
        ++samples;
    }
    EXPECT_GE(samples, 2);
    EXPECT_EQ(slotSwitchProgress(state, t0 + draw_ns), 1.0);

    // (3) Settled on the pistol, a melee swing and its put-back.
    state.live.slots.switched_at.reset();
    presentation.previous_slot = state.live.slots.current;
    PlayerState rest_state = state;
    rest_state.live.melee.cooldown_remaining = 0 * ns;
    HumanArmPose const hold = humanArmPoses(rest_state, aim, t0, motion, presentation).left;
    NanosecondI64 const cooldown = meleeCooldown(weapon::WeaponType::k_sword);
    std::int64_t const end =
        toNanos(meleeOf(weapon::WeaponType::k_sword).swing) + toNanos(k_melee_stow_duration);
    std::vector<std::string> phases;
    for (std::int64_t e = 0; e <= end + 5'000'000; e += 1'000'000) {
        PlayerState s = state;
        s.live.melee.cooldown_remaining = cooldown - e * ns;
        ASSERT_GT(s.live.melee.cooldown_remaining, 0 * ns);
        std::optional<WeaponBoxPose> const box =
            weaponBoxPoses(s, aim, t0, motion, presentation)[melee];
        ASSERT_TRUE(box.has_value());
        HumanArmPose const left = humanArmPoses(s, aim, t0, motion, presentation).left;
        WeaponBoxPose const rest = meleeRestBox(suit, weapon::WeaponType::k_sword,
                                                posedSkeleton(s, aim, t0, motion, presentation)
                                                    .bones[toUnderlying(Bone::k_left_forearm)]);
        std::optional<double> const q = meleeSwingProgress(s);
        std::string phase = "between";
        if (sameBox(rest, *box)) {
            phase = "rest";
        } else if (sameBox(meleeGripInHandBox(suit, weapon::WeaponType::k_sword, left), *box)) {
            phase = "grip";
        } else if (q.has_value() && *q < 1.0 && *q >= k_melee_grab_end &&
                   sameBox(meleeBladePose(s, meleeArcProgress(*q)), *box)) {
            phase = "blade";
        }
        if (phase != "between" && (phases.empty() || phases.back() != phase)) {
            phases.push_back(phase);
        }
        if (e == end + 5'000'000) {
            SCOPED_TRACE("after the put-back");
            EXPECT_EQ(hold.hold, left.hold);
            EXPECT_EQ(hold.grip, left.grip);
            EXPECT_EQ(hold.open_share, left.open_share);
            EXPECT_EQ(hold.shoulder.x.numerical_value_in(mm),
                      left.shoulder.x.numerical_value_in(mm));
            EXPECT_EQ(hold.elbow.y.numerical_value_in(mm), left.elbow.y.numerical_value_in(mm));
            EXPECT_EQ(hold.wrist.z.numerical_value_in(mm), left.wrist.z.numerical_value_in(mm));
            EXPECT_EQ(hold.hand_forward.x, left.hand_forward.x);
            EXPECT_EQ(hold.hand_up.y, left.hand_up.y);
        }
    }
    EXPECT_EQ(phases, (std::vector<std::string>{"rest", "grip", "blade", "grip", "rest"}));
}

SDL_FColor constexpr k_buckler_effect{0.2f, 0.4f, 0.9f, 1.0f};

void expectEffectRgb(std::array<SDL_FColor, 4> const& palette) {
    for (SDL_FColor const& c : palette) {
        EXPECT_FLOAT_EQ(c.r, k_buckler_effect.r);
        EXPECT_FLOAT_EQ(c.g, k_buckler_effect.g);
        EXPECT_FLOAT_EQ(c.b, k_buckler_effect.b);
    }
}

void expectEffectRgb(SDL_FColor const& c) {
    EXPECT_FLOAT_EQ(c.r, k_buckler_effect.r);
    EXPECT_FLOAT_EQ(c.g, k_buckler_effect.g);
    EXPECT_FLOAT_EQ(c.b, k_buckler_effect.b);
}

TEST(BucklerColorTest, TheProjectorColorIsTheEffectRgbAtTheProjectorAlpha) {
    SDL_FColor const color = bucklerProjectorColor(k_buckler_effect);
    expectEffectRgb(color);
    EXPECT_FLOAT_EQ(color.a, k_buckler_projector_alpha);
}

TEST(BucklerColorTest, TheProjectorAlphaIgnoresTheEffectsOwnAlpha) {
    SDL_FColor const faint{k_buckler_effect.r, k_buckler_effect.g, k_buckler_effect.b, 0.1f};
    SDL_FColor const color = bucklerProjectorColor(faint);
    expectEffectRgb(color);
    EXPECT_FLOAT_EQ(color.a, k_buckler_projector_alpha);
}

TEST(BucklerColorTest, TheDomeColorIsTheEffectRgb) {
    for (double const open : {0.0, 0.5, 1.0})
        expectEffectRgb(bucklerDomeColor(k_buckler_effect, open));
}

TEST(BucklerColorTest, TheDomeColorIsClearWhenClosed) {
    EXPECT_FLOAT_EQ(bucklerDomeColor(k_buckler_effect, 0.0).a, 0.0f);
}

TEST(BucklerColorTest, TheDomeAlphaIsLinearInOpen) {
    float const full = bucklerDomeColor(k_buckler_effect, 1.0).a;
    float const half = bucklerDomeColor(k_buckler_effect, 0.5).a;
    EXPECT_GT(full, 0.0f);
    EXPECT_NEAR(half, full / 2.0f, 1e-6);
}

TEST(BucklerViewPaletteTest, TheViewDomeGrowsTowardTheEdgeAndStaysFainterThanTheDome) {
    auto const palette = bucklerViewDomePalette(k_buckler_effect, 1.0);
    expectEffectRgb(palette);
    for (std::size_t i = 1; i < palette.size(); ++i) EXPECT_LT(palette[i - 1].a, palette[i].a);
    EXPECT_LT(palette[3].a, bucklerDomeColor(k_buckler_effect, 1.0).a);
}

TEST(BucklerViewPaletteTest, TheViewDomeIsClearWhenClosed) {
    auto const palette = bucklerViewDomePalette(k_buckler_effect, 0.0);
    expectEffectRgb(palette);
    for (SDL_FColor const& c : palette) EXPECT_FLOAT_EQ(c.a, 0.0f);
}

// --- the block flash and the break flash on the dome colours ---

constexpr std::array<double, 3> k_shares{0.0, 0.5, 1.0};

TEST(BucklerFlashColorTest, TheDomeColorAtNoFlashIsTheTwoArgumentColor) {
    for (double const open : k_shares) {
        EXPECT_FLOAT_EQ(bucklerDomeColor(k_buckler_effect, open, 0.0).a,
                        bucklerDomeColor(k_buckler_effect, open).a);
    }
}

TEST(BucklerFlashColorTest, TheDomeColorAtFullFlashIsTheFlashAlphaForEveryOpen) {
    for (double const open : k_shares) {
        SDL_FColor const color = bucklerDomeColor(k_buckler_effect, open, 1.0);
        expectEffectRgb(color);
        EXPECT_FLOAT_EQ(color.a, k_buckler_flash_dome_alpha);
    }
}

TEST(BucklerFlashColorTest, TheDomeColorIsNonDecreasingInFlashAndKeepsTheRgb) {
    for (double const open : k_shares) {
        float previous = 0.0f;
        for (int k = 0; k <= 10; ++k) {
            double const flash = k / 10.0;
            SDL_FColor const color = bucklerDomeColor(k_buckler_effect, open, flash);
            expectEffectRgb(color);
            EXPECT_GE(color.a, previous) << open << " " << flash;
            previous = color.a;
        }
    }
}

TEST(BucklerDomeGlowTest, AlphaTimesGlowIsTheRimsEmissivePeak) {
    for (double const open : {0.25, 0.5, 1.0}) {
        for (double const flash : k_shares) {
            float const a = bucklerDomeColor(k_buckler_effect, open, flash).a;
            double const rim = std::lerp(static_cast<double>(k_glow_peak_buckler_rim) * open,
                                         static_cast<double>(k_glow_peak_buckler_flash_rim), flash);
            EXPECT_NEAR(a * bucklerDomeGlow(open, flash), rim, 1e-5) << open << " " << flash;
        }
    }
}

TEST(BucklerDomeGlowTest, WithoutAFlashItIsTheSteadyRimsGlow) {
    for (double const open : {0.25, 0.5, 1.0}) {
        EXPECT_FLOAT_EQ(bucklerDomeGlow(open, 0.0), k_glow_peak_buckler_rim / k_buckler_dome_alpha)
            << open;
    }
}

TEST(BucklerDomeGlowTest, AtFullFlashTheRimPeaksBelowTheBloomThreshold) {
    for (double const open : {0.25, 0.5, 1.0}) {
        float const a = bucklerDomeColor(k_buckler_effect, open, 1.0).a;
        float const peak = a * bucklerDomeGlow(open, 1.0);
        EXPECT_NEAR(peak, k_glow_peak_buckler_flash_rim, 1e-5) << open;
        EXPECT_LT(peak, k_bloom_threshold) << open;
    }
}

TEST(BucklerDomeGlowTest, ClosedWithoutAFlashIsZero) { EXPECT_EQ(bucklerDomeGlow(0.0, 0.0), 0.0f); }

TEST(BucklerBreakColorTest, TheAlphaIsTheBreakAlphaTimesTheFlashInTheEffectRgb) {
    for (double const flash : k_shares) {
        SDL_FColor const color = bucklerBreakColor(k_buckler_effect, flash);
        expectEffectRgb(color);
        EXPECT_NEAR(color.a, k_buckler_break_dome_alpha * flash, 1e-6) << flash;
    }
}

TEST(BucklerBreakColorTest, ThePeakIsAboveTheBlockFlashsPeak) {
    EXPECT_GT(bucklerBreakColor(k_buckler_effect, 1.0).a,
              bucklerDomeColor(k_buckler_effect, 1.0, 1.0).a);
}

TEST(BucklerBreakGlowTest, ZeroWithoutAFlash) { EXPECT_EQ(bucklerBreakGlow(0.0), 0.0f); }

TEST(BucklerBreakGlowTest, AlphaTimesGlowIsTheBreakRimTimesTheFlash) {
    for (double const flash : {0.5, 1.0}) {
        float const a = bucklerBreakColor(k_buckler_effect, flash).a;
        EXPECT_NEAR(a * bucklerBreakGlow(flash), k_glow_peak_buckler_break_rim * flash, 1e-5)
            << flash;
    }
    float const peak = bucklerBreakColor(k_buckler_effect, 1.0).a * bucklerBreakGlow(1.0);
    EXPECT_GT(peak, k_glow_peak_buckler_flash_rim);
}

TEST(BucklerFlashViewPaletteTest, AtNoFlashItIsTheTwoArgumentPalette) {
    for (double const open : k_shares) {
        auto const flashed = bucklerViewDomePalette(k_buckler_effect, open, 0.0);
        auto const plain = bucklerViewDomePalette(k_buckler_effect, open);
        for (std::size_t i = 0; i < flashed.size(); ++i) EXPECT_FLOAT_EQ(flashed[i].a, plain[i].a);
    }
}

TEST(BucklerFlashViewPaletteTest, EveryToneIsTheUnflashedToneTimesTheGainRamp) {
    for (double const open : {0.5, 1.0}) {
        auto const plain = bucklerViewDomePalette(k_buckler_effect, open, 0.0);
        for (double const flash : {0.5, 1.0}) {
            auto const flashed = bucklerViewDomePalette(k_buckler_effect, open, flash);
            expectEffectRgb(flashed);
            float const factor = 1.0f + ((k_buckler_flash_view_gain - 1.0f) * flash);
            for (std::size_t i = 0; i < flashed.size(); ++i) {
                EXPECT_NEAR(flashed[i].a, plain[i].a * factor, 1e-6) << open << " " << flash;
            }
        }
    }
}

TEST(BucklerFlashViewPaletteTest, TonesStrictlyIncreaseForEveryFlash) {
    for (double const open : {0.5, 1.0}) {
        for (double const flash : k_shares) {
            auto const palette = bucklerViewDomePalette(k_buckler_effect, open, flash);
            for (std::size_t i = 1; i < palette.size(); ++i) {
                EXPECT_LT(palette[i - 1].a, palette[i].a) << open << " " << flash << " " << i;
            }
        }
    }
}

TEST(BucklerBreakViewPaletteTest, EveryToneIsTheViewAnchorTimesTheBreakGainAndTheFlash) {
    for (double const flash : k_shares) {
        auto const palette = bucklerBreakViewPalette(k_buckler_effect, flash);
        expectEffectRgb(palette);
        for (std::size_t i = 0; i < palette.size(); ++i) {
            EXPECT_NEAR(palette[i].a,
                        k_buckler_view_dome_alphas[i] * k_buckler_break_view_gain * flash, 1e-6)
                << flash << " " << i;
        }
    }
}

TEST(BucklerBreakViewPaletteTest, TonesStrictlyIncreaseUnderAFlash) {
    for (double const flash : {0.25, 0.5, 1.0}) {
        auto const palette = bucklerBreakViewPalette(k_buckler_effect, flash);
        for (std::size_t i = 1; i < palette.size(); ++i) {
            EXPECT_LT(palette[i - 1].a, palette[i].a) << flash << " " << i;
        }
    }
}

TEST(BucklerBreakViewPaletteTest, EveryToneAtThePeakIsAboveTheBlockFlashsPeakTone) {
    auto const broken = bucklerBreakViewPalette(k_buckler_effect, 1.0);
    auto const blocked = bucklerViewDomePalette(k_buckler_effect, 1.0, 1.0);
    for (std::size_t i = 0; i < broken.size(); ++i) EXPECT_GT(broken[i].a, blocked[i].a) << i;
}

// --- bucklerViewDomeRampAlpha ---

std::array<std::array<SDL_FColor, 4>, 4> rampPalettes() {
    return {bucklerViewDomePalette(k_buckler_effect, 1.0),
            bucklerViewDomePalette(k_buckler_effect, 0.5, 0.5),
            bucklerViewDomePalette(k_buckler_effect, 1.0, 1.0),
            bucklerBreakViewPalette(k_buckler_effect, 0.5)};
}

TEST(BucklerViewDomeRampAlphaTest, PassesThroughZeroAndTheFourAnchors) {
    for (auto const& palette : rampPalettes()) {
        EXPECT_FLOAT_EQ(bucklerViewDomeRampAlpha(palette, 0.0), 0.0f);
        for (std::size_t i = 0; i < palette.size(); ++i) {
            EXPECT_NEAR(bucklerViewDomeRampAlpha(palette, 15.0 * static_cast<double>(i + 1)),
                        palette[i].a, 1e-6)
                << i;
        }
    }
}

TEST(BucklerViewDomeRampAlphaTest, LinearBetweenAnchors) {
    for (auto const& palette : rampPalettes()) {
        std::array<float, 5> const anchors{0.0f, palette[0].a, palette[1].a, palette[2].a,
                                           palette[3].a};
        for (std::size_t i = 0; i + 1 < anchors.size(); ++i) {
            double const mid = (15.0 * static_cast<double>(i)) + 7.5;
            EXPECT_NEAR(bucklerViewDomeRampAlpha(palette, mid),
                        (anchors[i] + anchors[i + 1]) / 2.0f, 1e-6)
                << i;
        }
    }
}

TEST(BucklerViewDomeRampAlphaTest, StrictlyRisingToSixtyThenHeld) {
    for (auto const& palette : rampPalettes()) {
        float previous = bucklerViewDomeRampAlpha(palette, 0.0);
        for (double t = 0.5; t <= 60.0; t += 0.5) {
            float const alpha = bucklerViewDomeRampAlpha(palette, t);
            EXPECT_GT(alpha, previous) << t;
            previous = alpha;
        }
        for (double const t : {60.5, 75.0, 89.9, 90.0}) {
            EXPECT_FLOAT_EQ(bucklerViewDomeRampAlpha(palette, t), palette[3].a) << t;
        }
    }
}

// No step anywhere, ring edges (multiples of the ring step) and anchors included.
TEST(BucklerViewDomeRampAlphaTest, ContinuousAtRingEdgesAndAnchors) {
    double const eps = 1e-4;
    for (auto const& palette : rampPalettes()) {
        float largest_slope = 0.0f;  // alpha per degree, the steepest anchor segment
        std::array<float, 5> const anchors{0.0f, palette[0].a, palette[1].a, palette[2].a,
                                           palette[3].a};
        for (std::size_t i = 1; i < anchors.size(); ++i) {
            largest_slope = std::max(largest_slope, (anchors[i] - anchors[i - 1]) / 15.0f);
        }
        for (int edge = 1; edge * render3d::k_hemisphere_ring_step_deg <= 90; ++edge) {
            double const t = static_cast<double>(edge * render3d::k_hemisphere_ring_step_deg);
            float const jump = std::abs(bucklerViewDomeRampAlpha(palette, t + eps) -
                                        bucklerViewDomeRampAlpha(palette, t - eps));
            EXPECT_LE(jump, (2.0 * eps * largest_slope) + 1e-6) << t;
        }
    }
}

// --- bucklerDomeDraw / bucklerProjectorDraw ---

constexpr TickPoint k_buckler_deploy = k_tick_origin + 1'000'000'000 * ns;

// A medium suit holding the buckler in its melee slot, raised at `k_buckler_deploy` when `up`.
PlayerState bucklerAgent(bool up) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.spawn.loadout.weapons = defaultLoadout(state.spawn.suit_type).weapons;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_buckler;
    state.live.melee.deployed = up;
    if (up) state.live.melee.deployed_at = k_buckler_deploy;
    return state;
}

void expectSameShell(BucklerShell const& a, BucklerShell const& b) {
    EXPECT_QUANTITY_NEAR(a.center.x, b.center.x, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(a.center.y, b.center.y, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(a.center.z, b.center.z, 1e-9 * mm);
    EXPECT_DOUBLE_EQ(a.pole.x, b.pole.x);
    EXPECT_DOUBLE_EQ(a.pole.y, b.pole.y);
    EXPECT_DOUBLE_EQ(a.pole.z, b.pole.z);
    EXPECT_QUANTITY_NEAR(a.radius, b.radius, 1e-9 * mm);
    EXPECT_DOUBLE_EQ(a.open, b.open);
}

void expectSameColor(SDL_FColor const& a, SDL_FColor const& b) {
    EXPECT_FLOAT_EQ(a.r, b.r);
    EXPECT_FLOAT_EQ(a.g, b.g);
    EXPECT_FLOAT_EQ(a.b, b.b);
    EXPECT_FLOAT_EQ(a.a, b.a);
}

TEST(BucklerDomeDrawTest, LoweredWithNoBreakFlashDrawsNothing) {
    PlayerState const state = bucklerAgent(false);
    EXPECT_FALSE(bucklerDomeDraw(state, AgentPresentation{}, k_buckler_deploy + k_buckler_setup,
                                 k_buckler_effect)
                     .has_value());
}

TEST(BucklerDomeDrawTest, RaisedIsTheDomeShellWithItsOpenScaledPaletteGlowAndRim) {
    PlayerState const state = bucklerAgent(true);
    for (TickPoint const now :
         {k_buckler_deploy + k_buckler_setup / 2, k_buckler_deploy + k_buckler_setup}) {
        std::optional<BucklerShell> const shell = bucklerDomeShell(state, now);
        ASSERT_TRUE(shell.has_value());
        std::optional<BucklerHemisphereDraw> const draw =
            bucklerDomeDraw(state, AgentPresentation{}, now, k_buckler_effect);
        ASSERT_TRUE(draw.has_value());
        expectSameShell(draw->shell, *shell);
        expectSameColor(draw->color, bucklerDomeColor(k_buckler_effect, shell->open, 0.0));
        EXPECT_FLOAT_EQ(draw->glow, bucklerDomeGlow(shell->open, 0.0));
        EXPECT_FLOAT_EQ(draw->rim_exponent, k_glow_buckler_rim_exponent);
    }
}

TEST(BucklerDomeDrawTest, HalfSetUpTheDomeAlphaIsHalfTheFullOne) {
    PlayerState const state = bucklerAgent(true);
    std::optional<BucklerHemisphereDraw> const half = bucklerDomeDraw(
        state, AgentPresentation{}, k_buckler_deploy + k_buckler_setup / 2, k_buckler_effect);
    std::optional<BucklerHemisphereDraw> const full = bucklerDomeDraw(
        state, AgentPresentation{}, k_buckler_deploy + k_buckler_setup, k_buckler_effect);
    ASSERT_TRUE(half.has_value());
    ASSERT_TRUE(full.has_value());
    EXPECT_FLOAT_EQ(half->color.a, 0.5f * full->color.a);
}

TEST(BucklerDomeDrawTest, ABlockFlashUsesTheFlashedPaletteAndGlow) {
    PlayerState const state = bucklerAgent(true);
    TickPoint const now = k_buckler_deploy + k_buckler_setup;
    AgentPresentation presentation;
    presentation.last_buckler_block = now;
    std::optional<BucklerHemisphereDraw> const draw =
        bucklerDomeDraw(state, presentation, now, k_buckler_effect);
    ASSERT_TRUE(draw.has_value());
    expectSameColor(draw->color, bucklerDomeColor(k_buckler_effect, 1.0, 1.0));
    EXPECT_FLOAT_EQ(draw->glow, bucklerDomeGlow(1.0, 1.0));
}

TEST(BucklerDomeDrawTest, LoweredWithABreakFlashIsTheFullDomeInTheBreakPalette) {
    PlayerState const state = bucklerAgent(false);
    TickPoint const now = k_buckler_deploy;
    AgentPresentation presentation;
    presentation.last_buckler_break = now;
    std::optional<BucklerHemisphereDraw> const draw =
        bucklerDomeDraw(state, presentation, now, k_buckler_effect);
    ASSERT_TRUE(draw.has_value());
    expectSameShell(draw->shell, bucklerFullDomeShell(state));
    expectSameColor(draw->color, bucklerBreakColor(k_buckler_effect, 1.0));
    EXPECT_FLOAT_EQ(draw->glow, bucklerBreakGlow(1.0));
    EXPECT_FLOAT_EQ(draw->rim_exponent, k_glow_buckler_rim_exponent);
}

TEST(BucklerDomeDrawTest, AnExpiredBreakFlashDrawsNothing) {
    PlayerState const state = bucklerAgent(false);
    AgentPresentation presentation;
    presentation.last_buckler_break = k_buckler_deploy;
    EXPECT_FALSE(bucklerDomeDraw(state, presentation,
                                 k_buckler_deploy + k_buckler_break_flash_duration_ns,
                                 k_buckler_effect)
                     .has_value());
}

TEST(BucklerProjectorDrawTest, LoweredDrawsNothing) {
    PlayerState const state = bucklerAgent(false);
    EXPECT_FALSE(bucklerProjectorDraw(state, AgentPresentation{},
                                      k_buckler_deploy + k_buckler_setup, weaponAimOf(state),
                                      k_buckler_effect, BodyMotion{})
                     .has_value());
}

TEST(BucklerProjectorDrawTest, RaisedIsTheProjectorShellInTheProjectorPaletteWithoutGlow) {
    PlayerState const state = bucklerAgent(true);
    WeaponAim const aim = weaponAimOf(state);
    for (TickPoint const now :
         {k_buckler_deploy + k_buckler_setup / 2, k_buckler_deploy + k_buckler_setup}) {
        std::optional<BucklerShell> const shell = bucklerProjectorShell(
            state, humanArmPoses(state, aim, now, BodyMotion{}, AgentPresentation{}).left, now);
        ASSERT_TRUE(shell.has_value());
        std::optional<BucklerHemisphereDraw> const draw = bucklerProjectorDraw(
            state, AgentPresentation{}, now, aim, k_buckler_effect, BodyMotion{});
        ASSERT_TRUE(draw.has_value());
        expectSameShell(draw->shell, *shell);
        expectSameColor(draw->color, bucklerProjectorColor(k_buckler_effect));
        EXPECT_FLOAT_EQ(draw->glow, 0.0f);
        EXPECT_FLOAT_EQ(draw->rim_exponent, 0.0f);
    }
}

// --- drawnThrusterPodPoses ---------------------------------

// A mesh table with only the clearance tables filled, every suit and tuck step, as addThrusters
// needs them.
SuitMeshTable const& clearanceMeshTable() {
    static SuitMeshTable const k_table = [] {
        SuitMeshTable t;
        for (suit::SuitType const suit : k_pod_suits) {
            for (std::size_t n = 0; n < k_thruster_tuck_steps; ++n) {
                t.clearance[static_cast<std::size_t>(suit)][n] =
                    buildThrusterClearance(suit, n, k_thruster_flame_length_mm * mm);
            }
        }
        return t;
    }();
    return k_table;
}

void expectSameHold(ThrusterAimHold const& want, ThrusterAimHold const& got) {
    ASSERT_EQ(want.size(), got.size());
    for (auto const& [id, w] : want) {
        auto const it = got.find(id);
        ASSERT_NE(it, got.end()) << id;
        ThrusterAimHoldEntry const& g = it->second;
        EXPECT_EQ(w.count, g.count);
        EXPECT_EQ(w.last_ns, g.last_ns);
        EXPECT_EQ(w.seen, g.seen);
        for (std::size_t i = 0; i < w.count; ++i) {
            EXPECT_EQ(w.axis_in_bone[i].x, g.axis_in_bone[i].x);
            EXPECT_EQ(w.axis_in_bone[i].y, g.axis_in_bone[i].y);
            EXPECT_EQ(w.axis_in_bone[i].z, g.axis_in_bone[i].z);
        }
    }
}

void expectSamePods(ThrusterPodPoses const& want, ThrusterPodPoses const& got) {
    ASSERT_EQ(want.count, got.count);
    for (std::size_t i = 0; i < want.count; ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(want.pods[i].center_mm.x, got.pods[i].center_mm.x);
        EXPECT_EQ(want.pods[i].center_mm.y, got.pods[i].center_mm.y);
        EXPECT_EQ(want.pods[i].center_mm.z, got.pods[i].center_mm.z);
        EXPECT_EQ(want.pods[i].axis.x, got.pods[i].axis.x);
        EXPECT_EQ(want.pods[i].axis.y, got.pods[i].axis.y);
        EXPECT_EQ(want.pods[i].axis.z, got.pods[i].axis.z);
        EXPECT_EQ(want.pods[i].firing, got.pods[i].firing);
    }
}

TEST(DrawnThrusterPodPosesTest, EqualsTheSlewedPosesOfTheTuckTableAndStepsTheHoldAlike) {
    SuitMeshTable const& meshes = clearanceMeshTable();
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState state = jettingUpState(suit);
        state.spawn.agent_id = 9;
        BodyMotion const motion = flightPose(suit, 0.1);
        WeaponAim const aim = aimAt(90, 0);
        ThrusterAimHold hold;
        ThrusterAimHold copy;
        // Several frames, so the slew carries state from one call to the next.
        for (int f = 0; f < 30; ++f) {
            std::int64_t const pose_ns = k_pose_ns + f * 16'666'667;
            std::size_t const n = thrusterTuckStep(flightTuckOf(suit, motion));
            ThrusterPodPoses const want = slewedThrusterPodPoses(
                copy, state,
                thrusterPodPoses(state, AgentPresentation{}, aim, motion,
                                 meshes.clearance[static_cast<std::size_t>(suit)][n]),
                pose_ns);
            ThrusterPodPoses const got = drawnThrusterPodPoses(state, AgentPresentation{}, aim,
                                                               motion, meshes, hold, pose_ns);
            expectSamePods(want, got);
            expectSameHold(copy, hold);
        }
    }
}

TEST(DrawnThrusterPodPosesTest, ANonJettingStateHasNoFiringPod) {
    SuitMeshTable const& meshes = clearanceMeshTable();
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = podState(suit);
        ASSERT_FALSE(thrusterDemand(state, AgentPresentation{}, k_level_board).lit);
        ThrusterAimHold hold;
        for (int f = 0; f < 30; ++f) {
            ThrusterPodPoses const poses =
                drawnThrusterPodPoses(state, AgentPresentation{}, aimAt(0, 0), BodyMotion{}, meshes,
                                      hold, k_pose_ns + f * 16'666'667);
            for (std::size_t i = 0; i < poses.count; ++i) EXPECT_FALSE(poses.pods[i].firing) << i;
        }
    }
}

// Smoke, as the renderer draws: a heavy at rest draws every main trunk with the long arrival
// cap; jetting straight up (exhaust straight down), once settled, every firing main with the short.
TEST(DrawnThrusterPodPosesTest, HeavyMainsDrawTheLongCapAtRestAndTheShortJettingUp) {
    SuitMeshTable const& meshes = clearanceMeshTable();
    suit::SuitType const suit = suit::SuitType::k_heavy;
    double const long_cap = k_root_arrival_reach_long_mm[static_cast<std::size_t>(suit)];
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    auto settled = [&](PlayerState state) {
        state.spawn.agent_id = 11;
        ThrusterAimHold hold;
        ThrusterPodPoses poses;
        for (int f = 0; f < k_slew_settle_frames; ++f) {
            poses = drawnThrusterPodPoses(state, AgentPresentation{}, aimAt(0, 0), BodyMotion{},
                                          meshes, hold, k_pose_ns + f * k_slew_frame_ns);
        }
        return poses;
    };
    ThrusterPodPoses const rest = settled(podState(suit));
    ThrusterPodPoses const up = settled(jettingUpState(suit));
    int mains = 0;
    int firing = 0;
    for (std::size_t i = 0; i < specs.size(); ++i) {
        if (!isMainThruster(specs[i].role)) continue;
        SCOPED_TRACE(i);
        ++mains;
        EXPECT_NEAR(rest.pods[i].arrival_reach_mm, long_cap, 1e-9);
        if (!up.pods[i].firing) continue;
        ++firing;
        EXPECT_NEAR(up.pods[i].arrival_reach_mm, k_root_arrival_reach_mm, 1e-9);
    }
    EXPECT_GT(mains, 0);
    EXPECT_GT(firing, 0);
}

// --- jet trails from drawn pods (smoke) ---------------------

// As the renderer drives the trails: per frame, the firing pods of drawnThrusterPodPoses.
TEST(JetTrailSmokeTest, AJettingSuitLaysOneTrailPerFiringPodThatWidensAndFadesAway) {
    SuitMeshTable const& meshes = clearanceMeshTable();
    constexpr std::int64_t k_frame_ns = 16'666'667;
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState state = jettingUpState(suit);
        state.spawn.agent_id = 4;
        SDL_FColor const effect{0.2f, 0.6f, 0.9f, 1.0f};
        ThrusterAimHold hold;
        JetTrailField field;
        bool saw_full_width = false;
        for (int f = 0; f <= 726; ++f) {  // 12.1 s at 60 Hz
            std::int64_t const now_ns = f * k_frame_ns;
            if (f == 120) state.live.body.jetting = false;  // 2 s
            Vec3Point<ExactLength> const p{1200 * mm, -800 * mm,
                                           (450 + 20 * std::min(f, 120)) * mm};
            state.live.body.prev_position = state.live.body.position;
            state.live.body.position = p;
            beginJetTrailFrame(field, now_ns);
            ThrusterPodPoses const poses = drawnThrusterPodPoses(
                state, AgentPresentation{}, aimAt(0, 0), BodyMotion{}, meshes, hold, now_ns);
            std::vector<JetPodSample> firing;
            for (std::size_t i = 0; i < poses.count; ++i) {
                if (poses.pods[i].firing) firing.push_back({i, poses.pods[i].center_mm});
            }
            observeJetPods(field, state.spawn.agent_id, effect, firing);
            finishJetTrailFrame(field);
            if (f == 119) {
                ASSERT_FALSE(firing.empty());
                std::size_t open = 0;
                for (JetTrail const& t : field.trails) open += t.head.has_value() ? 1 : 0;
                EXPECT_EQ(open, firing.size());
                for (JetPodSample const& s : firing) {
                    EXPECT_EQ(std::count_if(field.trails.begin(), field.trails.end(),
                                            [&](JetTrail const& t) {
                                                return t.pod == s.pod && t.head.has_value();
                                            }),
                              1)
                        << s.pod;
                }
            }
            if (f == 420) {  // 7 s
                for (JetTrailSegment const& s : jetTrailSegments(field)) {
                    if (std::max(s.start_radius_mm, s.end_radius_mm) == k_jet_trail_max_radius_mm) {
                        saw_full_width = true;
                    }
                }
            }
        }
        EXPECT_TRUE(saw_full_width);
        EXPECT_TRUE(field.trails.empty());
        EXPECT_TRUE(jetTrailSegments(field).empty());
    }
}

// --- thrusterDemand: hover, hover fan and pre-aim ---

int fanSpeedMmS() { return static_cast<int>(k_thruster_hover_fan_speed_mm_s); }

// A jetting state with no move key and no thrust_z (a hover), moving along x at `speed_mm_s`.
PlayerState hoverState(int speed_mm_s, Vec3<double> const& thrust) {
    PlayerState state;
    state.live.body.jetting = true;
    state.live.body.jet_thrust_dir = thrust;
    state.live.body.velocity = Vec3<ExactSpeed>{speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};
    return state;
}

void expectDemand(ThrusterDemand const& d, bool lit, bool aimed, bool hover_fan,
                  Vec3<double> const& exhaust) {
    EXPECT_EQ(d.lit, lit);
    EXPECT_EQ(d.aimed, aimed);
    EXPECT_EQ(d.hover_fan, hover_fan);
    expectDirNear(d.exhaust, exhaust);
}

TEST(ThrusterDemandTest, ASlowHoverShowsTheLitFanAgainstItsThrust) {
    for (Vec3<double> const t : {Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.6, 0.0, 0.8}}) {
        expectDemand(thrusterDemand(hoverState(0, t), AgentPresentation{}, k_level_board), true,
                     true, true, normalized(t) * -1.0);
    }
}

TEST(ThrusterDemandTest, AHoverShowsTheFanOnlyBelowTheFanSpeed) {
    Vec3<double> const t{-0.6, 0.0, 0.8};
    for (int const v : {fanSpeedMmS() - 1, -(fanSpeedMmS() - 1)}) {
        SCOPED_TRACE(v);
        EXPECT_TRUE(thrusterDemand(hoverState(v, t), AgentPresentation{}, k_level_board).hover_fan);
    }
    for (int const v : {fanSpeedMmS(), fanSpeedMmS() + 1, -fanSpeedMmS()}) {
        SCOPED_TRACE(v);
        expectDemand(thrusterDemand(hoverState(v, t), AgentPresentation{}, k_level_board), true,
                     true, false, normalized(t) * -1.0);
    }
}

TEST(ThrusterDemandTest, AHoverWithoutThrustIsAimedAndDarkSlowOrFast) {
    for (int const v : {0, fanSpeedMmS()}) {
        SCOPED_TRACE(v);
        bool const slow = v < fanSpeedMmS();
        // |t|^2 == 0.25: no thrust; 0.26: thrust.
        expectDemand(thrusterDemand(hoverState(v, Vec3<double>{0.5, 0.0, 0.0}), AgentPresentation{},
                                    k_level_board),
                     false, true, slow, Vec3<double>{0.0, 0.0, -1.0});
        expectDemand(
            thrusterDemand(hoverState(v, Vec3<double>{}), AgentPresentation{}, k_level_board),
            false, true, slow, Vec3<double>{0.0, 0.0, -1.0});
        Vec3<double> const t{0.5, 0.1, 0.0};
        expectDemand(thrusterDemand(hoverState(v, t), AgentPresentation{}, k_level_board), true,
                     true, slow, normalized(t) * -1.0);
    }
}

TEST(ThrusterDemandTest, ADirectedJetIsLitAndAimedWithoutTheFan) {
    PlayerState keyed = hoverState(0, Vec3<double>{1.0, 0.0, 0.0});
    keyed.live.look.held.move_forward = true;
    expectDemand(thrusterDemand(keyed, AgentPresentation{}, k_level_board), true, true, false,
                 Vec3<double>{-1.0, 0.0, 0.0});
    PlayerState diving = hoverState(0, Vec3<double>{0.0, 0.0, -1.0});
    diving.live.look.held.thrust_z = -1;
    expectDemand(thrusterDemand(diving, AgentPresentation{}, k_level_board), true, true, false,
                 Vec3<double>{0.0, 0.0, 1.0});
}

TEST(ThrusterDemandTest, TheSkiAssistIsLitAndAimedWithoutTheFan) {
    PlayerState state;
    state.live.body.ski_locked = true;
    AgentPresentation presentation;
    presentation.ski_lock_assisting = true;
    expectDemand(thrusterDemand(state, presentation, k_level_board), true, true, false,
                 Vec3<double>{0.0, 0.0, -1.0});
}

// Held keys at view yaw 0 (forward +x, right -y) and the exhaust the pre-aim gives them.
struct KeyCase {
    bool f, b, l, r;
    Vec3<double> exhaust;
};

TEST(ThrusterDemandTest, EveryMoveKeyCombinationPreAimsAgainstTheWalkUnderAFreeHeading) {
    double const s2 = std::sqrt(0.5);
    for (KeyCase const& c : {
             KeyCase{true, false, false, false, {-1.0, 0.0, 0.0}},
             KeyCase{false, true, false, false, {1.0, 0.0, 0.0}},
             KeyCase{false, false, false, true, {0.0, 1.0, 0.0}},
             KeyCase{false, false, true, false, {0.0, -1.0, 0.0}},
             KeyCase{true, false, false, true, {-s2, s2, 0.0}},
             KeyCase{true, false, true, false, {-s2, -s2, 0.0}},
             KeyCase{false, true, false, true, {s2, s2, 0.0}},
             KeyCase{false, true, true, false, {s2, -s2, 0.0}},
         }) {
        SCOPED_TRACE(::testing::Message() << c.f << c.b << c.l << c.r);
        PlayerState state;
        state.live.look.held.move_forward = c.f;
        state.live.look.held.move_back = c.b;
        state.live.look.held.move_left = c.l;
        state.live.look.held.move_right = c.r;
        expectDemand(thrusterDemand(state, AgentPresentation{}, k_level_board, freeHeading()),
                     false, true, false, c.exhaust);
    }
}

TEST(ThrusterDemandTest, ThePreAimTurnsWithTheViewYaw) {
    PlayerState state;
    state.live.look.held.move_forward = true;
    state.live.look.view_yaw = 16384;  // facing +y
    expectDemand(thrusterDemand(state, AgentPresentation{}, k_level_board), false, true, false,
                 Vec3<double>{0.0, -1.0, 0.0});
}

TEST(ThrusterDemandTest, UnderAClampOnlyTheSideKeysPreAimAlongTheSlice) {
    Slice slice;
    slice.direction = Vec3d{0.6, 0.8, 0.0};
    MovementConstraint const clamp = clampedTo(slice);
    for (std::uint16_t const yaw : {std::uint16_t{0}, std::uint16_t{12345}}) {
        for (bool const forward : {false, true}) {
            SCOPED_TRACE(::testing::Message() << yaw << " " << forward);
            PlayerState state;
            state.live.look.view_yaw = yaw;
            state.live.look.held.move_forward = forward;
            state.live.look.held.move_right = true;
            expectDemand(thrusterDemand(state, AgentPresentation{}, k_level_board, clamp), false,
                         true, false, Vec3<double>{-0.6, -0.8, 0.0});
            state.live.look.held.move_right = false;
            state.live.look.held.move_left = true;
            expectDemand(thrusterDemand(state, AgentPresentation{}, k_level_board, clamp), false,
                         true, false, Vec3<double>{0.6, 0.8, 0.0});
            state.live.look.held.move_left = false;
            EXPECT_FALSE(thrusterDemand(state, AgentPresentation{}, k_level_board, clamp).aimed);
        }
    }
}

TEST(ThrusterDemandTest, ThrustZPreAimsOnlyWhileJetIsHeld) {
    PlayerState state;
    state.live.look.held.jet_held = true;  // energy empty: held but not jetting
    state.live.look.held.thrust_z = 1;
    expectDemand(thrusterDemand(state, AgentPresentation{}, k_level_board), false, true, false,
                 Vec3<double>{0.0, 0.0, -1.0});
    state.live.look.held.thrust_z = -1;
    expectDemand(thrusterDemand(state, AgentPresentation{}, k_level_board), false, true, false,
                 Vec3<double>{0.0, 0.0, 1.0});
    state.live.look.held.thrust_z = 1;
    state.live.look.held.move_forward = true;
    expectDemand(thrusterDemand(state, AgentPresentation{}, k_level_board), false, true, false,
                 normalized(Vec3<double>{-1.0, 0.0, -1.0}));
}

TEST(ThrusterDemandTest, ThrustZWithoutJetHeldIsNotAimed) {
    PlayerState state;
    state.live.look.held.thrust_z = 1;
    expectDemand(thrusterDemand(state, AgentPresentation{}, k_level_board), false, false, false,
                 Vec3<double>{0.0, 0.0, -1.0});
    state.live.look.held.move_forward = true;
    expectDemand(thrusterDemand(state, AgentPresentation{}, k_level_board), false, true, false,
                 Vec3<double>{-1.0, 0.0, 0.0});
}

TEST(ThrusterDemandTest, OppositeKeysCancel) {
    PlayerState state;
    state.live.look.held.move_left = true;
    state.live.look.held.move_right = true;
    EXPECT_FALSE(thrusterDemand(state, AgentPresentation{}, k_level_board).aimed);
    state.live.look.held.move_forward = true;
    expectDemand(thrusterDemand(state, AgentPresentation{}, k_level_board), false, true, false,
                 Vec3<double>{-1.0, 0.0, 0.0});
    state.live.look.held.move_back = true;
    EXPECT_FALSE(thrusterDemand(state, AgentPresentation{}, k_level_board).aimed);
}

TEST(ThrusterDemandTest, IdleIsNeitherLitNorAimedNorFanned) {
    expectDemand(thrusterDemand(PlayerState{}, AgentPresentation{}, k_level_board), false, false,
                 false, Vec3<double>{0.0, 0.0, -1.0});
}

TEST(ThrusterDemandTest, LitAndTheFanEachImplyAimedAndTheExhaustIsUnit) {
    std::vector<PlayerState> states = {PlayerState{}, hoverState(0, {0.0, 0.0, 1.0}),
                                       hoverState(0, {}), hoverState(fanSpeedMmS(), {})};
    PlayerState pre;
    pre.live.look.held.move_back = true;
    pre.live.look.held.move_left = true;
    states.push_back(pre);
    pre.live.body.jetting = true;
    pre.live.body.jet_thrust_dir = Vec3<double>{0.0, 1.0, 0.0};
    states.push_back(pre);
    for (std::size_t k = 0; k < states.size(); ++k) {
        SCOPED_TRACE(k);
        ThrusterDemand const d = thrusterDemand(states[k], AgentPresentation{}, k_level_board);
        if (d.lit) EXPECT_TRUE(d.aimed);
        if (d.hover_fan) EXPECT_TRUE(d.aimed);
        EXPECT_NEAR(dot(d.exhaust, d.exhaust), 1.0, 1e-12);
    }
}

// --- thrusterPodPoses: hover fan and pre-aim ---

TEST(ThrusterPodPosesTest, ASlowHoverFiresEveryPodAlongItsFanAxis) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table =
            buildThrusterClearance(suit, k_thruster_flame_length_mm * mm);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        PlayerState state = podState(suit);
        state.live.body.jetting = true;
        state.live.body.jet_thrust_dir = Vec3<double>{0.0, 0.0, 1.0};
        for (double const heading : {0.0, 90.0, 225.0}) {
            ThrusterPodPoses const poses = thrusterPodPoses(
                state, AgentPresentation{}, aimAt(heading, 0.0), BodyMotion{}, table);
            ASSERT_EQ(poses.count, specs.size());
            for (std::size_t i = 0; i < poses.count; ++i) {
                SCOPED_TRACE(::testing::Message() << heading << " pod " << i);
                BoneFrame const& f = poses.torso.bones[toUnderlying(thrusterBone(specs[i]))];
                Vec3<double> const a = thrusterHoverFanAxis(specs[i].role, specs[i].side);
                EXPECT_TRUE(poses.pods[i].firing);
                expectPodVecNear(poses.pods[i].axis, f.right * a.x + f.forward * a.y + f.up * a.z);
            }
        }
    }
}

TEST(ThrusterPodPosesTest, AHoverWithoutThrustFiresNoPodSlowOrFast) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table =
            buildThrusterClearance(suit, k_thruster_flame_length_mm * mm);
        for (int const v : {0, fanSpeedMmS() + 1}) {
            PlayerState state = podState(suit);
            state.live.body.jetting = true;
            state.live.body.velocity = Vec3<ExactSpeed>{v * mm / s, 0 * mm / s, 0 * mm / s};
            ThrusterPodPoses const poses =
                thrusterPodPoses(state, AgentPresentation{}, aimAt(30.0, 0.0), BodyMotion{}, table);
            for (std::size_t i = 0; i < poses.count; ++i) {
                EXPECT_FALSE(poses.pods[i].firing) << v << " pod " << i;
            }
        }
    }
}

// A pre-aimed state fires nothing and points every pod where the same state, jetting against the
// pre-aim's exhaust, points it.
TEST(ThrusterPodPosesTest, APreAimedPodPointsWhereTheLitJetWouldAndFiresNothing) {
    HeldControls forward;  // exhaust (-1, 0, 0)
    forward.move_forward = true;
    HeldControls rising;  // exhaust (0, 0, -1)
    rising.jet_held = true;
    rising.thrust_z = 1;
    std::array<std::pair<HeldControls, Vec3<double>>, 2> const cases = {
        std::pair{forward, Vec3<double>{1.0, 0.0, 0.0}},
        std::pair{rising, Vec3<double>{0.0, 0.0, 1.0}}};
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table =
            buildThrusterClearance(suit, k_thruster_flame_length_mm * mm);
        for (auto const& [held, thrust] : cases) {
            PlayerState pre = podState(suit);
            pre.live.look.held = held;
            PlayerState lit = pre;
            lit.live.body.jetting = true;
            lit.live.body.jet_thrust_dir = thrust;
            ASSERT_TRUE(thrusterDemand(pre, AgentPresentation{}, k_level_board).aimed);
            int fired_lit = 0;
            for (BodyMotion const& motion : podMotions()) {
                for (double const heading : {0.0, 90.0}) {
                    WeaponAim const aim = aimAt(heading, 0.0);
                    ThrusterPodPoses const p =
                        thrusterPodPoses(pre, AgentPresentation{}, aim, motion, table);
                    ThrusterPodPoses const q =
                        thrusterPodPoses(lit, AgentPresentation{}, aim, motion, table);
                    ASSERT_EQ(p.count, q.count);
                    for (std::size_t i = 0; i < p.count; ++i) {
                        SCOPED_TRACE(::testing::Message() << heading << " pod " << i);
                        EXPECT_FALSE(p.pods[i].firing);
                        expectPodVecNear(p.pods[i].axis, q.pods[i].axis);
                        fired_lit += q.pods[i].firing ? 1 : 0;
                    }
                }
            }
            EXPECT_GT(fired_lit, 0) << "the lit comparison state fired no pod";
        }
    }
}

TEST(ThrusterPodPosesTest, AnUnaimedStateRestsEveryPodOnItsIdleAxis) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table =
            buildThrusterClearance(suit, k_thruster_flame_length_mm * mm);
        PlayerState state = podState(suit);
        state.live.look.held.thrust_z = 1;  // without jet_held: not aimed
        state.live.look.held.move_left = true;
        state.live.look.held.move_right = true;
        ThrusterPodPoses const poses =
            thrusterPodPoses(state, AgentPresentation{}, aimAt(30.0, 0.0), BodyMotion{}, table);
        for (std::size_t i = 0; i < poses.count; ++i) {
            SCOPED_TRACE(i);
            EXPECT_FALSE(poses.pods[i].firing);
            expectPodVecNear(poses.pods[i].axis, poses.pods[i].idle_axis);
        }
    }
}

// --- slewedThrusterPodPoses: the lit memory ---

// Up and to one side, then up and to the other: a turn of several frames between two thrusts.
PlayerState leanLeft(suit::SuitType suit) { return slewJetState(suit, {-0.5, 0.0, 1.0}); }
PlayerState leanRight(suit::SuitType suit) { return slewJetState(suit, {0.5, 0.0, 1.0}); }
PlayerState slewIdle(suit::SuitType suit) {
    PlayerState state = podState(suit);
    state.spawn.agent_id = 7;
    return state;
}

// One slewed frame of `state` at `pose_ns`.
SlewFrame slewFrame(ThrusterAimHold& hold, PlayerState const& state, std::int64_t pose_ns) {
    ThrusterClearance const table =
        buildThrusterClearance(state.spawn.suit_type, k_thruster_flame_length_mm * mm);
    ThrusterPodPoses const in =
        thrusterPodPoses(state, AgentPresentation{}, aimAt(30, 0), BodyMotion{}, table);
    return {in, slewedThrusterPodPoses(hold, state, in, pose_ns)};
}

// Settles `hold` on `state`, advancing `pose_ns`; returns the last frame.
SlewFrame settleOn(ThrusterAimHold& hold, PlayerState const& state, std::int64_t& pose_ns) {
    SlewFrame fr;
    for (int f = 0; f < k_slew_settle_frames; ++f) {
        fr = slewFrame(hold, state, pose_ns);
        pose_ns += k_slew_frame_ns;
    }
    return fr;
}

bool sameVec(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

TEST(SlewedThrusterPodPosesTest, APodFiringBeforeItsTargetTurnsStaysLitThroughTheTurn) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterAimHold hold;
        std::int64_t pose_ns = k_pose_ns;
        SlewFrame const settled = settleOn(hold, leanLeft(suit), pose_ns);
        std::array<bool, k_max_thrusters> kept{};
        for (std::size_t i = 0; i < settled.out.count; ++i) kept[i] = settled.out.pods[i].firing;
        int lit_mid_turn = 0;
        for (int f = 0; f < k_slew_settle_frames; ++f) {
            SlewFrame const fr = slewFrame(hold, leanRight(suit), pose_ns);
            pose_ns += k_slew_frame_ns;
            for (std::size_t i = 0; i < fr.in.count; ++i) {
                SCOPED_TRACE(::testing::Message() << "frame " << f << " pod " << i);
                EXPECT_EQ(hold.at(7).lit[i], fr.out.pods[i].firing);
                if (!fr.in.pods[i].firing) kept[i] = false;
                if (!kept[i]) continue;
                EXPECT_TRUE(fr.out.pods[i].firing);
                lit_mid_turn += sameVec(fr.out.pods[i].axis, fr.in.pods[i].axis) ? 0 : 1;
            }
        }
        EXPECT_GT(lit_mid_turn, 0) << "no firing pod had to turn";
    }
}

TEST(SlewedThrusterPodPosesTest, APodLightingFromDarkWaitsUntilItArrives) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterAimHold hold;
        std::int64_t pose_ns = k_pose_ns;
        (void)settleOn(hold, slewIdle(suit), pose_ns);
        int waited = 0;
        SlewFrame fr;
        for (int f = 0; f < k_slew_settle_frames; ++f) {
            fr = slewFrame(hold, leanLeft(suit), pose_ns);
            pose_ns += k_slew_frame_ns;
            for (std::size_t i = 0; i < fr.in.count; ++i) {
                SCOPED_TRACE(::testing::Message() << "frame " << f << " pod " << i);
                if (fr.out.pods[i].firing) {
                    EXPECT_TRUE(sameVec(fr.out.pods[i].axis, fr.in.pods[i].axis));
                }
                waited += fr.in.pods[i].firing && !fr.out.pods[i].firing ? 1 : 0;
            }
        }
        EXPECT_GT(waited, 0) << "no pod had to turn before lighting";
        for (std::size_t i = 0; i < fr.in.count; ++i) {
            EXPECT_EQ(fr.out.pods[i].firing, fr.in.pods[i].firing) << "settled pod " << i;
        }
    }
}

TEST(SlewedThrusterPodPosesTest, ATargetGoingDarkMidTurnDarkensThePodAtOnce) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterAimHold hold;
        std::int64_t pose_ns = k_pose_ns;
        (void)settleOn(hold, leanLeft(suit), pose_ns);
        (void)slewFrame(hold, leanRight(suit), pose_ns);  // mid-turn
        pose_ns += k_slew_frame_ns;
        SlewFrame const dark = slewFrame(hold, slewIdle(suit), pose_ns);
        for (std::size_t i = 0; i < dark.out.count; ++i) {
            EXPECT_FALSE(dark.out.pods[i].firing) << i;
            EXPECT_FALSE(hold.at(7).lit[i]) << i;
        }
    }
}

TEST(SlewedThrusterPodPosesTest, ANewEntryStartsUnlitAndFiresOnItsSnappedTarget) {
    ThrusterAimHoldEntry const fresh;
    for (bool const lit : fresh.lit) EXPECT_FALSE(lit);
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterAimHold hold;
        SlewFrame const fr = slewFrame(hold, leanLeft(suit), k_pose_ns);
        int fired = 0;
        for (std::size_t i = 0; i < fr.in.count; ++i) {
            SCOPED_TRACE(i);
            EXPECT_EQ(fr.out.pods[i].firing, fr.in.pods[i].firing);
            EXPECT_TRUE(sameVec(fr.out.pods[i].axis, fr.in.pods[i].axis));
            EXPECT_EQ(hold.at(7).lit[i], fr.out.pods[i].firing);
            fired += fr.out.pods[i].firing ? 1 : 0;
        }
        EXPECT_GT(fired, 0);
    }
}

TEST(SlewedThrusterPodPosesTest, ASecondCallAtTheSamePoseTimeGivesTheSameResult) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        for (bool const from_dark : {false, true}) {
            ThrusterAimHold hold;
            std::int64_t pose_ns = k_pose_ns;
            (void)settleOn(hold, from_dark ? slewIdle(suit) : leanLeft(suit), pose_ns);
            SlewFrame const first = slewFrame(hold, leanRight(suit), pose_ns);
            ThrusterPodPoses const again =
                slewedThrusterPodPoses(hold, leanRight(suit), first.in, pose_ns);
            ASSERT_EQ(first.out.count, again.count);
            for (std::size_t i = 0; i < again.count; ++i) {
                SCOPED_TRACE(::testing::Message() << from_dark << " pod " << i);
                EXPECT_EQ(again.pods[i].firing, first.out.pods[i].firing);
                EXPECT_TRUE(sameVec(again.pods[i].axis, first.out.pods[i].axis));
                EXPECT_TRUE(sameVec(again.pods[i].center_mm, first.out.pods[i].center_mm));
            }
        }
    }
}

TEST(SlewedThrusterPodPosesTest, AfterAGapOverTheSnapTimeEveryPodIsOnTargetAndLitAtOnce) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        for (bool const from_dark : {false, true}) {
            ThrusterAimHold hold;
            std::int64_t pose_ns = k_pose_ns;
            (void)settleOn(hold, from_dark ? slewIdle(suit) : leanLeft(suit), pose_ns);
            SlewFrame const fr =
                slewFrame(hold, leanRight(suit), pose_ns + k_thruster_slew_snap_ns + 1);
            for (std::size_t i = 0; i < fr.in.count; ++i) {
                SCOPED_TRACE(::testing::Message() << from_dark << " pod " << i);
                EXPECT_TRUE(sameVec(fr.out.pods[i].axis, fr.in.pods[i].axis));
                EXPECT_EQ(fr.out.pods[i].firing, fr.in.pods[i].firing);
            }
        }
    }
}

// --- suitPoseFrame and the overloads on its poses ---

void expectBitwise(Vec3<Length> const& a, Vec3<Length> const& b) {
    EXPECT_QUANTITY_EQ(a.x, b.x);
    EXPECT_QUANTITY_EQ(a.y, b.y);
    EXPECT_QUANTITY_EQ(a.z, b.z);
}

void expectBitwise(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.z, b.z);
}

void expectBitwise(SkeletonPose const& a, SkeletonPose const& b) {
    for (std::size_t i = 0; i < a.bones.size(); ++i) {
        SCOPED_TRACE("bone " + std::to_string(i));
        expectBitwise(a.bones[i].origin, b.bones[i].origin);
        expectBitwise(a.bones[i].right, b.bones[i].right);
        expectBitwise(a.bones[i].forward, b.bones[i].forward);
        expectBitwise(a.bones[i].up, b.bones[i].up);
    }
}

void expectBitwise(HumanArmPose const& a, HumanArmPose const& b) {
    expectBitwise(a.shoulder, b.shoulder);
    expectBitwise(a.elbow, b.elbow);
    expectBitwise(a.wrist, b.wrist);
    expectBitwise(a.hand_forward, b.hand_forward);
    expectBitwise(a.hand_up, b.hand_up);
    EXPECT_EQ(a.hold, b.hold);
    EXPECT_EQ(a.grip, b.grip);
    EXPECT_EQ(a.open_share, b.open_share);
}

void expectBitwise(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    expectBitwise(a.center, b.center);
    expectBitwise(a.forward, b.forward);
    expectBitwise(a.right, b.right);
    expectBitwise(a.up, b.up);
    expectBitwise(a.half_extents, b.half_extents);
}

void expectBitwise(SDL_FColor const& a, SDL_FColor const& b) {
    EXPECT_EQ(a.r, b.r);
    EXPECT_EQ(a.g, b.g);
    EXPECT_EQ(a.b, b.b);
    EXPECT_EQ(a.a, b.a);
}

void expectBitwise(std::optional<SidearmHarnessDraw> const& a,
                   std::optional<SidearmHarnessDraw> const& b) {
    ASSERT_EQ(a.has_value(), b.has_value());
    if (!a.has_value()) return;
    for (std::size_t i = 0; i < a->ring.points.size(); ++i) {
        expectBitwise(a->ring.points[i], b->ring.points[i]);
    }
    EXPECT_QUANTITY_EQ(a->bar_radius, b->bar_radius);
    expectBitwise(a->color, b->color);
}

void expectBitwise(std::optional<MeleeRailDraw> const& a, std::optional<MeleeRailDraw> const& b) {
    ASSERT_EQ(a.has_value(), b.has_value());
    if (!a.has_value()) return;
    expectBitwise(a->rail, b->rail);
    expectBitwise(a->color, b->color);
}

struct PoseCase {
    std::string name;
    PlayerState state;
    AgentPresentation presentation;
};

TickPoint const k_frame_now = tickFromNanos(k_pose_ns);

PoseCase settledOn(PlayerState const& base, std::size_t slot, std::string const& name) {
    PoseCase c{name + " settled " + std::to_string(slot), base, {}};
    c.state.live.slots.current = static_cast<std::uint8_t>(slot);
    c.presentation.previous_slot = c.state.live.slots.current;
    return c;
}

// `t` of the way into the switch from `from` to `to`, timed by the incoming draw (`stow` false)
// or the outgoing stow (`stow` true).
PoseCase switching(PlayerState const& base, std::size_t from, std::size_t to, double t, bool stow,
                   std::string const& name) {
    PoseCase c{
        name + (stow ? " stow " : " switch ") + std::to_string(from) + "->" + std::to_string(to),
        base,
        {}};
    c.state.live.slots.current = static_cast<std::uint8_t>(to);
    c.presentation.previous_slot = static_cast<std::uint8_t>(from);
    suit::SuitType const suit = base.spawn.suit_type;
    NanosecondI64 const d =
        stow ? slotStowDuration(suit, base.spawn.loadout.weapons, static_cast<InventorySlot>(from))
             : slotSwitchDuration(suit, base.spawn.loadout.weapons, static_cast<InventorySlot>(to));
    c.state.live.slots.switched_at =
        k_frame_now - std::llround(static_cast<double>(toNanos(d)) * t) * ns;
    return c;
}

// Every suit with its default loadout (melee, side arm and large weapon where it carries them):
// settled on each slot, mid-switch, mid-stow, buckler up and speed lance out; each with the
// default and a switched presentation.
std::vector<PoseCase> suitPoseCases() {
    std::vector<PoseCase> out;
    auto const melee = static_cast<std::size_t>(InventorySlot::k_melee);
    for (suit::SuitType const suit : k_mesh_suits) {
        std::string const name(suit::name(suit));
        PlayerState base = meshAgent(suit);
        base.live.look.laser_on = false;
        std::vector<std::size_t> slots;
        for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
            if (base.spawn.loadout.weapons[s] != weapon::WeaponType::k_none) slots.push_back(s);
        }
        for (std::size_t const s : slots) {
            out.push_back(settledOn(base, s, name));
            PoseCase dflt = settledOn(base, s, name + " default-presentation");
            dflt.presentation = AgentPresentation{};
            out.push_back(dflt);
            if (s == melee) continue;
            out.push_back(switching(base, melee, s, 0.5, false, name));
            out.push_back(switching(base, s, melee, 0.5, true, name));
            out.push_back(switching(base, s, melee, 0.6, false, name));
        }
        if (std::optional<InventorySlot> const side = sidearmSlot(base)) {
            auto const sd = static_cast<std::size_t>(*side);
            out.push_back(switching(base, melee, sd, 0.45, false, name + " side draw"));
            out.push_back(switching(base, sd, melee, 0.2, true, name + " side put-away"));
        }
        for (weapon::WeaponType const w :
             {weapon::WeaponType::k_buckler, weapon::WeaponType::k_speed_lance}) {
            PlayerState s = base;
            s.spawn.loadout.weapons[melee] = w;
            s.live.melee.deployed = true;
            if (w == weapon::WeaponType::k_buckler) {
                s.live.melee.deployed_at = k_frame_now - 200'000'000 * ns;
            } else {
                s.live.melee.cooldown_remaining = meleeCooldown(w);
            }
            for (std::size_t const cur : {melee, slots.back()}) {
                PoseCase c = settledOn(s, cur, name + " " + std::string(weapon::name(w)) + " out");
                out.push_back(c);
            }
        }
    }
    return out;
}

TEST(SuitPoseFrameTest, EachPoseIsItsDocumentedSolveOnTheSameArguments) {
    std::vector<PoseCase> const cases = suitPoseCases();
    ASSERT_FALSE(cases.empty());
    for (PoseCase const& c : cases) {
        WeaponAim const aim = egoAim(c.state);
        for (BodyMotion const& motion : meshMotions()) {
            SCOPED_TRACE(c.name + (motion.torso_pitch != 0.0 ? " moved" : " still"));
            SuitPoseFrame const f =
                suitPoseFrame(c.state, c.presentation, aim, k_frame_now, motion);
            expectBitwise(torsoSkeletonPose(c.state, aim.frame, motion), f.torso);
            HumanArmPoses const arms =
                humanArmPoses(c.state, aim, k_frame_now, motion, c.presentation);
            {
                SCOPED_TRACE("left");
                expectBitwise(arms.left, f.arms.left);
            }
            {
                SCOPED_TRACE("right");
                expectBitwise(arms.right, f.arms.right);
            }
            auto const boxes = weaponBoxPoses(c.state, aim, k_frame_now, motion, c.presentation);
            for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
                SCOPED_TRACE("box " + std::to_string(s));
                ASSERT_EQ(boxes[s].has_value(), f.weapon_boxes[s].has_value());
                if (boxes[s].has_value()) expectBitwise(*boxes[s], *f.weapon_boxes[s]);
            }
            if (HasFatalFailure()) return;
        }
    }
}

// The harness classes: no side arm, at rest, on the draw arc, in the hand, on the put-away arc.
std::vector<PoseCase> harnessCases() {
    std::vector<PoseCase> out;
    auto const melee = static_cast<std::size_t>(InventorySlot::k_melee);
    for (suit::SuitType const suit : k_mesh_suits) {
        std::string const name(suit::name(suit));
        PlayerState const base = meshAgent(suit);
        std::optional<InventorySlot> const side = sidearmSlot(base);
        if (side.has_value()) {
            auto const sd = static_cast<std::size_t>(*side);
            out.push_back(settledOn(base, melee, name + " rest"));
            out.push_back(switching(base, melee, sd, 0.45, false, name + " draw"));
            out.push_back(settledOn(base, sd, name + " in hand"));
            out.push_back(switching(base, sd, melee, 0.2, true, name + " put-away"));
        }
        PlayerState bare = base;
        while (std::optional<InventorySlot> const s = sidearmSlot(bare)) {
            bare.spawn.loadout.weapons[static_cast<std::size_t>(*s)] = weapon::WeaponType::k_none;
        }
        out.push_back(settledOn(bare, melee, name + " no side arm"));
    }
    return out;
}

TEST(SidearmHarnessDrawOnPosesTest, EqualsTheSolvingFormOnTheFramesTorsoAndRightArm) {
    int engaged = 0;
    int in_hand = 0;
    for (PoseCase const& c : harnessCases()) {
        WeaponAim const aim = egoAim(c.state);
        for (BodyMotion const& motion : meshMotions()) {
            SCOPED_TRACE(c.name + (motion.torso_pitch != 0.0 ? " moved" : " still"));
            SuitPoseFrame const f =
                suitPoseFrame(c.state, c.presentation, aim, k_frame_now, motion);
            std::optional<SidearmHarnessDraw> const want =
                sidearmHarnessDraw(c.state, c.presentation, aim, k_frame_now, motion);
            std::optional<SidearmHarnessDraw> const got =
                sidearmHarnessDraw(c.state, c.presentation, k_frame_now, f.torso, f.arms.right);
            expectBitwise(want, got);
            std::optional<double> const s = sidearmHandShare(c.state, c.presentation, k_frame_now);
            if (got.has_value()) ++engaged;
            if (s.has_value() && *s >= 1.0) {
                EXPECT_FALSE(got.has_value());
                ++in_hand;
            }
        }
    }
    EXPECT_GT(engaged, 0);
    EXPECT_GT(in_hand, 0);
}

// On a torso from another aim the overload builds the documented harness on that torso: it solves
// no torso itself.
TEST(SidearmHarnessDrawOnPosesTest, AnotherAimsTorsoGivesTheFormulaOnThatTorso) {
    int compared = 0;
    for (PoseCase const& c : harnessCases()) {
        WeaponAim const aim = egoAim(c.state);
        Vec3<double> const other_frame = aimDirFromYawPitch(-0.7, 0.1);
        for (BodyMotion const& motion : meshMotions()) {
            SCOPED_TRACE(c.name + (motion.torso_pitch != 0.0 ? " moved" : " still"));
            SuitPoseFrame const f =
                suitPoseFrame(c.state, c.presentation, aim, k_frame_now, motion);
            SkeletonPose const other = torsoSkeletonPose(c.state, other_frame, motion);
            std::optional<SidearmHarnessDraw> const got =
                sidearmHarnessDraw(c.state, c.presentation, k_frame_now, other, f.arms.right);
            std::optional<double> const s = sidearmHandShare(c.state, c.presentation, k_frame_now);
            std::optional<InventorySlot> const side = sidearmSlot(c.state);
            if (!s.has_value() || *s >= 1.0 || !side.has_value()) {
                EXPECT_FALSE(got.has_value());
                continue;
            }
            weapon::WeaponType const w =
                c.state.spawn.loadout.weapons[static_cast<std::size_t>(*side)];
            SidearmSnapPose const snap = sidearmSnapPose(
                c.state.spawn.suit_type, w, forearmBone(other, f.arms.right, BodySide::k_right),
                f.arms.right, *s);
            std::optional<SidearmHarnessDraw> const want = SidearmHarnessDraw{
                snap.ring, MilliMeterF64{k_sidearm_ring_bar_radius}, k_forearm_mount_color};
            expectBitwise(want, got);
            ++compared;
        }
    }
    EXPECT_GT(compared, 0);
}

// The melee classes: empty melee slot, occupied and settled, occupied and swinging.
std::vector<PoseCase> railCases() {
    std::vector<PoseCase> out;
    auto const melee = static_cast<std::size_t>(InventorySlot::k_melee);
    auto const first = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    for (suit::SuitType const suit : k_mesh_suits) {
        std::string const name(suit::name(suit));
        PlayerState base = meshAgent(suit);
        base.spawn.loadout.weapons[melee] = weapon::WeaponType::k_sword;
        out.push_back(settledOn(base, melee, name + " sword"));
        out.push_back(settledOn(base, first, name + " sword"));
        PlayerState swinging = base;
        swinging.live.melee.cooldown_remaining = meleeCooldown(weapon::WeaponType::k_sword) -
                                                 meleeOf(weapon::WeaponType::k_sword).swing / 2;
        out.push_back(settledOn(swinging, first, name + " swinging"));
        PlayerState empty = base;
        empty.spawn.loadout.weapons[melee] = weapon::WeaponType::k_none;
        out.push_back(settledOn(empty, first, name + " empty melee"));
    }
    return out;
}

TEST(MeleeRailDrawOnPosesTest, EqualsTheSolvingFormOnTheFramesTorsoAndLeftArm) {
    int engaged = 0;
    int empty = 0;
    for (PoseCase const& c : railCases()) {
        WeaponAim const aim = egoAim(c.state);
        for (BodyMotion const& motion : meshMotions()) {
            SCOPED_TRACE(c.name + (motion.torso_pitch != 0.0 ? " moved" : " still"));
            SuitPoseFrame const f =
                suitPoseFrame(c.state, c.presentation, aim, k_frame_now, motion);
            std::optional<MeleeRailDraw> const want =
                meleeRailDraw(c.state, c.presentation, aim, k_frame_now, motion);
            std::optional<MeleeRailDraw> const got = meleeRailDraw(c.state, f.torso, f.arms.left);
            expectBitwise(want, got);
            if (got.has_value()) {
                ++engaged;
            } else {
                ++empty;
            }
        }
    }
    EXPECT_GT(engaged, 0);
    EXPECT_GT(empty, 0);
}

TEST(MeleeRailDrawOnPosesTest, AnotherAimsTorsoGivesTheFormulaOnThatTorso) {
    int compared = 0;
    for (PoseCase const& c : railCases()) {
        WeaponAim const aim = egoAim(c.state);
        for (BodyMotion const& motion : meshMotions()) {
            SCOPED_TRACE(c.name + (motion.torso_pitch != 0.0 ? " moved" : " still"));
            SuitPoseFrame const f =
                suitPoseFrame(c.state, c.presentation, aim, k_frame_now, motion);
            SkeletonPose const other =
                torsoSkeletonPose(c.state, aimDirFromYawPitch(-0.7, 0.1), motion);
            std::optional<MeleeRailDraw> const got = meleeRailDraw(c.state, other, f.arms.left);
            if (c.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] ==
                weapon::WeaponType::k_none) {
                EXPECT_FALSE(got.has_value());
                continue;
            }
            std::optional<MeleeRailDraw> const want =
                MeleeRailDraw{meleeRailBox(c.state.spawn.suit_type,
                                           forearmBone(other, f.arms.left, BodySide::k_left)),
                              k_forearm_mount_color};
            expectBitwise(want, got);
            ++compared;
        }
    }
    EXPECT_GT(compared, 0);
}

}  // namespace
}  // namespace unbound::render
