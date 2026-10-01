#include "src/unbound/animation/body_pose.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suit_types = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr double k_deg = std::numbers::pi / 180.0;

// Headings 0, 90 and 225 degrees; pitch 0 and +/-60 degrees.
std::vector<Vec3<double>> aimClasses() {
    std::vector<Vec3<double>> aims;
    for (double const yaw_deg : {0.0, 90.0, 225.0}) {
        for (double const pitch_deg : {0.0, 60.0, -60.0}) {
            aims.push_back(aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg));
        }
    }
    return aims;
}

PlayerState stateAt(suit::SuitType suit, Length x, Length y, Length z) {
    PlayerState state;
    state.suit_type = suit;
    state.body.position = Vec3Point<ExactLength>{
        static_cast<std::int64_t>(std::llround(x.numerical_value_in(mm))) * mm,
        static_cast<std::int64_t>(std::llround(y.numerical_value_in(mm))) * mm,
        static_cast<std::int64_t>(std::llround(z.numerical_value_in(mm))) * mm};
    state.body.prev_position = state.body.position;
    return state;
}

// The feet at the origin and a translated feet position.
std::vector<PlayerState> statesFor(suit::SuitType suit) {
    return {stateAt(suit, 0.0 * mm, 0.0 * mm, 0.0 * mm),
            stateAt(suit, 1234.0 * mm, -5678.0 * mm, 910.0 * mm)};
}

void expectVecNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tolerance) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tolerance);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tolerance);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tolerance);
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_NEAR(expected.x, actual.x, 1e-12);
    EXPECT_NEAR(expected.y, actual.y, 1e-12);
    EXPECT_NEAR(expected.z, actual.z, 1e-12);
}

Vec3<Length> feetOf(PlayerState const& state) {
    return Vec3<Length>{state.body.position.x, state.body.position.y, state.body.position.z};
}

TEST(BodyPartPosesTest, HasOnePoseForEveryBodyPart) {
    for (suit::SuitType const suit : k_suit_types) {
        for (Vec3<double> const& aim : aimClasses()) {
            BodyPartPoses const poses = bodyPartPoses(statesFor(suit)[0], aim);
            EXPECT_EQ(poses.count, k_body_part_max) << suit::name(suit);
            EXPECT_EQ(poses.count, suitBody(suit).size()) << suit::name(suit);
        }
    }
}

TEST(BodyPartPosesTest, EveryPartIsItsBodyDataPlacedThroughBodyPoint) {
    Length const tol = 1e-9 * mm;
    for (suit::SuitType const suit : k_suit_types) {
        std::span<BodyPart const> const body = suitBody(suit);
        for (PlayerState const& state : statesFor(suit)) {
            for (Vec3<double> const& aim : aimClasses()) {
                detail::HeadingBasis const heading = detail::headingBasis(aim);
                BodyPartPoses const poses = bodyPartPoses(state, aim);
                ASSERT_EQ(poses.count, body.size());
                for (std::size_t i = 0; i < poses.count; ++i) {
                    BodyPart const& part = body[i];
                    BodyPartPose const& pose = poses.parts[i];
                    EXPECT_EQ(pose.kind, part.kind) << i;
                    EXPECT_EQ(pose.side, part.side) << i;
                    EXPECT_EQ(pose.shape, part.shape) << i;
                    EXPECT_QUANTITY_EQ(Length{MilliMeterF64{part.radius}}, pose.radius);
                    expectVecNear(detail::bodyPoint(state, heading, part.a), pose.a, tol);
                    bool const segment = part.shape == BodyPartShape::k_capsule ||
                                         part.shape == BodyPartShape::k_cylinder;
                    Vec3<Length> const expected_b =
                        segment ? detail::bodyPoint(state, heading, part.b) : feetOf(state);
                    expectVecNear(expected_b, pose.b, tol);
                }
            }
        }
    }
}

TEST(BodyPartPosesTest, ABoxCopiesItsTaperAndEveryOtherShapeHasNone) {
    for (suit::SuitType const suit : k_suit_types) {
        std::span<BodyPart const> const body = suitBody(suit);
        for (Vec3<double> const& aim : aimClasses()) {
            BodyPartPoses const poses = bodyPartPoses(statesFor(suit)[1], aim);
            ASSERT_EQ(poses.count, body.size());
            for (std::size_t i = 0; i < poses.count; ++i) {
                Length const expected = body[i].shape == BodyPartShape::k_box
                                            ? Length{MilliMeterF64{body[i].taper_bottom_half_right}}
                                            : Length{0.0 * mm};
                EXPECT_QUANTITY_EQ(expected, poses.parts[i].taper_bottom_half_right)
                    << suit::name(suit) << " part " << i;
            }
        }
    }
}

// PLAN-suit-pack-and-arms test contract: on the heavy (the one suit whose utility root sits off
// the mirror plane), the utility arm's root joint sphere and every shoulder nozzle sphere are
// disjoint.
TEST(BodyPartPosesTest, TheHeavysArmRootJointClearsEveryShoulderNozzle) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    PlayerState const state = statesFor(suit)[0];
    detail::HeadingBasis const heading = detail::headingBasis(aimDirFromYawPitch(0.0, 0.0));
    SuitGeometry const& g = suitGeometry(suit);
    Vec3<Length> const root = detail::bodyPoint(state, heading, g.arm.root);
    Length const root_radius =
        Length{MilliMeterF64{g.arm.segment_radius}} * k_arm_root_joint_radius_scale;
    int shoulder_nozzles = 0;
    for (ThrusterGeometry const& nozzle : suitThrusters(suit)) {
        if (nozzle.side != ThrusterSide::k_left && nozzle.side != ThrusterSide::k_right) continue;
        ++shoulder_nozzles;
        Vec3<Length> const centre = detail::bodyPoint(state, heading, nozzle.center);
        EXPECT_GT(magnitude(centre - root), root_radius + Length{MilliMeterF64{nozzle.radius}})
            << "nozzle at right " << nozzle.center.right.numerical_value_in(mm) << ", up "
            << nozzle.center.up.numerical_value_in(mm);
    }
    EXPECT_GT(shoulder_nozzles, 0);
}

TEST(BodyPartPosesTest, BoxesUseTheHeadingBasisAndTheWeaponBoxHalfExtentsConvention) {
    Length const tol = 1e-9 * mm;
    for (suit::SuitType const suit : k_suit_types) {
        std::span<BodyPart const> const body = suitBody(suit);
        for (PlayerState const& state : statesFor(suit)) {
            for (Vec3<double> const& aim : aimClasses()) {
                detail::HeadingBasis const heading = detail::headingBasis(aim);
                BodyPartPoses const poses = bodyPartPoses(state, aim);
                for (std::size_t i = 0; i < poses.count; ++i) {
                    WeaponBoxPose const& box = poses.parts[i].box;
                    if (body[i].shape != BodyPartShape::k_box) {
                        expectVecNear(Vec3<Length>{}, box.center, tol);
                        expectVecNear(Vec3<Length>{}, box.half_extents, tol);
                        continue;
                    }
                    EXPECT_QUANTITY_EQ(Length{0.0 * mm}, poses.parts[i].radius);
                    expectVecNear(poses.parts[i].a, box.center, tol);
                    expectDirNear(heading.horizontal, box.forward);
                    expectDirNear(heading.right, box.right);
                    expectDirNear(Vec3<double>{0.0, 0.0, 1.0}, box.up);
                    EXPECT_QUANTITY_EQ(Length{MilliMeterF64{body[i].half_extents.right}},
                                       box.half_extents.x);
                    EXPECT_QUANTITY_EQ(Length{MilliMeterF64{body[i].half_extents.up}},
                                       box.half_extents.y);
                    EXPECT_QUANTITY_EQ(Length{MilliMeterF64{body[i].half_extents.forward}},
                                       box.half_extents.z);
                }
            }
        }
    }
}

// PLAN-suit-mesh-pipeline: every part carries its bone's frame, at rest and on a moved pose.
TEST(BodyPartPosesTest, EachPartCarriesItsBonesRestFrame) {
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        for (Vec3<double> const& aim : aimClasses()) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            BodyPartPoses const poses = bodyPartPoses(state, aim);
            ASSERT_EQ(poses.count, k_body_part_max);
            for (std::size_t i = 0; i < poses.count; ++i) {
                BodyPartPose const& p = poses.parts[i];
                BoneFrame const& f =
                    rest.bones[static_cast<std::size_t>(bodyPartBones(p.kind, p.side).bone)];
                expectVecNear(f.origin, p.frame_origin, 1e-9 * mm);
                expectDirNear(f.right, p.frame_right);
                expectDirNear(f.forward, p.frame_forward);
                expectDirNear(f.up, p.frame_up);
            }
        }
    }
}

// A pose whose every bone has its own origin and turned axes: the frames are copied as given
// and `a` is still the documented bonePoint placement.
TEST(BodyPartPosesTest, OnAMovedPoseEachPartCarriesItsBonesFrame) {
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        SkeletonPose pose;
        for (std::size_t b = 0; b < k_bone_count; ++b) {
            double const k = static_cast<double>(b);
            double const yaw = 0.3 * k;
            double const pitch = 0.1 * k;
            Vec3<double> const right{std::cos(yaw), std::sin(yaw), 0.0};
            Vec3<double> const level{-std::sin(yaw), std::cos(yaw), 0.0};
            Vec3<double> const forward =
                level * std::cos(pitch) + Vec3<double>{0.0, 0.0, 1.0} * std::sin(pitch);
            pose.bones[b] = BoneFrame{
                .origin = Vec3<Length>{100.0 * k * mm, -50.0 * k * mm, (900.0 + 30.0 * k) * mm},
                .right = right,
                .forward = forward,
                .up = cross(right, forward)};
        }
        std::span<BodyPart const> const body = suitBody(suit);
        Skeleton const& skeleton = suitSkeleton(suit);
        BodyPartPoses const poses = bodyPartPosesOn(state, pose);
        ASSERT_EQ(poses.count, body.size());
        for (std::size_t i = 0; i < poses.count; ++i) {
            BodyPartPose const& p = poses.parts[i];
            auto const bone = static_cast<std::size_t>(bodyPartBones(p.kind, p.side).bone);
            BoneFrame const& f = pose.bones[bone];
            expectVecNear(f.origin, p.frame_origin, 1e-9 * mm);
            expectDirNear(f.right, p.frame_right);
            expectDirNear(f.forward, p.frame_forward);
            expectDirNear(f.up, p.frame_up);
            EXPECT_EQ(p.kind, body[i].kind);
            expectVecNear(bonePoint(f, detail::offsetFrom(body[i].a, skeleton.joint[bone])), p.a,
                          1e-9 * mm);
        }
    }
}

TEST(BodyPartPosesTest, PitchDoesNotMoveTheBody) {
    Length const tol = 1e-6 * mm;
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        for (double const yaw_deg : {0.0, 90.0, 225.0}) {
            BodyPartPoses const level =
                bodyPartPoses(state, aimDirFromYawPitch(yaw_deg * k_deg, 0));
            for (double const pitch_deg : {60.0, -60.0}) {
                BodyPartPoses const pitched =
                    bodyPartPoses(state, aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg));
                ASSERT_EQ(pitched.count, level.count);
                for (std::size_t i = 0; i < level.count; ++i) {
                    expectVecNear(level.parts[i].a, pitched.parts[i].a, tol);
                    expectVecNear(level.parts[i].b, pitched.parts[i].b, tol);
                    expectVecNear(level.parts[i].box.center, pitched.parts[i].box.center, tol);
                }
            }
        }
    }
}

// Rotating the heading by an angle rotates every point about the vertical through the feet.
TEST(BodyPartPosesTest, TurningTheHeadingRotatesTheBodyAboutTheVerticalThroughTheFeet) {
    Length const tol = 1e-6 * mm;
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        Vec3<Length> const feet = feetOf(state);
        BodyPartPoses const base = bodyPartPoses(state, aimDirFromYawPitch(0.0, 0.0));
        for (double const turn_deg : {90.0, 225.0}) {
            double const c = std::cos(turn_deg * k_deg);
            double const s = std::sin(turn_deg * k_deg);
            auto const rotated = [&](Vec3<Length> const& p) {
                Vec3<Length> const d = p - feet;
                return feet + Vec3<Length>{d.x * c - d.y * s, d.x * s + d.y * c, d.z};
            };
            BodyPartPoses const turned =
                bodyPartPoses(state, aimDirFromYawPitch(turn_deg * k_deg, 0.0));
            ASSERT_EQ(turned.count, base.count);
            for (std::size_t i = 0; i < base.count; ++i) {
                expectVecNear(rotated(base.parts[i].a), turned.parts[i].a, tol);
                expectVecNear(rotated(base.parts[i].b), turned.parts[i].b, tol);
            }
        }
    }
}

TEST(BodyPartPosesTest, MovingTheFeetTranslatesEveryPoint) {
    Length const tol = 1e-6 * mm;
    for (suit::SuitType const suit : k_suit_types) {
        std::vector<PlayerState> const states = statesFor(suit);
        Vec3<Length> const shift = feetOf(states[1]) - feetOf(states[0]);
        for (Vec3<double> const& aim : aimClasses()) {
            BodyPartPoses const at_origin = bodyPartPoses(states[0], aim);
            BodyPartPoses const moved = bodyPartPoses(states[1], aim);
            for (std::size_t i = 0; i < at_origin.count; ++i) {
                expectVecNear(at_origin.parts[i].a + shift, moved.parts[i].a, tol);
                expectVecNear(at_origin.parts[i].b + shift, moved.parts[i].b, tol);
            }
        }
    }
}

TEST(BodyPartPosesTest, NearVerticalAimStaysFinite) {
    for (suit::SuitType const suit : k_suit_types) {
        for (Vec3<double> const& aim :
             {Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, 0.0, -1.0}}) {
            BodyPartPoses const poses = bodyPartPoses(statesFor(suit)[1], aim);
            ASSERT_EQ(poses.count, k_body_part_max);
            for (std::size_t i = 0; i < poses.count; ++i) {
                for (Vec3<Length> const& p : {poses.parts[i].a, poses.parts[i].b}) {
                    EXPECT_TRUE(std::isfinite(p.x.numerical_value_in(mm)) &&
                                std::isfinite(p.y.numerical_value_in(mm)) &&
                                std::isfinite(p.z.numerical_value_in(mm)))
                        << suit::name(suit) << " " << i;
                }
            }
        }
    }
}

// Smoke (plan): an agent runs forward on the flat test map through stepWorld, as the app steps
// it; its body follows the stepped feet and view yaw, and the feet stay on the ground.
TEST(BodyPartPosesSmokeTest, BodyFollowsARunningAgentSteppedByStepWorld) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : k_suit_types) {
        WorldState world;
        world.constraint = freeHeading();
        PlayerState agent;
        agent.suit_type = suit;
        agent.vitals.energy = suit::describe(suit).energy;
        agent.vitals.armor = suit::describe(suit).armor;
        agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        agent.body.prev_position = agent.body.position;
        world.agents.push_back(agent);

        PlayerInputState run;
        run.controls.move_forward = true;
        run.controls.view_yaw = yawToQuantum(35.0 * k_deg);
        WorldInput input;
        input.agent_inputs.push_back(run);

        for (int tick = 0; tick < 50; ++tick) world = stepWorld(world, input, map);
        ASSERT_EQ(world.agents.size(), 1u);
        PlayerState const& stepped = world.agents.front();
        Vec3<Length> const feet = feetOf(stepped);
        Length const moved = magnitude(Vec3<Length>{feet.x, feet.y, 0.0 * mm});
        EXPECT_GT(moved, Length{100.0 * mm}) << suit::name(suit);

        Vec3<double> const aim = aimDirFromViewAngles(stepped);
        detail::HeadingBasis const heading =
            detail::headingBasis(aimDirFromYawPitch(yawFromQuantum(stepped.look.view_yaw), 0.0));
        BodyPartPoses const poses = bodyPartPoses(stepped, aim);
        std::span<BodyPart const> const body = suitBody(suit);
        ASSERT_EQ(poses.count, body.size());
        for (std::size_t i = 0; i < poses.count; ++i) {
            expectVecNear(detail::bodyPoint(stepped, heading, body[i].a), poses.parts[i].a,
                          1e-6 * mm);
            bool const segment = body[i].shape == BodyPartShape::k_capsule ||
                                 body[i].shape == BodyPartShape::k_cylinder;
            expectVecNear(segment ? detail::bodyPoint(stepped, heading, body[i].b) : feet,
                          poses.parts[i].b, 1e-6 * mm);
            if (body[i].kind == BodyPartKind::k_foot) {
                EXPECT_QUANTITY_NEAR(
                    feet.z, poses.parts[i].box.center.z - poses.parts[i].box.half_extents.y,
                    1e-6 * mm)
                    << suit::name(suit);
            }
        }
        EXPECT_TRUE(stepped.body.grounded) << suit::name(suit);
    }
}

TEST(HeadingBasisTest, RightIsTheViewersRightAndLevel) {
    detail::HeadingBasis const east = detail::headingBasis(Vec3<double>{1.0, 0.0, 0.0});
    expectDirNear(Vec3<double>{0.0, -1.0, 0.0}, east.right);
    for (Vec3<double> const& aim : aimClasses()) {
        detail::HeadingBasis const heading = detail::headingBasis(aim);
        expectDirNear(cross(heading.horizontal, Vec3<double>{0.0, 0.0, 1.0}), heading.right);
        EXPECT_NEAR(heading.right.z, 0.0, 1e-12);
        EXPECT_NEAR(magnitude(heading.right), 1.0, 1e-12);
    }
}

TEST(BodyPartPosesTest, RightSidePartsLandOnTheViewersRight) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suit_types) {
        BodyPartPoses const poses = bodyPartPoses(statesFor(suit)[0], aim);
        for (std::size_t i = 0; i < poses.count; ++i) {
            if (poses.parts[i].side == BodySide::k_right) {
                EXPECT_LT(poses.parts[i].a.y, Length{0.0 * mm}) << suit::name(suit) << " " << i;
            } else if (poses.parts[i].side == BodySide::k_left) {
                EXPECT_GT(poses.parts[i].a.y, Length{0.0 * mm}) << suit::name(suit) << " " << i;
            }
        }
    }
}

}  // namespace
}  // namespace unbound
