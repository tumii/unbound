#include "unbound/modelling/suit/thruster_field.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// PLAN-thruster-orbs test contract: the 26 jet directions and the forbidden mask per role.
namespace unbound {
namespace {

constexpr std::array<ThrusterRole, 8> k_roles = {
    ThrusterRole::k_main_lower,       ThrusterRole::k_main_upper, ThrusterRole::k_main_lower_outer,
    ThrusterRole::k_main_upper_outer, ThrusterRole::k_shoulder,   ThrusterRole::k_hip,
    ThrusterRole::k_ankle_outer,      ThrusterRole::k_ankle_inner};

bool isMain(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_upper_outer;
}

/// \brief The role predicates as the Doxygen of thrusterForbiddenMask states them.
bool documentedForbidden(ThrusterRole role, JetDirection d) {
    int const o = d.out;
    int const f = d.forward;
    int const u = d.up;
    bool const opposite = o == -1 && f == 0 && u == 0;
    if (isMain(role)) return u == 1 || f == 1 || opposite;
    switch (role) {
        case ThrusterRole::k_shoulder:
            return opposite || (f == 1 && (u == -1 || o == -1)) ||
                   (o == -1 && ((f == 0 && u == -1) || (f == -1 && u == -1) ||
                                (f == -1 && u == 0) || (f == 0 && u == 1)));
        case ThrusterRole::k_hip:
            return opposite || (f == 1 && (u != 0 || o == -1));
        case ThrusterRole::k_ankle_outer:
            return u == 1 || opposite || (f == 1 && o == -1);
        case ThrusterRole::k_ankle_inner:
            return u == 1 || f == 1 || (f == 0 && u == 0);
        default:
            return false;
    }
}

std::size_t indexOf(int o, int f, int u) {
    std::size_t const raw = static_cast<std::size_t>((9 * (o + 1)) + (3 * (f + 1)) + (u + 1));
    return raw > 13 ? raw - 1 : raw;
}

bool bit(U32 mask, std::size_t k) { return ((mask >> k) & 1U) != 0; }

TEST(JetDirectionsTest, AreTwentySixDistinctNonZeroTriplesOfMinusOneZeroOne) {
    ASSERT_EQ(k_jet_directions.size(), 26u);
    for (std::size_t i = 0; i < k_jet_directions.size(); ++i) {
        JetDirection const d = k_jet_directions[i];
        for (int const c :
             {static_cast<int>(d.out), static_cast<int>(d.forward), static_cast<int>(d.up)}) {
            EXPECT_TRUE(c >= -1 && c <= 1) << i;
        }
        EXPECT_FALSE(d.out == 0 && d.forward == 0 && d.up == 0) << i;
        for (std::size_t j = 0; j < i; ++j) EXPECT_NE(k_jet_directions[j], d) << i << " " << j;
    }
}

TEST(JetDirectionsTest, AreStrictlyIncreasingInLexicographicOutForwardUp) {
    for (std::size_t i = 1; i < k_jet_directions.size(); ++i) {
        JetDirection const a = k_jet_directions[i - 1];
        JetDirection const b = k_jet_directions[i];
        bool const less = a.out != b.out           ? a.out < b.out
                          : a.forward != b.forward ? a.forward < b.forward
                                                   : a.up < b.up;
        EXPECT_TRUE(less) << i;
    }
}

TEST(JetDirectionsTest, FollowTheDocumentedIndexFormula) {
    for (int o = -1; o <= 1; ++o) {
        for (int f = -1; f <= 1; ++f) {
            for (int u = -1; u <= 1; ++u) {
                if (o == 0 && f == 0 && u == 0) continue;
                std::size_t const k = indexOf(o, f, u);
                ASSERT_LT(k, k_jet_directions.size());
                EXPECT_EQ(k_jet_directions[k].out, o);
                EXPECT_EQ(k_jet_directions[k].forward, f);
                EXPECT_EQ(k_jet_directions[k].up, u);
            }
        }
    }
}

TEST(ThrusterForbiddenMaskTest, EveryBitIsTheRolesDocumentedPredicate) {
    for (ThrusterRole const role : k_roles) {
        U32 const mask = thrusterForbiddenMask(role);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            EXPECT_EQ(bit(mask, k), documentedForbidden(role, k_jet_directions[k]))
                << static_cast<int>(role) << " k " << k;
        }
        for (std::size_t k = k_jet_direction_count; k < 32; ++k) {
            EXPECT_FALSE(bit(mask, k)) << static_cast<int>(role) << " k " << k;
        }
    }
}

TEST(ThrusterForbiddenMaskTest, DownAndDownBackAreAllowedForEveryRole) {
    for (ThrusterRole const role : k_roles) {
        U32 const mask = thrusterForbiddenMask(role);
        EXPECT_FALSE(bit(mask, indexOf(0, 0, -1))) << static_cast<int>(role);
        EXPECT_FALSE(bit(mask, indexOf(0, -1, -1))) << static_cast<int>(role);
    }
}

TEST(ThrusterForbiddenMaskTest, MainsForbidEveryUpOrForwardDirection) {
    for (ThrusterRole const role : k_roles) {
        if (!isMain(role)) continue;
        U32 const mask = thrusterForbiddenMask(role);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            JetDirection const d = k_jet_directions[k];
            if (d.up == 1 || d.forward == 1) EXPECT_TRUE(bit(mask, k)) << k;
        }
    }
}

TEST(ThrusterForbiddenMaskTest, TheInnerAnkleForbidsBothHorizontalSideDirections) {
    U32 const mask = thrusterForbiddenMask(ThrusterRole::k_ankle_inner);
    EXPECT_TRUE(bit(mask, indexOf(1, 0, 0)));
    EXPECT_TRUE(bit(mask, indexOf(-1, 0, 0)));
}

/// \brief The documented consequence: no allowed jet direction is ever inside a forbidden one's
///   cone.
TEST(ThrusterForbiddenConeTest, NoOtherJetDirectionLiesInsideAJetDirectionsCone) {
    double const cone = static_cast<double>(k_thruster_forbidden_cone.numerical_value_in(deg)) *
                        std::numbers::pi / 180.0;
    for (std::size_t i = 0; i < k_jet_direction_count; ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            JetDirection const a = k_jet_directions[i];
            JetDirection const b = k_jet_directions[j];
            double const d = (a.out * b.out) + (a.forward * b.forward) + (a.up * b.up);
            double const la = std::sqrt((a.out * a.out) + (a.forward * a.forward) + (a.up * a.up));
            double const lb = std::sqrt((b.out * b.out) + (b.forward * b.forward) + (b.up * b.up));
            EXPECT_GE(std::acos(std::clamp(d / (la * lb), -1.0, 1.0)), cone) << i << " " << j;
        }
    }
}

}  // namespace
}  // namespace unbound
