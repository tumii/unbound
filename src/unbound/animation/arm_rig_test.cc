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
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The keyframe rig of arm_rig.hpp: keyframe directions, forward
// kinematics, the per-segment slerp blend and the two-segment weapon-arm helpers. Relations only;
// the hang angle and the lengths are read from suitGeometry, never assumed.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

std::array<suit::SuitType, 3> const k_suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                               suit::SuitType::k_heavy};
std::array<ArmKeyframe, 7> const k_keyframes = {
    ArmKeyframe::k_idle,          ArmKeyframe::k_fling_ready,
    ArmKeyframe::k_release_level, ArmKeyframe::k_follow_through_level,
    ArmKeyframe::k_flag_carry,    ArmKeyframe::k_hold_in_view,
    ArmKeyframe::k_weapon_idle};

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
    state.spawn.suit_type = suit;
    return state;
}

// The chest frame of the upright body facing `aim`'s heading (the rest chest's axes): what
// armForward and blendArmJoints read in place of the aim.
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
                EXPECT_EQ(minus.segment[i].z, plus.segment[i].z);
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
// straight back, and hangs its third straight down on every suit.
TEST(ArmKeyframeDirectionsTest, IdleLeansTheFirstSegmentBackAndHangsTheThirdDown) {
    Vec3<double> const down{0.0, 0.0, -1.0};
    Vec3<double> const up{0.0, 0.0, 1.0};
    for (suit::SuitType const suit : k_suits) {
        for (double const side : {1.0, -1.0}) {
            ArmDirections const d = armKeyframeDirections(ArmKeyframe::k_idle, suit, side);
            EXPECT_NEAR(angleBetween(d.segment[0], up), tiltBackRad(suit), 1e-9);
            EXPECT_LE(d.segment[0].y, 0.0) << "tilted back, never forward";
            EXPECT_NEAR(d.segment[0].x, 0.0, 1e-12);
            EXPECT_NEAR(angleBetween(d.segment[1], Vec3<double>{0.0, -1.0, 0.0}), 0.0, 1e-9);
            EXPECT_NEAR(angleBetween(d.segment[2], down), 0.0, 1e-9)
                << static_cast<int>(suit) << " side " << side;
        }
    }
}

// The switch lift is the idle arm with its hand segment lifted to horizontal, straight back.
TEST(ArmKeyframeDirectionsTest, SwitchLiftIsTheIdleArmWithTheHandSegmentStraightBack) {
    for (suit::SuitType const suit : k_suits) {
        for (double const side : {1.0, -1.0}) {
            ArmDirections const idle = armKeyframeDirections(ArmKeyframe::k_idle, suit, side);
            ArmDirections const lift =
                armKeyframeDirections(ArmKeyframe::k_switch_lift, suit, side);
            for (std::size_t i = 0; i < 2; ++i) {
                EXPECT_NEAR(angleBetween(lift.segment[i], idle.segment[i]), 0.0, 1e-12) << i;
            }
            EXPECT_NEAR(angleBetween(lift.segment[2], Vec3<double>{0.0, -1.0, 0.0}), 0.0, 1e-9)
                << static_cast<int>(suit) << " side " << side;
        }
    }
}

// the hanging weapon arm's segments are the row's hang angles
// back from straight up in the vertical plane through the root, the third direction the hanging
// gun's axis, straight up, on both sides.
TEST(ArmKeyframeDirectionsTest, WeaponIdleFollowsTheRowsHangAnglesAndPointsTheGunUp) {
    for (suit::SuitType const suit : k_suits) {
        ArmHang const& hang = suitGeometry(suit).arm.hang;
        for (double const side : {1.0, -1.0}) {
            ArmDirections const d = armKeyframeDirections(ArmKeyframe::k_weapon_idle, suit, side);
            std::array<double, 2> const backs = {
                radians(static_cast<double>(hang.segment1_back.numerical_value_in(deg))),
                radians(static_cast<double>(hang.segment2_back.numerical_value_in(deg)))};
            for (std::size_t i = 0; i < 2; ++i) {
                EXPECT_EQ(d.segment[i].x, 0.0);
                EXPECT_NEAR(d.segment[i].y, -std::sin(backs[i]), 1e-12);
                EXPECT_NEAR(d.segment[i].z, std::cos(backs[i]), 1e-12);
            }
            EXPECT_EQ(d.segment[2].x, 0.0);
            EXPECT_EQ(d.segment[2].y, 0.0);
            EXPECT_EQ(d.segment[2].z, 1.0);
        }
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

double sideFor(suit::SuitType suit) {
    return suitGeometry(suit).carriers.large_arm.segment_count > 0 ? -1.0 : 1.0;
}

// hangingWeaponPose is hangingWeaponBox of its documented inputs: the k_weapon_idle effector, the
// folded (or the launcher's) half extents, the carrier's rail and the row's rear drop; muzzle up on
// both sides.
TEST(HangingWeaponPoseTest, IsTheHangingBoxOnTheIdleWeaponArmsEffectorMuzzleUp) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        for (double const side : {1.0, sideFor(suit)}) {
            weapon::WeaponCategoryType const carrier = side > 0.0
                                                           ? weapon::WeaponCategoryType::k_arm
                                                           : weapon::WeaponCategoryType::k_large;
            std::array<weapon::WeaponType, 2> const types =
                side > 0.0
                    ? std::array{weapon::WeaponType::k_railgun, weapon::WeaponType::k_grapple}
                    : std::array{weapon::WeaponType::k_mortar, weapon::WeaponType::k_impaler_l};
            for (weapon::WeaponType const type : types) {
                for (Vec3<double> const& aim : k_aims) {
                    WeaponBoxPose const box = hangingWeaponPose(state, aim, side, type);
                    std::array<Length, 3> const l = detail::armSegmentLengths(suit);
                    BoneFrame const chest = headingChest(aim);
                    Vec3<Length> const effector = armForward(
                        weaponArmRoot(state, aim, side), chest,
                        armKeyframeDirections(ArmKeyframe::k_weapon_idle, suit, side), l, 2)[2];
                    Vec3<Length> const half = weaponFrameVec(type == weapon::WeaponType::k_grapple
                                                                 ? k_grapple_launcher_half_extents
                                                                 : weaponFoldedHalfExtents(type));
                    WeaponPart const rail = *weaponRail(type, carrier);
                    WeaponBoxPose const expected = hangingWeaponBox(
                        effector, chest, half, rail,
                        railHangSlide(rail, half, suitGeometry(suit).arm.hang.rear_drop));
                    expectNearPoint(expected.center, box.center, 1e-9 * mm);
                    EXPECT_NEAR(magnitude(expected.forward - box.forward), 0.0, 1e-12);
                    EXPECT_NEAR(magnitude(expected.up - box.up), 0.0, 1e-12);
                    expectNearPoint(half, box.half_extents, 0.0 * mm);
                    EXPECT_NEAR(box.forward.z, 1.0, 1e-12) << "muzzle up";
                }
            }
        }
    }
}

// --- railHangSlide, hangingWeaponBox ---

WeaponPart const k_railgun_rail =
    *weaponRail(weapon::WeaponType::k_railgun, weapon::WeaponCategoryType::k_arm);
Vec3<Length> const k_railgun_hang_half =
    weaponFrameVec(weaponFoldedHalfExtents(weapon::WeaponType::k_railgun));

TEST(RailHangSlideTest, IsTheDocumentedFormulaUnclampedAndClampsAtBothLimits) {
    Length const limit = railSlideLimit(k_railgun_rail);
    Length const free_slide = 0.0 * mm;
    // The drop that puts the unclamped slide at 0, then drops on either side within the limit.
    Length const zero_drop =
        free_slide + k_railgun_hang_half.z + weaponFrameVec(k_railgun_rail.offset).z;
    for (double const delta : {-0.5, 0.0, 0.5}) {
        auto const drop =
            static_cast<I32>(std::lround((zero_drop + limit * delta).numerical_value_in(mm)));
        Length const want = MilliMeterF64{drop * mm} - k_railgun_hang_half.z -
                            weaponFrameVec(k_railgun_rail.offset).z;
        EXPECT_QUANTITY_NEAR(railHangSlide(k_railgun_rail, k_railgun_hang_half, drop * mm), want,
                             1e-9 * mm)
            << delta;
    }
    EXPECT_QUANTITY_EQ(railHangSlide(k_railgun_rail, k_railgun_hang_half, 100'000 * mm), limit);
    EXPECT_QUANTITY_EQ(railHangSlide(k_railgun_rail, k_railgun_hang_half, -100'000 * mm), -limit);
}

// Unclamped, the hanging gun's rear face lies `rear_drop` below the effector along chest up.
TEST(RailHangSlideTest, UnclampedTheHangingGunsRearFaceIsRearDropBelowTheEffector) {
    Vec3<Length> const effector{300.0 * mm, -150.0 * mm, 1650.0 * mm};
    BoneFrame const chest = headingChest(k_aims[2]);
    Length const zero_drop = k_railgun_hang_half.z + weaponFrameVec(k_railgun_rail.offset).z;
    for (double const delta_mm : {-60.0, 0.0, 80.0}) {
        auto const drop =
            static_cast<I32>(std::lround(zero_drop.numerical_value_in(mm) + delta_mm));
        Length const slide = railHangSlide(k_railgun_rail, k_railgun_hang_half, drop * mm);
        ASSERT_LT(abs(slide), railSlideLimit(k_railgun_rail));
        WeaponBoxPose const box =
            hangingWeaponBox(effector, chest, k_railgun_hang_half, k_railgun_rail, slide);
        Vec3<Length> const rear = box.center - box.forward * box.half_extents.z;
        EXPECT_QUANTITY_NEAR(dot(effector - rear, chest.up), MilliMeterF64{drop * mm}, 1e-9 * mm);
    }
}

TEST(HangingWeaponBoxTest, AnchorIsOnTheEffectorAndAxesAreTheDocumentedRightHandedOnes) {
    Vec3<Length> const effector{-80.0 * mm, 420.0 * mm, 1400.0 * mm};
    for (Vec3<double> const& aim : k_aims) {
        BoneFrame const chest = headingChest(aim);
        for (double const slide_mm : {-100.0, 0.0, 55.0}) {
            WeaponBoxPose const box = hangingWeaponBox(effector, chest, k_railgun_hang_half,
                                                       k_railgun_rail, slide_mm * mm);
            expectNearPoint(effector, railClawAnchor(box, k_railgun_rail, slide_mm * mm),
                            1e-9 * mm);
            EXPECT_LT(magnitude(box.forward - chest.up), 1e-12);
            EXPECT_LT(magnitude(box.up + chest.forward), 1e-12);
            EXPECT_LT(magnitude(box.right - chest.right), 1e-12);
            EXPECT_NEAR(magnitude(box.forward), 1.0, 1e-12);
            EXPECT_NEAR(magnitude(box.right), 1.0, 1e-12);
            EXPECT_NEAR(magnitude(box.up), 1.0, 1e-12);
            EXPECT_LT(magnitude(box.up - cross(box.right, box.forward)), 1e-12);
            expectNearPoint(k_railgun_hang_half, box.half_extents, 0.0 * mm);
        }
    }
}

// Rotating the chest and the effector together rotates the box with them.
TEST(HangingWeaponBoxTest, IsRigidUnderARotatedChest) {
    BoneFrame const chest = headingChest(k_aims[0]);
    Vec3<Length> const pivot{0.0 * mm, 0.0 * mm, 1200.0 * mm};
    Vec3<Length> const effector{-50.0 * mm, -180.0 * mm, 1750.0 * mm};
    // A rotation by 0.6 rad about a tilted axis, applied to directions and to points about `pivot`.
    Vec3<double> const axis = normalized(Vec3<double>{0.3, -0.5, 0.8});
    double const a = 0.6;
    auto const turn = [&](Vec3<double> const& v) {
        return v * std::cos(a) + cross(axis, v) * std::sin(a) +
               axis * (dot(axis, v) * (1 - std::cos(a)));
    };
    auto const turn_point = [&](Vec3<Length> const& p) {
        Vec3<Length> const d = p - pivot;
        return pivot + d * std::cos(a) + cross(axis, d) * std::sin(a) +
               axis * (dot(axis, d) * (1 - std::cos(a)));
    };
    BoneFrame const turned{.origin = turn_point(chest.origin),
                           .right = turn(chest.right),
                           .forward = turn(chest.forward),
                           .up = turn(chest.up)};
    WeaponBoxPose const box =
        hangingWeaponBox(effector, chest, k_railgun_hang_half, k_railgun_rail, 20.0 * mm);
    WeaponBoxPose const moved = hangingWeaponBox(turn_point(effector), turned, k_railgun_hang_half,
                                                 k_railgun_rail, 20.0 * mm);
    expectNearPoint(turn_point(box.center), moved.center, 1e-9 * mm);
    EXPECT_LT(magnitude(turn(box.forward) - moved.forward), 1e-12);
    EXPECT_LT(magnitude(turn(box.right) - moved.right), 1e-12);
    EXPECT_LT(magnitude(turn(box.up) - moved.up), 1e-12);
}

// The grapple hangs with the launcher's extents; the whole box rides on the chest under motion.
TEST(HangingWeaponPoseTest, TheGrappleUsesTheLauncherExtentsAndTheBoxRidesTheChest) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        WeaponBoxPose const grapple =
            hangingWeaponPose(state, k_aims[1], 1.0, weapon::WeaponType::k_grapple);
        expectNearPoint(weaponFrameVec(k_grapple_launcher_half_extents), grapple.half_extents,
                        0.0 * mm);

        BodyMotion motion{};
        motion.root_pitch = 0.2;
        motion.root_roll = -0.1;
        motion.torso_pitch = 0.15;
        motion.drop = 40.0 * mm;
        for (double const side : {1.0, sideFor(suit)}) {
            weapon::WeaponType const w =
                side > 0.0 ? weapon::WeaponType::k_railgun : weapon::WeaponType::k_mortar;
            Vec3<double> const aim = k_aims[2];
            BoneFrame const q0 =
                torsoSkeletonPose(state, aim, BodyMotion{}).bones[toUnderlying(Bone::k_chest)];
            BoneFrame const q1 =
                torsoSkeletonPose(state, aim, motion).bones[toUnderlying(Bone::k_chest)];
            auto const map_dir = [&](Vec3<double> const& v) {
                return q1.right * dot(v, q0.right) + q1.forward * dot(v, q0.forward) +
                       q1.up * dot(v, q0.up);
            };
            auto const map_point = [&](Vec3<Length> const& p) {
                Vec3<Length> const d = p - q0.origin;
                return q1.origin + q1.right * dot(d, q0.right) + q1.forward * dot(d, q0.forward) +
                       q1.up * dot(d, q0.up);
            };
            WeaponBoxPose const rest = hangingWeaponPose(state, aim, side, w);
            WeaponBoxPose const moved = hangingWeaponPose(state, aim, side, w, motion);
            expectNearPoint(map_point(rest.center), moved.center, 1e-6 * mm);
            EXPECT_LT(magnitude(map_dir(rest.forward) - moved.forward), 1e-9);
            EXPECT_LT(magnitude(map_dir(rest.up) - moved.up), 1e-9);
            EXPECT_NEAR(rest.forward.z, 1.0, 1e-12) << "muzzle up at rest";
        }
    }
}

}  // namespace
}  // namespace unbound
