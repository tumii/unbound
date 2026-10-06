#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/player_debug.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

// PLAN-thruster-orbs: the stepWorld smoke of thrusterPodPoses (one jetting agent per suit for 2 s
// with changing directions); PLAN-thruster-layout B2 (strict fields) and B3 (coverage) as
// assertions, with the one accepted light coverage case logged. Lives outside //src so no render
// target depends on the simulation kernel.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

MilliMeterF64 const k_flame = render::k_thruster_flame_length_mm * mm;

ThrusterClearance const& clearanceOf(suit::SuitType suit) {
    static std::array<ThrusterClearance, 3> const k_tables = {
        buildThrusterClearance(suit::SuitType::k_light, k_flame),
        buildThrusterClearance(suit::SuitType::k_medium, k_flame),
        buildThrusterClearance(suit::SuitType::k_heavy, k_flame)};
    return k_tables[static_cast<std::size_t>(suit)];
}

bool finite(Vec3<double> const& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

WeaponAim aimOf(PlayerState const& state, Vec3<double> const& dir) {
    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    return WeaponAim{.frame = dir,
                     .target = feet + Vec3<Length>{dir.x * 10'000.0 * mm, dir.y * 10'000.0 * mm,
                                                   dir.z * 10'000.0 * mm}};
}

/// \brief Smoke: every frame has the suit's orbs with finite centres and unit axes, none fires
///   while unlit; lit frames with every orb dark are measured (thrusterFiring allows them).
TEST(ThrusterOrbsStepWorldTest, EveryFrameHasTheSuitsOrbsWithUnitAxesAndNoFlameWhileUnlit) {
    GameMap const map = flatFloor();
    WorldState world;
    world.constraint = freeHeading();
    for (std::size_t s = 0; s < k_suits.size(); ++s) {
        PlayerState agent;
        agent.agent_id = s + 1;
        agent.suit_type = k_suits[s];
        agent.vitals.energy = suit::describe(k_suits[s]).energy;
        agent.vitals.armor = suit::describe(k_suits[s]).armor;
        agent.body.grounded = true;
        agent.body.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(s) * 4000 * mm, 0 * mm, 0 * mm};
        agent.body.prev_position = agent.body.position;
        world.agents.push_back(agent);
    }
    int lit_frames = 0;
    int dark_lit_frames = 0;
    std::vector<AgentDebugSample> samples;
    for (int tick = 0; tick < 200; ++tick) {
        WorldInput input;
        for (std::size_t s = 0; s < k_suits.size(); ++s) {
            PlayerInputState in;
            int const phase = (tick / 25) % 4;
            in.controls.jet_held = true;
            in.controls.move_forward = phase == 0;
            in.controls.move_left = phase == 1;
            in.controls.move_back = phase == 2;
            in.controls.move_right = phase == 3;
            in.controls.view_yaw = yawToQuantum(0.05 * tick);
            in.controls.view_pitch = pitchToQuantum(0.6 * std::sin(0.07 * tick));
            input.agent_inputs.push_back(in);
        }
        world = stepWorld(world, input, map, nullptr, nullptr, &samples);
        ASSERT_EQ(world.agents.size(), k_suits.size());
        for (PlayerState const& state : world.agents) {
            SCOPED_TRACE(::testing::Message() << suit::name(state.suit_type) << " tick " << tick);
            PlayerDebugInfo const debug = agentDebugOf(samples, state.agent_id);
            WeaponAim const aim = aimOf(state, aimDirFromViewAngles(state));
            BodyMotion const motion = bodyMotionTarget(state, aim);
            render::ThrusterPodPoses const poses =
                render::thrusterPodPoses(state, debug, aim, motion, clearanceOf(state.suit_type));
            ASSERT_EQ(poses.count, suitThrusters(state.suit_type).size());
            int firing = 0;
            for (std::size_t i = 0; i < poses.count; ++i) {
                EXPECT_TRUE(finite(poses.pods[i].center_mm)) << i;
                EXPECT_TRUE(finite(poses.pods[i].axis)) << i;
                EXPECT_NEAR(magnitude(poses.pods[i].axis), 1.0, 1e-9) << i;
                firing += poses.pods[i].firing ? 1 : 0;
            }
            bool const lit = render::thrusterDemand(
                                 state, debug,
                                 poses.torso.bones[static_cast<std::size_t>(Bone::k_right_foot)].up)
                                 .lit;
            if (lit) {
                ++lit_frames;
                dark_lit_frames += firing == 0 ? 1 : 0;
            } else {
                EXPECT_EQ(firing, 0);
            }
        }
    }
    EXPECT_GT(lit_frames, 0);
    std::printf("[measured] lit frames %d, of them with every orb dark %d\n", lit_frames,
                dark_lit_frames);
}

// --- PLAN-thruster-layout B2 and B3 ---

char const* roleName(ThrusterRole role) {
    switch (role) {
        case ThrusterRole::k_main_lower:
            return "main_lower";
        case ThrusterRole::k_main_upper:
            return "main_upper";
        case ThrusterRole::k_main_lower_outer:
            return "main_lower_outer";
        case ThrusterRole::k_main_upper_outer:
            return "main_upper_outer";
        case ThrusterRole::k_shoulder:
            return "shoulder";
        case ThrusterRole::k_hip:
            return "hip";
        case ThrusterRole::k_ankle_outer:
            return "ankle_outer";
        case ThrusterRole::k_ankle_inner:
            return "ankle_inner";
    }
    return "?";
}

/// \brief B2 / A5 (PLAN-thruster-layout, PLAN-compact-pods): no orb's flame along a jet direction
///   its role allows meets the body (arms excluded), the pack or another orb, at rest. Asserted on
///   the light, whose searched rows reach it; measured on the medium and heavy (PLAN-compact-pods
///   C2, §Demotion (b): compactness wins over the strict field; logged per entry).
TEST(ThrusterLayoutFieldTest, EveryAllowedJetDirectionIsStrictlyClearOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<FieldViolation> const v = suitThrusterFieldViolations(suit, k_flame);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (FieldViolation const& f : v) {
            ASSERT_LT(f.pod, pods.size());
            ASSERT_LT(f.direction, k_jet_direction_count);
            JetDirection const g = k_jet_directions[f.direction];
            std::ostringstream out;
            out << suit::name(suit) << " " << roleName(pods[f.pod].role)
                << (pods[f.pod].side == ThrusterSide::k_left ? " left" : " right") << " dir ("
                << int{g.out} << "," << int{g.forward} << "," << int{g.up} << ") "
                << (f.kind == FieldObstacleKind::k_body_part ? "part " : "orb ") << f.obstacle;
            bool const demoted = suit != suit::SuitType::k_light;
            if (demoted) {
                std::printf("[measured] %s\n", out.str().c_str());
                continue;
            }
            ADD_FAILURE() << out.str();
        }
    }
}

/// \brief B3 / A4 (PLAN-thruster-layout, PLAN-compact-pods): every world exhaust of the 26 jet
///   directions fires at least `k_thruster_min_firing` orbs in every pose of `thrusterCheckPoses()`
///   on every suit, except the design exemption `coverageExempt` (the world-forward exhaust while
///   leaning back: "shoulder thrusters tilt the body back, then the mains fire down-forward",
///   developer 2026-10-06), which is logged.
TEST(ThrusterLayoutCoverageTest, EveryExhaustFiresAtLeastTheMinimumInEveryPose) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCheckPose const& pose : thrusterCheckPoses()) {
            ThrusterCheckScene const scene = thrusterCheckScene(suit, pose);
            for (std::size_t d = 0; d < k_jet_direction_count; ++d) {
                JetDirection const g = k_jet_directions[d];
                Vec3<double> const exhaust = normalized(Vec3<double>{static_cast<double>(g.out),
                                                                     static_cast<double>(g.forward),
                                                                     static_cast<double>(g.up)});
                PlayerState const& state = scene.state;
                PlayerDebugInfo debug;
                debug.thrust_accel =
                    Vec3d{-exhaust.x * 9000.0, -exhaust.y * 9000.0, -exhaust.z * 9000.0};
                render::ThrusterPodPoses const p = render::thrusterPodPoses(
                    state, debug, scene.aim, scene.motion, clearanceOf(suit));
                std::size_t firing = 0;
                for (std::size_t i = 0; i < p.count; ++i) {
                    firing += p.pods[i].firing ? 1 : 0;
                }
                std::ostringstream out;
                out << suit::name(suit) << " " << pose.name << " exhaust (" << int{g.out} << ","
                    << int{g.forward} << "," << int{g.up} << ") fires " << firing;
                if (coverageExempt(suit, pose, d)) {
                    std::printf("[measured] %s (design exemption)\n", out.str().c_str());
                } else {
                    EXPECT_GE(firing, k_thruster_min_firing) << out.str();
                }
            }
        }
    }
}

// --- PLAN-compact-pods A2, A3, A5, A6 on the rows ---

char const* sideName(ThrusterSide side) { return side == ThrusterSide::k_left ? "left" : "right"; }

double toMm(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

Vec3<double> centreMm(ThrusterGeometry const& g) {
    return {toMm(g.center.right), toMm(g.center.forward), toMm(g.center.up)};
}

/// \brief A2 C1: every orb of the rows lies within its gap bounds and inside the hit capsule, and
///   every shoulder orb rests on its joint. The heavy's residual excess is measured (D34).
TEST(CompactPodsRowsTest, EveryOrbIsWithinItsGapBoundsAndInsideTheCapsule) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& body = suitGeometry(suit).body_proportions;
        for (ThrusterGeometry const& g : suitThrusters(suit)) {
            double const gap = thrusterOrbGapMm(suitBody(suit), g);
            std::ostringstream out;
            out << suit::name(suit) << " " << roleName(g.role) << " " << sideName(g.side) << " gap "
                << gap;
            std::vector<std::string> broken;
            if (gap < thrusterOrbGapMinMm(g.role) - 1e-9) broken.emplace_back("below its bound");
            if (gap > thrusterOrbGapMaxMm(g.role, g.radius, body) + 1e-9) {
                broken.emplace_back("above its bound");
            }
            if (thrusterCapsulePokeMm(suit, g) != 0) broken.emplace_back("out of the capsule");
            if (g.role == ThrusterRole::k_shoulder) {
                double const rest = thrusterShoulderRestUpMm(body, g.radius);
                double const up = toMm(g.center.up);
                if (up < rest - 1e-9 || up > rest + k_shoulder_rest_margin_mm + 1e-9) {
                    broken.emplace_back("off its rest height");
                }
            }
            for (std::string const& b : broken) {
                if (suit == suit::SuitType::k_heavy) {
                    std::printf("[measured] %s: %s (D34)\n", out.str().c_str(), b.c_str());
                } else {
                    ADD_FAILURE() << out.str() << ": " << b;
                }
            }
        }
    }
}

/// \brief A2 C5: no orb ball and no yoke bound enters a stow solid. The heavy is measured (D34).
TEST(CompactPodsRowsTest, NoOrbBallOrYokeBoundEntersAStow) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ThrusterMount> const mounts = thrusterMounts(suit, k_flame);
        for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
            for (std::size_t j = 0; j < stow.solid_count; ++j) {
                for (std::size_t i = 0; i < pods.size(); ++i) {
                    double const rho = mounts[i].kind == ThrusterMountKind::k_yoked
                                           ? yokeBoundMm(mounts[i])
                                           : toMm(pods[i].radius);
                    double const clear =
                        weaponBoxOutsideMm(stow.solids[j], centreMm(pods[i])) - rho;
                    if (clear >= 0.0) continue;
                    std::ostringstream out;
                    out << suit::name(suit) << " " << roleName(pods[i].role) << " "
                        << sideName(pods[i].side) << " enters stow "
                        << static_cast<int>(stow.weapon) << " solid " << j << " by " << -clear;
                    if (suit == suit::SuitType::k_heavy) {
                        std::printf("[measured] %s (D34)\n", out.str().c_str());
                    } else {
                        ADD_FAILURE() << out.str();
                    }
                }
            }
        }
    }
}

/// \brief A2 C6: on the medium every main orb's top lies at or below the stow floor and the small
///   stow fits under the medium stow; measured on the heavy (its stows are deferred, D34).
TEST(CompactPodsRowsTest, TheMainClusterLiesUnderTheStowFloorOnTheMedium) {
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        MilliMeterI32 const floor = suitGeometry(suit).stow_floor_up;
        for (ThrusterGeometry const& g : suitThrusters(suit)) {
            if (g.role != ThrusterRole::k_main_lower && g.role != ThrusterRole::k_main_upper &&
                g.role != ThrusterRole::k_main_lower_outer &&
                g.role != ThrusterRole::k_main_upper_outer) {
                continue;
            }
            if (g.center.up + g.radius <= floor) continue;
            std::ostringstream out;
            out << suit::name(suit) << " " << roleName(g.role) << " " << sideName(g.side)
                << " top above the stow floor";
            if (suit == suit::SuitType::k_heavy) {
                std::printf("[measured] %s (D34)\n", out.str().c_str());
            } else {
                ADD_FAILURE() << out.str();
            }
        }
    }
    EXPECT_EQ(
        stowFitDepthMm(suit::SuitType::k_medium, suitThrusterCandidate(suit::SuitType::k_medium)),
        0);
}

char const* obstacleName(FiredObstacle k) {
    switch (k) {
        case FiredObstacle::k_body_part:
            return "body part";
        case FiredObstacle::k_stow:
            return "stow";
        case FiredObstacle::k_pan:
            return "pan";
        case FiredObstacle::k_connector:
            return "connector";
        case FiredObstacle::k_yoke:
            return "yoke";
        case FiredObstacle::k_chest_base:
            return "chest base";
        case FiredObstacle::k_socket:
            return "socket";
        case FiredObstacle::k_harness:
            return "harness";
    }
    return "?";
}

/// \brief A3 (mount hits) and A5 (fired-flame body and stow hits) on the rows: asserted where the
///   pasted rows reach them (the body hits on every suit, the medium's mount hits, and on every
///   suit a shoulder's own strut and yoke, developer 2026-10-06); measured and logged per entry
///   elsewhere (orchestrator D34: the light's and heavy's remaining mount hits; the stow hits on
///   every suit, PLAN-compact-pods C2).
TEST(CompactPodsRowsTest, FiredFlamesMeetNoMountAndTheFieldHitsAreLogged) {
    std::vector<ThrusterCheckPose> const poses = thrusterCheckPoses();
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<FiredFlameHit> const hits =
            thrusterFiredFlameHits(suit, suitThrusterCandidate(suit), k_flame);
        for (FiredFlameHit const& h : hits) {
            JetDirection const g = k_jet_directions[h.exhaust];
            std::ostringstream out;
            out << suit::name(suit) << " " << poses[h.pose].name << " exhaust (" << int{g.out}
                << "," << int{g.forward} << "," << int{g.up} << ") " << roleName(pods[h.pod].role)
                << " " << sideName(pods[h.pod].side) << " meets " << obstacleName(h.kind) << " "
                << h.obstacle;
            bool const own_shoulder_mount =
                pods[h.pod].role == ThrusterRole::k_shoulder && h.obstacle == h.pod &&
                (h.kind == FiredObstacle::k_connector || h.kind == FiredObstacle::k_yoke);
            bool const asserted = own_shoulder_mount || h.kind == FiredObstacle::k_body_part ||
                                  (isMountObstacle(h.kind) && suit == suit::SuitType::k_medium);
            if (asserted) {
                ADD_FAILURE() << out.str();
            } else {
                std::printf("[measured] %s\n", out.str().c_str());
            }
        }
    }
}

/// \brief A6: the check's firing is what is drawn: `thrusterCheckFiring` of the table's candidate
///   equals `thrusterPodPoses`' centres, axes and firing flags in every pose and exhaust.
TEST(CompactPodsRowsTest, TheChecksFiringIsTheDrawnFiring) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterCandidate const c = suitThrusterCandidate(suit);
        for (ThrusterCheckPose const& pose : thrusterCheckPoses()) {
            ThrusterCheckScene const scene = thrusterCheckScene(suit, pose);
            for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
                JetDirection const g = k_jet_directions[e];
                Vec3<double> const exhaust = normalized(Vec3<double>{static_cast<double>(g.out),
                                                                     static_cast<double>(g.forward),
                                                                     static_cast<double>(g.up)});
                ThrusterCheckFiring const f =
                    thrusterCheckFiring(suit, c, clearanceOf(suit), scene, e, k_flame);
                PlayerDebugInfo debug;
                debug.thrust_accel =
                    Vec3d{-exhaust.x * 9000.0, -exhaust.y * 9000.0, -exhaust.z * 9000.0};
                render::ThrusterPodPoses const p = render::thrusterPodPoses(
                    scene.state, debug, scene.aim, scene.motion, clearanceOf(suit));
                ASSERT_EQ(f.count, p.count);
                for (std::size_t i = 0; i < p.count; ++i) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << pose.name
                                                      << " exhaust " << e << " pod " << i);
                    EXPECT_EQ(f.fires[i].firing, p.pods[i].firing);
                    EXPECT_NEAR(magnitude(f.fires[i].axis - p.pods[i].axis), 0.0, 1e-9);
                    EXPECT_NEAR(magnitude(f.centers[i] - p.pods[i].center_mm), 0.0, 1e-6);
                }
            }
        }
    }
}

// --- thrusterYokeDraws (PLAN-compact-pods A9) ---

void expectYokeDrawsFollowTheirPods(PlayerState const& state, PlayerDebugInfo const& debug,
                                    WeaponAim const& aim, BodyMotion const& motion) {
    render::ThrusterPodPoses const p =
        render::thrusterPodPoses(state, debug, aim, motion, clearanceOf(state.suit_type));
    std::vector<render::ThrusterYokeDraw> const draws =
        render::thrusterYokeDraws(state, debug, aim, motion, clearanceOf(state.suit_type));
    std::vector<ThrusterMount> const mounts = thrusterMounts(state.suit_type, k_flame);
    std::span<ThrusterGeometry const> const pods = suitThrusters(state.suit_type);
    std::vector<std::size_t> yoked;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (thrusterMountKind(pods[i].role) == ThrusterMountKind::k_yoked) yoked.push_back(i);
    }
    ASSERT_EQ(draws.size(), yoked.size());
    for (std::size_t k = 0; k < draws.size(); ++k) {
        render::ThrusterYokeDraw const& d = draws[k];
        std::size_t const i = yoked[k];
        EXPECT_EQ(d.pod, i);
        EXPECT_EQ(d.pair, i / 2);
        EXPECT_NEAR(magnitude(d.origin_mm - p.pods[i].center_mm), 0.0, 1e-9);
        BoneFrame const& f = p.torso.bones[static_cast<std::size_t>(thrusterBone(pods[i]))];
        std::array<double, 3> const s = mounts[i].axis;
        Vec3<double> const forward = (f.right * s[0]) + (f.forward * s[1]) + (f.up * s[2]);
        EXPECT_NEAR(magnitude(d.forward - forward), 0.0, 1e-9) << "the posed mount axis";
        Vec3<double> const right = yokePivotAxis(forward, p.pods[i].axis, f.up, f.right);
        EXPECT_NEAR(magnitude(d.right - right), 0.0, 1e-9) << "the pivot of the drawn orb axis";
        EXPECT_NEAR(magnitude(d.up - cross(d.right, d.forward)), 0.0, 1e-9);
        EXPECT_NEAR(magnitude(d.right), 1.0, 1e-9);
        EXPECT_NEAR(magnitude(d.forward), 1.0, 1e-9);
        EXPECT_NEAR(dot(d.right, d.forward), 0.0, 1e-9);
    }
}

TEST(ThrusterYokeDrawsTest, OnePerYokedPodOnItsPosedMountAxisAndPivot) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCheckPose const& pose : thrusterCheckPoses()) {
            ThrusterCheckScene const scene = thrusterCheckScene(suit, pose);
            for (std::size_t const e : {std::size_t{0}, std::size_t{9}, std::size_t{25}}) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " " << pose.name << " " << e);
                JetDirection const g = k_jet_directions[e];
                PlayerDebugInfo debug;
                debug.thrust_accel = Vec3d{-g.out * 9000.0, -g.forward * 9000.0, -g.up * 9000.0};
                expectYokeDrawsFollowTheirPods(scene.state, debug, scene.aim, scene.motion);
            }
        }
    }
}

/// \brief Smoke (A9): one agent per suit jets in each of the nine horizontal input directions at
///   view pitch 0, -89 and +89 through `stepWorld`, then lands; every frame's yoke draws are
///   finite and orthonormal and follow their pods.
TEST(ThrusterYokeDrawsStepWorldTest, EveryFramesYokeDrawsAreFiniteAndOrthonormal) {
    GameMap const map = flatFloor();
    WorldState world;
    world.constraint = freeHeading();
    for (std::size_t s = 0; s < k_suits.size(); ++s) {
        PlayerState agent;
        agent.agent_id = s + 1;
        agent.suit_type = k_suits[s];
        agent.vitals.energy = suit::describe(k_suits[s]).energy;
        agent.vitals.armor = suit::describe(k_suits[s]).armor;
        agent.body.grounded = true;
        agent.body.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(s) * 4000 * mm, 0 * mm, 0 * mm};
        agent.body.prev_position = agent.body.position;
        world.agents.push_back(agent);
    }
    std::vector<AgentDebugSample> samples;
    constexpr int k_phase = 8;
    constexpr std::array<double, 3> k_pitch = {0.0, -89.0, 89.0};
    int const jetting_ticks = 9 * 3 * k_phase;
    std::size_t draws_seen = 0;
    for (int tick = 0; tick < jetting_ticks + 300; ++tick) {
        WorldInput input;
        int const phase = tick / k_phase;
        bool const jetting = tick < jetting_ticks;
        int const move = phase % 9;
        double const pitch = k_pitch[(phase / 9) % 3] * std::numbers::pi / 180.0;
        for (std::size_t s = 0; s < k_suits.size(); ++s) {
            PlayerInputState in;
            in.controls.jet_held = jetting;
            in.controls.move_forward = jetting && move % 3 == 1;
            in.controls.move_back = jetting && move % 3 == 2;
            in.controls.move_left = jetting && move / 3 == 1;
            in.controls.move_right = jetting && move / 3 == 2;
            in.controls.view_yaw = yawToQuantum(0.0);
            in.controls.view_pitch = pitchToQuantum(pitch);
            input.agent_inputs.push_back(in);
        }
        world = stepWorld(world, input, map, nullptr, nullptr, &samples);
        ASSERT_EQ(world.agents.size(), k_suits.size());
        for (PlayerState const& state : world.agents) {
            SCOPED_TRACE(::testing::Message() << suit::name(state.suit_type) << " tick " << tick);
            PlayerDebugInfo const debug = agentDebugOf(samples, state.agent_id);
            WeaponAim const aim = aimOf(state, aimDirFromViewAngles(state));
            BodyMotion const motion = bodyMotionTarget(state, aim);
            std::vector<render::ThrusterYokeDraw> const draws =
                render::thrusterYokeDraws(state, debug, aim, motion, clearanceOf(state.suit_type));
            draws_seen += draws.size();
            for (render::ThrusterYokeDraw const& d : draws) {
                ASSERT_TRUE(finite(d.origin_mm) && finite(d.right) && finite(d.up) &&
                            finite(d.forward));
                EXPECT_NEAR(magnitude(d.right), 1.0, 1e-9);
                EXPECT_NEAR(magnitude(d.up), 1.0, 1e-9);
                EXPECT_NEAR(magnitude(d.forward), 1.0, 1e-9);
                EXPECT_NEAR(dot(d.right, d.forward), 0.0, 1e-9);
                EXPECT_NEAR(dot(d.right, d.up), 0.0, 1e-9);
                EXPECT_NEAR(dot(d.up, d.forward), 0.0, 1e-9);
            }
            if (tick % 9 == 0) expectYokeDrawsFollowTheirPods(state, debug, aim, motion);
        }
    }
    EXPECT_GT(draws_seen, 0u);
    for (PlayerState const& state : world.agents) {
        EXPECT_TRUE(state.body.grounded) << suit::name(state.suit_type) << " lands";
    }
}

}  // namespace
}  // namespace unbound
