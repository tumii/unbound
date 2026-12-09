/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/body_pose.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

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
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{
        static_cast<std::int64_t>(std::llround(x.numerical_value_in(mm))) * mm,
        static_cast<std::int64_t>(std::llround(y.numerical_value_in(mm))) * mm,
        static_cast<std::int64_t>(std::llround(z.numerical_value_in(mm))) * mm};
    state.live.body.prev_position = state.live.body.position;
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
    return Vec3<Length>{state.live.body.position.x, state.live.body.position.y,
                        state.live.body.position.z};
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
                    bool const segment = part.shape == BodyPartShape::k_capsule;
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

TEST(BodyPartPosesTest, BoxesAndEllipsoidsUseTheHeadingBasisAndTheWeaponBoxHalfExtentsConvention) {
    Length const tol = 1e-9 * mm;
    for (suit::SuitType const suit : k_suit_types) {
        std::span<BodyPart const> const body = suitBody(suit);
        for (PlayerState const& state : statesFor(suit)) {
            for (Vec3<double> const& aim : aimClasses()) {
                detail::HeadingBasis const heading = detail::headingBasis(aim);
                BodyPartPoses const poses = bodyPartPoses(state, aim);
                for (std::size_t i = 0; i < poses.count; ++i) {
                    WeaponBoxPose const& box = poses.parts[i].box;
                    if (body[i].shape != BodyPartShape::k_box &&
                        body[i].shape != BodyPartShape::k_ellipsoid) {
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

// every part carries its bone's frame, at rest and on a moved pose.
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
        world.rules.constraint = freeHeading();
        PlayerState agent;
        agent.spawn.suit_type = suit;
        agent.live.vitals.energy = suit::describe(suit).energy;
        agent.live.vitals.armor = suit::describe(suit).armor;
        agent.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        agent.live.body.prev_position = agent.live.body.position;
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
        detail::HeadingBasis const heading = detail::headingBasis(
            aimDirFromYawPitch(yawFromQuantum(stepped.live.look.view_yaw), 0.0));
        BodyPartPoses const poses = bodyPartPoses(stepped, aim);
        std::span<BodyPart const> const body = suitBody(suit);
        ASSERT_EQ(poses.count, body.size());
        for (std::size_t i = 0; i < poses.count; ++i) {
            expectVecNear(detail::bodyPoint(stepped, heading, body[i].a), poses.parts[i].a,
                          1e-6 * mm);
            bool const segment = body[i].shape == BodyPartShape::k_capsule;
            expectVecNear(segment ? detail::bodyPoint(stepped, heading, body[i].b) : feet,
                          poses.parts[i].b, 1e-6 * mm);
            if (body[i].kind == BodyPartKind::k_foot) {
                EXPECT_QUANTITY_NEAR(
                    feet.z, poses.parts[i].box.center.z - poses.parts[i].box.half_extents.y,
                    1e-6 * mm)
                    << suit::name(suit);
            }
        }
        EXPECT_TRUE(stepped.live.body.grounded) << suit::name(suit);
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

// --- layers, posedBodyPartOutsideMm, eyeOrbPosesOn ---

// A pose whose every bone has its own origin and orthonormal, turned axes.
SkeletonPose movedPose() {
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
    return pose;
}

TEST(BodyPartPosesOnTest, TheDefaultLayerIsTheDrawnLayer) {
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        SkeletonPose const pose = movedPose();
        BodyPartPoses const by_default = bodyPartPosesOn(state, pose);
        BodyPartPoses const drawn = bodyPartPosesOn(state, pose, BodyLayer::k_drawn);
        ASSERT_EQ(by_default.count, drawn.count);
        for (std::size_t i = 0; i < drawn.count; ++i) {
            EXPECT_QUANTITY_EQ(drawn.parts[i].radius, by_default.parts[i].radius);
            EXPECT_QUANTITY_EQ(drawn.parts[i].end_radius, by_default.parts[i].end_radius);
            expectVecNear(drawn.parts[i].box.half_extents, by_default.parts[i].box.half_extents,
                          0.0 * mm);
            expectVecNear(drawn.parts[i].a, by_default.parts[i].a, 0.0 * mm);
        }
    }
}

TEST(BodyPartPosesOnTest, ABoxCarriesItsForwardTaperInEitherLayerAndEveryOtherShapeNone) {
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        for (BodyLayer const layer : {BodyLayer::k_drawn, BodyLayer::k_core}) {
            std::span<BodyPart const> const body =
                layer == BodyLayer::k_core ? suitCoreBody(suit) : suitBody(suit);
            BodyPartPoses const poses = bodyPartPosesOn(state, movedPose(), layer);
            ASSERT_EQ(poses.count, body.size());
            int tapered = 0;
            for (std::size_t i = 0; i < poses.count; ++i) {
                Length const expected =
                    body[i].shape == BodyPartShape::k_box
                        ? Length{MilliMeterF64{body[i].taper_bottom_half_forward}}
                        : Length{0.0 * mm};
                EXPECT_QUANTITY_EQ(expected, poses.parts[i].taper_bottom_half_forward)
                    << suit::name(suit) << " part " << i;
                if (body[i].taper_bottom_half_forward > 0 * mm) ++tapered;
            }
            EXPECT_GT(tapered, 0) << suit::name(suit);
        }
    }
}

TEST(BodyPartPosesOnTest, TheCoreAndDrawnLayersShareFramesAndCentresAndDifferByTheInflation) {
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        MilliMeterI32 const inflation = suitGeometry(suit).body_proportions.inflation;
        for (SkeletonPose const& pose :
             {movedPose(), restSkeletonPose(state, aimDirFromYawPitch(0.7, 0.2))}) {
            BodyPartPoses const drawn = bodyPartPosesOn(state, pose, BodyLayer::k_drawn);
            BodyPartPoses const core = bodyPartPosesOn(state, pose, BodyLayer::k_core);
            ASSERT_EQ(drawn.count, k_body_part_max);
            ASSERT_EQ(core.count, k_body_part_max);
            for (std::size_t i = 0; i < k_body_part_max; ++i) {
                SCOPED_TRACE(i);
                BodyPartPose const& d = drawn.parts[i];
                BodyPartPose const& c = core.parts[i];
                EXPECT_EQ(d.kind, c.kind);
                EXPECT_EQ(d.side, c.side);
                EXPECT_EQ(d.shape, c.shape);
                EXPECT_EQ(d.index, i);
                EXPECT_EQ(c.index, i);
                expectVecNear(d.a, c.a, 1e-9 * mm);
                expectVecNear(d.b, c.b, 1e-9 * mm);
                expectVecNear(d.frame_origin, c.frame_origin, 0.0 * mm);
                expectDirNear(d.frame_right, c.frame_right);
                expectDirNear(d.frame_forward, c.frame_forward);
                expectDirNear(d.frame_up, c.frame_up);
                Length const grow{MilliMeterF64{drawnInflation(d.kind, inflation)}};
                switch (d.shape) {
                    case BodyPartShape::k_sphere:
                        EXPECT_QUANTITY_NEAR(d.radius, c.radius + grow, 1e-9 * mm);
                        break;
                    case BodyPartShape::k_capsule:
                        EXPECT_QUANTITY_NEAR(d.radius, c.radius + grow, 1e-9 * mm);
                        EXPECT_QUANTITY_NEAR(d.end_radius, c.end_radius + grow, 1e-9 * mm);
                        break;
                    case BodyPartShape::k_ellipsoid:
                    case BodyPartShape::k_box:
                        expectVecNear(d.box.half_extents,
                                      c.box.half_extents + Vec3<Length>{grow, grow, grow},
                                      1e-9 * mm);
                        break;
                }
            }
        }
    }
}

TEST(BodyPartPosesOnTest, AnEllipsoidFillsItsBoxWithTheBoneFramesAxes) {
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        std::span<BodyPart const> const body = suitBody(suit);
        BodyPartPoses const poses = bodyPartPosesOn(state, movedPose());
        int ellipsoids = 0;
        for (std::size_t i = 0; i < poses.count; ++i) {
            BodyPartPose const& p = poses.parts[i];
            if (p.shape != BodyPartShape::k_ellipsoid) continue;
            ++ellipsoids;
            expectVecNear(p.a, p.box.center, 0.0 * mm);
            expectDirNear(p.frame_right, p.box.right);
            expectDirNear(p.frame_forward, p.box.forward);
            expectDirNear(p.frame_up, p.box.up);
            expectVecNear(weaponFrameVec(body[i].half_extents), p.box.half_extents, 1e-9 * mm);
            EXPECT_QUANTITY_EQ(p.taper_bottom_half_right, 0.0 * mm);
            EXPECT_QUANTITY_EQ(p.rounding, 0.0 * mm);
            EXPECT_QUANTITY_EQ(p.radius, 0.0 * mm);
        }
        EXPECT_GT(ellipsoids, 0) << suit::name(suit);
    }
}

// Body-frame sample points around and inside a part (mm, integers so bodyPoint takes them).
std::vector<FrameOffsetMm> samplesAround(BodyPart const& part) {
    std::vector<FrameOffsetMm> points;
    for (int dr : {-90, -25, 0, 30, 110}) {
        for (int df : {-70, 0, 45}) {
            for (int du : {-120, -10, 0, 60}) {
                points.push_back({.right = part.a.right + dr * mm,
                                  .forward = part.a.forward + df * mm,
                                  .up = part.a.up + du * mm});
            }
        }
    }
    return points;
}

TEST(PosedBodyPartOutsideMmTest, AtRestItIsTheRestPartsSolidAtTheBodyFramePoint) {
    for (suit::SuitType const suit : k_suit_types) {
        for (PlayerState const& state : statesFor(suit)) {
            for (Vec3<double> const& aim : aimClasses()) {
                detail::HeadingBasis const heading = detail::headingBasis(aim);
                SkeletonPose const rest = restSkeletonPose(state, aim);
                for (BodyLayer const layer : {BodyLayer::k_drawn, BodyLayer::k_core}) {
                    std::span<BodyPart const> const body =
                        layer == BodyLayer::k_core ? suitCoreBody(suit) : suitBody(suit);
                    BodyPartPoses const poses = bodyPartPosesOn(state, rest, layer);
                    for (std::size_t i = 0; i < poses.count; ++i) {
                        for (FrameOffsetMm const& q : samplesAround(body[i])) {
                            double const expected = bodyPartOutsideMm(
                                body[i], static_cast<double>(q.right.numerical_value_in(mm)),
                                static_cast<double>(q.forward.numerical_value_in(mm)),
                                static_cast<double>(q.up.numerical_value_in(mm)));
                            EXPECT_NEAR(
                                posedBodyPartOutsideMm(state, layer, poses.parts[i],
                                                       detail::bodyPoint(state, heading, q)),
                                expected, 1e-6)
                                << suit::name(suit) << " part " << i;
                        }
                    }
                }
            }
        }
    }
}

// `v` turned by `angle` about the unit `axis` (Rodrigues).
Vec3<double> turned(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

Vec3<Length> turnedPoint(Vec3<Length> const& p, Vec3<double> const& axis, double angle,
                         Vec3<Length> const& shift) {
    Vec3<double> const raw{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                           p.z.numerical_value_in(mm)};
    Vec3<double> const t = turned(raw, axis, angle);
    return Vec3<Length>{t.x * mm, t.y * mm, t.z * mm} + shift;
}

TEST(PosedBodyPartOutsideMmTest, IsRigidUnderTurningAndMovingThePoseAndThePointTogether) {
    Vec3<double> const axis = normalized(Vec3<double>{0.3, -0.5, 0.8});
    double const angle = 0.9;
    Vec3<Length> const shift{1500.0 * mm, -320.0 * mm, 75.0 * mm};
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[0];
        SkeletonPose const pose = movedPose();
        SkeletonPose moved = pose;
        for (BoneFrame& bone : moved.bones) {
            bone.origin = turnedPoint(bone.origin, axis, angle, shift);
            bone.right = turned(bone.right, axis, angle);
            bone.forward = turned(bone.forward, axis, angle);
            bone.up = turned(bone.up, axis, angle);
        }
        for (BodyLayer const layer : {BodyLayer::k_drawn, BodyLayer::k_core}) {
            BodyPartPoses const before = bodyPartPosesOn(state, pose, layer);
            BodyPartPoses const after = bodyPartPosesOn(state, moved, layer);
            for (std::size_t i = 0; i < before.count; ++i) {
                Vec3<Length> const centre = before.parts[i].a;
                for (Vec3<Length> const offset :
                     {Vec3<Length>{}, Vec3<Length>{40.0 * mm, -15.0 * mm, 22.0 * mm},
                      Vec3<Length>{-130.0 * mm, 90.0 * mm, -60.0 * mm},
                      Vec3<Length>{5.0 * mm, 300.0 * mm, 10.0 * mm}}) {
                    Vec3<Length> const p = centre + offset;
                    EXPECT_NEAR(posedBodyPartOutsideMm(state, layer, before.parts[i], p),
                                posedBodyPartOutsideMm(state, layer, after.parts[i],
                                                       turnedPoint(p, axis, angle, shift)),
                                1e-6)
                        << suit::name(suit) << " part " << i;
                }
            }
        }
    }
}

TEST(PosedBodyPartOutsideMmTest, ThePartsOwnCentreIsInsideIt) {
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        for (BodyLayer const layer : {BodyLayer::k_drawn, BodyLayer::k_core}) {
            BodyPartPoses const poses = bodyPartPosesOn(state, movedPose(), layer);
            for (std::size_t i = 0; i < poses.count; ++i) {
                EXPECT_LT(posedBodyPartOutsideMm(state, layer, poses.parts[i], poses.parts[i].a),
                          0.0)
                    << suit::name(suit) << " part " << i;
            }
        }
    }
}

// The body-frame optics `eyeOrbPosesOn` places for `seat`.
std::span<EyeOrb const> opticsOf(suit::SuitType suit, EyeSeat seat) {
    return seat == EyeSeat::k_mesh ? suitHelmetOptics(suit) : suitEyeOrbs(suit);
}

constexpr std::array<EyeSeat, 2> k_eye_seats = {EyeSeat::k_drawn, EyeSeat::k_mesh};

TEST(EyeOrbPosesOnTest, AtRestEachOrbIsItsBodyFrameCentreAtTheHeading) {
    for (suit::SuitType const suit : k_suit_types) {
        for (EyeSeat const seat : k_eye_seats) {
            std::span<EyeOrb const> const orbs = opticsOf(suit, seat);
            for (PlayerState const& state : statesFor(suit)) {
                for (Vec3<double> const& aim : aimClasses()) {
                    detail::HeadingBasis const heading = detail::headingBasis(aim);
                    EyeOrbPoses const placed =
                        eyeOrbPosesOn(state, restSkeletonPose(state, aim), seat);
                    ASSERT_EQ(placed.count, orbs.size());
                    for (std::size_t i = 0; i < placed.count; ++i) {
                        expectVecNear(detail::bodyPoint(state, heading, orbs[i].center),
                                      placed.orbs[i].center, 1e-6 * mm);
                        EXPECT_QUANTITY_EQ(Length{MilliMeterF64{orbs[i].radius}},
                                           placed.orbs[i].radius);
                    }
                }
            }
        }
    }
}

TEST(EyeOrbPosesOnTest, TheDefaultSeatIsTheDrawnHelmet) {
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        SkeletonPose const pose = restSkeletonPose(state, aimDirFromYawPitch(0.3, 0.0));
        EyeOrbPoses const by_default = eyeOrbPosesOn(state, pose);
        EyeOrbPoses const drawn = eyeOrbPosesOn(state, pose, EyeSeat::k_drawn);
        ASSERT_EQ(by_default.count, drawn.count);
        for (std::size_t i = 0; i < drawn.count; ++i) {
            expectVecNear(by_default.orbs[i].center, drawn.orbs[i].center, 0.0 * mm);
        }
    }
}

// The orb's offset from the head joint, read in the head bone's axes.
Vec3<double> inHeadFrame(BoneFrame const& head, Vec3<Length> const& p) {
    Vec3<Length> const rel = p - head.origin;
    return Vec3<double>{dot(rel, head.right).numerical_value_in(mm),
                        dot(rel, head.forward).numerical_value_in(mm),
                        dot(rel, head.up).numerical_value_in(mm)};
}

std::vector<BodyMotion> someMotions() {
    std::vector<BodyMotion> motions(6);
    motions[1].head_pitch = 0.6;
    motions[2].torso_pitch = 0.25;
    motions[2].head_pitch = -0.4;
    motions[3].root_pitch = 0.2;
    motions[3].root_roll = -0.15;
    motions[4].drop = 60.0 * mm;
    motions[4].right_foot = {.forward = 120.0 * mm, .lift = 40.0 * mm};
    motions[5].foot_lift = 50.0 * mm;
    motions[5].head_pitch = -0.8;
    return motions;
}

TEST(EyeOrbPosesOnTest, UnderAnyMotionTheOrbsKeepTheirRestOffsetInTheHeadBonesFrame) {
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(Bone::k_head)];
        for (EyeSeat const seat : k_eye_seats) {
            std::span<EyeOrb const> const orbs = opticsOf(suit, seat);
            for (Vec3<double> const& aim : aimClasses()) {
                for (BodyMotion const& motion : someMotions()) {
                    SkeletonPose const pose = torsoSkeletonPose(state, aim, motion);
                    BoneFrame const& head = pose.bones[toUnderlying(Bone::k_head)];
                    EyeOrbPoses const placed = eyeOrbPosesOn(state, pose, seat);
                    ASSERT_EQ(placed.count, orbs.size());
                    for (std::size_t i = 0; i < placed.count; ++i) {
                        Vec3<double> const local = inHeadFrame(head, placed.orbs[i].center);
                        EXPECT_NEAR(local.x,
                                    (orbs[i].center.right - joint.right).numerical_value_in(mm),
                                    1e-6);
                        EXPECT_NEAR(local.y,
                                    (orbs[i].center.forward - joint.forward).numerical_value_in(mm),
                                    1e-6);
                        EXPECT_NEAR(local.z, (orbs[i].center.up - joint.up).numerical_value_in(mm),
                                    1e-6);
                    }
                }
            }
        }
    }
}

TEST(EyeOrbPosesOnTest, AHeadPitchTurnsTheOrbsAboutTheHeadJoint) {
    for (suit::SuitType const suit : k_suit_types) {
        PlayerState const state = statesFor(suit)[1];
        Vec3<double> const aim = aimDirFromYawPitch(0.4, 0.0);
        BodyMotion pitched;
        pitched.head_pitch = 0.5;
        SkeletonPose const level_pose = torsoSkeletonPose(state, aim, BodyMotion{});
        SkeletonPose const pitched_pose = torsoSkeletonPose(state, aim, pitched);
        Vec3<Length> const joint = level_pose.bones[toUnderlying(Bone::k_head)].origin;
        expectVecNear(joint, pitched_pose.bones[toUnderlying(Bone::k_head)].origin, 1e-9 * mm);
        for (EyeSeat const seat : k_eye_seats) {
            EyeOrbPoses const level = eyeOrbPosesOn(state, level_pose, seat);
            EyeOrbPoses const turned_orbs = eyeOrbPosesOn(state, pitched_pose, seat);
            ASSERT_EQ(level.count, turned_orbs.count);
            for (std::size_t i = 0; i < level.count; ++i) {
                EXPECT_GT(magnitude(level.orbs[i].center - turned_orbs.orbs[i].center), 1.0 * mm)
                    << i;
                EXPECT_QUANTITY_NEAR(magnitude(level.orbs[i].center - joint),
                                     magnitude(turned_orbs.orbs[i].center - joint), 1e-6 * mm);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
