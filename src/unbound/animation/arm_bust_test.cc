/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// arm_bust.hpp: swivelledElbow keeps shoulder, wrist and both segment lengths, turns right-handed
// about the shoulder-to-wrist axis and commutes with translation; bustClearSwivelDeg returns 0 on
// clear arms, the smallest clearing angle on deep ones and the limit on unclearable ones;
// heldArmBustDepthMm is invariant under translation and keeps its sample count for a segment a
// hair above a multiple of 5 mm. No angle or coordinate is pinned.
#include "src/unbound/animation/arm_bust.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/female_bust.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_deg = std::numbers::pi / 180.0;
Length const k_tol = 1e-6 * mm;

// The torso of `suit` standing at view yaw 0 and pitch 0, no body motion.
SkeletonPose standingTorso(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    Vec3<double> const view = aimDirFromYawPitch(0.0, 0.0);
    WeaponAim const aim = weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
    return torsoSkeletonPose(state, aim.frame, BodyMotion{});
}

// A settled hold of one held case: its torso and right arm.
struct Grip {
    SkeletonPose torso;
    HumanArmPose right;
    std::string label;
};

Grip gripOf(suit::SuitType suit, HeldArmCase const& c) {
    DrivenMotion const& d = c.driven;
    InventorySlot const slot = placedOn(suit, c.weapon, c.carrier).second;
    WeaponBoxPose const held = firingWeaponPose(d.state, d.aim, slot);
    HumanArmPoses const arms = settledHoldArms(d.state, d.aim, held, d.motion);
    return {torsoSkeletonPose(d.state, d.aim.frame, d.motion), arms.right,
            std::string(weapon::name(c.weapon)) + " " + d.label + (c.laser ? " laser" : "")};
}

// The standing grips (laser not shown) of `suit` at pitches -45, 0 and 45.
std::vector<Grip> standingGrips(suit::SuitType suit) {
    std::vector<Grip> out;
    for (HeldArmCase const& c : heldCases(suit, HeldCaseSet::k_search)) {
        if (c.laser) continue;
        double const p = c.driven.pitch_deg;
        if (p != -45.0 && p != 0.0 && p != 45.0) continue;
        out.push_back(gripOf(suit, c));
    }
    return out;
}

// The first standing grip of `suit`.
Grip firstGrip(suit::SuitType suit) {
    return gripOf(suit, heldCases(suit, HeldCaseSet::k_search).front());
}

void expectVecNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tol) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tol);
}

void expectVecEq(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_EQ(expected.x, actual.x);
    EXPECT_QUANTITY_EQ(expected.y, actual.y);
    EXPECT_QUANTITY_EQ(expected.z, actual.z);
}

void expectSameArm(HumanArmPose const& a, HumanArmPose const& b) {
    expectVecEq(a.shoulder, b.shoulder);
    expectVecEq(a.elbow, b.elbow);
    expectVecEq(a.wrist, b.wrist);
    EXPECT_EQ(a.hand_forward.x, b.hand_forward.x);
    EXPECT_EQ(a.hand_forward.y, b.hand_forward.y);
    EXPECT_EQ(a.hand_forward.z, b.hand_forward.z);
    EXPECT_EQ(a.hand_up.x, b.hand_up.x);
    EXPECT_EQ(a.hand_up.y, b.hand_up.y);
    EXPECT_EQ(a.hand_up.z, b.hand_up.z);
    EXPECT_EQ(a.hold, b.hold);
    EXPECT_EQ(a.grip, b.grip);
    EXPECT_EQ(a.open_share, b.open_share);
}

// Every arm swivelledElbow is tested on: both ready arms and the right arm of a standing grip.
struct NamedArm {
    std::string name;
    HumanArmPose arm;
};

std::vector<NamedArm> testArms() {
    std::vector<NamedArm> out;
    for (suit::SuitType const suit : k_suits) {
        std::string const s(suit::name(suit));
        SkeletonPose const torso = standingTorso(suit);
        out.push_back({s + " ready left", detail::readyArmPose(torso, BodySide::k_left)});
        out.push_back({s + " ready right", detail::readyArmPose(torso, BodySide::k_right)});
        Grip const g = firstGrip(suit);
        out.push_back({s + " grip " + g.label, g.right});
    }
    return out;
}

// The world point of the body-frame point `b` (mm) through `pose`'s chest bone, the inverse of
// the map heldArmBustDepthMm documents.
Vec3<Length> worldOf(suit::SuitType suit, SkeletonPose const& pose, std::array<double, 3> b) {
    BoneFrame const& k = pose.bones[toUnderlying(Bone::k_chest)];
    FrameOffsetMm const j = suitSkeleton(suit).joint[toUnderlying(Bone::k_chest)];
    Length const r = b[0] * mm - MilliMeterF64{j.right};
    Length const f = b[1] * mm - MilliMeterF64{j.forward};
    Length const u = b[2] * mm - MilliMeterF64{j.up};
    return k.origin + k.right * r + k.forward * f + k.up * u;
}

// The foot of `p` on the line from `s` through `w`.
Vec3<Length> footOn(Vec3<Length> const& s, Vec3<Length> const& w, Vec3<Length> const& p) {
    Vec3<Length> const a = w - s;
    return s + a * (dot(p - s, a) / dot(a, a));
}

double depth(suit::SuitType suit, HumanArmPose const& arm, SkeletonPose const& pose) {
    return heldArmBustDepthMm(suit, arm, pose);
}

// ---- swivelledElbow ----

TEST(SwivelledElbowTest, ShoulderAndWristAreBitEqual) {
    for (NamedArm const& n : testArms()) {
        for (double const deg : {-30.0, -10.0, 10.0, 45.0, 90.0}) {
            SCOPED_TRACE(n.name + " deg " + std::to_string(deg));
            HumanArmPose const out = swivelledElbow(n.arm, deg);
            expectVecEq(n.arm.shoulder, out.shoulder);
            expectVecEq(n.arm.wrist, out.wrist);
        }
    }
}

TEST(SwivelledElbowTest, KeepsTheUpperArmAndForearmLengths) {
    for (NamedArm const& n : testArms()) {
        for (double const deg : {-30.0, -10.0, 10.0, 45.0, 90.0}) {
            SCOPED_TRACE(n.name + " deg " + std::to_string(deg));
            HumanArmPose const out = swivelledElbow(n.arm, deg);
            EXPECT_QUANTITY_NEAR(magnitude(n.arm.elbow - n.arm.shoulder),
                                 magnitude(out.elbow - out.shoulder), k_tol);
            EXPECT_QUANTITY_NEAR(magnitude(n.arm.wrist - n.arm.elbow),
                                 magnitude(out.wrist - out.elbow), k_tol);
        }
    }
}

TEST(SwivelledElbowTest, ZeroDegreesReturnsTheArmUnchanged) {
    for (NamedArm const& n : testArms()) {
        SCOPED_TRACE(n.name);
        expectSameArm(n.arm, swivelledElbow(n.arm, 0.0));
    }
}

TEST(SwivelledElbowTest, CopiesEveryOtherMember) {
    for (NamedArm const& n : testArms()) {
        SCOPED_TRACE(n.name);
        HumanArmPose const out = swivelledElbow(n.arm, 20.0);
        HumanArmPose expected = n.arm;
        expected.elbow = out.elbow;
        expectSameArm(expected, out);
    }
}

TEST(SwivelledElbowTest, ThetaThenMinusThetaReturnsTheElbow) {
    for (NamedArm const& n : testArms()) {
        for (double const deg : {-30.0, -10.0, 10.0, 45.0}) {
            SCOPED_TRACE(n.name + " deg " + std::to_string(deg));
            HumanArmPose const back = swivelledElbow(swivelledElbow(n.arm, deg), -deg);
            expectVecNear(n.arm.elbow, back.elbow, k_tol);
        }
    }
}

TEST(SwivelledElbowTest, NinetyDegreesTurnsRightHandedAboutShoulderToWrist) {
    for (NamedArm const& n : testArms()) {
        SCOPED_TRACE(n.name);
        Vec3<Length> const c = footOn(n.arm.shoulder, n.arm.wrist, n.arm.elbow);
        HumanArmPose const out = swivelledElbow(n.arm, 90.0);
        Vec3<Length> const turned = out.elbow - c;
        auto const expected = cross(n.arm.wrist - n.arm.shoulder, n.arm.elbow - c);
        auto const cosine = dot(turned, expected) / (magnitude(turned) * magnitude(expected));
        EXPECT_GE(cosine.numerical_value_in(mp_units::one), 1.0 - 1e-9);
    }
}

TEST(SwivelledElbowTest, AnElbowOnTheShoulderToWristAxisComesBackUnchanged) {
    for (NamedArm const& n : testArms()) {
        SCOPED_TRACE(n.name);
        HumanArmPose straight = n.arm;
        straight.elbow = n.arm.shoulder + (n.arm.wrist - n.arm.shoulder) * 0.4;
        for (double const deg : {-30.0, 10.0, 90.0}) {
            expectSameArm(straight, swivelledElbow(straight, deg));
        }
    }
}

TEST(SwivelledElbowTest, TranslatingTheArmTranslatesTheResult) {
    std::array<Vec3<Length>, 3> const offsets = {
        Vec3<Length>{1200.0 * mm, -700.0 * mm, 300.0 * mm},
        Vec3<Length>{-50'000.0 * mm, 20'000.0 * mm, 7.5 * mm},
        Vec3<Length>{0.25 * mm, 0.0 * mm, -900.0 * mm}};
    for (NamedArm const& n : testArms()) {
        for (Vec3<Length> const& off : offsets) {
            for (double const deg : {-30.0, 10.0, 45.0}) {
                SCOPED_TRACE(n.name + " deg " + std::to_string(deg));
                HumanArmPose moved = n.arm;
                moved.shoulder = moved.shoulder + off;
                moved.elbow = moved.elbow + off;
                moved.wrist = moved.wrist + off;
                expectVecNear(swivelledElbow(n.arm, deg).elbow + off,
                              swivelledElbow(moved, deg).elbow, k_tol);
            }
        }
    }
}

// ---- bustClearSwivelDeg ----

TEST(BustClearSwivelDegTest, ClearArmsReturnExactlyZero) {
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose const torso = standingTorso(suit);
        std::vector<NamedArm> arms = {
            {"ready left", detail::readyArmPose(torso, BodySide::k_left)},
            {"ready right", detail::readyArmPose(torso, BodySide::k_right)}};
        for (NamedArm const& n : arms) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + n.name);
            ASSERT_LE(depth(suit, n.arm, torso), k_held_bust_overlap_mm);
            EXPECT_EQ(bustClearSwivelDeg(suit, n.arm, torso), 0.0);
        }
    }
    for (Grip const& g : standingGrips(suit::SuitType::k_heavy)) {
        SCOPED_TRACE("heavy " + g.label);
        ASSERT_LE(depth(suit::SuitType::k_heavy, g.right, g.torso), k_held_bust_overlap_mm);
        EXPECT_EQ(bustClearSwivelDeg(suit::SuitType::k_heavy, g.right, g.torso), 0.0);
    }
}

// A light or medium standing grip arm swivelled by +theta0, kept when deeper than the allowance.
struct DeepArm {
    suit::SuitType suit;
    SkeletonPose torso;
    HumanArmPose arm;
    std::string name;
};

std::vector<DeepArm> deepArms() {
    std::vector<DeepArm> out;
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        for (Grip const& g : standingGrips(suit)) {
            for (int theta0 = 5; theta0 <= 40; theta0 += 5) {
                HumanArmPose const arm = swivelledElbow(g.right, theta0);
                if (depth(suit, arm, g.torso) <= k_held_bust_overlap_mm) continue;
                out.push_back({suit, g.torso, arm,
                               std::string(suit::name(suit)) + " " + g.label + " +" +
                                   std::to_string(theta0)});
            }
        }
    }
    return out;
}

TEST(BustClearSwivelDegTest, DeepArmsGetTheSmallestClearingAngle) {
    std::vector<DeepArm> const arms = deepArms();
    ASSERT_FALSE(arms.empty()) << "no light or medium grip swivelled outward lies deep";
    for (DeepArm const& d : arms) {
        SCOPED_TRACE(d.name);
        double const t = bustClearSwivelDeg(d.suit, d.arm, d.torso);
        if (t == k_bust_swivel_max_deg) {
            // Unclearable within the limit: the limit itself is still deeper.
            EXPECT_GT(depth(d.suit, swivelledElbow(d.arm, k_bust_swivel_max_deg), d.torso),
                      k_held_bust_overlap_mm);
            continue;
        }
        EXPECT_GT(t, k_bust_swivel_max_deg);
        EXPECT_LT(t, 0.0);
        EXPECT_LE(depth(d.suit, swivelledElbow(d.arm, t), d.torso), k_held_bust_overlap_mm);
        if (t > k_bust_swivel_max_deg + 1e-3) {
            EXPECT_GT(depth(d.suit, swivelledElbow(d.arm, t + 1e-3), d.torso),
                      k_held_bust_overlap_mm - 1e-6);
        }
    }
}

TEST(BustClearSwivelDegTest, AnArmDeepAtEveryAngleReturnsTheLimit) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        SkeletonPose const torso = standingTorso(suit);
        std::array<double, 3> c = bustForm(suit).center;
        HumanArmPose arm = detail::readyArmPose(torso, BodySide::k_right);
        arm.elbow = worldOf(suit, torso, c);
        c[1] -= 60.0;
        arm.shoulder = worldOf(suit, torso, c);
        c[1] += 120.0;
        arm.wrist = worldOf(suit, torso, c);
        ASSERT_GT(depth(suit, swivelledElbow(arm, k_bust_swivel_max_deg), torso),
                  k_held_bust_overlap_mm);
        EXPECT_EQ(bustClearSwivelDeg(suit, arm, torso), k_bust_swivel_max_deg);
    }
}

TEST(BustClearSwivelDegTest, TheAllowanceSeparatesZeroFromATurn) {
    std::vector<DeepArm> const arms = deepArms();
    ASSERT_FALSE(arms.empty());
    int crossings = 0;
    for (DeepArm const& d : arms) {
        // Walk the elbow back in small steps until the depth crosses the allowance.
        std::optional<HumanArmPose> deep;
        std::optional<HumanArmPose> clear;
        HumanArmPose prev = d.arm;
        for (double deg = -0.25; deg >= -60.0; deg -= 0.25) {
            HumanArmPose const next = swivelledElbow(d.arm, deg);
            if (depth(d.suit, prev, d.torso) > k_held_bust_overlap_mm &&
                depth(d.suit, next, d.torso) <= k_held_bust_overlap_mm) {
                deep = prev;
                clear = next;
                break;
            }
            prev = next;
        }
        if (!deep) continue;
        ++crossings;
        SCOPED_TRACE(d.name);
        EXPECT_NE(bustClearSwivelDeg(d.suit, *deep, d.torso), 0.0);
        EXPECT_EQ(bustClearSwivelDeg(d.suit, *clear, d.torso), 0.0);
    }
    EXPECT_GT(crossings, 0);
}

// ---- heldArmBustDepthMm ----

TEST(HeldArmBustDepthTranslationTest, TranslatingPoseAndArmKeepsTheDepth) {
    Vec3<Length> const off{1200.0 * mm, -700.0 * mm, 300.0 * mm};
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        SkeletonPose const torso = standingTorso(suit);
        BoneFrame const& k = torso.bones[toUnderlying(Bone::k_chest)];
        HumanArmPose const ready = detail::readyArmPose(torso, BodySide::k_right);
        // Segments of exactly 300 mm and 250 mm along the chest's axes, toward and across the
        // breasts.
        HumanArmPose arm = ready;
        arm.elbow = arm.shoulder + k.forward * (300.0 * mm);
        arm.wrist = arm.elbow - k.right * (250.0 * mm);
        HumanArmPose through = ready;
        through.elbow = worldOf(suit, torso, bustForm(suit).center);
        through.shoulder = through.elbow - k.forward * (200.0 * mm);
        through.wrist = through.elbow + k.right * (150.0 * mm);
        for (HumanArmPose const& a : {arm, through}) {
            SkeletonPose moved_pose = torso;
            for (BoneFrame& b : moved_pose.bones) b.origin = b.origin + off;
            HumanArmPose moved = a;
            moved.shoulder = moved.shoulder + off;
            moved.elbow = moved.elbow + off;
            moved.wrist = moved.wrist + off;
            EXPECT_NEAR(depth(suit, a, torso), depth(suit, moved, moved_pose), 1e-6);
        }
    }
}

// An arm along the chest's up axis whose upper arm (`upper` true) or forearm crosses the right
// breast's centre 160 mm (a multiple of 5) past the segment's start, so its deepest sample is an
// interior one; `extra` lengthens that segment past the suit's female rest length.
HumanArmPose verticalArmThroughBust(suit::SuitType suit, SkeletonPose const& torso, bool upper,
                                    Length extra) {
    BoneFrame const& k = torso.bones[toUnderlying(Bone::k_chest)];
    BodyProportions const& p = genderProportions(suit, Gender::k_female);
    Length const upper_len = MilliMeterF64{p.upper_arm_length} + (upper ? extra : Length{0.0 * mm});
    Length const fore_len = MilliMeterF64{p.forearm_length} + (upper ? Length{0.0 * mm} : extra);
    Vec3<Length> const c = worldOf(suit, torso, bustForm(suit).center);
    HumanArmPose arm = detail::readyArmPose(torso, BodySide::k_right);
    Vec3<Length> const start = c - k.up * (160.0 * mm);
    if (upper) {
        arm.shoulder = start;
        arm.elbow = start + k.up * upper_len;
        arm.wrist = arm.elbow + k.up * fore_len;
    } else {
        arm.elbow = start;
        arm.shoulder = start - k.up * upper_len;
        arm.wrist = start + k.up * fore_len;
    }
    return arm;
}

TEST(HeldArmBustDepthStepTest, AHairAboveAMultipleOfFiveMmKeepsTheSampleCount) {
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose const torso = standingTorso(suit);
        for (bool const upper : {true, false}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + (upper ? " upper arm" : " forearm"));
            BodyProportions const& p = genderProportions(suit, Gender::k_female);
            ASSERT_EQ((upper ? p.upper_arm_length : p.forearm_length)
                              .numerical_value_in(mp_units::si::milli<mp_units::si::metre>) %
                          5,
                      0);
            HumanArmPose const arm = verticalArmThroughBust(suit, torso, upper, 0.0 * mm);
            double const d = depth(suit, arm, torso);
            // The maximum lies inside the crossed segment: it exceeds what any segment end, with
            // the largest radius of the arm, could contribute.
            double const r_max = static_cast<double>(
                std::max({p.upper_arm_radius.start, p.forearm_radius.start, p.elbow_joint_radius})
                    .numerical_value_in(mp_units::si::milli<mp_units::si::metre>));
            BoneFrame const& k = torso.bones[toUnderlying(Bone::k_chest)];
            for (Vec3<Length> const& w : {arm.shoulder, arm.elbow, arm.wrist}) {
                Vec3<Length> const rel = w - worldOf(suit, torso, {0.0, 0.0, 0.0});
                double const outside =
                    eggFormOutsideMm(bustForm(suit), dot(rel, k.right).numerical_value_in(mm),
                                     dot(rel, k.forward).numerical_value_in(mm),
                                     dot(rel, k.up).numerical_value_in(mm));
                ASSERT_LT(r_max - outside, d);
            }
            ASSERT_GT(d, 0.0);
            HumanArmPose const longer = verticalArmThroughBust(suit, torso, upper, 1e-7 * mm);
            EXPECT_NEAR(depth(suit, longer, torso), d, 1e-4);
        }
    }
}

}  // namespace
}  // namespace unbound
