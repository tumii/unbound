#include "src/unbound/animation/arm_rig.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The keyframe rig of arm_rig.hpp (PLAN-utility-arm-rig): keyframe directions, forward
// kinematics, the per-segment slerp blend and the two-segment weapon-arm helpers. Relations only;
// the hang angle and the lengths are read from suitGeometry, never assumed.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

std::array<suit::SuitType, 3> const k_suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                               suit::SuitType::k_heavy};
std::array<ArmKeyframe, 8> const k_keyframes = {
    ArmKeyframe::k_idle,          ArmKeyframe::k_fling_ready,
    ArmKeyframe::k_release_level, ArmKeyframe::k_follow_through_level,
    ArmKeyframe::k_flag_carry,    ArmKeyframe::k_hold_in_view,
    ArmKeyframe::k_weapon_idle,   ArmKeyframe::k_weapon_fire};

double radians(double degrees) { return degrees * std::numbers::pi / 180.0; }

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::atan2(magnitude(cross(a, b)), dot(a, b));
}

// Elevation of a heading-frame direction (r, f, u) above the horizontal plane.
double elevation(Vec3<double> const& d) { return std::atan2(d.z, std::hypot(d.x, d.y)); }

double tiltBackRad(suit::SuitType suit) {
    return radians(
        static_cast<double>(suitGeometry(suit).arm.idle_tilt_back.numerical_value_in(deg)));
}

void expectNearPoint(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tol) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tol);
}

void expectSameBits(Vec3<Length> const& a, Vec3<Length> const& b) {
    EXPECT_EQ(a.x.numerical_value_in(mm), b.x.numerical_value_in(mm));
    EXPECT_EQ(a.y.numerical_value_in(mm), b.y.numerical_value_in(mm));
    EXPECT_EQ(a.z.numerical_value_in(mm), b.z.numerical_value_in(mm));
}

PlayerState stateOf(suit::SuitType suit) {
    PlayerState state;
    state.suit_type = suit;
    return state;
}

// The chest frame of the upright body facing `aim`'s heading (the rest chest's axes): what
// armForward and blendArmJoints read in place of the aim since PLAN-movable-rig.
BoneFrame headingChest(Vec3<double> const& aim) {
    detail::HeadingBasis const h = detail::headingBasis(aim);
    return BoneFrame{
        .origin = {}, .right = h.right, .forward = h.horizontal, .up = {0.0, 0.0, 1.0}};
}

std::array<Vec3<double>, 3> const k_aims = {
    aimDirFromYawPitch(0.0, 0.0),
    aimDirFromYawPitch(radians(90.0), radians(-45.0)),
    aimDirFromYawPitch(radians(200.0), radians(30.0)),
};

// --- armKeyframeDirections ---

TEST(ArmKeyframeDirectionsTest, EveryDirectionIsUnitOnBothSides) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmKeyframe const k : k_keyframes) {
            for (double const side : {1.0, -1.0}) {
                ArmDirections const d = armKeyframeDirections(k, suit, side);
                for (Vec3<double> const& segment : d.segment) {
                    EXPECT_NEAR(magnitude(segment), 1.0, 1e-12)
                        << static_cast<int>(suit) << " keyframe " << static_cast<int>(k);
                }
            }
        }
    }
}

TEST(ArmKeyframeDirectionsTest, SideMinusOneIsTheRightNegatedMirror) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmKeyframe const k : k_keyframes) {
            ArmDirections const plus = armKeyframeDirections(k, suit, 1.0);
            ArmDirections const minus = armKeyframeDirections(k, suit, -1.0);
            for (std::size_t i = 0; i < 3; ++i) {
                EXPECT_EQ(minus.segment[i].x, -plus.segment[i].x);
                EXPECT_EQ(minus.segment[i].y, plus.segment[i].y);
                // k_weapon_idle's third direction is the hanging weapon's axis: down on side +1,
                // up on side -1 (the large weapon hangs muzzle up).
                bool const weapon_axis = k == ArmKeyframe::k_weapon_idle && i == 2;
                EXPECT_EQ(minus.segment[i].z, weapon_axis ? -plus.segment[i].z : plus.segment[i].z);
            }
        }
    }
}

// k_hold_in_view reads its azimuths from the centred table on a suit whose utility root is on the
// centre plane and from the off-centre table on one whose root is right of it.
TEST(ArmKeyframeDirectionsTest, HoldInViewPicksTheAzimuthTableByTheUtilityRootsSide) {
    bool saw_centred = false;
    bool saw_off_centre = false;
    for (suit::SuitType const suit : k_suits) {
        bool const off_centre = suitGeometry(suit).arm.root.right > 0 * mm;
        (off_centre ? saw_off_centre : saw_centred) = true;
        std::array<double, 3> const& azimuths =
            off_centre ? k_arm_hold_in_view_off_centre_azimuth_deg : k_arm_hold_in_view_azimuth_deg;
        ArmDirections const d = armKeyframeDirections(ArmKeyframe::k_hold_in_view, suit, 1.0);
        for (std::size_t i = 0; i < 3; ++i) {
            double const p = radians(k_arm_hold_in_view_polar_deg[i]);
            double const a = radians(azimuths[i]);
            EXPECT_NEAR(d.segment[i].x, std::sin(p) * std::sin(a), 1e-12) << i;
            EXPECT_NEAR(d.segment[i].y, std::sin(p) * std::cos(a), 1e-12) << i;
            EXPECT_NEAR(d.segment[i].z, std::cos(p), 1e-12) << i;
        }
    }
    EXPECT_TRUE(saw_centred);
    EXPECT_TRUE(saw_off_centre) << "the heavy's utility root is right of centre";
}

// Release and follow-through share their first two segments (one straight upper arm), the
// release's third segment points straight ahead (level), and the follow-through's third segment has
// the release's horizontal direction and an elevation k_arm_follow_through_deg lower.
TEST(ArmKeyframeDirectionsTest, FollowThroughSharesTheReleaseUpperArmAndDropsTheForearm) {
    for (suit::SuitType const suit : k_suits) {
        ArmDirections const release =
            armKeyframeDirections(ArmKeyframe::k_release_level, suit, 1.0);
        ArmDirections const follow =
            armKeyframeDirections(ArmKeyframe::k_follow_through_level, suit, 1.0);
        for (std::size_t i = 0; i < 2; ++i) {
            EXPECT_NEAR(dot(release.segment[0], release.segment[1]), 1.0, 1e-12);
            EXPECT_NEAR(dot(release.segment[i], follow.segment[i]), 1.0, 1e-12);
        }
        EXPECT_NEAR(release.segment[2].x, 0.0, 1e-12);
        EXPECT_NEAR(release.segment[2].y, 1.0, 1e-12);
        EXPECT_NEAR(release.segment[2].z, 0.0, 1e-12);
        EXPECT_NEAR(elevation(release.segment[2]) - elevation(follow.segment[2]),
                    radians(k_arm_follow_through_deg), 1e-9);
        EXPECT_NEAR(std::atan2(release.segment[2].x, release.segment[2].y),
                    std::atan2(follow.segment[2].x, follow.segment[2].y), 1e-12);
        EXPECT_GT(elevation(release.segment[0]), 0.0) << "the upper arm points up";
    }
}

// The idle arm leans its first segment back by the suit's idle_tilt_back, points its second
// straight back and hangs its third straight down; k_weapon_idle's third direction is the hanging
// weapon's axis: down on side +1, up on side -1.
TEST(ArmKeyframeDirectionsTest, IdleLeansTheFirstSegmentBackAndHangsTheThirdStraightDown) {
    Vec3<double> const down{0.0, 0.0, -1.0};
    Vec3<double> const up{0.0, 0.0, 1.0};
    for (suit::SuitType const suit : k_suits) {
        for (double const side : {1.0, -1.0}) {
            for (ArmKeyframe const k : {ArmKeyframe::k_idle, ArmKeyframe::k_weapon_idle}) {
                ArmDirections const d = armKeyframeDirections(k, suit, side);
                EXPECT_NEAR(angleBetween(d.segment[0], up), tiltBackRad(suit), 1e-9);
                EXPECT_LE(d.segment[0].y, 0.0) << "tilted back, never forward";
                EXPECT_NEAR(d.segment[0].x, 0.0, 1e-12);
                EXPECT_NEAR(angleBetween(d.segment[1], Vec3<double>{0.0, -1.0, 0.0}), 0.0, 1e-9);
                Vec3<double> const third =
                    k == ArmKeyframe::k_weapon_idle && side < 0.0 ? up : down;
                EXPECT_NEAR(angleBetween(d.segment[2], third), 0.0, 1e-9)
                    << static_cast<int>(suit) << " side " << side;
            }
        }
    }
}

TEST(ArmKeyframeDirectionsTest, WeaponFireRepeatsItsSecondSegment) {
    for (suit::SuitType const suit : k_suits) {
        ArmDirections const d = armKeyframeDirections(ArmKeyframe::k_weapon_fire, suit, 1.0);
        EXPECT_EQ(d.segment[1].x, d.segment[2].x);
        EXPECT_EQ(d.segment[1].y, d.segment[2].y);
        EXPECT_EQ(d.segment[1].z, d.segment[2].z);
    }
}

// --- armForward ---

TEST(ArmForwardTest, JointsAreTheRootPlusTheWorldDirectionsTimesTheLengths) {
    Vec3<Length> const root{120.0 * mm, -340.0 * mm, 1500.0 * mm};
    std::array<Length, 3> const lengths{250.0 * mm, 250.0 * mm, 500.0 * mm};
    for (Vec3<double> const& aim : k_aims) {
        detail::HeadingBasis const h = detail::headingBasis(aim);
        for (ArmKeyframe const k : k_keyframes) {
            ArmDirections const d = armKeyframeDirections(k, suit::SuitType::k_medium, 1.0);
            std::array<Vec3<Length>, 4> const joints =
                armForward(root, headingChest(aim), d, lengths, 3);
            Vec3<Length> expected = root;
            expectNearPoint(expected, joints[0], 0.0 * mm);
            for (std::size_t i = 0; i < 3; ++i) {
                Vec3<double> const world = h.right * d.segment[i].x +
                                           h.horizontal * d.segment[i].y +
                                           Vec3<double>{0.0, 0.0, 1.0} * d.segment[i].z;
                expected = expected + world * lengths[i];
                expectNearPoint(expected, joints[i + 1], 1e-9 * mm);
            }
            std::array<Vec3<Length>, 4> const two =
                armForward(root, headingChest(aim), d, lengths, 2);
            EXPECT_EQ(magnitude(two[3]).numerical_value_in(mm), 0.0) << "entries past count zero";
        }
    }
}

// --- blendArmJoints ---

TEST(BlendArmJointsTest, EndpointsAreTheInputsAndLengthsAreExactInBetween) {
    Vec3<Length> const root{0.0 * mm, 0.0 * mm, 1600.0 * mm};
    std::array<Length, 3> const lengths{250.0 * mm, 250.0 * mm, 500.0 * mm};
    for (Vec3<double> const& aim : k_aims) {
        detail::HeadingBasis const h = detail::headingBasis(aim);
        for (ArmKeyframe const a : k_keyframes) {
            for (ArmKeyframe const b : k_keyframes) {
                auto const from =
                    armForward(root, headingChest(aim),
                               armKeyframeDirections(a, suit::SuitType::k_heavy, 1.0), lengths, 3);
                auto const to =
                    armForward(root, headingChest(aim),
                               armKeyframeDirections(b, suit::SuitType::k_heavy, 1.0), lengths, 3);
                auto const at0 = blendArmJoints(from, to, lengths, 3, 0.0, headingChest(aim));
                auto const at1 = blendArmJoints(from, to, lengths, 3, 1.0, headingChest(aim));
                for (std::size_t i = 0; i < 4; ++i) {
                    expectSameBits(from[i], at0[i]);
                    expectSameBits(to[i], at1[i]);
                }
                for (double const t : {0.25, 0.5, 0.75}) {
                    auto const mid = blendArmJoints(from, to, lengths, 3, t, headingChest(aim));
                    expectSameBits(root, mid[0]);
                    for (std::size_t i = 0; i < 3; ++i) {
                        EXPECT_QUANTITY_NEAR(lengths[i], magnitude(mid[i + 1] - mid[i]),
                                             lengths[i] * 1e-9);
                        Vec3<double> const want =
                            slerpUnit(normalized(from[i + 1] - from[i]),
                                      normalized(to[i + 1] - to[i]), t, h.right);
                        EXPECT_NEAR(dot(want, normalized(mid[i + 1] - mid[i])), 1.0, 1e-12)
                            << "keyframes " << static_cast<int>(a) << "->" << static_cast<int>(b)
                            << " t=" << t << " segment " << i;
                    }
                }
            }
        }
    }
}

// --- weapon-arm helpers ---

WeaponBoxPose const k_box{Vec3<Length>{100.0 * mm, 200.0 * mm, 1300.0 * mm},
                          normalized(Vec3<double>{1.0, 1.0, 0.0}),
                          normalized(Vec3<double>{1.0, -1.0, 0.0}), Vec3<double>{0.0, 0.0, 1.0},
                          Vec3<Length>{30.0 * mm, 40.0 * mm, 300.0 * mm}};

TEST(ArmGripPointTest, LiesOnTheBottomFaceCentreLineAndClampsAtBothEnds) {
    Length const z = k_box.half_extents.z;
    for (double const g_mm : {-500.0, -300.0, -120.0, 0.0, 250.0, 300.0, 900.0}) {
        Vec3<Length> const p = armGripPoint(k_box, g_mm * mm);
        Vec3<Length> const rel = p - k_box.center;
        EXPECT_QUANTITY_NEAR(-k_box.half_extents.y, dot(rel, k_box.up), 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(0.0 * mm, dot(rel, k_box.right), 1e-9 * mm);
        Length const expected_along = std::clamp<Length>(g_mm * mm, -z, z);
        EXPECT_QUANTITY_NEAR(expected_along, dot(rel, k_box.forward), 1e-9 * mm) << g_mm;
    }
    expectNearPoint(armGripPoint(k_box, -z), armGripPoint(k_box, -z - 1.0 * mm), 0.0 * mm);
    expectNearPoint(armGripPoint(k_box, z), armGripPoint(k_box, z + 1.0 * mm), 0.0 * mm);
}

TEST(NearestGripParameterTest, IsTheClampedProjectionOnTheForwardAxis) {
    Length const z = k_box.half_extents.z;
    Vec3<double> const off = k_box.right * 77.0 + k_box.up * -55.0;
    for (double const along_mm : {-800.0, -300.0, -10.0, 150.0, 300.0, 1000.0}) {
        Vec3<Length> const point = k_box.center + k_box.forward * (along_mm * mm) + off * mm;
        EXPECT_QUANTITY_NEAR(std::clamp<Length>(along_mm * mm, -z, z),
                             nearestGripParameter(k_box, point), 1e-9 * mm)
            << along_mm;
    }
}

TEST(WeaponArmRootTest, IsTheUtilityRootOnPlusOneAndTheLargeArmRootOnMinusOne) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        for (Vec3<double> const& aim : k_aims) {
            detail::HeadingBasis const h = detail::headingBasis(aim);
            expectNearPoint(detail::bodyPoint(state, h, suitGeometry(suit).arm.root),
                            weaponArmRoot(state, aim, 1.0), 1e-9 * mm);
            if (suitGeometry(suit).carriers.large_arm.segment_count > 0) {
                expectNearPoint(
                    detail::bodyPoint(state, h, suitGeometry(suit).carriers.large_arm.root),
                    weaponArmRoot(state, aim, -1.0), 1e-9 * mm);
            }
        }
    }
}

Vec3<Length> const k_railish_half{40.0 * mm, 50.0 * mm, 600.0 * mm};

double sideFor(suit::SuitType suit) {
    return suitGeometry(suit).carriers.large_arm.segment_count > 0 ? -1.0 : 1.0;
}

TEST(HangingWeaponPoseTest, HangsByItsRailEndFromTheIdleWeaponArm) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        for (double const side : {1.0, sideFor(suit)}) {
            for (Vec3<double> const& aim : k_aims) {
                WeaponBoxPose const box = hangingWeaponPose(state, aim, side, k_railish_half);
                std::array<Length, 3> const l = detail::armSegmentLengths(suit);
                Vec3<Length> const effector = armForward(
                    weaponArmRoot(state, aim, side), headingChest(aim),
                    armKeyframeDirections(ArmKeyframe::k_weapon_idle, suit, side), l, 2)[2];
                Length const end = side > 0.0 ? -box.half_extents.z : box.half_extents.z;
                expectNearPoint(effector, armGripPoint(box, end), 1e-9 * mm);
                expectNearPoint(k_railish_half, box.half_extents, 0.0 * mm);
            }
        }
    }
}

TEST(HangingWeaponPoseTest, HangsStraightDownOnPlusOneAndMuzzleUpOnMinusOneTopFaceAwayFromThePack) {
    Vec3<double> const down{0.0, 0.0, -1.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        for (double const side : {1.0, sideFor(suit)}) {
            for (Vec3<double> const& aim : k_aims) {
                detail::HeadingBasis const h = detail::headingBasis(aim);
                WeaponBoxPose const box = hangingWeaponPose(state, aim, side, k_railish_half);
                EXPECT_NEAR(magnitude(box.forward), 1.0, 1e-12);
                EXPECT_NEAR(magnitude(box.right), 1.0, 1e-12);
                EXPECT_NEAR(magnitude(box.up), 1.0, 1e-12);
                EXPECT_NEAR(dot(box.forward, box.right), 0.0, 1e-12);
                EXPECT_NEAR(dot(box.forward, box.up), 0.0, 1e-12);
                EXPECT_NEAR(dot(box.right, box.up), 0.0, 1e-12);
                EXPECT_NEAR(magnitude(cross(box.right, box.forward) - box.up), 0.0, 1e-12);
                EXPECT_NEAR(dot(box.forward, down), side > 0.0 ? 1.0 : -1.0, 1e-12);
                EXPECT_NEAR(dot(box.up, h.horizontal), -1.0, 1e-12);
            }
        }
    }
}

// A grip within the two segments' reach is reached; a grip beyond it gets a straight arm toward
// it; both segments keep their exact lengths.
TEST(WeaponArmPoseTest, ReachesAReachableGripAndStretchesStraightTowardAnUnreachableOne) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        std::array<Length, 3> const l = detail::armSegmentLengths(suit);
        Length const reach = l[0] + l[1];
        for (double const side : {1.0, sideFor(suit)}) {
            for (Vec3<double> const& aim : k_aims) {
                Vec3<Length> const root = weaponArmRoot(state, aim, side);
                for (double const fraction : {0.3, 0.7, 1.0, 1.4}) {
                    // A box whose rear bottom-face end sits `fraction * reach` from the root.
                    Vec3<double> const dir = normalized(Vec3<double>{0.3, 0.8, -0.2});
                    WeaponBoxPose box = k_box;
                    box.center = root + dir * (reach * fraction) +
                                 box.forward * box.half_extents.z + box.up * box.half_extents.y;
                    Length const g = -box.half_extents.z;
                    Vec3<Length> const grip = armGripPoint(box, g);
                    ChainPosture const arm = weaponArmPose(state, aim, side, box, g);
                    ASSERT_EQ(arm.segment_count, 2);
                    expectNearPoint(root, arm.joint[0], 1e-9 * mm);
                    EXPECT_QUANTITY_NEAR(l[0], magnitude(arm.joint[1] - arm.joint[0]), l[0] * 1e-9);
                    EXPECT_QUANTITY_NEAR(l[1], magnitude(arm.joint[2] - arm.joint[1]), l[1] * 1e-9);
                    if (fraction <= 1.0) {
                        expectNearPoint(grip, arm.joint[2], 1e-6 * mm);
                    } else {
                        expectNearPoint(root + normalized(grip - root) * reach, arm.joint[2],
                                        1e-6 * mm);
                    }
                }
            }
        }
    }
}

TEST(FiringGripParameterTest, IsTheGripNearestTheFiringKeyframesHand) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        std::array<Length, 3> const l = detail::armSegmentLengths(suit);
        for (double const side : {1.0, sideFor(suit)}) {
            for (Vec3<double> const& aim : k_aims) {
                Vec3<Length> const hand = armForward(
                    weaponArmRoot(state, aim, side), headingChest(aim),
                    armKeyframeDirections(ArmKeyframe::k_weapon_fire, suit, side), l, 2)[2];
                WeaponBoxPose box = k_box;
                box.center = hand + Vec3<Length>{50.0 * mm, -30.0 * mm, 60.0 * mm};
                EXPECT_QUANTITY_NEAR(nearestGripParameter(box, hand),
                                     firingGripParameter(state, aim, side, box), 1e-9 * mm);
            }
        }
    }
}

// --- weaponArmPoseAt (PLAN-weapon-stow-and-equip) ---

// weaponArmPose on a grip is weaponArmPoseAt on that grip's point.
TEST(WeaponArmPoseAtTest, EqualsWeaponArmPoseForTheGripPointOfABox) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        for (double const side : {1.0, sideFor(suit)}) {
            for (Vec3<double> const& aim : k_aims) {
                WeaponBoxPose box = k_box;
                box.center = weaponArmRoot(state, aim, side) +
                             Vec3<Length>{120.0 * mm, 180.0 * mm, -90.0 * mm};
                for (Length const g :
                     std::array<Length, 3>{-box.half_extents.z, Length{}, box.half_extents.z}) {
                    ChainPosture const by_box = weaponArmPose(state, aim, side, box, g);
                    ChainPosture const by_point =
                        weaponArmPoseAt(state, aim, side, armGripPoint(box, g));
                    ASSERT_EQ(by_box.segment_count, by_point.segment_count);
                    for (std::size_t j = 0; j <= 2; ++j) {
                        expectNearPoint(by_box.joint[j], by_point.joint[j], 1e-9 * mm);
                    }
                }
            }
        }
    }
}

// A target within the two segments' reach is reached within 1e-6 mm, one beyond it gets a straight
// arm toward it, and both segments keep their exact lengths either way.
TEST(WeaponArmPoseAtTest, ReachesAReachableTargetAndStretchesStraightTowardAnUnreachableOne) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        std::array<Length, 2> const l = detail::weaponArmSegmentLengths(suit);
        Length const reach = l[0] + l[1];
        for (double const side : {1.0, sideFor(suit)}) {
            for (Vec3<double> const& aim : k_aims) {
                Vec3<Length> const root = weaponArmRoot(state, aim, side);
                for (Vec3<double> const dir : {normalized(Vec3<double>{0.3, 0.8, -0.2}),
                                               normalized(Vec3<double>{-0.5, 0.1, 0.9})}) {
                    for (double const fraction : {0.2, 0.6, 0.99, 1.0, 1.01, 1.8}) {
                        Vec3<Length> const target = root + dir * (reach * fraction);
                        ChainPosture const arm = weaponArmPoseAt(state, aim, side, target);
                        ASSERT_EQ(arm.segment_count, 2);
                        expectNearPoint(root, arm.joint[0], 1e-9 * mm);
                        EXPECT_QUANTITY_NEAR(l[0], magnitude(arm.joint[1] - arm.joint[0]),
                                             l[0] * 1e-9);
                        EXPECT_QUANTITY_NEAR(l[1], magnitude(arm.joint[2] - arm.joint[1]),
                                             l[1] * 1e-9);
                        if (fraction <= 1.0) {
                            expectNearPoint(target, arm.joint[2], 1e-6 * mm);
                        } else {
                            expectNearPoint(root + dir * reach, arm.joint[2], 1e-6 * mm);
                            expectNearPoint(root + dir * l[0], arm.joint[1], 1e-6 * mm);
                        }
                    }
                }
            }
        }
    }
}

// --- the large firing mount (k_suit_geometries' Sources, PLAN-weapon-stow-and-equip) ---

// firing[k_left_shoulder] is the muzzle anchor of a class-target large box whose trigger centre
// sits on the large arm's fire-keyframe effector E_f at level aim, yaw 0, for the 2026-09-29
// k_weapon_fire keyframe the derivation names (segments unit(-tan 20, -1, 1), unit(-tan 20, 1, 1)
// on side -1; the keyframe itself changed with PLAN-weapon-arm-rails, the mount did not): E_f
// recovered from the mount by the documented construction lies within 5 mm of E_f, on every suit.
TEST(LargeFiringMountTest, TheMountPutsTheClassTargetTriggerOnTheDerivationsFireEffector) {
    FrameOffsetMm const target = weaponClassTarget(weapon::WeaponCategoryType::k_large);
    double const z_l = static_cast<double>(target.forward.numerical_value_in(mm));
    double const y_l = static_cast<double>(target.up.numerical_value_in(mm));
    double const trigger_up =
        static_cast<double>(k_weapon_trigger_half_extents.up.numerical_value_in(mm));
    Vec3<double> const aim = aimDirFromYawPitch(0.0, 0.0);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        detail::HeadingBasis const h = detail::headingBasis(aim);
        double const tilt = std::tan(20.0 * std::numbers::pi / 180.0);
        Vec3<double> const second = normalized(Vec3<double>{-tilt, 1.0, 1.0});
        ArmDirections const derivation{
            {normalized(Vec3<double>{-tilt, -1.0, 1.0}), second, second}};
        Vec3<Length> const effector =
            armForward(weaponArmRoot(state, aim, -1.0), headingChest(aim), derivation,
                       detail::weaponArmSegmentLengths(suit), 2)[2];
        FrameOffsetMm const mount = firingOffset(suit, FiringMount::k_left_shoulder);
        FrameOffsetMm const muzzle_body{.right = mount.right,
                                        .forward = mount.forward,
                                        .up = mount.up + suitGeometry(suit).eye_height};
        Vec3<Length> const predicted = detail::bodyPoint(state, h, muzzle_body) -
                                       h.horizontal * ((z_l + z_l * 2.0 / 3.0) * mm) -
                                       Vec3<double>{0.0, 0.0, 1.0} * ((y_l + trigger_up) * mm);
        EXPECT_LE(magnitude(predicted - effector).numerical_value_in(mm), 5.0)
            << static_cast<int>(suit);
    }
}

}  // namespace
}  // namespace unbound
