// rail_arm.hpp (PLAN-weapon-arm-rails): railSlideLimit, railRestSlide, railDrawnSlide and the
// two-segment weapon arm railArmPose (reach interval, preferred slide, soft reach band, body-fixed
// bend side, segment lengths, determinism), from the header's Doxygen.

#include "src/unbound/animation/rail_arm.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

double lengthMm(Length v) { return v.numerical_value_in(mm); }

// Every (type, rail) pair a robot carrier `carrier` rides.
std::vector<std::pair<weapon::WeaponType, WeaponPart>> railGuns(Category carrier) {
    std::vector<std::pair<weapon::WeaponType, WeaponPart>> out;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (std::optional<WeaponPart> const rail = weaponRail(w, carrier))
            out.emplace_back(w, *rail);
    }
    return out;
}

PlayerState mediumState() {
    PlayerState state;
    state.suit_type = suit::SuitType::k_medium;
    state.body.position = Vec3Point<ExactLength>{1300 * mm, -450 * mm, 200 * mm};
    return state;
}

Vec3<double> const k_aim{1.0, 0.0, 0.0};

double reachMm(PlayerState const& state) {
    std::array<Length, 2> const l = detail::weaponArmSegmentLengths(state.suit_type);
    return lengthMm(l[0] + l[1]);
}

// An axis-aligned box whose claw anchor at slide 0 lies `offset` from the arm root of `side`.
WeaponBoxPose boxWithAnchorAt(PlayerState const& state, WeaponPart const& rail,
                              Vec3<Length> const& offset, double side = 1.0) {
    WeaponBoxPose box{Vec3<Length>{}, Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, -1.0, 0.0},
                      Vec3<double>{0.0, 0.0, 1.0}, Vec3<Length>{50 * mm, 50 * mm, 300 * mm}};
    Vec3<Length> const anchor0 = railClawAnchor(box, rail, 0.0 * mm);
    Vec3<Length> const root = weaponArmRoot(state, k_aim, side);
    box.center = root + offset - anchor0;
    return box;
}

// An offset from the root orthogonal to the box's forward (world x), so `|a(g) - R|^2 = d^2 + g^2`.
Vec3<Length> sideways(double d_mm) { return Vec3<Length>{0.0 * mm, 0.0 * mm, -d_mm * mm}; }

TEST(RailSlideLimitTest, IsTheRailHalfLengthLessTheSaddleAndPositive) {
    RailClawGeometry const c = detail::railArmClaw();
    for (Category const carrier : {Category::k_arm, Category::k_large}) {
        auto const guns = railGuns(carrier);
        ASSERT_FALSE(guns.empty());
        for (auto const& [w, rail] : guns) {
            SCOPED_TRACE(std::string(weapon::name(w)));
            Length const limit = railSlideLimit(rail);
            EXPECT_QUANTITY_NEAR(
                limit, weaponFrameVec(rail.half_extents).z - MilliMeterF64{c.saddle_half.forward},
                1e-9 * mm);
            EXPECT_GE(lengthMm(limit), 0.0);
        }
    }
}

TEST(RailRestSlideTest, RearEndForTheRightSideFrontEndForTheLeft) {
    auto const guns = railGuns(Category::k_large);
    ASSERT_FALSE(guns.empty());
    for (auto const& [w, rail] : guns) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        EXPECT_QUANTITY_EQ(railRestSlide(rail, 1.0), -railSlideLimit(rail));
        EXPECT_QUANTITY_EQ(railRestSlide(rail, -1.0), railSlideLimit(rail));
    }
}

TEST(RailDrawnSlideTest, StaysOnTheRailAndReadsOnlyCentreAndForward) {
    PlayerState const state = mediumState();
    for (auto const& [w, rail] : railGuns(Category::k_arm)) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const box = boxWithAnchorAt(state, rail, sideways(100.0));
        Length const g = railDrawnSlide(state, k_aim, 1.0, box, rail);
        EXPECT_LE(lengthMm(abs(g)), lengthMm(railSlideLimit(rail)) + 1e-9);
        WeaponBoxPose other = box;
        other.half_extents = Vec3<Length>{1 * mm, 2 * mm, 3 * mm};
        other.right = -box.right;
        other.up = -box.up;
        EXPECT_QUANTITY_EQ(railDrawnSlide(state, k_aim, 1.0, other, rail), g);
    }
}

// Moving the gun along its own forward moves the rail point nearest the keyframe effector the
// other way along the rail, until the rail's end clamps it.
TEST(RailDrawnSlideTest, ShiftingTheGunAlongItsForwardShiftsTheSlideBack) {
    PlayerState const state = mediumState();
    for (auto const& [w, rail] : railGuns(Category::k_arm)) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const box = boxWithAnchorAt(state, rail, sideways(100.0));
        Length const g = railDrawnSlide(state, k_aim, 1.0, box, rail);
        Length const limit = railSlideLimit(rail);
        if (lengthMm(limit) < 2.0 || lengthMm(abs(g)) > lengthMm(limit) - 2.0) continue;
        WeaponBoxPose shifted = box;
        double const step = g > 0.0 * mm ? 1.0 : -1.0;
        shifted.center = box.center + box.forward * (step * mm);
        EXPECT_QUANTITY_NEAR(railDrawnSlide(state, k_aim, 1.0, shifted, rail), g - step * mm,
                             1e-6 * mm);
    }
}

struct Probe {
    weapon::WeaponType type;
    WeaponPart rail;
};

Probe firstArmGun() {
    auto const guns = railGuns(Category::k_arm);
    return {guns.front().first, guns.front().second};
}

TEST(RailArmPoseTest, ChainIsTwoSegmentsFromTheRootWithExactLengths) {
    PlayerState const state = mediumState();
    std::array<Length, 2> const l = detail::weaponArmSegmentLengths(state.suit_type);
    for (double const d : {0.3, 0.9, 2.0}) {
        Probe const p = firstArmGun();
        WeaponBoxPose const box = boxWithAnchorAt(state, p.rail, sideways(d * reachMm(state)));
        RailArmPose const pose = railArmPose(state, k_aim, 1.0, box, p.rail, 0.0 * mm);
        EXPECT_EQ(pose.chain.segment_count, 2u);
        EXPECT_LT(lengthMm(magnitude(pose.chain.joint[0] - weaponArmRoot(state, k_aim, 1.0))),
                  1e-9);
        EXPECT_NEAR(lengthMm(magnitude(pose.chain.joint[1] - pose.chain.joint[0])) / lengthMm(l[0]),
                    1.0, 1e-9);
        EXPECT_NEAR(lengthMm(magnitude(pose.chain.joint[2] - pose.chain.joint[1])) / lengthMm(l[1]),
                    1.0, 1e-9);
        for (std::size_t i = 3; i < pose.chain.joint.size(); ++i) {
            EXPECT_EQ(lengthMm(magnitude(pose.chain.joint[i])), 0.0) << i;
        }
    }
}

// Within reach, a preferred slide inside the reach interval is kept and the effector is on the
// claw anchor there.
TEST(RailArmPoseTest, InReachThePreferredSlideIsKeptAndTheClawsHoldTheAnchor) {
    PlayerState const state = mediumState();
    Probe const p = firstArmGun();
    WeaponBoxPose const box = boxWithAnchorAt(state, p.rail, sideways(0.5 * reachMm(state)));
    Length const limit = railSlideLimit(p.rail);
    for (double const share : {-0.5, 0.0, 0.5}) {
        Length const preferred = limit * share;
        RailArmPose const pose = railArmPose(state, k_aim, 1.0, box, p.rail, preferred);
        EXPECT_TRUE(pose.reached);
        EXPECT_QUANTITY_NEAR(pose.slide, preferred, 1e-9 * mm);
        EXPECT_LT(
            lengthMm(magnitude(pose.chain.joint[2] - railClawAnchor(box, p.rail, pose.slide))),
            1e-6);
    }
}

// A preferred slide outside the reach interval clamps to its nearer end: the anchor there sits
// on the comfortable reach sphere (or the rail's end), never beyond it.
TEST(RailArmPoseTest, APreferredSlideOutOfReachClampsToTheReachInterval) {
    PlayerState const state = mediumState();
    double const r = reachMm(state);
    double const c = (1.0 - k_rail_arm_soft_reach_band) * r;
    Vec3<Length> const root = weaponArmRoot(state, k_aim, 1.0);
    for (auto const& [w, rail] : railGuns(Category::k_arm)) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const box = boxWithAnchorAt(state, rail, sideways(0.9 * c));
        for (double const far : {-5000.0, 5000.0}) {
            RailArmPose const pose = railArmPose(state, k_aim, 1.0, box, rail, far * mm);
            ASSERT_TRUE(pose.reached);
            double const g = lengthMm(pose.slide);
            EXPECT_LE(std::abs(g), lengthMm(railSlideLimit(rail)) + 1e-9);
            EXPECT_EQ(g > 0.0, far > 0.0);
            double const d = lengthMm(magnitude(railClawAnchor(box, rail, pose.slide) - root));
            EXPECT_LE(d, c + 1e-6);
            bool const at_rail_end = std::abs(g) >= lengthMm(railSlideLimit(rail)) - 1e-9;
            if (!at_rail_end) EXPECT_NEAR(d, c, 1e-6);
            EXPECT_LT(
                lengthMm(magnitude(pose.chain.joint[2] - railClawAnchor(box, rail, pose.slide))),
                1e-6);
        }
    }
}

// Out of comfortable reach: not reached, the slide is the rail point nearest the root, and the
// effector sits short of the anchor on the root-to-anchor line, never at full stretch.
TEST(RailArmPoseTest, OutOfReachTheArmEasesOutOnTheLineToTheNearestAnchor) {
    PlayerState const state = mediumState();
    double const r = reachMm(state);
    double const c = (1.0 - k_rail_arm_soft_reach_band) * r;
    Vec3<Length> const root = weaponArmRoot(state, k_aim, 1.0);
    Probe const p = firstArmGun();
    double previous_short = -1.0;
    for (double const d : {c + 0.25 * (r - c), c + 0.75 * (r - c), r, 1.5 * r, 3.0 * r}) {
        SCOPED_TRACE(d);
        WeaponBoxPose const box = boxWithAnchorAt(state, p.rail, sideways(d));
        RailArmPose const pose = railArmPose(state, k_aim, 1.0, box, p.rail, 40.0 * mm);
        EXPECT_FALSE(pose.reached);
        EXPECT_NEAR(lengthMm(pose.slide), 0.0, 1e-6);
        Vec3<Length> const anchor = railClawAnchor(box, p.rail, pose.slide);
        Vec3<Length> const to_effector = pose.chain.joint[2] - root;
        Vec3<double> const line = normalized(anchor - root);
        EXPECT_LT(lengthMm(magnitude(to_effector - line * dot(to_effector, line))), 1e-6);
        double const reach = lengthMm(dot(to_effector, line));
        EXPECT_GT(reach, c);
        EXPECT_LT(reach, r + 1e-9);
        double const short_of = d - reach;
        EXPECT_GT(short_of, 0.0);
        if (d <= r) EXPECT_LE(short_of, (r - c) / std::numbers::e + 1e-6);
        EXPECT_GT(short_of, previous_short) << "the shortfall grows with the distance";
        previous_short = short_of;
    }
}

// The soft target meets the anchor at the comfortable reach: no snap across the band's edge.
TEST(RailArmPoseTest, TheEffectorIsContinuousAcrossTheComfortableReach) {
    PlayerState const state = mediumState();
    double const c = (1.0 - k_rail_arm_soft_reach_band) * reachMm(state);
    Probe const p = firstArmGun();
    WeaponBoxPose const inside = boxWithAnchorAt(state, p.rail, sideways(c - 1e-4));
    WeaponBoxPose const outside = boxWithAnchorAt(state, p.rail, sideways(c + 1e-4));
    RailArmPose const a = railArmPose(state, k_aim, 1.0, inside, p.rail, 0.0 * mm);
    RailArmPose const b = railArmPose(state, k_aim, 1.0, outside, p.rail, 0.0 * mm);
    EXPECT_TRUE(a.reached);
    EXPECT_FALSE(b.reached);
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_LT(lengthMm(magnitude(a.chain.joint[i] - b.chain.joint[i])), 1e-2) << i;
    }
}

// The elbow lies on the body-fixed hint's side of the chord; the hint tilts toward the arm's own
// side and does not roll with the gun.
TEST(RailArmPoseTest, TheElbowBendsTowardTheBodyFixedHintAndIgnoresTheGunsRoll) {
    PlayerState const state = mediumState();
    BoneFrame const chest =
        torsoSkeletonPose(state, k_aim, BodyMotion{}).bones[toUnderlying(Bone::k_chest)];
    double const beta = k_rail_arm_outward_deg * std::numbers::pi / 180.0;
    Vec3<double> const h = chest.up * -std::cos(beta) + chest.right * std::sin(beta);
    Probe const p = firstArmGun();
    Vec3<Length> const root = weaponArmRoot(state, k_aim, 1.0);
    WeaponBoxPose const box = boxWithAnchorAt(state, p.rail, sideways(0.6 * reachMm(state)));
    RailArmPose const pose = railArmPose(state, k_aim, 1.0, box, p.rail, 0.0 * mm);
    Vec3<double> const chord = normalized(pose.chain.joint[2] - root);
    Vec3<double> const n = h - chord * dot(h, chord);
    EXPECT_GE(lengthMm(dot(pose.chain.joint[1] - root, n)), 0.0);

    WeaponBoxPose rolled = box;
    rolled.right = -box.right;
    Vec3<Length> const anchor = railClawAnchor(box, p.rail, pose.slide);
    rolled.up = -box.up;
    rolled.center = box.center + (anchor - railClawAnchor(rolled, p.rail, pose.slide));
    RailArmPose const again = railArmPose(state, k_aim, 1.0, rolled, p.rail, 0.0 * mm);
    ASSERT_LT(lengthMm(magnitude(railClawAnchor(rolled, p.rail, pose.slide) - anchor)), 1e-9);
    EXPECT_LT(lengthMm(magnitude(again.chain.joint[1] - pose.chain.joint[1])), 1e-6);
}

TEST(RailArmPoseTest, IsDeterministic) {
    PlayerState const state = mediumState();
    Probe const p = firstArmGun();
    for (double const d : {0.4, 1.2}) {
        WeaponBoxPose const box = boxWithAnchorAt(state, p.rail, sideways(d * reachMm(state)));
        RailArmPose const a = railArmPose(state, k_aim, 1.0, box, p.rail, 12.5 * mm);
        RailArmPose const b = railArmPose(state, k_aim, 1.0, box, p.rail, 12.5 * mm);
        EXPECT_EQ(a.reached, b.reached);
        EXPECT_EQ(lengthMm(a.slide), lengthMm(b.slide));
        for (std::size_t i = 0; i < 3; ++i) {
            EXPECT_EQ(lengthMm(a.chain.joint[i].x), lengthMm(b.chain.joint[i].x));
            EXPECT_EQ(lengthMm(a.chain.joint[i].y), lengthMm(b.chain.joint[i].y));
            EXPECT_EQ(lengthMm(a.chain.joint[i].z), lengthMm(b.chain.joint[i].z));
        }
    }
}

// --- side -1: the heavy's large arm, mirrored ---

PlayerState heavyState() {
    PlayerState state;
    state.suit_type = suit::SuitType::k_heavy;
    state.body.position = Vec3Point<ExactLength>{-200 * mm, 900 * mm, 50 * mm};
    return state;
}

// On side -1 the reach interval, the soft band and the chain shape hold as on side +1, for every
// gun the large carrier rides.
TEST(RailArmPoseLeftTest, ReachAndSoftBandHoldOnTheLargeArm) {
    PlayerState const state = heavyState();
    double const r = reachMm(state);
    double const c = (1.0 - k_rail_arm_soft_reach_band) * r;
    std::array<Length, 2> const l = detail::weaponArmSegmentLengths(state.suit_type);
    Vec3<Length> const root = weaponArmRoot(state, k_aim, -1.0);
    auto const guns = railGuns(Category::k_large);
    ASSERT_FALSE(guns.empty());
    for (auto const& [w, rail] : guns) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const near = boxWithAnchorAt(state, rail, sideways(0.5 * r), -1.0);
        RailArmPose const in =
            railArmPose(state, k_aim, -1.0, near, rail, railRestSlide(rail, -1.0));
        EXPECT_TRUE(in.reached);
        EXPECT_EQ(in.chain.segment_count, 2u);
        EXPECT_LT(lengthMm(magnitude(in.chain.joint[0] - root)), 1e-9);
        EXPECT_NEAR(lengthMm(magnitude(in.chain.joint[1] - in.chain.joint[0])) / lengthMm(l[0]),
                    1.0, 1e-9);
        EXPECT_NEAR(lengthMm(magnitude(in.chain.joint[2] - in.chain.joint[1])) / lengthMm(l[1]),
                    1.0, 1e-9);
        EXPECT_LT(lengthMm(magnitude(in.chain.joint[2] - railClawAnchor(near, rail, in.slide))),
                  1e-6);

        WeaponBoxPose const far = boxWithAnchorAt(state, rail, sideways(0.5 * (c + r)), -1.0);
        RailArmPose const out = railArmPose(state, k_aim, -1.0, far, rail, 0.0 * mm);
        EXPECT_FALSE(out.reached);
        double const gap =
            lengthMm(magnitude(out.chain.joint[2] - railClawAnchor(far, rail, out.slide)));
        EXPECT_GT(gap, 0.0);
        EXPECT_LE(gap, (r - c) / std::numbers::e + 1e-6);
    }
}

// The hint mirrors: on side -1 it tilts toward the chest's left, and the elbow lies on its side
// of the chord.
TEST(RailArmPoseLeftTest, TheElbowBendsTowardTheMirroredHint) {
    PlayerState const state = heavyState();
    BoneFrame const chest =
        torsoSkeletonPose(state, k_aim, BodyMotion{}).bones[toUnderlying(Bone::k_chest)];
    double const beta = k_rail_arm_outward_deg * std::numbers::pi / 180.0;
    Vec3<double> const h = chest.up * -std::cos(beta) - chest.right * std::sin(beta);
    Vec3<Length> const root = weaponArmRoot(state, k_aim, -1.0);
    for (auto const& [w, rail] : railGuns(Category::k_large)) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const box =
            boxWithAnchorAt(state, rail, sideways(0.6 * reachMm(state)), -1.0);
        RailArmPose const pose = railArmPose(state, k_aim, -1.0, box, rail, 0.0 * mm);
        Vec3<double> const chord = normalized(pose.chain.joint[2] - root);
        Vec3<double> const n = h - chord * dot(h, chord);
        EXPECT_GE(lengthMm(dot(pose.chain.joint[1] - root, n)), 0.0);
    }
}

TEST(RailDrawnSlideTest, IsTheRailPointNearestTheUprightFireKeyframesEffector) {
    for (double const side : {1.0, -1.0}) {
        PlayerState const state = side > 0.0 ? mediumState() : heavyState();
        Category const carrier = side > 0.0 ? Category::k_arm : Category::k_large;
        BoneFrame const chest = restSkeletonPose(state, k_aim).bones[toUnderlying(Bone::k_chest)];
        Vec3<Length> const effector =
            armForward(weaponArmRoot(state, k_aim, side), chest,
                       armKeyframeDirections(ArmKeyframe::k_weapon_fire, state.suit_type, side),
                       detail::weaponArmSegmentLengths(state.suit_type), 2)[2];
        for (auto const& [w, rail] : railGuns(carrier)) {
            SCOPED_TRACE(std::string(weapon::name(w)) + " side " + std::to_string(side));
            WeaponBoxPose const held = boxWithAnchorAt(state, rail, sideways(150.0), side);
            Vec3<Length> const rail_center =
                held.center + held.forward * weaponFrameVec(rail.offset).z;
            Length const limit = railSlideLimit(rail);
            Length const expected =
                std::clamp(dot(effector - rail_center, held.forward), -limit, limit);
            EXPECT_QUANTITY_NEAR(railDrawnSlide(state, k_aim, side, held, rail), expected,
                                 1e-9 * mm);
        }
    }
}

TEST(RailDrawnSlideTest, AGunFarAlongItsForwardClampsToTheRailsEnds) {
    PlayerState const state = mediumState();
    for (auto const& [w, rail] : railGuns(Category::k_arm)) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose ahead = boxWithAnchorAt(state, rail, sideways(100.0));
        WeaponBoxPose behind = ahead;
        ahead.center = ahead.center + ahead.forward * (10'000.0 * mm);
        behind.center = behind.center - behind.forward * (10'000.0 * mm);
        EXPECT_QUANTITY_EQ(railDrawnSlide(state, k_aim, 1.0, ahead, rail), -railSlideLimit(rail));
        EXPECT_QUANTITY_EQ(railDrawnSlide(state, k_aim, 1.0, behind, rail), railSlideLimit(rail));
    }
}

// With the anchor line orthogonal to the root offset `d`, `I = [-w, w]` cut to `[-L, L]` with
// `w = sqrt(c^2 - d^2)`: a preferred slide past either end lands exactly on it.
TEST(RailArmPoseTest, APreferredSlidePastTheReachIntervalLandsOnItsEnds) {
    PlayerState const state = mediumState();
    double const c = (1.0 - k_rail_arm_soft_reach_band) * reachMm(state);
    int checked = 0;
    for (auto const& [w, rail] : railGuns(Category::k_arm)) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        double const limit = lengthMm(railSlideLimit(rail));
        if (limit <= 0.0 || limit >= c) continue;
        double const half = 0.5 * limit;
        WeaponBoxPose const box =
            boxWithAnchorAt(state, rail, sideways(std::sqrt((c * c) - (half * half))));
        RailArmPose const high = railArmPose(state, k_aim, 1.0, box, rail, 5000.0 * mm);
        RailArmPose const low = railArmPose(state, k_aim, 1.0, box, rail, -5000.0 * mm);
        EXPECT_TRUE(high.reached);
        EXPECT_TRUE(low.reached);
        EXPECT_NEAR(lengthMm(high.slide), half, 1e-6);
        EXPECT_NEAR(lengthMm(low.slide), -half, 1e-6);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

// When the whole rail is within comfortable reach, `I = [-L, L]`: the preferred `±L` is kept
// exactly and anything past it lands on `±L`.
TEST(RailArmPoseTest, AWhollyReachableRailClampsThePreferredSlideToItsEnds) {
    PlayerState const state = mediumState();
    double const c = (1.0 - k_rail_arm_soft_reach_band) * reachMm(state);
    int checked = 0;
    for (auto const& [w, rail] : railGuns(Category::k_arm)) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        Length const limit = railSlideLimit(rail);
        if (lengthMm(limit) >= 0.9 * c) continue;
        WeaponBoxPose const box = boxWithAnchorAt(state, rail, sideways(0.3 * c));
        for (double const sign : {1.0, -1.0}) {
            EXPECT_QUANTITY_EQ(railArmPose(state, k_aim, 1.0, box, rail, limit * sign).slide,
                               limit * sign);
            EXPECT_QUANTITY_EQ(
                railArmPose(state, k_aim, 1.0, box, rail, (lengthMm(limit) + 500.0) * sign * mm)
                    .slide,
                limit * sign);
        }
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

}  // namespace
}  // namespace unbound
