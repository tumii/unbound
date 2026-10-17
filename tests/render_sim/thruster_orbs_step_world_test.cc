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
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/debug.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/debug.hpp"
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
    std::vector<AgentDebugSample> samples;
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
        world = stepWorld(world, input, map, nullptr, &events, &samples);
        folded = foldWorldPresentation(folded, before, world, events);
        ASSERT_EQ(world.agents.size(), k_suits.size());
        for (PlayerState const& state : world.agents) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(state.spawn.suit_type) << " tick " << tick);
            PlayerDebugInfo const debug = agentDebugOf(samples, state.spawn.agent_id);
            WeaponAim const aim = aimOf(state, aimDirFromViewAngles(state));
            BodyMotion const motion = bodyMotionTarget(state, aim);
            AgentPresentation const presentation = presentationOf(folded, state.spawn.agent_id);
            render::ThrusterPodPoses const poses = render::thrusterPodPoses(
                state, presentation, debug, aim, motion, clearanceOf(state.spawn.suit_type));
            ASSERT_EQ(poses.count, suitThrusters(state.spawn.suit_type).size());
            int firing = 0;
            for (std::size_t i = 0; i < poses.count; ++i) {
                EXPECT_TRUE(finite(poses.pods[i].center_mm)) << i;
                EXPECT_TRUE(finite(poses.pods[i].axis)) << i;
                EXPECT_NEAR(magnitude(poses.pods[i].axis), 1.0, 1e-9) << i;
                firing += poses.pods[i].firing ? 1 : 0;
            }
            bool const lit = render::thrusterDemand(
                                 state, presentation, debug,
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

/// \brief Smoke: for each suit and each of the 26 jet directions `(o, f, u)` an agent spawned
///   standing jets for 30 ticks of `stepWorld` with `move_right`/`move_left` for `o = +-1`,
///   `move_forward`/`move_back` for `f = +-1`, `jet_held` always and `ski_held` for `u = -1` (jet
///   down). In every frame no firing orb's flame (`flameClearsOrb` over the drawn flame length)
///   passes within `R + R/2 + k_thruster_clearance_margin_mm` of another orb's posed centre, and
///   over the 30 frames at least one orb fires.
TEST(ThrusterOrbsStepWorldTest, JettingEveryWayNoFlameCrossesAnOrbAndSomeOrbFires) {
    GameMap const map = flatFloor();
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
            std::vector<AgentDebugSample> samples;
            WorldPresentation folded;
            for (int tick = 0; tick < 30; ++tick) {
                WorldInput input;
                PlayerInputState in;
                in.controls.jet_held = true;
                in.controls.ski_held = g.up == -1;
                in.controls.move_right = g.out == 1;
                in.controls.move_left = g.out == -1;
                in.controls.move_forward = g.forward == 1;
                in.controls.move_back = g.forward == -1;
                input.agent_inputs.push_back(in);
                WorldState const before = world;
                WorldStepEvents events;
                world = stepWorld(world, input, map, nullptr, &events, &samples);
                folded = foldWorldPresentation(folded, before, world, events);
                PlayerState const& state = world.agents.front();
                PlayerDebugInfo const debug = agentDebugOf(samples, state.spawn.agent_id);
                WeaponAim const aim = aimOf(state, aimDirFromViewAngles(state));
                BodyMotion const motion = bodyMotionTarget(state, aim);
                render::ThrusterPodPoses const poses =
                    render::thrusterPodPoses(state, presentationOf(folded, state.spawn.agent_id),
                                             debug, aim, motion, clearanceOf(suit));
                for (std::size_t i = 0; i < poses.count; ++i) {
                    if (!poses.pods[i].firing) continue;
                    ++fired;
                    for (std::size_t j = 0; j < poses.count; ++j) {
                        if (j == i) continue;
                        EXPECT_TRUE(flameClearsOrb(poses.pods[i].center_mm, specs[i].radius,
                                                   poses.pods[i].axis, k_flame,
                                                   poses.pods[j].center_mm, specs[j].radius))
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
        case ThrusterRole::k_foot_rear:
            return "foot_rear";
        case ThrusterRole::k_foot_outer:
            return "foot_outer";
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

/// \brief A4: no orb ball enters a stow solid; asserted on the light, measured where the stow fit
///   is deferred (`stowFitDeferred`).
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
                    // ISSUE 26-10-10-01 Belt-height mains raise the medium's stows into each other
                    if (stowFitDeferred(suit)) {
                        std::printf("[measured] %s\n", out.str().c_str());
                        continue;
                    }
                    ADD_FAILURE() << out.str();
                }
            }
        }
    }
}

/// \brief A8: the stow fit is asserted where it is not deferred and logged where it is.
TEST(CompactPodsRowsTest, TheStowFitHoldsUnlessDeferred) {
    for (suit::SuitType const suit : k_suits) {
        I64 const depth = stowFitDepthMm(suit);
        if (stowFitDeferred(suit)) {
            std::printf("[measured] %s stow fit depth %lld mm (deferred)\n",
                        std::string(suit::name(suit)).c_str(), static_cast<long long>(depth));
        } else {
            EXPECT_EQ(depth, 0) << suit::name(suit);
        }
    }
}

/// \brief The check's firing is what is drawn: `thrusterCheckFiring` equals `thrusterPodPoses`'
/// centres, axes and firing flags in every pose and exhaust.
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
                PlayerDebugInfo debug;
                debug.thrust_accel =
                    Vec3d{-exhaust.x * 9000.0, -exhaust.y * 9000.0, -exhaust.z * 9000.0};
                render::ThrusterPodPoses const p =
                    render::thrusterPodPoses(scene.state, AgentPresentation{}, debug, scene.aim,
                                             scene.motion, clearanceOf(suit));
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

}  // namespace
}  // namespace unbound
