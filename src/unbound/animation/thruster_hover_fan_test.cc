/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/thruster_hover_fan.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>

#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound {
namespace {

constexpr std::array<ThrusterRole, 8> k_roles = {
    ThrusterRole::k_main_lower, ThrusterRole::k_main_upper, ThrusterRole::k_main_lower_outer,
    ThrusterRole::k_main_rear,  ThrusterRole::k_shoulder,   ThrusterRole::k_waist,
    ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner};
constexpr std::array<ThrusterSide, 2> k_sides = {ThrusterSide::k_left, ThrusterSide::k_right};

double sigmaOf(ThrusterSide side) { return side == ThrusterSide::k_right ? 1.0 : -1.0; }

TEST(ThrusterHoverFanAxisTest, EveryAxisIsUnit) {
    for (ThrusterRole const role : k_roles) {
        for (ThrusterSide const side : k_sides) {
            Vec3<double> const v = thrusterHoverFanAxis(role, side);
            EXPECT_NEAR(dot(v, v), 1.0, 1e-12) << static_cast<int>(role);
        }
    }
}

TEST(ThrusterHoverFanAxisTest, NoAxisHasAForwardComponent) {
    for (ThrusterRole const role : k_roles) {
        for (ThrusterSide const side : k_sides) {
            EXPECT_EQ(thrusterHoverFanAxis(role, side).y, 0.0) << static_cast<int>(role);
        }
    }
}

TEST(ThrusterHoverFanAxisTest, TwinsMirrorInRight) {
    for (ThrusterRole const role : k_roles) {
        Vec3<double> const l = thrusterHoverFanAxis(role, ThrusterSide::k_left);
        Vec3<double> const r = thrusterHoverFanAxis(role, ThrusterSide::k_right);
        EXPECT_EQ(l.x, -r.x) << static_cast<int>(role);
        EXPECT_EQ(l.y, r.y) << static_cast<int>(role);
        EXPECT_EQ(l.z, r.z) << static_cast<int>(role);
    }
}

TEST(ThrusterHoverFanAxisTest, OnlyTheShoulderPointsUpAndTheWaistIsLevel) {
    for (ThrusterRole const role : k_roles) {
        for (ThrusterSide const side : k_sides) {
            double const up = thrusterHoverFanAxis(role, side).z;
            if (role == ThrusterRole::k_shoulder) {
                EXPECT_GT(up, 0.0);
            } else if (role == ThrusterRole::k_waist) {
                EXPECT_EQ(up, 0.0);
            } else {
                EXPECT_LT(up, 0.0) << static_cast<int>(role);
            }
        }
    }
}

TEST(ThrusterHoverFanAxisTest, EveryRoleButTheInnerHeelPointsAwayFromTheBody) {
    for (ThrusterRole const role : k_roles) {
        for (ThrusterSide const side : k_sides) {
            double const out = sigmaOf(side) * thrusterHoverFanAxis(role, side).x;
            if (role == ThrusterRole::k_heel_inner) {
                EXPECT_LT(out, 0.0);
            } else {
                EXPECT_GT(out, 0.0) << static_cast<int>(role);
            }
        }
    }
}

TEST(ThrusterHoverFanAxisTest, TheMainsSpreadFurtherFromStraightDownRearLowerUpperLowerOuter) {
    constexpr std::array<ThrusterRole, 4> k_mains = {
        ThrusterRole::k_main_rear, ThrusterRole::k_main_lower, ThrusterRole::k_main_upper,
        ThrusterRole::k_main_lower_outer};
    Vec3<double> const down{0.0, 0.0, -1.0};
    for (ThrusterSide const side : k_sides) {
        for (std::size_t k = 1; k < k_mains.size(); ++k) {
            double const before = std::acos(dot(thrusterHoverFanAxis(k_mains[k - 1], side), down));
            double const after = std::acos(dot(thrusterHoverFanAxis(k_mains[k], side), down));
            EXPECT_LT(before, after) << k;
        }
    }
}

}  // namespace
}  // namespace unbound
