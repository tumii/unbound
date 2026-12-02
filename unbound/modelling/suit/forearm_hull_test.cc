/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/suit/forearm_hull.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <string>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// forearmHull and the ridge functions against forearm_hull.hpp's documented relations. No hull
// radius, length or position is pinned: only the relations to the core forearm and the skeleton.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<BodySide, 2> k_sides = {BodySide::k_left, BodySide::k_right};
constexpr MilliMeterF64 k_tol = 1e-6 * mm;

Vec3<Length> jointPoint(FrameOffsetMm const& o) {
    return Vec3<Length>{MilliMeterF64{o.right}, MilliMeterF64{o.forward}, MilliMeterF64{o.up}};
}

// `|b - a|` of the right `k_forearm` part of `suitCoreBody(suit)`.
Length coreForearmLength(suit::SuitType suit) {
    for (BodyPart const& part : suitCoreBody(suit)) {
        if (part.side == BodySide::k_right && part.kind == BodyPartKind::k_forearm) {
            return magnitude(jointPoint(part.b) - jointPoint(part.a));
        }
    }
    ADD_FAILURE() << "no right forearm";
    return 0.0 * mm;
}

// Distance from `p` to the line through `hull.elbow` along `hull.axis`.
Length distanceToAxis(ForearmHull const& hull, Vec3<Length> const& p) {
    Vec3<Length> const d = p - hull.elbow;
    return magnitude(d - hull.axis * dot(d, hull.axis));
}

TEST(ForearmHullTest, StartsAtTheSkeletonsForearmJointWithAUnitAxisAndAnOrthogonalUnitSide) {
    for (suit::SuitType const suit : k_suits) {
        for (BodySide const side : k_sides) {
            SCOPED_TRACE(std::string(suit::name(suit)) +
                         (side == BodySide::k_left ? " left" : " right"));
            ForearmHull const hull = forearmHull(suit, side);
            Bone const bone =
                side == BodySide::k_left ? Bone::k_left_forearm : Bone::k_right_forearm;
            Vec3<Length> const joint =
                jointPoint(suitSkeleton(suit).joint[static_cast<std::size_t>(bone)]);
            EXPECT_QUANTITY_NEAR(joint.x, hull.elbow.x, k_tol);
            EXPECT_QUANTITY_NEAR(joint.y, hull.elbow.y, k_tol);
            EXPECT_QUANTITY_NEAR(joint.z, hull.elbow.z, k_tol);
            EXPECT_NEAR(magnitude(hull.axis), 1.0, 1e-12);
            EXPECT_NEAR(magnitude(hull.side), 1.0, 1e-12);
            EXPECT_NEAR(dot(hull.axis, hull.side), 0.0, 1e-12);
        }
    }
}

TEST(ForearmHullTest, TheFrontEdgeLiesInsideTheCoreForearmAndTheHullTapersTowardIt) {
    for (suit::SuitType const suit : k_suits) {
        for (BodySide const side : k_sides) {
            SCOPED_TRACE(std::string(suit::name(suit)) +
                         (side == BodySide::k_left ? " left" : " right"));
            ForearmHull const hull = forearmHull(suit, side);
            EXPECT_GT(hull.front_along, 0.0 * mm);
            EXPECT_LT(hull.front_along, coreForearmLength(suit));
            EXPECT_LT(hull.front_outer_radius, hull.elbow_outer_radius);
            EXPECT_GT(hull.thickness, 0.0 * mm);
        }
    }
}

// The ridge side is outward (toward the arm's own side) and down.
TEST(ForearmHullTest, TheSidePointsOutwardAndDown) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const right = forearmHull(suit, BodySide::k_right);
        ForearmHull const left = forearmHull(suit, BodySide::k_left);
        EXPECT_LT(right.side.z, 0.0) << suit::name(suit);
        EXPECT_LT(left.side.z, 0.0) << suit::name(suit);
        EXPECT_GT(dot(right.side, Vec3<double>{1.0, 0.0, -1.0}), 0.0) << suit::name(suit);
        EXPECT_GT(dot(left.side, Vec3<double>{-1.0, 0.0, -1.0}), 0.0) << suit::name(suit);
    }
}

TEST(ForearmHullTest, TheLeftHullIsTheRightOneMirroredInX) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ForearmHull const r = forearmHull(suit, BodySide::k_right);
        ForearmHull const l = forearmHull(suit, BodySide::k_left);
        EXPECT_QUANTITY_EQ(-r.elbow.x, l.elbow.x);
        EXPECT_QUANTITY_EQ(r.elbow.y, l.elbow.y);
        EXPECT_QUANTITY_EQ(r.elbow.z, l.elbow.z);
        EXPECT_EQ(-r.axis.x, l.axis.x);
        EXPECT_EQ(r.axis.y, l.axis.y);
        EXPECT_EQ(r.axis.z, l.axis.z);
        EXPECT_EQ(-r.side.x, l.side.x);
        EXPECT_EQ(r.side.y, l.side.y);
        EXPECT_EQ(r.side.z, l.side.z);
        EXPECT_QUANTITY_EQ(r.front_along, l.front_along);
        EXPECT_QUANTITY_EQ(r.elbow_outer_radius, l.elbow_outer_radius);
        EXPECT_QUANTITY_EQ(r.front_outer_radius, l.front_outer_radius);
        EXPECT_QUANTITY_EQ(r.thickness, l.thickness);
        EXPECT_QUANTITY_EQ(r.tip, l.tip);
    }
}

TEST(ForearmHullTest, IsDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const a = forearmHull(suit, BodySide::k_right);
        ForearmHull const b = forearmHull(suit, BodySide::k_right);
        EXPECT_QUANTITY_EQ(a.elbow.x, b.elbow.x);
        EXPECT_EQ(a.axis.y, b.axis.y);
        EXPECT_EQ(a.side.z, b.side.z);
        EXPECT_QUANTITY_EQ(a.front_along, b.front_along);
    }
}

// --- forearmRidgePoint / Direction / Normal ---

TEST(ForearmRidgePointTest, IsLinearInAlong) {
    for (suit::SuitType const suit : k_suits) {
        for (BodySide const side : k_sides) {
            ForearmHull const hull = forearmHull(suit, side);
            Length const f = hull.front_along;
            for (Length const a : std::array<Length, 5>{-hull.tip, 0.0 * mm, f * 0.3, f, f * 1.4}) {
                for (Length const b : std::array<Length, 3>{-hull.tip, f * 0.5, f * 1.2}) {
                    Vec3<Length> const pa = forearmRidgePoint(hull, a);
                    Vec3<Length> const pb = forearmRidgePoint(hull, b);
                    Vec3<Length> const mid = forearmRidgePoint(hull, (a + b) * 0.5);
                    Vec3<Length> const want = pa + (pb - pa) * 0.5;
                    EXPECT_QUANTITY_NEAR(want.x, mid.x, k_tol) << suit::name(suit);
                    EXPECT_QUANTITY_NEAR(want.y, mid.y, k_tol) << suit::name(suit);
                    EXPECT_QUANTITY_NEAR(want.z, mid.z, k_tol) << suit::name(suit);
                }
            }
        }
    }
}

TEST(ForearmRidgePointTest, LiesTheOuterRadiusFromTheAxisAtTheElbowAndAtTheFrontEdge) {
    for (suit::SuitType const suit : k_suits) {
        for (BodySide const side : k_sides) {
            SCOPED_TRACE(suit::name(suit));
            ForearmHull const hull = forearmHull(suit, side);
            Vec3<Length> const at_elbow = forearmRidgePoint(hull, 0.0 * mm);
            Vec3<Length> const at_front = forearmRidgePoint(hull, hull.front_along);
            EXPECT_QUANTITY_NEAR(hull.elbow_outer_radius, distanceToAxis(hull, at_elbow), k_tol);
            EXPECT_QUANTITY_NEAR(hull.front_outer_radius, distanceToAxis(hull, at_front), k_tol);
            // Along the axis by exactly `along` from the elbow, off it along `side`.
            EXPECT_QUANTITY_NEAR(dot(at_front - hull.elbow, hull.axis), hull.front_along, k_tol);
            EXPECT_QUANTITY_NEAR(dot(at_elbow - hull.elbow, hull.axis), 0.0 * mm, k_tol);
            EXPECT_GT(dot(at_elbow - hull.elbow, hull.side), 0.0 * mm);
        }
    }
}

TEST(ForearmRidgeDirectionTest, IsUnitAlongTheRidgeAndPointsTowardTheWrist) {
    for (suit::SuitType const suit : k_suits) {
        for (BodySide const side : k_sides) {
            ForearmHull const hull = forearmHull(suit, side);
            Vec3<double> const v = forearmRidgeDirection(hull);
            EXPECT_NEAR(magnitude(v), 1.0, 1e-12) << suit::name(suit);
            EXPECT_GT(dot(v, hull.axis), 0.0) << suit::name(suit);
            Vec3<Length> const chord = forearmRidgePoint(hull, hull.front_along * 0.7) -
                                       forearmRidgePoint(hull, -hull.tip);
            EXPECT_NEAR(dot(normalized(chord), v), 1.0, 1e-9) << suit::name(suit);
        }
    }
}

TEST(ForearmRidgeNormalTest, IsUnitOrthogonalToTheRidgeOutwardAndInTheAxisSidePlane) {
    for (suit::SuitType const suit : k_suits) {
        for (BodySide const side : k_sides) {
            SCOPED_TRACE(suit::name(suit));
            ForearmHull const hull = forearmHull(suit, side);
            Vec3<double> const n = forearmRidgeNormal(hull);
            EXPECT_NEAR(magnitude(n), 1.0, 1e-12);
            EXPECT_NEAR(dot(n, forearmRidgeDirection(hull)), 0.0, 1e-12);
            EXPECT_GT(dot(n, hull.side), 0.0);
            EXPECT_NEAR(dot(n, cross(hull.axis, hull.side)), 0.0, 1e-12);
        }
    }
}

}  // namespace
}  // namespace unbound
