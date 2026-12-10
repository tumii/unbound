/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// animation/hand_pose.hpp (digitCurl, handPose, humanHandPoses) and the hand
// relations of human_arm_pose.hpp (palmCenter, gripPalmPoint, the k_grip hand under the gun, the
// wrist laser's beam against the seven boxes), weapon_motion.hpp's pistol magazine against the
// left hand, and a stepWorld smoke. Relations only; no hand dimension or curl angle as a literal.
#include "src/unbound/animation/hand_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr double k_half_pi = std::numbers::pi / 2.0;
inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;
inline constexpr MilliMeterF64 k_on_target = 0.01 * mm;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<HandGrip, 5> k_grips = {HandGrip::k_open, HandGrip::k_relaxed,
                                             HandGrip::k_fist, HandGrip::k_trigger,
                                             HandGrip::k_cradle};
constexpr std::array<BodySide, 2> k_sides = {BodySide::k_left, BodySide::k_right};
constexpr std::array<Digit, 3> k_digits = {Digit::k_thumb, Digit::k_index, Digit::k_mitt};

double mmOf(Length l) { return l.numerical_value_in(mm); }

void expectVecNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tolerance) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tolerance);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tolerance);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tolerance);
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tolerance) {
    EXPECT_NEAR(expected.x, actual.x, tolerance);
    EXPECT_NEAR(expected.y, actual.y, tolerance);
    EXPECT_NEAR(expected.z, actual.z, tolerance);
}

// --- frames and boxes ---

// Rodrigues rotation of `v` about the unit `axis` by `angle`.
Vec3<double> rotated(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

struct Motion {
    Vec3<double> axis;
    double angle;
    Vec3<Length> shift;
    Vec3<double> dir(Vec3<double> const& v) const { return rotated(v, axis, angle); }
    Vec3<Length> point(Vec3<Length> const& p) const {
        Vec3<double> const ex = dir({1.0, 0.0, 0.0});
        Vec3<double> const ey = dir({0.0, 1.0, 0.0});
        Vec3<double> const ez = dir({0.0, 0.0, 1.0});
        return ex * p.x + ey * p.y + ez * p.z + shift;
    }
};

Motion const k_motion{normalized(Vec3<double>{0.3, -0.5, 0.8}), 1.1,
                      Vec3<Length>{350.0 * mm, -1200.0 * mm, 740.0 * mm}};

// The identity hand frame: right +x, forward +y, up = cross(right, forward) = +z, at the origin.
BoneFrame identityFrame() {
    return BoneFrame{.origin = Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm},
                     .right = {1.0, 0.0, 0.0},
                     .forward = {0.0, 1.0, 0.0},
                     .up = {0.0, 0.0, 1.0}};
}

BoneFrame moved(BoneFrame const& f, Motion const& m) {
    return BoneFrame{.origin = m.point(f.origin),
                     .right = m.dir(f.right),
                     .forward = m.dir(f.forward),
                     .up = m.dir(f.up)};
}

std::vector<BoneFrame> frames() { return {identityFrame(), moved(identityFrame(), k_motion)}; }

std::array<Vec3<Length>, 8> corners(WeaponBoxPose const& b) {
    std::array<Vec3<Length>, 8> out{};
    std::size_t i = 0;
    for (double const sx : {-1.0, 1.0}) {
        for (double const sy : {-1.0, 1.0}) {
            for (double const sz : {-1.0, 1.0}) {
                out[i++] = b.center + b.right * (b.half_extents.x * sx) +
                           b.up * (b.half_extents.y * sy) + b.forward * (b.half_extents.z * sz);
            }
        }
    }
    return out;
}

void expectOrthonormalRightHanded(WeaponBoxPose const& b) {
    EXPECT_NEAR(dot(b.forward, b.forward), 1.0, 1e-12);
    EXPECT_NEAR(dot(b.right, b.right), 1.0, 1e-12);
    EXPECT_NEAR(dot(b.up, b.up), 1.0, 1e-12);
    EXPECT_NEAR(dot(b.forward, b.right), 0.0, 1e-12);
    EXPECT_NEAR(dot(b.forward, b.up), 0.0, 1e-12);
    EXPECT_NEAR(dot(b.right, b.up), 0.0, 1e-12);
    expectDirNear(cross(b.right, b.forward), b.up, 1e-12);
}

// Whether the segment from `a` to `b` has a point strictly inside `box` (by more than `k_tol`).
bool segmentEnters(Vec3<Length> const& a, Vec3<Length> const& b, WeaponBoxPose const& box) {
    double lo = 0.0;
    double hi = 1.0;
    std::array<Vec3<double>, 3> const axes{box.right, box.up, box.forward};
    std::array<double, 3> const half{mmOf(box.half_extents.x) - mmOf(k_tol),
                                     mmOf(box.half_extents.y) - mmOf(k_tol),
                                     mmOf(box.half_extents.z) - mmOf(k_tol)};
    for (std::size_t i = 0; i < 3; ++i) {
        double const o = mmOf(dot(a - box.center, axes[i]));
        double const d = mmOf(dot(b - a, axes[i]));
        if (std::abs(d) < 1e-15) {
            if (std::abs(o) >= half[i]) return false;
            continue;
        }
        double t0 = (-half[i] - o) / d;
        double t1 = (half[i] - o) / d;
        if (t0 > t1) std::swap(t0, t1);
        lo = std::max(lo, t0);
        hi = std::min(hi, t1);
        if (lo >= hi) return false;
    }
    return true;
}

// Whether two oriented boxes share interior (the separating axis test, with a `k_tol` margin).
bool boxesOverlap(WeaponBoxPose const& p, WeaponBoxPose const& q) {
    std::array<Vec3<double>, 3> const pa{p.right, p.up, p.forward};
    std::array<Vec3<double>, 3> const qa{q.right, q.up, q.forward};
    std::array<double, 3> const ph{mmOf(p.half_extents.x), mmOf(p.half_extents.y),
                                   mmOf(p.half_extents.z)};
    std::array<double, 3> const qh{mmOf(q.half_extents.x), mmOf(q.half_extents.y),
                                   mmOf(q.half_extents.z)};
    std::vector<Vec3<double>> axes(pa.begin(), pa.end());
    axes.insert(axes.end(), qa.begin(), qa.end());
    for (Vec3<double> const& u : pa) {
        for (Vec3<double> const& v : qa) {
            Vec3<double> const c = cross(u, v);
            if (magnitude(c) > 1e-9) axes.push_back(normalized(c));
        }
    }
    for (Vec3<double> const& n : axes) {
        double rp = 0.0;
        double rq = 0.0;
        for (std::size_t i = 0; i < 3; ++i) {
            rp += ph[i] * std::abs(dot(pa[i], n));
            rq += qh[i] * std::abs(dot(qa[i], n));
        }
        if (std::abs(mmOf(dot(q.center - p.center, n))) >= rp + rq - mmOf(k_tol)) return false;
    }
    return true;
}

WeaponBoxPose const& part(HandPose const& h, HandPart p) { return h.parts[toUnderlying(p)]; }

struct DigitParts {
    Digit digit;
    HandPart proximal;
    HandPart distal;
};
constexpr std::array<DigitParts, 3> k_digit_parts{{
    {Digit::k_thumb, HandPart::k_thumb_proximal, HandPart::k_thumb_distal},
    {Digit::k_index, HandPart::k_index_proximal, HandPart::k_index_distal},
    {Digit::k_mitt, HandPart::k_mitt_proximal, HandPart::k_mitt_distal},
}};

double sideSign(BodySide side) { return side == BodySide::k_left ? -1.0 : 1.0; }

Vec3<Length> palmOf(suit::SuitType suit, BoneFrame const& f) {
    return f.origin + f.forward * MilliMeterF64{suitHand(suit).wrist_to_palm};
}

// The overlap helpers themselves: a hit is a hit, a touch is not.
TEST(HandTestHelpersTest, SegmentAndBoxOverlapDetectInteriorsOnly) {
    WeaponBoxPose const box{Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm}, Vec3<double>{0.0, 1.0, 0.0},
                            Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0},
                            Vec3<Length>{10.0 * mm, 10.0 * mm, 10.0 * mm}};
    EXPECT_TRUE(segmentEnters(Vec3<Length>{-50.0 * mm, 1.0 * mm, 0.0 * mm},
                              Vec3<Length>{50.0 * mm, 1.0 * mm, 0.0 * mm}, box));
    EXPECT_FALSE(segmentEnters(Vec3<Length>{-50.0 * mm, 10.0 * mm, 0.0 * mm},
                               Vec3<Length>{50.0 * mm, 10.0 * mm, 0.0 * mm}, box));
    EXPECT_FALSE(segmentEnters(Vec3<Length>{20.0 * mm, 0.0 * mm, 0.0 * mm},
                               Vec3<Length>{50.0 * mm, 0.0 * mm, 0.0 * mm}, box));
    WeaponBoxPose other = box;
    other.center = Vec3<Length>{19.0 * mm, 0.0 * mm, 0.0 * mm};
    EXPECT_TRUE(boxesOverlap(box, other));
    other.center = Vec3<Length>{20.0 * mm, 0.0 * mm, 0.0 * mm};
    EXPECT_FALSE(boxesOverlap(box, other));
}

// --- digitCurl ---

TEST(DigitCurlTest, AnOpenHandIsFlat) {
    for (Digit const d : k_digits) {
        EXPECT_EQ(digitCurl(HandGrip::k_open, d).proximal, 0.0);
        EXPECT_EQ(digitCurl(HandGrip::k_open, d).distal, 0.0);
    }
}

TEST(DigitCurlTest, AFistClosesEveryDigitToARightAngle) {
    for (Digit const d : k_digits) {
        EXPECT_DOUBLE_EQ(digitCurl(HandGrip::k_fist, d).proximal, k_half_pi);
        EXPECT_DOUBLE_EQ(digitCurl(HandGrip::k_fist, d).distal, k_half_pi);
    }
}

TEST(DigitCurlTest, TheTriggerGripClosesThumbAndMittAndHalfCurlsTheIndex) {
    for (Digit const d : {Digit::k_thumb, Digit::k_mitt}) {
        EXPECT_DOUBLE_EQ(digitCurl(HandGrip::k_trigger, d).proximal, k_half_pi);
        EXPECT_DOUBLE_EQ(digitCurl(HandGrip::k_trigger, d).distal, k_half_pi);
    }
    DigitCurl const index = digitCurl(HandGrip::k_trigger, Digit::k_index);
    DigitCurl const relaxed = digitCurl(HandGrip::k_relaxed, Digit::k_index);
    EXPECT_LT(index.proximal, k_half_pi);
    EXPECT_LT(index.distal, k_half_pi);
    EXPECT_GT(index.proximal, relaxed.proximal);
    EXPECT_GT(index.distal, relaxed.distal);
}

TEST(DigitCurlTest, ARelaxedHandCurlsEveryDigitStrictlyBetweenFlatAndClosed) {
    for (Digit const d : k_digits) {
        DigitCurl const c = digitCurl(HandGrip::k_relaxed, d);
        EXPECT_GT(c.proximal, 0.0);
        EXPECT_LT(c.proximal, k_half_pi);
        EXPECT_GT(c.distal, 0.0);
        EXPECT_LT(c.distal, k_half_pi);
    }
}

TEST(DigitCurlTest, ACradleRaisesTheThumbAtARightAngleAndLeavesTheFingersFlat) {
    DigitCurl const thumb = digitCurl(HandGrip::k_cradle, Digit::k_thumb);
    EXPECT_DOUBLE_EQ(thumb.proximal, k_half_pi);
    EXPECT_EQ(thumb.distal, 0.0);
    for (Digit const d : {Digit::k_index, Digit::k_mitt}) {
        EXPECT_EQ(digitCurl(HandGrip::k_cradle, d).proximal, 0.0);
        EXPECT_EQ(digitCurl(HandGrip::k_cradle, d).distal, 0.0);
    }
}

TEST(DigitCurlTest, EveryCurlIsWithinFlatAndARightAngle) {
    for (HandGrip const g : k_grips) {
        for (Digit const d : k_digits) {
            DigitCurl const c = digitCurl(g, d);
            EXPECT_GE(c.proximal, 0.0);
            EXPECT_LE(c.proximal, k_half_pi);
            EXPECT_GE(c.distal, 0.0);
            EXPECT_LE(c.distal, k_half_pi);
        }
    }
}

static_assert(digitCurl(HandGrip::k_open, Digit::k_mitt).proximal == 0.0, "DigitCurlIsConstexpr");

// --- blendedDigitCurl ---

TEST(BlendedDigitCurlTest, ItsEndsAreTheGripsCurlAndTheOpenCurlExactly) {
    for (HandGrip const g : k_grips) {
        for (Digit const d : k_digits) {
            EXPECT_EQ(blendedDigitCurl(g, 0.0, d).proximal, digitCurl(g, d).proximal);
            EXPECT_EQ(blendedDigitCurl(g, 0.0, d).distal, digitCurl(g, d).distal);
            EXPECT_EQ(blendedDigitCurl(g, 1.0, d).proximal,
                      digitCurl(HandGrip::k_open, d).proximal);
            EXPECT_EQ(blendedDigitCurl(g, 1.0, d).distal, digitCurl(HandGrip::k_open, d).distal);
        }
    }
}

TEST(BlendedDigitCurlTest, IsLinearInTheShareForEachAngle) {
    for (HandGrip const g : k_grips) {
        for (Digit const d : k_digits) {
            DigitCurl const closed = digitCurl(g, d);
            DigitCurl const open = digitCurl(HandGrip::k_open, d);
            for (double const s : {0.1, 0.25, 0.5, 0.8}) {
                DigitCurl const c = blendedDigitCurl(g, s, d);
                EXPECT_NEAR(c.proximal, ((1.0 - s) * closed.proximal) + (s * open.proximal), 1e-12);
                EXPECT_NEAR(c.distal, ((1.0 - s) * closed.distal) + (s * open.distal), 1e-12);
            }
        }
    }
}

TEST(BlendedDigitCurlTest, AShareOutsideZeroToOneIsClamped) {
    for (HandGrip const g : k_grips) {
        for (Digit const d : k_digits) {
            for (double const below : {-0.5, -3.0}) {
                EXPECT_EQ(blendedDigitCurl(g, below, d).proximal, digitCurl(g, d).proximal);
                EXPECT_EQ(blendedDigitCurl(g, below, d).distal, digitCurl(g, d).distal);
            }
            for (double const above : {1.5, 7.0}) {
                EXPECT_EQ(blendedDigitCurl(g, above, d).proximal,
                          digitCurl(HandGrip::k_open, d).proximal);
                EXPECT_EQ(blendedDigitCurl(g, above, d).distal,
                          digitCurl(HandGrip::k_open, d).distal);
            }
        }
    }
}

// --- handPose ---

TEST(HandPoseTest, ThePalmSitsWristToPalmAheadOfTheWristOnTheHandsAxes) {
    for (suit::SuitType const suit : k_suits) {
        HandGeometry const& g = suitHand(suit);
        for (BoneFrame const& f : frames()) {
            for (BodySide const side : k_sides) {
                for (HandGrip const grip : k_grips) {
                    WeaponBoxPose const palm =
                        part(handPose(suit, side, f, grip), HandPart::k_palm);
                    expectVecNear(palmOf(suit, f), palm.center, k_tol);
                    expectDirNear(f.right, palm.right, 1e-12);
                    expectDirNear(f.forward, palm.forward, 1e-12);
                    expectDirNear(f.up, palm.up, 1e-12);
                    EXPECT_QUANTITY_NEAR(MilliMeterF64{g.palm_half.right}, palm.half_extents.x,
                                         k_tol);
                    EXPECT_QUANTITY_NEAR(MilliMeterF64{g.palm_half.up}, palm.half_extents.y, k_tol);
                    EXPECT_QUANTITY_NEAR(MilliMeterF64{g.palm_half.forward}, palm.half_extents.z,
                                         k_tol);
                }
            }
        }
    }
}

TEST(HandPoseTest, EveryBoxIsOrthonormalAndRightHanded) {
    for (suit::SuitType const suit : k_suits) {
        for (BoneFrame const& f : frames()) {
            for (BodySide const side : k_sides) {
                for (HandGrip const grip : k_grips) {
                    for (WeaponBoxPose const& b : handPose(suit, side, f, grip).parts) {
                        expectOrthonormalRightHanded(b);
                    }
                }
            }
        }
    }
}

// Each digit's segments have its lengths, width and thickness and meet at the hinge.
TEST(HandPoseTest, ProximalAndDistalSegmentsMeetAtTheHinge) {
    for (suit::SuitType const suit : k_suits) {
        HandGeometry const& g = suitHand(suit);
        for (BoneFrame const& f : frames()) {
            for (BodySide const side : k_sides) {
                for (HandGrip const grip : k_grips) {
                    HandPose const h = handPose(suit, side, f, grip);
                    for (DigitParts const& dp : k_digit_parts) {
                        DigitGeometry const& d = g.digits[toUnderlying(dp.digit)];
                        WeaponBoxPose const& p = part(h, dp.proximal);
                        WeaponBoxPose const& q = part(h, dp.distal);
                        EXPECT_QUANTITY_NEAR(MilliMeterF64{d.proximal_length} / 2.0,
                                             p.half_extents.z, k_tol);
                        EXPECT_QUANTITY_NEAR(MilliMeterF64{d.distal_length} / 2.0, q.half_extents.z,
                                             k_tol);
                        for (WeaponBoxPose const* b : {&p, &q}) {
                            EXPECT_QUANTITY_NEAR(MilliMeterF64{d.half_width}, b->half_extents.x,
                                                 k_tol);
                            EXPECT_QUANTITY_NEAR(MilliMeterF64{d.half_thickness}, b->half_extents.y,
                                                 k_tol);
                        }
                        expectDirNear(p.right, q.right, 1e-12);
                        expectVecNear(p.center + p.forward * p.half_extents.z,
                                      q.center - q.forward * q.half_extents.z, k_tol);
                    }
                }
            }
        }
    }
}

// The closed grips in the hand's own coordinates about the palm centre (`right` times the side's
// sign): no corner above the back of the palm, beyond `grip_span` on the thumb side or beyond the
// palm's width on the other; a fist also no corner beyond `b + t` forward.
TEST(HandPoseTest, ClosedGripsStayInsideTheirDocumentedBounds) {
    for (suit::SuitType const suit : k_suits) {
        HandGeometry const& g = suitHand(suit);
        Length const a = MilliMeterF64{g.palm_half.right};
        Length const b = MilliMeterF64{g.palm_half.forward};
        Length const c = MilliMeterF64{g.palm_half.up};
        Length const t = MilliMeterF64{g.digits[toUnderlying(Digit::k_index)].half_thickness};
        Length const span = MilliMeterF64{g.grip_span};
        for (BoneFrame const& f : frames()) {
            Vec3<Length> const palm = palmOf(suit, f);
            for (BodySide const side : k_sides) {
                double const s = sideSign(side);
                for (HandGrip const grip : {HandGrip::k_fist, HandGrip::k_trigger}) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " side " << s
                                                      << " grip " << static_cast<int>(grip));
                    for (WeaponBoxPose const& box : handPose(suit, side, f, grip).parts) {
                        for (Vec3<Length> const& k : corners(box)) {
                            Vec3<Length> const d = k - palm;
                            EXPECT_LE(dot(d, f.up), c + k_tol);
                            EXPECT_GE(dot(d, f.right) * s, -span - k_tol);
                            EXPECT_LE(dot(d, f.right) * s, a + k_tol);
                            if (grip == HandGrip::k_fist)
                                EXPECT_LE(dot(d, f.forward), b + t + k_tol);
                        }
                    }
                }
            }
        }
    }
}

TEST(HandPoseTest, AnOpenHandsDigitsLieFlatOnItsAxes) {
    for (suit::SuitType const suit : k_suits) {
        Length const t =
            MilliMeterF64{suitHand(suit).digits[toUnderlying(Digit::k_index)].half_thickness};
        for (BoneFrame const& f : frames()) {
            Vec3<Length> const palm = palmOf(suit, f);
            for (BodySide const side : k_sides) {
                double const s = sideSign(side);
                HandPose const h = handPose(suit, side, f, HandGrip::k_open);
                for (DigitParts const& dp : k_digit_parts) {
                    for (HandPart const hp : {dp.proximal, dp.distal}) {
                        WeaponBoxPose const& b = part(h, hp);
                        if (dp.digit == Digit::k_thumb) {
                            expectDirNear(f.right * -s, b.forward, 1e-12);
                            expectDirNear(f.forward, b.right, 1e-12);
                            expectDirNear(f.up * s, b.up, 1e-12);
                        } else {
                            expectDirNear(f.forward, b.forward, 1e-12);
                            expectDirNear(f.right, b.right, 1e-12);
                            expectDirNear(f.up, b.up, 1e-12);
                        }
                        for (Vec3<Length> const& k : corners(b)) {
                            EXPECT_LE(abs(dot(k - palm, f.up)), t + k_tol);
                        }
                    }
                }
            }
        }
    }
}

// The left hand is the right hand mirrored through the plane of `forward` and `up` through the palm
// centre: each box's centre mirrored, its half extents equal.
TEST(HandPoseTest, TheLeftHandIsTheMirrorImageOfTheRight) {
    for (suit::SuitType const suit : k_suits) {
        for (BoneFrame const& f : frames()) {
            Vec3<Length> const palm = palmOf(suit, f);
            for (HandGrip const grip : k_grips) {
                HandPose const left = handPose(suit, BodySide::k_left, f, grip);
                HandPose const right = handPose(suit, BodySide::k_right, f, grip);
                for (std::size_t i = 0; i < k_hand_part_count; ++i) {
                    Vec3<Length> const r = right.parts[i].center;
                    Vec3<Length> const mirrored = r - f.right * (2.0 * dot(r - palm, f.right));
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " grip "
                                                      << static_cast<int>(grip) << " part " << i);
                    expectVecNear(mirrored, left.parts[i].center, k_tol);
                    expectVecNear(right.parts[i].half_extents, left.parts[i].half_extents, k_tol);
                }
            }
        }
    }
}

TEST(HandPoseTest, MovingTheFrameMovesEveryBoxRigidly) {
    for (suit::SuitType const suit : k_suits) {
        BoneFrame const f0 = identityFrame();
        BoneFrame const f1 = moved(f0, k_motion);
        for (BodySide const side : k_sides) {
            for (HandGrip const grip : k_grips) {
                HandPose const h0 = handPose(suit, side, f0, grip);
                HandPose const h1 = handPose(suit, side, f1, grip);
                for (std::size_t i = 0; i < k_hand_part_count; ++i) {
                    expectVecNear(k_motion.point(h0.parts[i].center), h1.parts[i].center,
                                  1e-9 * mm);
                    expectDirNear(k_motion.dir(h0.parts[i].forward), h1.parts[i].forward, 1e-12);
                    expectDirNear(k_motion.dir(h0.parts[i].right), h1.parts[i].right, 1e-12);
                    expectDirNear(k_motion.dir(h0.parts[i].up), h1.parts[i].up, 1e-12);
                    expectVecNear(h0.parts[i].half_extents, h1.parts[i].half_extents, 1e-12 * mm);
                }
            }
        }
    }
}

void expectSameHand(HandPose const& want, HandPose const& got) {
    for (std::size_t i = 0; i < k_hand_part_count; ++i) {
        expectVecNear(want.parts[i].center, got.parts[i].center, 1e-9 * mm);
        expectDirNear(want.parts[i].forward, got.parts[i].forward, 1e-12);
        expectDirNear(want.parts[i].right, got.parts[i].right, 1e-12);
        expectDirNear(want.parts[i].up, got.parts[i].up, 1e-12);
        expectVecNear(want.parts[i].half_extents, got.parts[i].half_extents, 1e-12 * mm);
    }
}

TEST(HandPoseTest, AZeroOpenShareIsTheGripHandAndAFullShareTheOpenHand) {
    for (suit::SuitType const suit : k_suits) {
        for (BoneFrame const& f : frames()) {
            for (BodySide const side : k_sides) {
                for (HandGrip const grip : k_grips) {
                    expectSameHand(handPose(suit, side, f, grip),
                                   handPose(suit, side, f, grip, 0.0));
                    expectSameHand(handPose(suit, side, f, HandGrip::k_open),
                                   handPose(suit, side, f, grip, 1.0));
                }
            }
        }
    }
}

// --- palmCenter, gripPalmPoint ---

TEST(PalmCenterTest, IsWristToPalmAlongTheHandsForward) {
    for (suit::SuitType const suit : k_suits) {
        HumanArmPose arm;
        arm.wrist = Vec3<Length>{120.0 * mm, -40.0 * mm, 1300.0 * mm};
        arm.hand_forward = normalized(Vec3<double>{0.2, 0.9, -0.3});
        expectVecNear(arm.wrist + arm.hand_forward * MilliMeterF64{suitHand(suit).wrist_to_palm},
                      palmCenter(suit, arm), k_tol);
    }
}

std::vector<weapon::WeaponType> triggeredWeapons() {
    std::vector<weapon::WeaponType> out;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weaponTriggerBox(w, weapon::describe(w).category).has_value()) out.push_back(w);
    }
    return out;
}

WeaponBoxPose const k_gun{Vec3<Length>{400.0 * mm, 250.0 * mm, 1100.0 * mm},
                          Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, -1.0, 0.0},
                          Vec3<double>{0.0, 0.0, 1.0},
                          Vec3<Length>{20.0 * mm, 30.0 * mm, 200.0 * mm}};

TEST(GripPalmPointTest, SitsGripSpanUnderTheGunBesideTheTriggerBoxOnTheHandsSide) {
    ASSERT_FALSE(triggeredWeapons().empty());
    for (suit::SuitType const suit : k_suits) {
        HandGeometry const& g = suitHand(suit);
        Length const side_offset =
            MilliMeterF64{k_weapon_trigger_half_extents.right + g.palm_half.up};
        for (weapon::WeaponType const w : triggeredWeapons()) {
            for (BodySide const side : k_sides) {
                expectVecNear(fistGripPoint(k_gun, w, MilliMeterF64{g.grip_span}) +
                                  k_gun.right * (side_offset * sideSign(side)),
                              gripPalmPoint(k_gun, w, suit, side), k_tol);
            }
            expectVecNear(k_gun.right * (side_offset * 2.0),
                          gripPalmPoint(k_gun, w, suit, BodySide::k_right) -
                              gripPalmPoint(k_gun, w, suit, BodySide::k_left),
                          k_tol);
        }
    }
}

TEST(GripPalmPointTest, MovesWithTheBoxUnderTranslationAndRotation) {
    WeaponBoxPose moved_gun = k_gun;
    moved_gun.center = k_motion.point(k_gun.center);
    moved_gun.forward = k_motion.dir(k_gun.forward);
    moved_gun.right = k_motion.dir(k_gun.right);
    moved_gun.up = k_motion.dir(k_gun.up);
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : triggeredWeapons()) {
            for (BodySide const side : k_sides) {
                expectVecNear(k_motion.point(gripPalmPoint(k_gun, w, suit, side)),
                              gripPalmPoint(moved_gun, w, suit, side), 1e-6 * mm);
            }
        }
    }
}

// --- humanHandPoses on game states ---

SlotWeapons emptyWeapons() {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
    return weapons;
}

PlayerState holding(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot current) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.spawn.loadout.weapons = weapons;
    state.live.slots.current = static_cast<std::uint8_t>(current);
    state.live.look.laser_warmup_ns = k_laser_warmup_ns;
    state.live.look.guided = true;
    if (current == InventorySlot::k_arm) state.live.arm.item = ArmItem::k_weapon;
    return state;
}

WeaponAim aimAt(PlayerState const& state, Vec3<double> const& view, double range_mm) {
    return weaponAim(state, eyePoint(state) + view * (range_mm * mm), view);
}

struct HoldCase {
    suit::SuitType suit;
    SlotWeapons weapons;
    InventorySlot slot;
};

// Every slot of each suit's default loadout, the railgun in the arm slot, and an empty slot.
std::vector<HoldCase> holdCases() {
    std::vector<HoldCase> cases;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            if (suitHasSlot(suit, slot)) cases.push_back({suit, weapons, slot});
        }
        SlotWeapons with_railgun = weapons;
        with_railgun[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        cases.push_back({suit, with_railgun, InventorySlot::k_arm});
        cases.push_back({suit, emptyWeapons(), InventorySlot::k_weapon_1});
    }
    return cases;
}

TEST(HumanHandPosesTest, EqualsHandPoseOnTheSkeletonsHandBoneWithTheArmsGrip) {
    for (HoldCase const& hc : holdCases()) {
        for (bool const laser : {false, true}) {
            PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
            state.live.look.laser_on = laser;
            // Mid-switch too, from the melee slot.
            for (int const eighths : {4, 8}) {
                AgentPresentation presentation;
                presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
                state.live.slots.switched_at =
                    k_now - (slotSwitchDuration(hc.suit, hc.weapons, hc.slot) * eighths / 8);
                for (double const pitch_deg : {-40.0, 0.0, 35.0}) {
                    WeaponAim const aim =
                        aimAt(state, aimDirFromYawPitch(0.7, pitch_deg * k_deg), 10'000.0);
                    SkeletonPose const skeleton =
                        posedSkeleton(state, aim, k_now, {}, presentation);
                    HumanArmPoses const arms = humanArmPoses(state, aim, k_now, {}, presentation);
                    HumanHandPoses const hands =
                        humanHandPoses(state, aim, k_now, {}, presentation);
                    HandPose const left = handPose(hc.suit, BodySide::k_left,
                                                   skeleton.bones[toUnderlying(Bone::k_left_hand)],
                                                   arms.left.grip, arms.left.open_share);
                    HandPose const right =
                        handPose(hc.suit, BodySide::k_right,
                                 skeleton.bones[toUnderlying(Bone::k_right_hand)], arms.right.grip,
                                 arms.right.open_share);
                    for (std::size_t i = 0; i < k_hand_part_count; ++i) {
                        for (auto const& [want, got] :
                             {std::pair{left.parts[i], hands.left.parts[i]},
                              std::pair{right.parts[i], hands.right.parts[i]}}) {
                            EXPECT_TRUE(want.center.x == got.center.x &&
                                        want.center.y == got.center.y &&
                                        want.center.z == got.center.z)
                                << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot)
                                << " part " << i;
                            EXPECT_TRUE(want.forward.x == got.forward.x &&
                                        want.forward.y == got.forward.y &&
                                        want.forward.z == got.forward.z && want.up.x == got.up.x &&
                                        want.up.y == got.up.y && want.up.z == got.up.z);
                        }
                    }
                }
            }
        }
    }
}

// The grip box `B` of humanArmPoses' \detail: the firing pose with the grip half extents.
WeaponBoxPose gripBox(PlayerState const& state, WeaponAim const& aim, InventorySlot slot) {
    WeaponBoxPose box = firingWeaponPose(state, aim, slot);
    box.half_extents = weaponFrameVec(
        weaponGripHalfExtents(state.spawn.loadout.weapons[static_cast<std::size_t>(slot)]));
    return box;
}

// No corner of `hand` above the plane of the top face of `w`'s trigger box on the gun pose `x`.
void expectBelowTheTriggerTopFace(WeaponBoxPose const& x, weapon::WeaponType w,
                                  HandPose const& hand) {
    Vec3<Length> const face =
        triggerGripPoint(x, w) + x.up * MilliMeterF64{k_weapon_trigger_half_extents.up};
    for (WeaponBoxPose const& box : hand.parts) {
        for (Vec3<Length> const& k : corners(box)) EXPECT_LE(dot(k - face, x.up), 1e-3 * mm);
    }
}

// A small-carried impaler or ball launcher in the right hand's leg of its tube switch (`t` in
// (1/2, 1)): the right hand's target is `grip(C, w, right)` on the carried pose `C`, the incoming
// box of `tubeSwitchPoses`, whose envelope is taller than the grip box. Where the hand is on that
// target and not turned, no point of it is above the trigger box's top face on `C`, and the trigger
// centre is in the up band.
TEST(HumanHandPosesTest, AHandOnACarriedImpalerOrBallLauncherStaysUnderItsTriggerTopFace) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        HandGeometry const& g = suitHand(suit);
        DigitGeometry const& mitt = g.digits[toUnderlying(Digit::k_mitt)];
        for (weapon::WeaponType const w :
             {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_imploder_s,
              weapon::WeaponType::k_ball_launcher}) {
            SlotWeapons weapons = emptyWeapons();
            weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = w;
            if (!suitHasSlot(suit, InventorySlot::k_weapon_2) ||
                carrierClass(suit, weapons, InventorySlot::k_weapon_2) != Category::k_small) {
                continue;
            }
            PlayerState state = holding(suit, weapons, InventorySlot::k_weapon_2);
            AgentPresentation presentation;
            presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
            std::int64_t const duration =
                toNanos(slotSwitchDuration(suit, weapons, InventorySlot::k_weapon_2));
            for (int const k : {5, 6, 7}) {
                state.live.slots.switched_at = k_now - (duration * k / 8) * ns;
                double const t = slotSwitchProgress(state, k_now);
                ASSERT_GT(t, 0.5);
                ASSERT_LT(t, 1.0);
                for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 15) {
                    WeaponAim const aim =
                        aimAt(state, aimDirFromYawPitch(0.2, pitch_deg * k_deg), 10'000.0);
                    std::optional<SwitchGunPose> const incoming =
                        tubeSwitchPoses(state, aim, k_now, {}, presentation).incoming;
                    ASSERT_TRUE(incoming.has_value());
                    WeaponBoxPose const c = incoming->box;
                    HumanArmPose const arm =
                        humanArmPoses(state, aim, k_now, {}, presentation).right;
                    ASSERT_EQ(arm.hold, HandHold::k_grip);
                    if (magnitude(palmCenter(suit, arm) -
                                  gripPalmPoint(c, w, suit, BodySide::k_right)) > k_on_target) {
                        continue;
                    }
                    if (dot(arm.hand_forward, c.forward) < 1.0 - 1e-12) continue;
                    ++checked;
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << weapon::name(w)
                                                      << " t " << t << " pitch " << pitch_deg);
                    expectBelowTheTriggerTopFace(
                        c, w, humanHandPoses(state, aim, k_now, {}, presentation).right);
                    double const up =
                        mmOf(dot(triggerGripPoint(c, w) - palmCenter(suit, arm), arm.hand_up));
                    EXPECT_GT(up, -mmOf(MilliMeterF64{mitt.proximal_length - mitt.half_thickness}));
                    EXPECT_LT(up, -mmOf(MilliMeterF64{g.palm_half.up}));
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// A settled right hand gripping its gun, on its target and not turned: no point of the hand above
// the gun's bottom face plane, and the trigger box centre, in the hand's coordinates about the palm
// centre, between the mitt's distal segment's nearer face and the palm's inner face along `up`.
TEST(HumanHandPosesTest, AGrippingRightHandIsUnderTheGunAndClosedAroundTheTrigger) {
    int checked = 0;
    for (HoldCase const& hc : holdCases()) {
        Category const c = carrierClass(hc.suit, hc.weapons, hc.slot);
        if (c != Category::k_side_arm && c != Category::k_small && c != Category::k_medium) {
            continue;
        }
        weapon::WeaponType const w = hc.weapons[static_cast<std::size_t>(hc.slot)];
        HandGeometry const& g = suitHand(hc.suit);
        DigitGeometry const& mitt = g.digits[toUnderlying(Digit::k_mitt)];
        Length const l1 = MilliMeterF64{mitt.proximal_length};
        Length const td = MilliMeterF64{mitt.half_thickness};
        Length const palm_c = MilliMeterF64{g.palm_half.up};
        PlayerState const state = holding(hc.suit, hc.weapons, hc.slot);
        for (double const yaw_deg : {0.0, 125.0}) {
            for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 5) {
                WeaponAim const aim =
                    aimAt(state, aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg), 10'000.0);
                HumanArmPose const arm = humanArmPoses(state, aim, k_now).right;
                ASSERT_EQ(arm.hold, HandHold::k_grip);
                WeaponBoxPose const b = gripBox(state, aim, hc.slot);
                Vec3<Length> const target = gripPalmPoint(b, w, hc.suit, BodySide::k_right);
                if (magnitude(palmCenter(hc.suit, arm) - target) > k_on_target) continue;
                if (dot(arm.hand_forward, b.forward) < 1.0 - 1e-12) continue;
                ++checked;
                SCOPED_TRACE(::testing::Message() << suit::name(hc.suit) << " " << weapon::name(w)
                                                  << " yaw " << yaw_deg << " pitch " << pitch_deg);
                HandPose const hand = humanHandPoses(state, aim, k_now).right;
                for (WeaponBoxPose const& box : hand.parts) {
                    for (Vec3<Length> const& k : corners(box)) {
                        EXPECT_LE(dot(k - b.center, b.up), -b.half_extents.y + 1e-3 * mm);
                    }
                }
                double const up =
                    mmOf(dot(triggerGripPoint(b, w) - palmCenter(hc.suit, arm), arm.hand_up));
                EXPECT_GT(up, -mmOf(l1 - td));
                EXPECT_LT(up, -mmOf(palm_c));
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The wrist laser's clearance promise as a segment against the seven boxes of the left hand: the
// pointed laser arm, every suit and carrier, pitch -45..45, targets 0.5 m and 10 m from the eye.
TEST(WristLaserClearanceTest, TheBeamEntersNoBoxOfThePointingHand) {
    int checked = 0;
    for (HoldCase const& hc : holdCases()) {
        PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
        state.live.look.laser_on = true;
        state.live.look.guided = true;
        ASSERT_TRUE(laserShown(state));
        for (double const yaw_deg : {0.0, 125.0}) {
            for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 5) {
                Vec3<double> const view = aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg);
                for (double const range : {500.0, 10'000.0}) {
                    WeaponAim const aim = aimAt(state, view, range);
                    ASSERT_EQ(humanArmPoses(state, aim, k_now).left.hold, HandHold::k_laser);
                    Vec3<Length> const start = wristLaserPoint(state, aim, k_now);
                    HandPose const hand = humanHandPoses(state, aim, k_now).left;
                    for (std::size_t i = 0; i < k_hand_part_count; ++i) {
                        ++checked;
                        EXPECT_FALSE(segmentEnters(start, aim.target, hand.parts[i]))
                            << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot)
                            << " yaw " << yaw_deg << " pitch " << pitch_deg << " range " << range
                            << " part " << i;
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- the cradle and the steadying hand ---

TEST(HandPoseTest, ACradleLaysTheFingersFlatAndRaisesTheThumbTowardThePalmSide) {
    for (suit::SuitType const suit : k_suits) {
        HandGeometry const& g = suitHand(suit);
        DigitGeometry const& thumb = g.digits[toUnderlying(Digit::k_thumb)];
        Length const a = MilliMeterF64{g.palm_half.right};
        Length const l1 = MilliMeterF64{thumb.proximal_length};
        Length const l2 = MilliMeterF64{thumb.distal_length};
        Length const t = MilliMeterF64{g.digits[toUnderlying(Digit::k_index)].half_thickness};
        for (BoneFrame const& f : frames()) {
            Vec3<Length> const palm = palmOf(suit, f);
            for (BodySide const side : k_sides) {
                double const s = sideSign(side);
                HandPose const h = handPose(suit, side, f, HandGrip::k_cradle);
                for (HandPart const p : {HandPart::k_index_proximal, HandPart::k_index_distal,
                                         HandPart::k_mitt_proximal, HandPart::k_mitt_distal}) {
                    expectDirNear(f.forward, part(h, p).forward, 1e-12);
                    expectDirNear(f.right, part(h, p).right, 1e-12);
                    for (Vec3<Length> const& k : corners(part(h, p))) {
                        EXPECT_LE(abs(dot(k - palm, f.up)), t + k_tol);
                    }
                }
                for (auto const& [p, up] :
                     {std::pair{HandPart::k_thumb_proximal, -(l1 / 2.0)},
                      std::pair{HandPart::k_thumb_distal, -(l1 + l2 / 2.0)}}) {
                    WeaponBoxPose const& b = part(h, p);
                    expectDirNear(f.up * -1.0, b.forward, 1e-12);
                    expectDirNear(f.forward, b.right, 1e-12);
                    EXPECT_QUANTITY_NEAR(-a * s, dot(b.center - palm, f.right), k_tol);
                    EXPECT_QUANTITY_NEAR(up, dot(b.center - palm, f.up), k_tol);
                }
            }
        }
    }
}

// humanArmPoses' `k_steady` consequences for a settled steadying hand on its target (not turned
// at the inner reach, wrist inside the reach): no point strictly inside `B`, the raised thumb's
// inner face in `B`'s left face plane; at the edge's front end the hand does not overlap the
// settled right hand, and when the muzzle limit decides the placement the fingertips are at or
// behind `B`'s front face.
TEST(HumanHandPosesTest, ASteadyingHandCradlesTheGunWithoutEnteringItOrTheRightHand) {
    int checked = 0;
    int front_end = 0;
    for (HoldCase const& hc : holdCases()) {
        PlayerState const state = holding(hc.suit, hc.weapons, hc.slot);
        weapon::WeaponType const w = hc.weapons[static_cast<std::size_t>(hc.slot)];
        HandGeometry const& g = suitHand(hc.suit);
        DigitGeometry const& mitt = g.digits[toUnderlying(Digit::k_mitt)];
        BodyProportions const& p = suitGeometry(hc.suit).body_proportions;
        Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
        for (double const yaw_deg : {0.0, 125.0}) {
            for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 5) {
                WeaponAim const aim =
                    aimAt(state, aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg), 10'000.0);
                HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
                if (arms.left.hold != HandHold::k_steady) continue;
                WeaponBoxPose const b = gripBox(state, aim, hc.slot);
                double const tilt = detail::steadyTilt(hc.suit);
                Vec3<double> const steady_forward =
                    b.forward * std::cos(tilt) + b.up * std::sin(tilt);
                if (dot(arms.left.hand_forward, steady_forward) < 1.0 - 1e-12) continue;
                if (magnitude(arms.left.wrist - arms.left.shoulder) > reach - 1e-3 * mm) continue;
                ++checked;
                SCOPED_TRACE(::testing::Message() << suit::name(hc.suit) << " " << weapon::name(w)
                                                  << " yaw " << yaw_deg << " pitch " << pitch_deg);
                EXPECT_EQ(arms.left.grip, HandGrip::k_cradle);
                HumanHandPoses const hands = humanHandPoses(state, aim, k_now);
                for (WeaponBoxPose const& box : hands.left.parts) {
                    EXPECT_FALSE(boxesOverlap(box, b));
                }
                Length thumb_inner = -1e9 * mm;
                for (HandPart const tp : {HandPart::k_thumb_proximal, HandPart::k_thumb_distal}) {
                    for (Vec3<Length> const& k : corners(part(hands.left, tp))) {
                        thumb_inner = std::max(thumb_inner, dot(k - b.center, b.right));
                    }
                }
                EXPECT_QUANTITY_NEAR(-b.half_extents.x, thumb_inner, 1e-3 * mm);

                // The edge's front end: the palm centre `m` ahead of B's centre.
                Length const z = b.half_extents.z;
                Length const e =
                    MilliMeterF64{g.palm_half.forward + mitt.proximal_length + mitt.distal_length};
                Length const before_muzzle = std::min(z * (2.0 / 3.0), z - e);
                Length const after_right =
                    MilliMeterF64{
                        weaponTriggerBox(w, weapon::describe(w).category)->offset.forward} +
                    detail::handForwardReach(hc.suit, HandGrip::k_trigger) +
                    MilliMeterF64{g.palm_half.forward};
                Length const m = std::max(before_muzzle, after_right);
                Length const ahead = dot(palmCenter(hc.suit, arms.left) - b.center, b.forward);
                Length const tilt_back =
                    MilliMeterF64{suitHand(hc.suit).wrist_to_palm} * (1.0 - std::cos(tilt));
                if (abs(ahead - (m - tilt_back)) > 1e-3 * mm) continue;
                ++front_end;
                for (WeaponBoxPose const& l : hands.left.parts) {
                    for (WeaponBoxPose const& r : hands.right.parts) {
                        EXPECT_FALSE(boxesOverlap(l, r));
                    }
                }
                if (before_muzzle >= after_right) {
                    for (WeaponBoxPose const& box : hands.left.parts) {
                        for (Vec3<Length> const& k : corners(box)) {
                            EXPECT_LE(
                                dot(k - b.center, b.forward),
                                z + MilliMeterF64{g.palm_half.up} * std::sin(tilt) + 1e-3 * mm);
                        }
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
    EXPECT_GT(front_end, 0);
}

// --- looseReloadParts against the left hand ---

PlayerState sideArmReloadAt(suit::SuitType suit, weapon::WeaponType w, double p) {
    SlotWeapons weapons = defaultLoadout(suit).weapons;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = w;
    PlayerState state = holding(suit, weapons, InventorySlot::k_weapon_1);
    NanosecondI64 const total = magazineReload(w);
    state.live.slots
        .magazine_reload_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        static_cast<std::int64_t>(std::llround(static_cast<double>(toNanos(total)) * (1.0 - p))) *
        ns;
    return state;
}

TEST(LooseReloadPartsTest, TheLoosePartsInTheLeftHandOverlapNoBoxOfThatHand) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w :
             {weapon::WeaponType::k_pistol, weapon::WeaponType::k_revolver}) {
            for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 15) {
                for (int i = 0; i < 24; ++i) {
                    double const p = 0.2 + (0.6 * (i + 0.5) / 24.0);
                    PlayerState const state = sideArmReloadAt(suit, w, p);
                    WeaponAim const aim =
                        aimAt(state, aimDirFromYawPitch(0.4, pitch_deg * k_deg), 10'000.0);
                    WeaponPartPoses const loose = looseReloadParts(state, aim, k_now);
                    ASSERT_GT(loose.count, 0U) << suit::name(suit) << " p " << p;
                    HandPose const hand = humanHandPoses(state, aim, k_now).left;
                    for (std::size_t j = 0; j < loose.count; ++j) {
                        for (std::size_t k = 0; k < k_hand_part_count; ++k) {
                            ++checked;
                            EXPECT_FALSE(boxesOverlap(loose.parts[j].pose, hand.parts[k]))
                                << suit::name(suit) << " " << static_cast<int>(w) << " pitch "
                                << pitch_deg << " p " << p << " loose " << j << " part " << k;
                        }
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- smoke ---

constexpr std::uint64_t k_agent = 7;

PlayerState const* agentOf(WorldState const& world) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_agent) return &a;
    }
    return nullptr;
}

// For each suit with its default loadout on a flat floor, stepWorld switches to a pair-carried
// gun, fires, turns the laser on and reloads. Every tick: fourteen orthonormal hand boxes; once the
// switch has settled the right hand is under the trigger box's top face with the trigger centre in
// the documented up band between the palm and the mitt's distal segment; with the laser pointed the
// beam enters no box of the left hand.
TEST(HumanHandsSmokeTest, SwitchFireLaserAndReloadThroughStepWorld) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        std::optional<InventorySlot> pair_slot;
        for (std::size_t i = 0; i < k_inventory_slot_count && !pair_slot; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            if (!suitHasSlot(suit, slot)) continue;
            Category const c = carrierClass(suit, weapons, slot);
            if (c == Category::k_small || c == Category::k_medium) pair_slot = slot;
        }
        if (!pair_slot) continue;
        SCOPED_TRACE(suit::name(suit));
        weapon::WeaponType const w = weapons[static_cast<std::size_t>(*pair_slot)];
        PlayerState agent;
        agent.spawn.agent_id = k_agent;
        agent.spawn.suit_type = suit;
        agent.live.vitals.energy = suit::describe(suit).energy;
        agent.live.vitals.armor = suit::describe(suit).armor;
        agent.live.body.grounded = true;
        agent.spawn.loadout.weapons = weapons;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            agent.live.slots.magazine_rounds[i] = magazineRounds(weapons[i]);
        }
        agent.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
        WorldState world;
        world.agents.push_back(agent);

        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(*pair_slot);
        int settled_ticks = 0;
        int laser_ticks = 0;
        bool fired = false;
        for (int t = 0; t < 600; ++t) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            PlayerState const* before = agentOf(world);
            ASSERT_NE(before, nullptr);
            bool const settled_before = before->live.slots.current == toUnderlying(*pair_slot) &&
                                        slotSwitchProgress(*before, world.tick) >= 1.0;
            in.controls.fire_held = settled_before && t < 200;
            in.intents.fire_pressed = in.controls.fire_held;
            in.controls.laser_held = t >= 200 && t < 400;
            in.intents.reload_pressed = t == 420;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            WorldStepEvents events;
            world = stepWorld(world, wi, map, nullptr, &events);
            in.intents.select_slot.reset();
            for (AgentActionRecord const& r : events.actions) {
                if (r.agent_id == k_agent && r.action.kind == ActionKind::k_fire) fired = true;
            }
            PlayerState const* a = agentOf(world);
            ASSERT_NE(a, nullptr);
            WeaponAim const aim = weaponAimOf(*a);
            HumanHandPoses const hands = humanHandPoses(*a, aim, world.tick);
            for (HandPose const* h : {&hands.left, &hands.right}) {
                for (WeaponBoxPose const& b : h->parts) expectOrthonormalRightHanded(b);
            }
            if (a->live.slots.current != toUnderlying(*pair_slot) ||
                slotSwitchProgress(*a, world.tick) < 1.0) {
                continue;
            }
            ++settled_ticks;
            HumanArmPoses const arms = humanArmPoses(*a, aim, world.tick);
            WeaponBoxPose const b = gripBox(*a, aim, *pair_slot);
            if (magnitude(palmCenter(suit, arms.right) -
                          gripPalmPoint(b, w, suit, BodySide::k_right)) <= k_on_target) {
                Vec3<Length> const palm = palmCenter(suit, arms.right);
                HandGeometry const& g = suitHand(suit);
                DigitGeometry const& mitt = g.digits[toUnderlying(Digit::k_mitt)];
                expectBelowTheTriggerTopFace(b, w, hands.right);
                double const up = mmOf(dot(triggerGripPoint(b, w) - palm, arms.right.hand_up));
                EXPECT_GT(up, -mmOf(MilliMeterF64{mitt.proximal_length - mitt.half_thickness}))
                    << "tick " << t;
                EXPECT_LT(up, -mmOf(MilliMeterF64{g.palm_half.up})) << "tick " << t;
            }
            if (arms.left.hold == HandHold::k_laser) {
                std::optional<double> const swing = meleeSwingProgress(*a);
                if (swing.has_value() && *swing < 1.0) continue;
                ++laser_ticks;
                Vec3<Length> const start = wristLaserPoint(*a, aim, world.tick);
                for (WeaponBoxPose const& box : hands.left.parts) {
                    EXPECT_FALSE(segmentEnters(start, aim.target, box)) << "tick " << t;
                }
            }
        }
        EXPECT_TRUE(fired);
        EXPECT_GT(settled_ticks, 0);
        EXPECT_GT(laser_ticks, 0);
    }
}

}  // namespace
}  // namespace unbound
