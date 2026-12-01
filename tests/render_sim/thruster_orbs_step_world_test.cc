/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_slew.hpp"
#include "src/unbound/animation/thruster_tuck.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"

// The stepWorld smoke of thrusterPodPoses (one jetting agent per suit with changing directions, and
// one per suit and jet direction); the strict and stow field, rest coverage, capsule and stow fit
// checks of the rule-placed rows, with the deferred stow cases logged. Lives outside //src so no
// render target depends on the simulation kernel.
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
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    return WeaponAim{.frame = dir,
                     .target = feet + Vec3<Length>{dir.x * 10'000.0 * mm, dir.y * 10'000.0 * mm,
                                                   dir.z * 10'000.0 * mm}};
}

/// \brief Smoke: every frame has the suit's orbs with finite centres and unit axes, none fires
///   while unlit; lit frames with every orb dark are measured (thrusterFiring allows them).
TEST(ThrusterOrbsStepWorldTest, EveryFrameHasTheSuitsOrbsWithUnitAxesAndNoFlameWhileUnlit) {
    GameMap const map = flatFloor();
    WorldState world;
    world.rules.constraint = freeHeading();
    for (std::size_t s = 0; s < k_suits.size(); ++s) {
        PlayerState agent;
        agent.spawn.agent_id = s + 1;
        agent.spawn.suit_type = k_suits[s];
        agent.live.vitals.energy = suit::describe(k_suits[s]).energy;
        agent.live.vitals.armor = suit::describe(k_suits[s]).armor;
        agent.live.body.grounded = true;
        agent.live.body.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(s) * 4000 * mm, 0 * mm, 0 * mm};
        agent.live.body.prev_position = agent.live.body.position;
        world.agents.push_back(agent);
    }
    int lit_frames = 0;
    int dark_lit_frames = 0;
    WorldPresentation folded;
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
        WorldState const before = world;
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events, nullptr);
        folded = foldWorldPresentation(folded, before, world, events);
        ASSERT_EQ(world.agents.size(), k_suits.size());
        for (PlayerState const& state : world.agents) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(state.spawn.suit_type) << " tick " << tick);
            WeaponAim const aim = aimOf(state, aimDirFromViewAngles(state));
            BodyMotion const motion = bodyMotionTarget(state, aim);
            AgentPresentation const presentation = presentationOf(folded, state.spawn.agent_id);
            render::ThrusterPodPoses const poses = render::thrusterPodPoses(
                state, presentation, aim, motion, clearanceOf(state.spawn.suit_type));
            ASSERT_EQ(poses.count, suitThrusters(state.spawn.suit_type).size());
            int firing = 0;
            for (std::size_t i = 0; i < poses.count; ++i) {
                EXPECT_TRUE(finite(poses.pods[i].center_mm)) << i;
                EXPECT_TRUE(finite(poses.pods[i].axis)) << i;
                EXPECT_NEAR(magnitude(poses.pods[i].axis), 1.0, 1e-9) << i;
                firing += poses.pods[i].firing ? 1 : 0;
            }
            bool const lit = render::thrusterDemand(
                                 state, presentation,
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

/// \brief A mesh table with only the clearance tables filled, every suit and tuck step, as
///   `drawnThrusterPodPoses` needs them.
render::SuitMeshTable const& clearanceMeshTable() {
    static render::SuitMeshTable const k_table = [] {
        render::SuitMeshTable t;
        for (suit::SuitType const suit : k_suits) {
            for (std::size_t n = 0; n < k_thruster_tuck_steps; ++n) {
                t.clearance[static_cast<std::size_t>(suit)][n] =
                    buildThrusterClearance(suit, n, k_flame);
            }
        }
        return t;
    }();
    return k_table;
}

constexpr std::int64_t k_frame_ns = 10'000'000;  // one 10 ms frame per stepWorld tick

/// \brief Smoke: for each suit and each of the 26 jet directions `(o, f, u)` an agent spawned
///   standing jets for 30 ticks of `stepWorld` with `move_right`/`move_left` for `o = +-1`,
///   `move_forward`/`move_back` for `f = +-1`, `jet_held` always and `thrust_z = u`. In every frame
///   of the drawn pods (`drawnThrusterPodPoses`, 10 ms frames) no firing orb's flame
///   (`flameClearsOrb` over the drawn flame length, from its drawn centre) passes within `R + R/2 +
///   k_thruster_clearance_margin_mm` of another orb's drawn centre, except the pairs
///   `isThrusterOrbObstacle` exempts (a heel orb in a main's forward-and-down exhaust), and over
///   the 30 frames at least one orb fires.
TEST(ThrusterOrbsStepWorldTest, JettingEveryWayNoFlameCrossesAnOrbAndSomeOrbFires) {
    GameMap const map = flatFloor();
    render::SuitMeshTable const& meshes = clearanceMeshTable();
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            JetDirection const g = k_jet_directions[k];
            WorldState world;
            world.rules.constraint = freeHeading();
            PlayerState agent;
            agent.spawn.agent_id = 1;
            agent.spawn.suit_type = suit;
            agent.live.vitals.energy = suit::describe(suit).energy;
            agent.live.vitals.armor = suit::describe(suit).armor;
            agent.live.body.grounded = true;
            world.agents.push_back(agent);
            int fired = 0;
            WorldPresentation folded;
            ThrusterAimHold hold;
            for (int tick = 0; tick < 30; ++tick) {
                WorldInput input;
                PlayerInputState in;
                in.controls.jet_held = true;
                in.controls.thrust_z = static_cast<std::int8_t>(g.up);
                in.controls.move_right = g.out == 1;
                in.controls.move_left = g.out == -1;
                in.controls.move_forward = g.forward == 1;
                in.controls.move_back = g.forward == -1;
                input.agent_inputs.push_back(in);
                WorldState const before = world;
                WorldStepEvents events;
                world = stepWorld(world, input, map, nullptr, &events, nullptr);
                folded = foldWorldPresentation(folded, before, world, events);
                PlayerState const& state = world.agents.front();
                WeaponAim const aim = aimOf(state, aimDirFromViewAngles(state));
                BodyMotion const motion = bodyMotionTarget(state, aim);
                render::ThrusterPodPoses const poses = render::drawnThrusterPodPoses(
                    state, presentationOf(folded, state.spawn.agent_id), aim, motion, meshes, hold,
                    tick * k_frame_ns);
                BoneFrame const& chest = poses.torso.bones[static_cast<std::size_t>(Bone::k_chest)];
                for (std::size_t i = 0; i < poses.count; ++i) {
                    if (!poses.pods[i].firing) continue;
                    ++fired;
                    Vec3<double> const v = poses.pods[i].axis;
                    for (std::size_t j = 0; j < poses.count; ++j) {
                        if (j == i) continue;
                        Vec3<double> const b{dot(chest.right, v), dot(chest.forward, v),
                                             dot(chest.up, v)};
                        if (!isThrusterOrbObstacle(specs[i].role, specs[j].role, b)) continue;
                        EXPECT_TRUE(flameClearsOrb(poses.pods[i].center_mm, specs[i].radius, v,
                                                   k_flame, poses.pods[j].center_mm,
                                                   specs[j].radius))
                            << suit::name(suit) << " dir " << k << " tick " << tick << " pod " << i
                            << " crosses orb " << j;
                    }
                }
            }
            EXPECT_GT(fired, 0) << suit::name(suit) << " dir " << k;
        }
    }
}

// --- Strict fields and coverage ---

char const* roleName(ThrusterRole role) {
    switch (role) {
        case ThrusterRole::k_main_lower:
            return "main_lower";
        case ThrusterRole::k_main_upper:
            return "main_upper";
        case ThrusterRole::k_main_lower_outer:
            return "main_lower_outer";
        case ThrusterRole::k_main_rear:
            return "main_rear";
        case ThrusterRole::k_shoulder:
            return "shoulder";
        case ThrusterRole::k_waist:
            return "waist";
        case ThrusterRole::k_heel_outer:
            return "heel_outer";
        case ThrusterRole::k_heel_inner:
            return "heel_inner";
    }
    return "?";
}

char const* kindName(FieldObstacleKind kind) {
    switch (kind) {
        case FieldObstacleKind::k_body_part:
            return "part";
        case FieldObstacleKind::k_orb:
            return "orb";
        case FieldObstacleKind::k_stow:
            return "stow";
    }
    return "?";
}

/// \brief Logs and fails every entry of `v` (`pods` the suit's orbs).
void expectNoViolation(suit::SuitType suit, std::vector<FieldViolation> const& v) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    for (FieldViolation const& f : v) {
        ASSERT_LT(f.pod, pods.size());
        ASSERT_LT(f.direction, k_jet_direction_count);
        JetDirection const g = k_jet_directions[f.direction];
        ADD_FAILURE() << suit::name(suit) << " " << roleName(pods[f.pod].role)
                      << (pods[f.pod].side == ThrusterSide::k_left ? " left" : " right") << " dir ("
                      << int{g.out} << "," << int{g.forward} << "," << int{g.up} << ") "
                      << kindName(f.kind) << " " << f.obstacle;
    }
}

/// \brief A2: no orb's exhaust column along a jet direction its role allows meets the body (arms
///   excluded), the pack or another orb, at rest, on every suit.
TEST(ThrusterLayoutFieldTest, EveryAllowedJetDirectionIsStrictlyClearOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        expectNoViolation(suit, suitThrusterFieldViolations(suit, k_flame));
    }
}

/// \brief A3: no orb's exhaust column along a jet direction its role allows meets a stowed gun, at
///   rest, on every suit.
TEST(ThrusterLayoutFieldTest, EveryAllowedJetDirectionClearsTheStowsOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        expectNoViolation(suit, suitThrusterStowViolations(suit, k_flame));
    }
}

/// \brief A6: at rest every one of the 26 world exhausts fires at least one orb; the two straight
///   sideways exhausts fire at least `k_thruster_min_firing`, among them the outermost bottom-row
///   main and the shoulder on the side the exhaust leaves. Logs how many exhausts reach the minimum
///   and how many fire only through the split.
TEST(ThrusterLayoutCoverageTest, EveryExhaustFiresAtRestAndSidewaysFiresTheOuterMainAndShoulder) {
    ThrusterCheckPose const rest = thrusterCheckPoses().front();
    for (suit::SuitType const suit : k_suits) {
        ThrusterCheckScene const scene = thrusterCheckScene(suit, rest);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        bool const has_outer = std::any_of(pods.begin(), pods.end(), [](ThrusterGeometry const& g) {
            return g.role == ThrusterRole::k_main_lower_outer;
        });
        ThrusterRole const outermost =
            has_outer ? ThrusterRole::k_main_lower_outer : ThrusterRole::k_main_lower;
        int at_minimum = 0;
        int split_only = 0;
        for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
            JetDirection const g = k_jet_directions[e];
            Vec3<double> const exhaust =
                normalized(Vec3<double>{static_cast<double>(g.out), static_cast<double>(g.forward),
                                        static_cast<double>(g.up)});
            ThrusterCheckFiring const f =
                thrusterCheckFiring(suit, clearanceOf(suit), scene, e, k_flame);
            std::size_t firing = 0;
            std::size_t exact = 0;
            for (std::size_t i = 0; i < f.count; ++i) {
                if (!f.fires[i].firing) continue;
                ++firing;
                if (magnitude(f.fires[i].axis - exhaust) < 1e-9) ++exact;
            }
            EXPECT_GE(firing, 1u) << suit::name(suit) << " exhaust " << e;
            at_minimum += firing >= k_thruster_min_firing ? 1 : 0;
            split_only += firing > 0 && exact == 0 ? 1 : 0;
            if (g.forward != 0 || g.up != 0) continue;
            EXPECT_GE(firing, k_thruster_min_firing) << suit::name(suit) << " sideways " << e;
            ThrusterSide const side = g.out > 0 ? ThrusterSide::k_right : ThrusterSide::k_left;
            for (ThrusterRole const role : {outermost, ThrusterRole::k_shoulder}) {
                bool fired = false;
                for (std::size_t i = 0; i < f.count; ++i) {
                    fired =
                        fired || (pods[i].role == role && pods[i].side == side &&
                                  f.fires[i].firing && magnitude(f.fires[i].axis - exhaust) < 1e-9);
                }
                EXPECT_TRUE(fired)
                    << suit::name(suit) << " " << roleName(role) << " sideways " << e;
            }
        }
        std::printf(
            "[measured] %s rest: %d of 26 exhausts fire at least %zu orbs, %d only "
            "through the split\n",
            std::string(suit::name(suit)).c_str(), at_minimum, k_thruster_min_firing, split_only);
    }
}

char const* sideName(ThrusterSide side) { return side == ThrusterSide::k_left ? "left" : "right"; }

/// \brief The up-thrust read: at rest the straight-down world exhaust (`(0, 0, -1)`) fires every
///   `k_main_lower` orb exactly along it, on every suit.
TEST(ThrusterLayoutCoverageTest, StraightDownFiresEveryBottomMainExactlyAlongItAtRest) {
    ThrusterCheckPose const rest = thrusterCheckPoses().front();
    std::optional<std::size_t> down;
    for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
        JetDirection const g = k_jet_directions[e];
        if (g.out == 0 && g.forward == 0 && g.up == -1) down = e;
    }
    ASSERT_TRUE(down.has_value());
    Vec3<double> const exhaust{0.0, 0.0, -1.0};
    for (suit::SuitType const suit : k_suits) {
        ThrusterCheckScene const scene = thrusterCheckScene(suit, rest);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        ThrusterCheckFiring const f =
            thrusterCheckFiring(suit, clearanceOf(suit), scene, *down, k_flame);
        ASSERT_EQ(f.count, pods.size());
        int mains = 0;
        for (std::size_t i = 0; i < f.count; ++i) {
            if (pods[i].role != ThrusterRole::k_main_lower) continue;
            ++mains;
            EXPECT_TRUE(f.fires[i].firing) << suit::name(suit) << " " << sideName(pods[i].side);
            EXPECT_LT(magnitude(f.fires[i].axis - exhaust), 1e-9)
                << suit::name(suit) << " " << sideName(pods[i].side);
        }
        EXPECT_EQ(mains, 2) << suit::name(suit);
    }
}

// --- The rows ---

double toMm(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

Vec3<double> centreMm(ThrusterGeometry const& g) {
    return {toMm(g.center.right), toMm(g.center.forward), toMm(g.center.up)};
}

/// \brief Measured, not promised: every orb of the rows that pokes out of the hit capsule is
///   logged with its depth, on every suit.
TEST(CompactPodsRowsTest, OrbsOutsideTheCapsuleAreLogged) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterGeometry const& g : suitThrusters(suit)) {
            auto const poke = static_cast<long long>(thrusterCapsulePokeMm(suit, g));
            if (poke == 0) continue;
            std::printf("[measured] capsule %s %s %s pokes out by %lld mm\n",
                        std::string(suit::name(suit)).c_str(), roleName(g.role), sideName(g.side),
                        poke);
        }
    }
}

/// \brief A4: no orb ball enters a stow solid; asserted on every suit.
TEST(CompactPodsRowsTest, NoOrbBallEntersAStow) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
            for (std::size_t j = 0; j < stow.solid_count; ++j) {
                for (std::size_t i = 0; i < pods.size(); ++i) {
                    double const rho = toMm(pods[i].radius);
                    double const clear =
                        weaponBoxOutsideMm(stow.solids[j], centreMm(pods[i])) - rho;
                    if (clear >= 0.0) continue;
                    std::ostringstream out;
                    out << suit::name(suit) << " " << roleName(pods[i].role) << " "
                        << sideName(pods[i].side) << " enters stow "
                        << static_cast<int>(stow.weapon) << " solid " << j << " by " << -clear;
                    ADD_FAILURE() << out.str();
                }
            }
        }
    }
}

/// \brief A8: the small and medium stows of every suit do not overlap.
TEST(CompactPodsRowsTest, TheStowFitHolds) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(stowFitDepthMm(suit), 0) << suit::name(suit);
    }
}

/// \brief The check's firing is what is drawn: `thrusterCheckFiring` equals `thrusterPodPoses`'
/// centres and firing flags in every pose and exhaust, and the axis of every firing pod: a dark
/// pod's drawn axis is its calm pose, which the firing rule does not decide.
TEST(CompactPodsRowsTest, TheChecksFiringIsTheDrawnFiring) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterCheckPose const& pose : thrusterCheckPoses()) {
            ThrusterCheckScene const scene = thrusterCheckScene(suit, pose);
            for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
                JetDirection const g = k_jet_directions[e];
                Vec3<double> const exhaust = normalized(Vec3<double>{static_cast<double>(g.out),
                                                                     static_cast<double>(g.forward),
                                                                     static_cast<double>(g.up)});
                ThrusterCheckFiring const f =
                    thrusterCheckFiring(suit, clearanceOf(suit), scene, e, k_flame);
                PlayerState jetting = scene.state;
                jetting.live.body.jet_thrust_dir = exhaust * -1.0;
                jetting.live.look.held.thrust_z = 1;
                render::ThrusterPodPoses const p = render::thrusterPodPoses(
                    jetting, AgentPresentation{}, scene.aim, scene.motion, clearanceOf(suit));
                ASSERT_EQ(f.count, p.count);
                for (std::size_t i = 0; i < p.count; ++i) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << pose.name
                                                      << " exhaust " << e << " pod " << i);
                    EXPECT_EQ(f.fires[i].firing, p.pods[i].firing);
                    if (f.fires[i].firing) {
                        EXPECT_NEAR(magnitude(f.fires[i].axis - p.pods[i].axis), 0.0, 1e-9);
                    }
                    EXPECT_NEAR(magnitude(f.centers[i] - p.pods[i].center_mm), 0.0, 1e-6);
                }
            }
        }
    }
}

/// \brief The jet direction index of `(o, f, u)` in `k_jet_directions`.
std::size_t jetIndex(int o, int f, int u) {
    for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
        JetDirection const g = k_jet_directions[e];
        if (g.out == o && g.forward == f && g.up == u) return e;
    }
    ADD_FAILURE() << "no jet direction (" << o << "," << f << "," << u << ")";
    return 0;
}

bool isHeel(ThrusterRole role) {
    return role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner;
}

/// \brief Smoke of the heel fire cone: on the heavy at rest a wanted world exhaust straight forward
///   fires no heel orb, and one straight down fires both heel orbs of each foot exactly along it.
TEST(ThrusterLayoutCoverageTest, HeavyAtRestHeelsStayDarkForwardAndFireStraightDown) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    ThrusterCheckScene const scene = thrusterCheckScene(suit, thrusterCheckPoses().front());
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);

    ThrusterCheckFiring const forward =
        thrusterCheckFiring(suit, clearanceOf(suit), scene, jetIndex(0, 1, 0), k_flame);
    ThrusterCheckFiring const down =
        thrusterCheckFiring(suit, clearanceOf(suit), scene, jetIndex(0, 0, -1), k_flame);
    ASSERT_EQ(forward.count, pods.size());
    ASSERT_EQ(down.count, pods.size());
    Vec3<double> const exhaust_down{0.0, 0.0, -1.0};
    int heels = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (!isHeel(pods[i].role)) continue;
        ++heels;
        SCOPED_TRACE(::testing::Message()
                     << roleName(pods[i].role) << " " << sideName(pods[i].side));
        EXPECT_FALSE(forward.fires[i].firing);
        EXPECT_TRUE(down.fires[i].firing);
        EXPECT_NEAR(magnitude(down.fires[i].axis - exhaust_down), 0.0, 1e-9);
    }
    EXPECT_EQ(heels, 4) << "the heavy has an outer and an inner heel orb on each foot";
}

}  // namespace
}  // namespace unbound
