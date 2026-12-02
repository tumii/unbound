/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/suit/thruster_field.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <numbers>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

// Test contract: the 26 jet directions and the forbidden mask per suit and role.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

bool isMain(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
}

/// \brief Whether `suit` has `role`.
bool hasRole(suit::SuitType suit, ThrusterRole role) {
    auto const [roles, count] = thrusterRoles(suit);
    return std::find(roles.begin(), roles.begin() + static_cast<std::ptrdiff_t>(count), role) !=
           roles.begin() + static_cast<std::ptrdiff_t>(count);
}

/// \brief Whether (`suit`, `role`, `d`) is in `k_main_field_exceptions`.
bool isException(suit::SuitType suit, ThrusterRole role, JetDirection d) {
    return std::any_of(k_main_field_exceptions.begin(), k_main_field_exceptions.end(),
                       [&](MainFieldException const& e) {
                           return e.suit == suit && e.role == role && e.jet == d;
                       });
}

/// \brief The role predicates as the Doxygen of thrusterForbiddenMask states them.
bool documentedForbidden(suit::SuitType suit, ThrusterRole role, JetDirection d) {
    int const o = d.out;
    int const f = d.forward;
    int const u = d.up;
    switch (role) {
        case ThrusterRole::k_main_lower:
        case ThrusterRole::k_main_lower_outer:
        case ThrusterRole::k_main_rear:
        case ThrusterRole::k_main_upper:
            return !(u == -1 || f == -1 || (o == 1 && f == 0 && u == 0)) ||
                   isException(suit, role, d);
        case ThrusterRole::k_shoulder:
            return o == -1 && f != -1;
        case ThrusterRole::k_waist:
            return !(o == 1 || (o >= 0 && (f == -1 || u == -1)) || (o == 0 && f == 1 && u == 0));
        case ThrusterRole::k_heel_outer:
            return f >= 0 && u >= 0 && o <= 0;
        case ThrusterRole::k_heel_inner:
            return f >= 0 && u >= 0;
    }
    return false;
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
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            ThrusterRole const role = roles[q];
            U32 const mask = thrusterForbiddenMask(suit, role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                EXPECT_EQ(bit(mask, k), documentedForbidden(suit, role, k_jet_directions[k]))
                    << static_cast<int>(role) << " k " << k;
            }
            for (std::size_t k = k_jet_direction_count; k < 32; ++k) {
                EXPECT_FALSE(bit(mask, k)) << static_cast<int>(role) << " k " << k;
            }
        }
    }
}

TEST(ThrusterForbiddenMaskTest, DownAndDownBackAreAllowedForEveryRole) {
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            U32 const mask = thrusterForbiddenMask(suit, roles[q]);
            EXPECT_FALSE(bit(mask, indexOf(0, 0, -1))) << static_cast<int>(roles[q]);
            EXPECT_FALSE(bit(mask, indexOf(0, -1, -1))) << static_cast<int>(roles[q]);
        }
    }
}

TEST(ThrusterForbiddenMaskTest, MainsAllowEveryDownwardAndBackwardDirectionAndStraightOut) {
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            ThrusterRole const role = roles[q];
            if (!isMain(role)) continue;
            U32 const mask = thrusterForbiddenMask(suit, role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                JetDirection const d = k_jet_directions[k];
                bool const in_rule =
                    d.up == -1 || d.forward == -1 || (d.out == 1 && d.forward == 0 && d.up == 0);
                EXPECT_EQ(!bit(mask, k), in_rule && !isException(suit, role, d))
                    << static_cast<int>(role) << " on " << static_cast<int>(suit) << " k " << k;
            }
        }
    }
}

TEST(ThrusterForbiddenMaskTest, MainsForbidEveryUpwardNonBackwardDirection) {
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            if (!isMain(roles[q])) continue;
            U32 const mask = thrusterForbiddenMask(suit, roles[q]);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                JetDirection const d = k_jet_directions[k];
                if (d.forward >= 0 && d.up >= 0 && !(d.out == 1 && d.forward == 0 && d.up == 0)) {
                    EXPECT_TRUE(bit(mask, k)) << k;
                }
            }
        }
    }
}

TEST(MainFieldExceptionsTest, HoldTheThreeDecidedPairsOnMainRolesOfTheirSuit) {
    using S = suit::SuitType;
    using R = ThrusterRole;
    EXPECT_TRUE(isException(S::k_medium, R::k_main_upper, {-1, 1, -1}));
    EXPECT_TRUE(isException(S::k_heavy, R::k_main_rear, {-1, 1, -1}));
    EXPECT_TRUE(isException(S::k_heavy, R::k_main_rear, {0, 1, -1}));
    for (MainFieldException const& e : k_main_field_exceptions) {
        EXPECT_TRUE(isMain(e.role));
        EXPECT_TRUE(hasRole(e.suit, e.role));
    }
}

TEST(MainFieldExceptionsTest, EachExceptionIsForbiddenThoughTheMainRuleAllowsIt) {
    for (MainFieldException const& e : k_main_field_exceptions) {
        bool const in_rule = e.jet.up == -1 || e.jet.forward == -1 ||
                             (e.jet.out == 1 && e.jet.forward == 0 && e.jet.up == 0);
        EXPECT_TRUE(in_rule);
        std::size_t const k = indexOf(e.jet.out, e.jet.forward, e.jet.up);
        EXPECT_TRUE(bit(thrusterForbiddenMask(e.suit, e.role), k));
    }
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

int allowedCount(U32 mask) {
    int n = 0;
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) n += bit(mask, k) ? 0 : 1;
    return n;
}

std::size_t exceptionCount(suit::SuitType suit, ThrusterRole role) {
    return static_cast<std::size_t>(std::count_if(
        k_main_field_exceptions.begin(), k_main_field_exceptions.end(),
        [&](MainFieldException const& e) { return e.suit == suit && e.role == role; }));
}

// The allowed counts the Doxygen states per role: a main allows 16 less its exceptions.
TEST(ThrusterForbiddenMaskTest, EachRoleAllowsItsDocumentedCount) {
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            ThrusterRole const role = roles[q];
            int expected = 0;
            switch (role) {
                case ThrusterRole::k_main_lower:
                case ThrusterRole::k_main_lower_outer:
                case ThrusterRole::k_main_rear:
                case ThrusterRole::k_main_upper:
                    expected = 16 - static_cast<int>(exceptionCount(suit, role));
                    break;
                case ThrusterRole::k_waist:
                    expected = 15;
                    break;
                case ThrusterRole::k_shoulder:
                    expected = 20;
                    break;
                case ThrusterRole::k_heel_outer:
                    expected = 19;
                    break;
                case ThrusterRole::k_heel_inner:
                    expected = 15;
                    break;
            }
            EXPECT_EQ(allowedCount(thrusterForbiddenMask(suit, role)), expected)
                << static_cast<int>(role) << " on " << static_cast<int>(suit);
        }
    }
}

// Every suit, also one without the role: the shoulder fires along no direction with an inward
// part unless it also points back.
TEST(ThrusterForbiddenMaskTest, TheShoulderAllowsNoInwardJetExceptInwardBack) {
    for (suit::SuitType const suit : k_suits) {
        U32 const mask = thrusterForbiddenMask(suit, ThrusterRole::k_shoulder);
        for (int f = -1; f <= 1; ++f) {
            for (int u = -1; u <= 1; ++u) {
                EXPECT_EQ(bit(mask, indexOf(-1, f, u)), f != -1) << f << " " << u;
            }
        }
        EXPECT_EQ(allowedCount(mask), 20);
    }
}

TEST(ThrusterForbiddenMaskTest, TheShoulderAllowsForwardDownAndEveryOutwardJet) {
    for (suit::SuitType const suit : k_suits) {
        U32 const mask = thrusterForbiddenMask(suit, ThrusterRole::k_shoulder);
        EXPECT_FALSE(bit(mask, indexOf(0, 1, -1)));
        for (int f = -1; f <= 1; ++f) {
            for (int u = -1; u <= 1; ++u) EXPECT_FALSE(bit(mask, indexOf(1, f, u)));
        }
    }
}

TEST(ThrusterForbiddenMaskTest, TheWaistForbidsForwardUpAndInwardBackButAllowsStraightForward) {
    for (suit::SuitType const suit : k_suits) {
        U32 const mask = thrusterForbiddenMask(suit, ThrusterRole::k_waist);
        EXPECT_TRUE(bit(mask, indexOf(0, 1, 1)));
        for (int u = -1; u <= 1; ++u) EXPECT_TRUE(bit(mask, indexOf(-1, -1, u))) << u;
        EXPECT_FALSE(bit(mask, indexOf(0, 1, 0)));
        for (int f = -1; f <= 1; ++f) {
            for (int u = -1; u <= 1; ++u) EXPECT_FALSE(bit(mask, indexOf(1, f, u)));
        }
        EXPECT_EQ(allowedCount(mask), 15);
    }
}

// The heel fields hold on every suit, also one without the role.
TEST(ThrusterForbiddenMaskTest, TheHeelCountsHoldOnEverySuitAndAgreeAcrossSuits) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(allowedCount(thrusterForbiddenMask(suit, ThrusterRole::k_heel_outer)), 19);
        EXPECT_EQ(allowedCount(thrusterForbiddenMask(suit, ThrusterRole::k_heel_inner)), 15);
        for (ThrusterRole const role : {ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner}) {
            EXPECT_EQ(thrusterForbiddenMask(suit, role),
                      thrusterForbiddenMask(suit::SuitType::k_light, role));
        }
    }
}

TEST(ThrusterForbiddenMaskTest, MasksDifferBetweenSuitsOnlyByTheMainExceptions) {
    for (suit::SuitType const a : k_suits) {
        for (suit::SuitType const b : k_suits) {
            auto const [roles, count] = thrusterRoles(a);
            for (std::size_t q = 0; q < count; ++q) {
                ThrusterRole const role = roles[q];
                if (!hasRole(b, role)) continue;
                U32 const ma = thrusterForbiddenMask(a, role);
                U32 const mb = thrusterForbiddenMask(b, role);
                for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                    JetDirection const d = k_jet_directions[k];
                    if (isException(a, role, d) || isException(b, role, d)) continue;
                    EXPECT_EQ(bit(ma, k), bit(mb, k)) << static_cast<int>(role) << " k " << k;
                }
            }
        }
    }
}

TEST(ThrusterForbiddenMaskTest, StraightOutIsAllowedForEveryMainRole) {
    std::size_t const out = indexOf(1, 0, 0);
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            if (!isMain(roles[q])) continue;
            EXPECT_FALSE(bit(thrusterForbiddenMask(suit, roles[q]), out))
                << static_cast<int>(roles[q]) << " on " << static_cast<int>(suit);
        }
    }
}

TEST(ThrusterForbiddenMaskTest, ForwardIsAllowedOnlyForShoulderAndWaist) {
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            ThrusterRole const r = roles[q];
            bool const allowed = r == ThrusterRole::k_shoulder || r == ThrusterRole::k_waist;
            EXPECT_EQ(!bit(thrusterForbiddenMask(suit, r), indexOf(0, 1, 0)), allowed)
                << static_cast<int>(r);
        }
    }
}

TEST(ThrusterForbiddenMaskTest, StraightUpIsAllowedOnlyForTheShoulder) {
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            ThrusterRole const r = roles[q];
            EXPECT_EQ(!bit(thrusterForbiddenMask(suit, r), indexOf(0, 0, 1)),
                      r == ThrusterRole::k_shoulder)
                << static_cast<int>(r);
        }
    }
}

TEST(ThrusterForbiddenMaskTest, NoRoleAllowsStraightInward) {
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            EXPECT_TRUE(bit(thrusterForbiddenMask(suit, roles[q]), indexOf(-1, 0, 0)))
                << static_cast<int>(roles[q]);
        }
    }
}

void expectVecEq(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_DOUBLE_EQ(a.x, b.x);
    EXPECT_DOUBLE_EQ(a.y, b.y);
    EXPECT_DOUBLE_EQ(a.z, b.z);
}

constexpr std::array<ThrusterRole, 2> k_heel_roles = {ThrusterRole::k_heel_outer,
                                                      ThrusterRole::k_heel_inner};

/// \brief A deterministic spread of directions over every octant, with zero components.
std::array<Vec3<double>, 27 * 2> sampledDirections() {
    std::array<Vec3<double>, 27 * 2> out{};
    std::size_t n = 0;
    for (int a = -1; a <= 1; ++a) {
        for (int b = -1; b <= 1; ++b) {
            for (int c = -1; c <= 1; ++c) {
                out[n++] = Vec3<double>{0.7 * a + 0.1, -1.3 * b + 0.05, 0.9 * c - 0.2};
                out[n++] = Vec3<double>{2.0 * a, 0.5 * b, 1.5 * c + 0.3};
            }
        }
    }
    return out;
}

TEST(HeelHullNearestTest, OuterKeepsAPointInsideItsOctant) {
    expectVecEq(heelHullNearest(ThrusterRole::k_heel_outer, {2.0, -3.0, -1.0}), {2.0, -3.0, -1.0});
}

TEST(HeelHullNearestTest, OuterDropsTheForwardPart) {
    expectVecEq(heelHullNearest(ThrusterRole::k_heel_outer, {1.0, 2.0, -1.0}), {1.0, 0.0, -1.0});
}

TEST(HeelHullNearestTest, OuterMapsInwardForwardUpToZero) {
    expectVecEq(heelHullNearest(ThrusterRole::k_heel_outer, {-1.0, 1.0, 1.0}), {0.0, 0.0, 0.0});
}

TEST(HeelHullNearestTest, InnerDropsTheOutwardPart) {
    expectVecEq(heelHullNearest(ThrusterRole::k_heel_inner, {2.0, -3.0, -1.0}), {0.0, -3.0, -1.0});
}

TEST(HeelHullNearestTest, InnerMapsForwardUpToZero) {
    expectVecEq(heelHullNearest(ThrusterRole::k_heel_inner, {0.0, 1.0, 1.0}), {0.0, 0.0, 0.0});
}

TEST(HeelHullNearestTest, IsAnOrthogonalProjectionNoLongerThanItsInput) {
    for (ThrusterRole const role : k_heel_roles) {
        for (Vec3<double> const& w : sampledDirections()) {
            Vec3<double> const p = heelHullNearest(role, w);
            EXPECT_NEAR(dot(w - p, p), 0.0, 1e-12) << static_cast<int>(role);
            EXPECT_LE(dot(p, p), dot(w, w)) << static_cast<int>(role);
        }
    }
}

TEST(HeelHullNearestTest, IsScaleEquivariant) {
    for (ThrusterRole const role : k_heel_roles) {
        for (Vec3<double> const& w : sampledDirections()) {
            Vec3<double> const scaled = heelHullNearest(role, w * 3.0);
            Vec3<double> const p = heelHullNearest(role, w);
            EXPECT_NEAR(scaled.x, 3.0 * p.x, 1e-12);
            EXPECT_NEAR(scaled.y, 3.0 * p.y, 1e-12);
            EXPECT_NEAR(scaled.z, 3.0 * p.z, 1e-12);
        }
    }
}

TEST(HeelHullNearestTest, IsUsableInAConstantExpression) {
    constexpr Vec3<double> k_p = heelHullNearest(ThrusterRole::k_heel_outer, {1.0, 2.0, -1.0});
    static_assert(k_p.x == 1.0 && k_p.y == 0.0 && k_p.z == -1.0);
    SUCCEED();
}

}  // namespace
}  // namespace unbound
