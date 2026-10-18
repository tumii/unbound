// rail_arm.hpp: railSlideLimit and the two-segment
// weapon arm (railArmSolve with railArmPose's root, lengths and hold hint: reach interval,
// preferred slide, soft reach band, the hold's elbow hint, segment lengths, determinism;
// railArmPose holding the grip), from the header's Doxygen.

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
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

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
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.live.body.position = Vec3Point<ExactLength>{1300 * mm, -450 * mm, 200 * mm};
    return state;
}

Vec3<double> const k_aim{1.0, 0.0, 0.0};

double reachMm(PlayerState const& state) {
    std::array<Length, 2> const l = detail::weaponArmSegmentLengths(state.spawn.suit_type);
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

// The weapon arm on `side` of `state` clamping `rail` of `box` at the preferred slide `preferred`:
// railArmSolve with railArmPose's root, segment lengths and hold hint.
RailArmPose solveAt(PlayerState const& state, double side, WeaponBoxPose const& box,
                    WeaponPart const& rail, Length preferred) {
    BoneFrame const chest =
        torsoSkeletonPose(state, k_aim, BodyMotion{}).bones[toUnderlying(Bone::k_chest)];
    std::array<Length, 2> const l = detail::weaponArmSegmentLengths(state.spawn.suit_type);
    Vec3<Length> const root = weaponArmRoot(state, k_aim, side);
    return railArmSolve(root, l[0], l[1], railArmHoldHint(state, k_aim, side, root, chest), box,
                        rail, preferred);
}

// An offset from the root orthogonal to the box's forward (world x), so `|a(g) - R|^2 = d^2 + g^2`.
Vec3<Length> sideways(double d_mm) { return Vec3<Length>{0.0 * mm, 0.0 * mm, -d_mm * mm}; }

// ISSUE 26-10-04-00 Rail arm: gun path, no-snap, test nits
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
    std::array<Length, 2> const l = detail::weaponArmSegmentLengths(state.spawn.suit_type);
    for (double const d : {0.3, 0.9, 2.0}) {
        Probe const p = firstArmGun();
        WeaponBoxPose const box = boxWithAnchorAt(state, p.rail, sideways(d * reachMm(state)));
        RailArmPose const pose = solveAt(state, 1.0, box, p.rail, 0.0 * mm);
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
        RailArmPose const pose = solveAt(state, 1.0, box, p.rail, preferred);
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
            RailArmPose const pose = solveAt(state, 1.0, box, rail, far * mm);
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
        RailArmPose const pose = solveAt(state, 1.0, box, p.rail, 40.0 * mm);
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
    RailArmPose const a = solveAt(state, 1.0, inside, p.rail, 0.0 * mm);
    RailArmPose const b = solveAt(state, 1.0, outside, p.rail, 0.0 * mm);
    EXPECT_TRUE(a.reached);
    EXPECT_FALSE(b.reached);
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_LT(lengthMm(magnitude(a.chain.joint[i] - b.chain.joint[i])), 1e-2) << i;
    }
}

// The elbow lies on the hold hint's side of the chord; the hint does not roll with the gun.
TEST(RailArmPoseTest, TheElbowBendsTowardTheHoldHintAndIgnoresTheGunsRoll) {
    PlayerState const state = mediumState();
    BoneFrame const chest =
        torsoSkeletonPose(state, k_aim, BodyMotion{}).bones[toUnderlying(Bone::k_chest)];
    Probe const p = firstArmGun();
    Vec3<Length> const root = weaponArmRoot(state, k_aim, 1.0);
    Vec3<double> const h = railArmHoldHint(state, k_aim, 1.0, root, chest);
    WeaponBoxPose const box = boxWithAnchorAt(state, p.rail, sideways(0.6 * reachMm(state)));
    RailArmPose const pose = solveAt(state, 1.0, box, p.rail, 0.0 * mm);
    Vec3<double> const chord = normalized(pose.chain.joint[2] - root);
    Vec3<double> const n = h - chord * dot(h, chord);
    EXPECT_GE(lengthMm(dot(pose.chain.joint[1] - root, n)), 0.0);

    WeaponBoxPose rolled = box;
    rolled.right = -box.right;
    Vec3<Length> const anchor = railClawAnchor(box, p.rail, pose.slide);
    rolled.up = -box.up;
    rolled.center = box.center + (anchor - railClawAnchor(rolled, p.rail, pose.slide));
    RailArmPose const again = solveAt(state, 1.0, rolled, p.rail, 0.0 * mm);
    ASSERT_LT(lengthMm(magnitude(railClawAnchor(rolled, p.rail, pose.slide) - anchor)), 1e-9);
    EXPECT_LT(lengthMm(magnitude(again.chain.joint[1] - pose.chain.joint[1])), 1e-6);
}

TEST(RailArmPoseTest, IsDeterministic) {
    PlayerState const state = mediumState();
    Probe const p = firstArmGun();
    for (double const d : {0.4, 1.2}) {
        WeaponBoxPose const box = boxWithAnchorAt(state, p.rail, sideways(d * reachMm(state)));
        RailArmPose const a = solveAt(state, 1.0, box, p.rail, 12.5 * mm);
        RailArmPose const b = solveAt(state, 1.0, box, p.rail, 12.5 * mm);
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
    state.spawn.suit_type = suit::SuitType::k_heavy;
    state.live.body.position = Vec3Point<ExactLength>{-200 * mm, 900 * mm, 50 * mm};
    return state;
}

// On side -1 the reach interval, the soft band and the chain shape hold as on side +1, for every
// gun the large carrier rides.
TEST(RailArmPoseLeftTest, ReachAndSoftBandHoldOnTheLargeArm) {
    PlayerState const state = heavyState();
    double const r = reachMm(state);
    double const c = (1.0 - k_rail_arm_soft_reach_band) * r;
    std::array<Length, 2> const l = detail::weaponArmSegmentLengths(state.spawn.suit_type);
    Vec3<Length> const root = weaponArmRoot(state, k_aim, -1.0);
    auto const guns = railGuns(Category::k_large);
    ASSERT_FALSE(guns.empty());
    for (auto const& [w, rail] : guns) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const near = boxWithAnchorAt(state, rail, sideways(0.5 * r), -1.0);
        RailArmPose const in = solveAt(state, -1.0, near, rail, railSlideLimit(rail));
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
        RailArmPose const out = solveAt(state, -1.0, far, rail, 0.0 * mm);
        EXPECT_FALSE(out.reached);
        double const gap =
            lengthMm(magnitude(out.chain.joint[2] - railClawAnchor(far, rail, out.slide)));
        EXPECT_GT(gap, 0.0);
        EXPECT_LE(gap, (r - c) / std::numbers::e + 1e-6);
    }
}

// On side -1 the elbow lies on the large hold's hint's side of the chord.
TEST(RailArmPoseLeftTest, TheElbowBendsTowardTheLargeHoldsHint) {
    PlayerState const state = heavyState();
    BoneFrame const chest =
        torsoSkeletonPose(state, k_aim, BodyMotion{}).bones[toUnderlying(Bone::k_chest)];
    Vec3<Length> const root = weaponArmRoot(state, k_aim, -1.0);
    Vec3<double> const h = railArmHoldHint(state, k_aim, -1.0, root, chest);
    for (auto const& [w, rail] : railGuns(Category::k_large)) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const box =
            boxWithAnchorAt(state, rail, sideways(0.6 * reachMm(state)), -1.0);
        RailArmPose const pose = solveAt(state, -1.0, box, rail, 0.0 * mm);
        Vec3<double> const chord = normalized(pose.chain.joint[2] - root);
        Vec3<double> const n = h - chord * dot(h, chord);
        EXPECT_GE(lengthMm(dot(pose.chain.joint[1] - root, n)), 0.0);
    }
}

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
        RailArmPose const high = solveAt(state, 1.0, box, rail, 5000.0 * mm);
        RailArmPose const low = solveAt(state, 1.0, box, rail, -5000.0 * mm);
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
            EXPECT_QUANTITY_EQ(solveAt(state, 1.0, box, rail, limit * sign).slide, limit * sign);
            EXPECT_QUANTITY_EQ(
                solveAt(state, 1.0, box, rail, (lengthMm(limit) + 500.0) * sign * mm).slide,
                limit * sign);
        }
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

// --- railReachInterval, railReachSlide ---

// The arm root of the pure reach tests: the origin.
Vec3<Length> const k_origin{};

// An axis-aligned box (forward world x) whose claw anchor at slide 0 lies at `anchor0`.
WeaponBoxPose boxAnchoredAt(WeaponPart const& rail, Vec3<Length> const& anchor0) {
    WeaponBoxPose box{Vec3<Length>{}, Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, -1.0, 0.0},
                      Vec3<double>{0.0, 0.0, 1.0}, Vec3<Length>{50 * mm, 50 * mm, 300 * mm}};
    box.center = anchor0 - railClawAnchor(box, rail, 0.0 * mm);
    return box;
}

Probe railgun() {
    return {weapon::WeaponType::k_railgun,
            *weaponRail(weapon::WeaponType::k_railgun, Category::k_arm)};
}

double anchorDistanceMm(WeaponBoxPose const& box, WeaponPart const& rail, double g_mm) {
    return lengthMm(magnitude(railClawAnchor(box, rail, g_mm * mm) - k_origin));
}

// Every slide in the interval is within comfort; just outside it, the slide is beyond comfort or
// past a rail limit.
TEST(RailReachIntervalTest, InsideIsWithinComfortAndJustOutsideIsBeyondItOrPastALimit) {
    Probe const p = railgun();
    double const limit = lengthMm(railSlideLimit(p.rail));
    double const comfort = 380.0;
    for (Vec3<Length> const& anchor0 :
         {Vec3<Length>{0 * mm, 0 * mm, -200 * mm}, Vec3<Length>{150 * mm, 50 * mm, -250 * mm},
          Vec3<Length>{-300 * mm, 0 * mm, -100 * mm}, Vec3<Length>{0 * mm, 0 * mm, -20 * mm}}) {
        WeaponBoxPose const box = boxAnchoredAt(p.rail, anchor0);
        std::optional<RailReach> const reach =
            railReachInterval(k_origin, comfort * mm, box, p.rail);
        ASSERT_TRUE(reach.has_value());
        double const low = lengthMm(reach->low);
        double const high = lengthMm(reach->high);
        EXPECT_LE(low, high);
        EXPECT_GE(low, -limit);
        EXPECT_LE(high, limit);
        for (int i = 0; i <= 10; ++i) {
            double const g = low + ((high - low) * i / 10.0);
            EXPECT_LE(anchorDistanceMm(box, p.rail, g), comfort + 1e-6) << g;
        }
        double const eps = 1e-3;
        EXPECT_TRUE(low <= -limit + 1e-9 || anchorDistanceMm(box, p.rail, low - eps) > comfort);
        EXPECT_TRUE(high >= limit - 1e-9 || anchorDistanceMm(box, p.rail, high + eps) > comfort);
    }
}

TEST(RailReachIntervalTest, IsEmptyWhenTheRailIsOutOfReach) {
    Probe const p = railgun();
    WeaponBoxPose const box = boxAnchoredAt(p.rail, Vec3<Length>{0 * mm, 0 * mm, -500 * mm});
    EXPECT_FALSE(railReachInterval(k_origin, 400.0 * mm, box, p.rail).has_value());
    // In line with the rail but past its end by more than the comfort.
    double const limit = lengthMm(railSlideLimit(p.rail));
    WeaponBoxPose const beyond =
        boxAnchoredAt(p.rail, Vec3<Length>{(-limit - 500.0) * mm, 0 * mm, 0 * mm});
    EXPECT_FALSE(railReachInterval(k_origin, 400.0 * mm, beyond, p.rail).has_value());
}

TEST(RailReachIntervalTest, IsASinglePointWhenTheRailLineIsTangent) {
    Probe const p = railgun();
    WeaponBoxPose const box = boxAnchoredAt(p.rail, Vec3<Length>{0 * mm, 0 * mm, -300 * mm});
    Length const comfort = magnitude(railClawAnchor(box, p.rail, 0.0 * mm) - k_origin);
    std::optional<RailReach> const reach = railReachInterval(k_origin, comfort, box, p.rail);
    ASSERT_TRUE(reach.has_value());
    EXPECT_QUANTITY_NEAR(reach->low, reach->high, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(reach->low, 0.0 * mm, 1e-6 * mm);
}

TEST(RailReachIntervalTest, IsCutToTheRailsSlideLimits) {
    Probe const p = railgun();
    Length const limit = railSlideLimit(p.rail);
    WeaponBoxPose const box = boxAnchoredAt(p.rail, Vec3<Length>{0 * mm, 0 * mm, -10 * mm});
    std::optional<RailReach> const reach = railReachInterval(k_origin, limit * 4.0, box, p.rail);
    ASSERT_TRUE(reach.has_value());
    EXPECT_QUANTITY_EQ(reach->low, -limit);
    EXPECT_QUANTITY_EQ(reach->high, limit);
}

TEST(RailReachSlideTest, IsTheIntervalsMidpointWhenItIsNonEmpty) {
    Probe const p = railgun();
    for (Vec3<Length> const& anchor0 :
         {Vec3<Length>{100 * mm, 0 * mm, -200 * mm}, Vec3<Length>{-250 * mm, 30 * mm, -150 * mm}}) {
        WeaponBoxPose const box = boxAnchoredAt(p.rail, anchor0);
        std::optional<RailReach> const reach = railReachInterval(k_origin, 380.0 * mm, box, p.rail);
        ASSERT_TRUE(reach.has_value());
        EXPECT_QUANTITY_NEAR(railReachSlide(k_origin, 380.0 * mm, box, p.rail),
                             (reach->low + reach->high) * 0.5, 1e-9 * mm);
    }
}

// Empty: the slide in [-L, L] whose anchor is nearest the root.
TEST(RailReachSlideTest, IsTheNearestSlideWhenTheIntervalIsEmpty) {
    Probe const p = railgun();
    double const limit = lengthMm(railSlideLimit(p.rail));
    // Nearest point inside the rail: the root's projection.
    WeaponBoxPose const side = boxAnchoredAt(p.rail, Vec3<Length>{-120 * mm, 0 * mm, -900 * mm});
    EXPECT_QUANTITY_NEAR(railReachSlide(k_origin, 380.0 * mm, side, p.rail), 120.0 * mm, 1e-9 * mm);
    // Nearest point past the rail's end: the limit.
    WeaponBoxPose const end =
        boxAnchoredAt(p.rail, Vec3<Length>{(limit + 2000.0) * mm, 0 * mm, -900 * mm});
    EXPECT_QUANTITY_NEAR(railReachSlide(k_origin, 380.0 * mm, end, p.rail), -limit * mm, 1e-9 * mm);
    for (double const g : {-limit, -limit / 2.0, 0.0, limit / 2.0, limit}) {
        double const best = anchorDistanceMm(
            side, p.rail, lengthMm(railReachSlide(k_origin, 380.0 * mm, side, p.rail)));
        EXPECT_LE(best, anchorDistanceMm(side, p.rail, g) + 1e-9);
    }
}

// Sampled continuity: a box moved in small steps while the interval stays non-empty moves the
// slide in small steps.
TEST(RailReachSlideTest, IsContinuousForABoxMovedContinuouslyWhileReached) {
    Probe const p = railgun();
    double const comfort = 380.0;
    double previous = 0.0;
    bool first = true;
    for (int i = 0; i <= 2000; ++i) {
        double const t = i / 2000.0;
        Vec3<Length> const anchor0{(-200.0 + 400.0 * t) * mm, (60.0 * std::sin(6.0 * t)) * mm,
                                   (-150.0 - 150.0 * t) * mm};
        WeaponBoxPose box = boxAnchoredAt(p.rail, anchor0);
        // Turn the box a little about its own anchor as it moves.
        double const a = 0.3 * t;
        box.forward = Vec3<double>{std::cos(a), std::sin(a), 0.0};
        box.right = Vec3<double>{std::sin(a), -std::cos(a), 0.0};
        box.center = box.center + (anchor0 - railClawAnchor(box, p.rail, 0.0 * mm));
        ASSERT_TRUE(railReachInterval(k_origin, comfort * mm, box, p.rail).has_value()) << t;
        double const g = lengthMm(railReachSlide(k_origin, comfort * mm, box, p.rail));
        if (!first) EXPECT_LT(std::abs(g - previous), 5.0) << t;
        previous = g;
        first = false;
    }
}

// --- railArmFireHint ---

TEST(RailArmFireHintTest, IsUnitAndItsPolesAreTheChestsUpForwardAndTheArmsSide) {
    PlayerState state = mediumState();
    state.live.look.view_yaw = yawToQuantum(0.7);
    BoneFrame const chest =
        torsoSkeletonPose(state, normalized(Vec3<double>{0.3, 0.8, 0.2}), BodyMotion{})
            .bones[toUnderlying(Bone::k_chest)];
    for (double const side : {1.0, -1.0}) {
        for (I32 const az : {0, 45, 90, -120}) {
            Vec3<double> const up = railArmFireHint(chest, ArmFireHint{0 * deg, az * deg}, side);
            EXPECT_LT(magnitude(up - chest.up), 1e-12) << side << " " << az;
        }
        Vec3<double> const fwd = railArmFireHint(chest, ArmFireHint{90 * deg, 0 * deg}, side);
        EXPECT_LT(magnitude(fwd - chest.forward), 1e-12) << side;
        Vec3<double> const out = railArmFireHint(chest, ArmFireHint{90 * deg, 90 * deg}, side);
        EXPECT_LT(magnitude(out - chest.right * side), 1e-12) << side;
        for (I32 const polar : {10, 45, 120, 180}) {
            for (I32 const az : {-150, -30, 0, 60, 170}) {
                Vec3<double> const h =
                    railArmFireHint(chest, ArmFireHint{polar * deg, az * deg}, side);
                EXPECT_NEAR(magnitude(h), 1.0, 1e-12);
                // Mirrored: side -1 negates the chest-right component only.
                Vec3<double> const m =
                    railArmFireHint(chest, ArmFireHint{polar * deg, az * deg}, -side);
                EXPECT_NEAR(dot(h, chest.right), -dot(m, chest.right), 1e-12);
                EXPECT_NEAR(dot(h, chest.forward), dot(m, chest.forward), 1e-12);
                EXPECT_NEAR(dot(h, chest.up), dot(m, chest.up), 1e-12);
            }
        }
    }
}

// --- railArmPose is railArmSolve of its documented arguments ---

TEST(RailArmPoseTest, IsRailArmSolveOfTheRootLengthsAndHoldHintAtTheGripSlide) {
    for (PlayerState const& state : {mediumState(), heavyState()}) {
        std::vector<double> const sides = state.spawn.suit_type == suit::SuitType::k_heavy
                                              ? std::vector<double>{1.0, -1.0}
                                              : std::vector<double>{1.0};
        for (double const side : sides) {
            Category const carrier = side > 0.0 ? Category::k_arm : Category::k_large;
            BoneFrame const chest =
                torsoSkeletonPose(state, k_aim, BodyMotion{}).bones[toUnderlying(Bone::k_chest)];
            std::array<Length, 2> const l = detail::weaponArmSegmentLengths(state.spawn.suit_type);
            Vec3<Length> const root = weaponArmRoot(state, k_aim, side);
            Vec3<double> const hint = railArmHoldHint(state, k_aim, side, root, chest);
            for (auto const& [w, rail] : railGuns(carrier)) {
                for (double const d : {0.4, 1.3}) {
                    WeaponBoxPose const box =
                        boxWithAnchorAt(state, rail, sideways(d * reachMm(state)), side);
                    RailArmPose const a = railArmPose(state, k_aim, side, box, rail);
                    RailArmPose const b = railArmSolve(root, l[0], l[1], hint, box, rail,
                                                       MilliMeterF64{railGripSlide(rail)});
                    EXPECT_EQ(a.reached, b.reached);
                    EXPECT_QUANTITY_NEAR(a.slide, b.slide, 1e-9 * mm);
                    for (std::size_t j = 0; j < 3; ++j) {
                        EXPECT_LT(lengthMm(magnitude(a.chain.joint[j] - b.chain.joint[j])), 1e-9)
                            << weapon::name(w) << " " << j;
                    }
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
