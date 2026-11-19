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

/// \brief The role predicates as the Doxygen of thrusterForbiddenMask states them.
bool documentedForbidden(suit::SuitType suit, ThrusterRole role, JetDirection d) {
    int const o = d.out;
    int const f = d.forward;
    int const u = d.up;
    bool const outermost =
        role == ThrusterRole::k_main_lower_outer ||
        (role == ThrusterRole::k_main_lower && !hasRole(suit, ThrusterRole::k_main_lower_outer));
    switch (role) {
        case ThrusterRole::k_main_lower:
        case ThrusterRole::k_main_lower_outer:
            return u == 1 || f == 1 || (f == 0 && u == 0 && (o == -1 || !outermost));
        case ThrusterRole::k_main_rear:
            return u == 1 || f == 1 || (f == 0 && u == 0);
        case ThrusterRole::k_main_upper:
            return u == 1 || f == 1 || o == -1;
        case ThrusterRole::k_shoulder:
            return o == -1 || (f == 1 && u == -1);
        case ThrusterRole::k_waist:
            return o == -1 || u == 1 || (f == 1 && u == -1);
        case ThrusterRole::k_heel_outer:
            return f == 1 || (o == -1 && (f == 0 || hasRole(suit, ThrusterRole::k_heel_inner))) ||
                   (o == 0 && f == 0 && u == 1);
        case ThrusterRole::k_heel_inner:
            return o == -1 || u == 1 || (o == 0 && f == -1 && u == 0);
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

TEST(ThrusterForbiddenMaskTest, MainsForbidEveryUpOrForwardDirection) {
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            if (!isMain(roles[q])) continue;
            U32 const mask = thrusterForbiddenMask(suit, roles[q]);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                JetDirection const d = k_jet_directions[k];
                if (d.up == 1 || d.forward == 1) EXPECT_TRUE(bit(mask, k)) << k;
            }
        }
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

// The allowed counts the Doxygen states per role (bottom row 10 when outermost, else 9).
TEST(ThrusterForbiddenMaskTest, EachRoleAllowsItsDocumentedCount) {
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        bool const has_outer = hasRole(suit, ThrusterRole::k_main_lower_outer);
        for (std::size_t q = 0; q < count; ++q) {
            ThrusterRole const role = roles[q];
            int expected = 0;
            switch (role) {
                case ThrusterRole::k_main_lower:
                    expected = has_outer ? 9 : 10;
                    break;
                case ThrusterRole::k_main_lower_outer:
                    expected = 10;
                    break;
                case ThrusterRole::k_main_rear:
                case ThrusterRole::k_waist:
                    expected = 9;
                    break;
                case ThrusterRole::k_main_upper:
                    expected = 7;
                    break;
                case ThrusterRole::k_shoulder:
                    expected = 15;
                    break;
                case ThrusterRole::k_heel_outer:
                    expected = hasRole(suit, ThrusterRole::k_heel_inner) ? 10 : 13;
                    break;
                case ThrusterRole::k_heel_inner:
                    expected = 10;
                    break;
            }
            EXPECT_EQ(allowedCount(thrusterForbiddenMask(suit, role)), expected)
                << static_cast<int>(role) << " on " << static_cast<int>(suit);
        }
    }
}

TEST(ThrusterForbiddenMaskTest, OnlyTheBottomRowRolesDifferBetweenSuits) {
    for (suit::SuitType const a : k_suits) {
        for (suit::SuitType const b : k_suits) {
            auto const [roles, count] = thrusterRoles(a);
            for (std::size_t q = 0; q < count; ++q) {
                ThrusterRole const role = roles[q];
                if (!hasRole(b, role) || role == ThrusterRole::k_main_lower ||
                    role == ThrusterRole::k_main_lower_outer ||
                    role == ThrusterRole::k_heel_outer) {
                    continue;
                }
                EXPECT_EQ(thrusterForbiddenMask(a, role), thrusterForbiddenMask(b, role))
                    << static_cast<int>(role);
            }
        }
    }
    EXPECT_NE(thrusterForbiddenMask(suit::SuitType::k_light, ThrusterRole::k_main_lower),
              thrusterForbiddenMask(suit::SuitType::k_heavy, ThrusterRole::k_main_lower));
    EXPECT_NE(thrusterForbiddenMask(suit::SuitType::k_medium, ThrusterRole::k_heel_outer),
              thrusterForbiddenMask(suit::SuitType::k_heavy, ThrusterRole::k_heel_outer));
}

// A paired rear foot orb forbids exactly the three inward-backward directions an unpaired one
// allows; every other bit agrees.
TEST(ThrusterForbiddenMaskTest, PairingTheRearFootOrbForbidsExactlyTheThreeInwardBackwardOnes) {
    auto const paired = thrusterForbiddenMask(suit::SuitType::k_heavy, ThrusterRole::k_heel_outer);
    auto const lone = thrusterForbiddenMask(suit::SuitType::k_medium, ThrusterRole::k_heel_outer);
    int differing = 0;
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        bool const p = ((paired >> k) & 1U) != 0;
        bool const l = ((lone >> k) & 1U) != 0;
        JetDirection const d = k_jet_directions[k];
        bool const inward_backward = d.out == -1 && d.forward == -1;
        EXPECT_EQ(p != l, inward_backward) << k;
        if (inward_backward) {
            EXPECT_TRUE(p) << k;
            EXPECT_FALSE(l) << k;
        }
        differing += p != l ? 1 : 0;
    }
    EXPECT_EQ(differing, 3);
}

TEST(ThrusterForbiddenMaskTest, StraightOutIsAllowedForTheOutermostBottomRowAndTheUpperOnly) {
    std::size_t const out = indexOf(1, 0, 0);
    using S = suit::SuitType;
    using R = ThrusterRole;
    EXPECT_FALSE(bit(thrusterForbiddenMask(S::k_light, R::k_main_lower), out));
    EXPECT_FALSE(bit(thrusterForbiddenMask(S::k_medium, R::k_main_lower), out));
    EXPECT_TRUE(bit(thrusterForbiddenMask(S::k_heavy, R::k_main_lower), out));
    EXPECT_FALSE(bit(thrusterForbiddenMask(S::k_heavy, R::k_main_lower_outer), out));
    EXPECT_TRUE(bit(thrusterForbiddenMask(S::k_heavy, R::k_main_rear), out));
    EXPECT_FALSE(bit(thrusterForbiddenMask(S::k_medium, R::k_main_upper), out));
    EXPECT_FALSE(bit(thrusterForbiddenMask(S::k_heavy, R::k_main_upper), out));
}

TEST(ThrusterForbiddenMaskTest, ForwardIsAllowedOnlyForShoulderWaistAndOuterFoot) {
    for (suit::SuitType const suit : k_suits) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) {
            ThrusterRole const r = roles[q];
            bool const allowed = r == ThrusterRole::k_shoulder || r == ThrusterRole::k_waist ||
                                 r == ThrusterRole::k_heel_inner;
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

}  // namespace
}  // namespace unbound
