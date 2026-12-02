/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// thruster_slide.hpp against its Doxygen: the slide and anchor tables' shape, the per-jet slide
// rule and the interpolated slide between jets. Distances are compared with the table rows, never
// as literals: the table is re-measured by hand.
#include "unbound/modelling/suit/thruster_slide.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <tuple>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<ThrusterSide, 2> k_sides = {ThrusterSide::k_left, ThrusterSide::k_right};
constexpr std::array<ThrusterRole, 4> k_main_roles = {
    ThrusterRole::k_main_lower, ThrusterRole::k_main_upper, ThrusterRole::k_main_lower_outer,
    ThrusterRole::k_main_rear};
constexpr std::array<ThrusterRole, 4> k_other_roles = {
    ThrusterRole::k_shoulder, ThrusterRole::k_waist, ThrusterRole::k_heel_outer,
    ThrusterRole::k_heel_inner};
constexpr double k_eps = 1e-9;

double sigmaOf(ThrusterSide side) { return side == ThrusterSide::k_left ? -1.0 : 1.0; }
double whole(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
V mmOf(FrameOffsetMm const& p) { return {whole(p.right), whole(p.forward), whole(p.up)}; }
double dot(V const& a, V const& b) { return (a.x * b.x) + (a.y * b.y) + (a.z * b.z); }
V cross(V const& a, V const& b) {
    return {(a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x)};
}
double norm(V const& a) { return std::sqrt(dot(a, a)); }
V add(V const& a, V const& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V sub(V const& a, V const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V scale(V const& a, double s) { return {a.x * s, a.y * s, a.z * s}; }

void expectNear(V const& a, V const& b, double tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

std::size_t jetIndex(JetDirection g) {
    auto const it = std::find(k_jet_directions.begin(), k_jet_directions.end(), g);
    return static_cast<std::size_t>(it - k_jet_directions.begin());
}

/// \brief The roles of `suit` as `thrusterRoles` lists them.
std::span<ThrusterRole const> rolesOf(suit::SuitType suit) {
    static auto const k_light = thrusterRoles(suit::SuitType::k_light);
    static auto const k_medium = thrusterRoles(suit::SuitType::k_medium);
    static auto const k_heavy = thrusterRoles(suit::SuitType::k_heavy);
    auto const& r = suit == suit::SuitType::k_light    ? k_light
                    : suit == suit::SuitType::k_medium ? k_medium
                                                       : k_heavy;
    return {r.first.data(), r.second};
}

bool hasRole(suit::SuitType suit, ThrusterRole role) {
    auto const roles = rolesOf(suit);
    return std::find(roles.begin(), roles.end(), role) != roles.end();
}

std::optional<I32> rowDistance(suit::SuitType suit, ThrusterRole role, JetDirection g) {
    for (JetSlide const& row : k_jet_slides) {
        if (row.suit == suit && row.role == role && row.jet == g) return row.distance_mm;
    }
    return std::nullopt;
}

bool roleHasRow(suit::SuitType suit, ThrusterRole role) {
    return std::any_of(k_jet_slides.begin(), k_jet_slides.end(),
                       [&](JetSlide const& r) { return r.suit == suit && r.role == role; });
}

bool isDownForward(JetDirection g) { return g.forward == 1 && g.up == -1; }

/// \brief Jet `g`'s direction for an orb on `side`: `(σ g.out, g.forward, g.up)`.
V jetDirection(JetDirection g, ThrusterSide side) {
    return {sigmaOf(side) * g.out, static_cast<double>(g.forward), static_cast<double>(g.up)};
}

/// \brief Calls `f(suit, role, side)` for every orb role of every suit on both sides.
template <typename F>
void forEveryOrb(F f) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterRole const role : rolesOf(suit)) {
            for (ThrusterSide const side : k_sides) f(suit, role, side);
        }
    }
}

/// \brief Non-jet sample directions; none is a multiple of a lattice jet.
constexpr std::array<V, 8> k_samples = {{{0.3, -0.7, 0.9},
                                         {-0.8, -0.2, 0.45},
                                         {0.1, 0.95, -0.6},
                                         {-0.55, 0.35, -1.0},
                                         {1.0, -0.15, 0.05},
                                         {-0.4, -1.0, -0.25},
                                         {0.65, 0.8, 0.2},
                                         {-0.9, 0.6, 0.7}}};

TEST(IsMainThruster, TrueForTheFourMainRolesOnly) {
    for (ThrusterRole const role : k_main_roles) EXPECT_TRUE(isMainThruster(role));
    for (ThrusterRole const role : k_other_roles) EXPECT_FALSE(isMainThruster(role));
}

TEST(MainJetSlides, EveryRowIsAMainOrShoulderRoleOfItsSuitWithAPositiveDistance) {
    for (JetSlide const& row : k_jet_slides) {
        EXPECT_TRUE(isMainThruster(row.role) || row.role == ThrusterRole::k_shoulder);
        EXPECT_TRUE(hasRole(row.suit, row.role));
        EXPECT_GT(row.distance_mm, 0);
        EXPECT_LT(jetIndex(row.jet), k_jet_direction_count);
    }
}

TEST(MainJetSlides, NoTwoRowsShareSuitRoleAndJet) {
    for (std::size_t i = 0; i < k_jet_slides.size(); ++i) {
        for (std::size_t j = i + 1; j < k_jet_slides.size(); ++j) {
            auto const& a = k_jet_slides[i];
            auto const& b = k_jet_slides[j];
            EXPECT_FALSE(a.suit == b.suit && a.role == b.role && a.jet == b.jet) << i << " " << j;
        }
    }
}

TEST(MainJetSlides, RowsAreOrderedBySuitRoleThenJetIndex) {
    auto const key = [](JetSlide const& r) {
        return std::make_tuple(static_cast<int>(r.suit), static_cast<int>(r.role), jetIndex(r.jet));
    };
    for (std::size_t i = 1; i < k_jet_slides.size(); ++i) {
        EXPECT_LT(key(k_jet_slides[i - 1]), key(k_jet_slides[i])) << i;
    }
}

// Every slide row is a jet its role fires on its suit, so no row is a field exception.
TEST(MainJetSlides, EveryRowsJetIsAllowedForItsRoleOnItsSuit) {
    for (JetSlide const& row : k_jet_slides) {
        std::size_t const k = jetIndex(row.jet);
        EXPECT_EQ((thrusterForbiddenMask(row.suit, row.role) >> k) & 1U, 0U)
            << static_cast<int>(row.suit) << " role " << static_cast<int>(row.role) << " k " << k;
    }
}

TEST(MainJetSlides, NoFieldExceptionHasARow) {
    for (MainFieldException const& e : k_main_field_exceptions) {
        for (JetSlide const& row : k_jet_slides) {
            EXPECT_FALSE(row.suit == e.suit && row.role == e.role && row.jet == e.jet)
                << static_cast<int>(e.suit) << " role " << static_cast<int>(e.role);
        }
    }
}

TEST(MainJetSlides, EveryShoulderRowIsDownForward) {
    for (JetSlide const& row : k_jet_slides) {
        if (row.role == ThrusterRole::k_shoulder) EXPECT_TRUE(isDownForward(row.jet));
    }
}

TEST(MainSlideAnchors, EveryRowThatIsNotDownForwardHasExactlyOneAnchor) {
    for (JetSlide const& row : k_jet_slides) {
        if (isDownForward(row.jet)) continue;
        auto const n = std::count_if(
            k_trunk_slide_anchors.begin(), k_trunk_slide_anchors.end(),
            [&](TrunkSlideAnchor const& a) { return a.suit == row.suit && a.role == row.role; });
        EXPECT_EQ(n, 1);
    }
}

TEST(MainSlideAnchors, AreMainRolesOfTheirSuitOrderedBySuitThenRole) {
    for (std::size_t i = 0; i < k_trunk_slide_anchors.size(); ++i) {
        auto const& a = k_trunk_slide_anchors[i];
        EXPECT_TRUE(isMainThruster(a.role));
        EXPECT_TRUE(hasRole(a.suit, a.role));
        if (i == 0) continue;
        auto const& p = k_trunk_slide_anchors[i - 1];
        EXPECT_LT(std::make_tuple(static_cast<int>(p.suit), static_cast<int>(p.role)),
                  std::make_tuple(static_cast<int>(a.suit), static_cast<int>(a.role)));
    }
}

TEST(ThrusterJetSlideMm, LengthEqualsTheRowDistanceOrZeroWithoutARow) {
    forEveryOrb([](suit::SuitType suit, ThrusterRole role, ThrusterSide side) {
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            V const s = thrusterJetSlideMm(suit, role, side, k);
            auto const d = rowDistance(suit, role, k_jet_directions[k]);
            if (d) {
                EXPECT_NEAR(norm(s), static_cast<double>(*d), k_eps);
            } else {
                expectNear(s, V{0.0, 0.0, 0.0}, 0.0);
            }
        }
    });
}

TEST(ThrusterJetSlideMm, DownForwardJetSlidesStraightOut) {
    for (JetSlide const& row : k_jet_slides) {
        if (!isDownForward(row.jet)) continue;
        for (ThrusterSide const side : k_sides) {
            V const s = thrusterJetSlideMm(row.suit, row.role, side, jetIndex(row.jet));
            expectNear(s, V{sigmaOf(side) * row.distance_mm, 0.0, 0.0}, k_eps);
        }
    }
}

TEST(ThrusterJetSlideMm, OtherJetsSlideAlongTheTrunkFromTheAnchorTowardTheOrb) {
    for (JetSlide const& row : k_jet_slides) {
        if (isDownForward(row.jet)) continue;
        auto const anchor = std::find_if(
            k_trunk_slide_anchors.begin(), k_trunk_slide_anchors.end(),
            [&](TrunkSlideAnchor const& a) { return a.suit == row.suit && a.role == row.role; });
        ASSERT_NE(anchor, k_trunk_slide_anchors.end());
        for (ThrusterSide const side : k_sides) {
            std::optional<V> centre;
            for (ThrusterGeometry const& orb : suitThrusters(row.suit)) {
                if (orb.role == row.role && orb.side == side) centre = mmOf(orb.center);
            }
            ASSERT_TRUE(centre.has_value());
            V a = mmOf(anchor->root);
            a.x *= sigmaOf(side);
            V const ca = sub(*centre, a);
            V const s = thrusterJetSlideMm(row.suit, row.role, side, jetIndex(row.jet));
            // Cross product zero (relative to |c - a|, so in mm), dot product positive.
            EXPECT_NEAR(norm(cross(s, ca)) / norm(ca), 0.0, 1e-9);
            EXPECT_GT(dot(s, ca), 0.0);
        }
    }
}

TEST(ThrusterJetSlideMm, LeftTwinMirrorsTheRightTwin) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterRole const role : rolesOf(suit)) {
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                V const r = thrusterJetSlideMm(suit, role, ThrusterSide::k_right, k);
                V const l = thrusterJetSlideMm(suit, role, ThrusterSide::k_left, k);
                expectNear(l, V{-r.x, r.y, r.z}, k_eps);
            }
        }
    }
}

TEST(ThrusterJetSlideMm, WaistAndHeelRolesNeverSlide) {
    forEveryOrb([](suit::SuitType suit, ThrusterRole role, ThrusterSide side) {
        if (isMainThruster(role) || role == ThrusterRole::k_shoulder) return;
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            expectNear(thrusterJetSlideMm(suit, role, side, k), V{0.0, 0.0, 0.0}, 0.0);
        }
    });
}

// Every suit, with or without a shoulder row: straight out by the row's distance along the
// forward-down jet, nothing along every other jet.
TEST(ThrusterJetSlideMm, TheShoulderSlidesStraightOutOnlyAlongForwardDown) {
    for (suit::SuitType const suit : k_suits) {
        auto const d = rowDistance(suit, ThrusterRole::k_shoulder, {0, 1, -1});
        for (ThrusterSide const side : k_sides) {
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                V const s = thrusterJetSlideMm(suit, ThrusterRole::k_shoulder, side, k);
                if (k == jetIndex({0, 1, -1}) && d) {
                    expectNear(s, V{sigmaOf(side) * *d, 0.0, 0.0}, k_eps);
                } else {
                    expectNear(s, V{0.0, 0.0, 0.0}, 0.0);
                }
            }
        }
    }
}

// The shoulder slides, along the bone's right axis, exactly when the axis is forward and down
// (bone axes) and its out component is not the largest.
TEST(ThrusterSlideMm, TheShoulderSlidesOnlyWhenForwardAndDownWithoutADominantOutComponent) {
    std::array<V, 12> const outside = {{{1.0, 0.5, -0.5},
                                        {-1.0, 0.5, -0.5},
                                        {0.9, 0.9, -0.3},
                                        {-0.8, 0.2, -0.8},
                                        {0.3, 0.0, -0.8},
                                        {0.2, -0.5, -0.6},
                                        {-0.4, 0.7, 0.0},
                                        {0.1, 0.9, 0.3},
                                        {0.0, -1.0, 0.0},
                                        {0.5, 0.0, 1.0},
                                        {-1.0, 0.2, -0.1},
                                        {0.0, 0.0, -1.0}}};
    std::array<V, 6> const inside = {{{0.0, 1.0, -1.0},
                                      {0.2, 0.7, -0.9},
                                      {-0.3, 1.0, -0.4},
                                      {0.5, 0.6, -1.0},
                                      {0.99, 1.0, -0.5},
                                      {-0.99, 0.5, -1.0}}};
    for (suit::SuitType const suit : k_suits) {
        if (!hasRole(suit, ThrusterRole::k_shoulder)) continue;
        bool const has_row = rowDistance(suit, ThrusterRole::k_shoulder, {0, 1, -1}).has_value();
        for (ThrusterSide const side : k_sides) {
            for (V const& e : outside) {
                expectNear(thrusterSlideMm(suit, ThrusterRole::k_shoulder, side, e),
                           V{0.0, 0.0, 0.0}, 0.0);
            }
            for (V const& e : inside) {
                V const s = thrusterSlideMm(suit, ThrusterRole::k_shoulder, side, e);
                EXPECT_EQ(s.y, 0.0);
                EXPECT_EQ(s.z, 0.0);
                if (has_row) EXPECT_GT(sigmaOf(side) * s.x, 0.0) << suit::name(suit);
            }
        }
    }
}

TEST(ThrusterSlideMm, EqualsTheJetSlideAtEveryPositiveMultipleOfAJet) {
    forEveryOrb([](suit::SuitType suit, ThrusterRole role, ThrusterSide side) {
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            V const want = thrusterJetSlideMm(suit, role, side, k);
            for (double const s : {0.25, 1.0, 7.0}) {
                V const e = scale(jetDirection(k_jet_directions[k], side), s);
                expectNear(thrusterSlideMm(suit, role, side, e), want, k_eps);
            }
        }
    });
}

TEST(ThrusterSlideMm, MidwayBetweenEdgeAdjacentJetsIsTheirMean) {
    auto const suit = suit::SuitType::k_heavy;
    auto const role = ThrusterRole::k_main_upper;
    auto const side = ThrusterSide::k_right;
    V const a = thrusterJetSlideMm(suit, role, side, jetIndex({-1, -1, -1}));
    V const b = thrusterJetSlideMm(suit, role, side, jetIndex({-1, 0, -1}));
    expectNear(thrusterSlideMm(suit, role, side, V{-1.0, -0.5, -1.0}), scale(add(a, b), 0.5),
               k_eps);
}

TEST(ThrusterSlideMm, MidwayRuleHoldsOnEveryFaceEdgeOfEveryMainTwin) {
    forEveryOrb([](suit::SuitType suit, ThrusterRole role, ThrusterSide side) {
        if (!isMainThruster(role)) return;
        for (std::size_t i = 0; i < k_jet_direction_count; ++i) {
            for (std::size_t j = i + 1; j < k_jet_direction_count; ++j) {
                JetDirection const g = k_jet_directions[i];
                JetDirection const h = k_jet_directions[j];
                std::array<int, 3> const gv{g.out, g.forward, g.up};
                std::array<int, 3> const hv{h.out, h.forward, h.up};
                // Edge-adjacent on one cube face: one axis differs by 1, a shared axis is ±1.
                int diff = 0;
                int axis = 0;
                bool face = false;
                for (int a = 0; a < 3; ++a) {
                    if (gv[a] != hv[a]) {
                        ++diff;
                        axis = a;
                    } else if (gv[a] != 0) {
                        face = true;
                    }
                }
                if (diff != 1 || !face || std::abs(gv[axis] - hv[axis]) != 1) continue;
                V const dir{sigmaOf(side) * (gv[0] + hv[0]) / 2.0, (gv[1] + hv[1]) / 2.0,
                            (gv[2] + hv[2]) / 2.0};
                V const want = scale(add(thrusterJetSlideMm(suit, role, side, i),
                                         thrusterJetSlideMm(suit, role, side, j)),
                                     0.5);
                expectNear(thrusterSlideMm(suit, role, side, dir), want, k_eps);
            }
        }
    });
}

TEST(ThrusterSlideMm, LeftTwinMirrorsTheRightTwin) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterRole const role : rolesOf(suit)) {
            for (V const& e : k_samples) {
                V const r = thrusterSlideMm(suit, role, ThrusterSide::k_right, e);
                V const l = thrusterSlideMm(suit, role, ThrusterSide::k_left, V{-e.x, e.y, e.z});
                expectNear(l, V{-r.x, r.y, r.z}, k_eps);
            }
        }
    }
}

TEST(ThrusterSlideMm, ZeroForEveryRoleWithoutARow) {
    forEveryOrb([](suit::SuitType suit, ThrusterRole role, ThrusterSide side) {
        if (roleHasRow(suit, role)) return;
        for (V const& e : k_samples) {
            expectNear(thrusterSlideMm(suit, role, side, e), V{0.0, 0.0, 0.0}, 0.0);
        }
    });
}

TEST(ThrusterSlideMm, IsContinuousInTheDirection) {
    forEveryOrb([](suit::SuitType suit, ThrusterRole role, ThrusterSide side) {
        for (V const& e : k_samples) {
            V const base = thrusterSlideMm(suit, role, side, e);
            for (V const& nudge : {V{1e-6, 0.0, 0.0}, V{0.0, 1e-6, 0.0}, V{0.0, 0.0, 1e-6}}) {
                V const moved = thrusterSlideMm(suit, role, side, add(e, scale(nudge, norm(e))));
                EXPECT_LT(norm(sub(moved, base)), 1e-3);
            }
        }
    });
}

TEST(ThrusterSlideMm, NeverLongerThanTheRolesLongestJetSlide) {
    forEveryOrb([](suit::SuitType suit, ThrusterRole role, ThrusterSide side) {
        double longest = 0.0;
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            longest = std::max(longest, norm(thrusterJetSlideMm(suit, role, side, k)));
        }
        if (role == ThrusterRole::k_shoulder) {
            for (ShoulderPassSlide const& row : k_shoulder_pass_slides) {
                if (row.suit == suit) longest = std::max(longest, static_cast<double>(row.peak_mm));
            }
        }
        for (V const& e : k_samples) {
            EXPECT_LE(norm(thrusterSlideMm(suit, role, side, e)), longest + k_eps);
        }
    });
}

// --- shoulderPassSlideMm ---

ShoulderPassSlide passRow(suit::SuitType suit) {
    for (ShoulderPassSlide const& row : k_shoulder_pass_slides) {
        if (row.suit == suit) return row;
    }
    ADD_FAILURE() << "no pass row for " << suit::name(suit);
    return {};
}

/// \brief The suit's shoulder forward-down row distance, 0 without a row.
double shoulderRowMm(suit::SuitType suit) {
    auto const d = rowDistance(suit, ThrusterRole::k_shoulder, {0, 1, -1});
    return d ? static_cast<double>(*d) : 0.0;
}

/// \brief The unit direction `t_deg` below forward with outward share `u` (right-twin frame).
V passDir(double t_deg, double u) {
    double const t = t_deg * std::numbers::pi / 180.0;
    double const c = std::sqrt(1.0 - (u * u));
    return {u, c * std::cos(t), -c * std::sin(t)};
}

double pass(suit::SuitType suit, V const& e) { return shoulderPassSlideMm(suit, e); }

TEST(ShoulderPassSlideMm, TableHasOneRowPerSuitInOrderWithAPositivePeakAfterARise) {
    for (std::size_t i = 0; i < k_suits.size(); ++i) {
        ShoulderPassSlide const& row = k_shoulder_pass_slides[i];
        EXPECT_EQ(row.suit, k_suits[i]);
        EXPECT_GT(row.full_from_deg, row.rise_from_deg);
        EXPECT_GT(row.peak_mm, 0);
    }
}

TEST(ShoulderPassSlideMm, ZeroWhenNotForwardOrNotDown) {
    std::array<V, 6> const outside = {{{0.0, 0.0, -1.0},
                                       {0.0, -1.0, -0.2},
                                       {0.0, 1.0, 0.0},
                                       {0.0, 1.0, 0.3},
                                       {0.1, -0.5, -1.0},
                                       {0.0, -1.0, 0.0}}};
    for (suit::SuitType const suit : k_suits) {
        for (V const& e : outside) EXPECT_EQ(pass(suit, e), 0.0) << suit::name(suit);
    }
}

TEST(ShoulderPassSlideMm, ZeroAtOrBeyondTheFadeToShare) {
    for (suit::SuitType const suit : k_suits) {
        for (double const u : {k_shoulder_pass_fade_to_share, k_shoulder_pass_fade_to_share + 1e-6,
                               0.35, 0.7, 0.99}) {
            for (double const t : {20.0, 30.0, 45.0, 60.0}) {
                EXPECT_EQ(pass(suit, passDir(t, u)), 0.0) << suit::name(suit) << " u " << u;
            }
        }
    }
}

TEST(ShoulderPassSlideMm, ZeroUpToTheRiseTilt) {
    for (suit::SuitType const suit : k_suits) {
        double const a = passRow(suit).rise_from_deg;
        for (double const t : {0.5, a - 1.0, a - 1e-3}) {
            EXPECT_EQ(pass(suit, passDir(t, 0.0)), 0.0) << suit::name(suit) << " t " << t;
        }
        EXPECT_NEAR(pass(suit, passDir(a, 0.0)), 0.0, 1e-6);
    }
}

TEST(ShoulderPassSlideMm, PeakOnThePlateauWithoutFade) {
    for (suit::SuitType const suit : k_suits) {
        ShoulderPassSlide const row = passRow(suit);
        double const peak = static_cast<double>(row.peak_mm);
        double const f = k_shoulder_pass_fall_from_deg;
        for (double const t : {row.full_from_deg, (row.full_from_deg + f) / 2.0, f}) {
            for (double const u :
                 {0.0, k_shoulder_pass_fade_from_share / 2.0, k_shoulder_pass_fade_from_share}) {
                EXPECT_NEAR(pass(suit, passDir(t, u)), peak, 1e-9)
                    << suit::name(suit) << " t " << t << " u " << u;
            }
        }
    }
}

TEST(ShoulderPassSlideMm, AtFortyFiveDegreesEqualsTheForwardDownRow) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_NEAR(pass(suit, V{0.0, 1.0, -1.0}), shoulderRowMm(suit), 1e-9) << suit::name(suit);
        EXPECT_NEAR(pass(suit, passDir(45.0, k_shoulder_pass_fade_from_share)), shoulderRowMm(suit),
                    1e-6)
            << suit::name(suit);
    }
}

TEST(ShoulderPassSlideMm, FadeStartsJustPastTheFadeFromShare) {
    for (suit::SuitType const suit : k_suits) {
        double const peak = static_cast<double>(passRow(suit).peak_mm);
        EXPECT_NEAR(pass(suit, passDir(25.0, k_shoulder_pass_fade_from_share - 1e-6)), peak, 1e-9);
        double const faded = pass(suit, passDir(25.0, k_shoulder_pass_fade_from_share + 1e-3));
        EXPECT_LT(faded, peak) << suit::name(suit);
        EXPECT_GT(faded, 0.0) << suit::name(suit);
    }
}

TEST(ShoulderPassSlideMm, FadeEndsAtTheFadeToShare) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_GT(pass(suit, passDir(25.0, k_shoulder_pass_fade_to_share - 1e-3)), 0.0)
            << suit::name(suit);
        EXPECT_EQ(pass(suit, passDir(25.0, k_shoulder_pass_fade_to_share + 1e-6)), 0.0)
            << suit::name(suit);
    }
}

TEST(ShoulderPassSlideMm, ContinuousAcrossFortyFiveDegrees) {
    for (suit::SuitType const suit : k_suits) {
        for (double const u : {0.0, 0.1}) {
            EXPECT_NEAR(pass(suit, passDir(45.0 - 1e-6, u)), pass(suit, passDir(45.0 + 1e-6, u)),
                        1e-3)
                << suit::name(suit) << " u " << u;
        }
    }
}

TEST(ShoulderPassSlideMm, TendsToZeroTowardStraightDown) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_LT(pass(suit, passDir(90.0 - 1e-6, 0.0)), 1e-3) << suit::name(suit);
    }
}

TEST(ShoulderPassSlideMm, EvenInTheOutComponent) {
    for (suit::SuitType const suit : k_suits) {
        for (double t = 0.0; t <= 80.0; t += 2.5) {
            for (double const u : {0.0, 0.01, 0.05, 0.15, 0.29}) {
                V const e = passDir(t, u);
                EXPECT_EQ(pass(suit, e), pass(suit, V{-e.x, e.y, e.z})) << t << " " << u;
            }
        }
    }
}

TEST(ShoulderPassSlideMm, ScaleInvariant) {
    for (suit::SuitType const suit : k_suits) {
        for (double t = 0.0; t <= 80.0; t += 2.5) {
            for (double const u : {0.0, 0.05, 0.15, 0.29}) {
                V const e = passDir(t, u);
                EXPECT_NEAR(pass(suit, scale(e, 3.7)), pass(suit, e), 1e-9) << t << " " << u;
            }
        }
    }
}

TEST(ShoulderPassSlideMm, NonDecreasingInTiltOverTheRise) {
    for (suit::SuitType const suit : k_suits) {
        ShoulderPassSlide const row = passRow(suit);
        double prev = pass(suit, passDir(row.rise_from_deg, 0.0));
        for (double t = row.rise_from_deg + 0.05; t <= row.full_from_deg; t += 0.05) {
            double const cur = pass(suit, passDir(t, 0.0));
            EXPECT_GE(cur, prev) << suit::name(suit) << " t " << t;
            prev = cur;
        }
        EXPECT_GT(prev, 0.0);
    }
}

TEST(ShoulderPassSlideMm, NonIncreasingInOutwardShare) {
    for (suit::SuitType const suit : k_suits) {
        double prev = pass(suit, passDir(25.0, 0.0));
        for (double u = 0.005; u <= 0.4; u += 0.005) {
            double const cur = pass(suit, passDir(25.0, u));
            EXPECT_LE(cur, prev) << suit::name(suit) << " u " << u;
            prev = cur;
        }
    }
}

// thrusterSlideMm bounds the shoulder's slide by max(row, peak), and its slide is at least the
// pass, so the pass is bounded by it too.
TEST(ShoulderPassSlideMm, NeverAboveThePeakOrTheForwardDownRow) {
    for (suit::SuitType const suit : k_suits) {
        double const bound =
            std::max(static_cast<double>(passRow(suit).peak_mm), shoulderRowMm(suit));
        for (double t = 0.0; t < 90.0; t += 0.5) {
            for (double u = 0.0; u <= 0.4; u += 0.01) {
                double const s = pass(suit, passDir(t, u));
                EXPECT_GE(s, 0.0);
                EXPECT_LE(s, bound + 1e-9) << suit::name(suit) << " t " << t << " u " << u;
            }
        }
    }
}

// --- thrusterSlideMm with the shoulder pass ---

TEST(ThrusterSlideMm, ShoulderIsStraightOutAndAtLeastThePass) {
    for (suit::SuitType const suit : k_suits) {
        if (!hasRole(suit, ThrusterRole::k_shoulder)) continue;
        for (ThrusterSide const side : k_sides) {
            double const sigma = sigmaOf(side);
            for (double t = 0.0; t <= 80.0; t += 1.0) {
                for (double const u : {0.0, 0.02, 0.1, 0.25, 0.35}) {
                    V const r = passDir(t, u);
                    V const e{sigma * r.x, r.y, r.z};  // outward for this twin
                    V const s = thrusterSlideMm(suit, ThrusterRole::k_shoulder, side, e);
                    EXPECT_EQ(s.y, 0.0);
                    EXPECT_EQ(s.z, 0.0);
                    EXPECT_GE(sigma * s.x, 0.0);
                    EXPECT_GE(sigma * s.x, pass(suit, r) - k_eps)
                        << suit::name(suit) << " t " << t << " u " << u;
                }
            }
        }
    }
}

// At 20 degrees below forward the header's lattice weights give tan(20) of the forward-down row,
// below every suit's pass there, so the slide is the pass.
TEST(ThrusterSlideMm, ShoulderEqualsThePassWhereItExceedsTheLattice) {
    double const t = 20.0 * std::numbers::pi / 180.0;
    V const e{0.0, std::cos(t), -std::sin(t)};
    for (suit::SuitType const suit : k_suits) {
        if (!hasRole(suit, ThrusterRole::k_shoulder)) continue;
        double const lattice = std::tan(t) * shoulderRowMm(suit);
        double const p = pass(suit, e);
        ASSERT_GT(p, lattice) << suit::name(suit);
        for (ThrusterSide const side : k_sides) {
            expectNear(thrusterSlideMm(suit, ThrusterRole::k_shoulder, side, e),
                       V{sigmaOf(side) * p, 0.0, 0.0}, k_eps);
        }
    }
}

TEST(ThrusterSlideMm, ShoulderMirrorAndContinuityHoldThroughThePass) {
    for (suit::SuitType const suit : k_suits) {
        if (!hasRole(suit, ThrusterRole::k_shoulder)) continue;
        for (double t = 3.0; t <= 70.0; t += 3.7) {
            for (double const u : {0.0, 0.013, 0.08, 0.21, 0.31}) {
                for (double const sx : {1.0, -1.0}) {
                    V r = passDir(t, u);
                    r.x *= sx;
                    V const right =
                        thrusterSlideMm(suit, ThrusterRole::k_shoulder, ThrusterSide::k_right, r);
                    V const left = thrusterSlideMm(suit, ThrusterRole::k_shoulder,
                                                   ThrusterSide::k_left, V{-r.x, r.y, r.z});
                    expectNear(left, V{-right.x, right.y, right.z}, k_eps);
                    for (V const& nudge :
                         {V{1e-6, 0.0, 0.0}, V{0.0, 1e-6, 0.0}, V{0.0, 0.0, 1e-6}}) {
                        V const moved = thrusterSlideMm(suit, ThrusterRole::k_shoulder,
                                                        ThrusterSide::k_right, add(r, nudge));
                        EXPECT_LT(norm(sub(moved, right)), 1e-3) << t << " " << u;
                    }
                }
            }
        }
    }
}

TEST(ThrusterSlideMm, ShoulderNeverLongerThanTheRowOrThePeakThroughThePass) {
    for (suit::SuitType const suit : k_suits) {
        if (!hasRole(suit, ThrusterRole::k_shoulder)) continue;
        double const bound =
            std::max(static_cast<double>(passRow(suit).peak_mm), shoulderRowMm(suit));
        for (ThrusterSide const side : k_sides) {
            for (double t = 0.0; t < 90.0; t += 1.5) {
                for (double const u : {0.0, 0.1, 0.4}) {
                    V const s =
                        thrusterSlideMm(suit, ThrusterRole::k_shoulder, side, passDir(t, u));
                    EXPECT_LE(norm(s), bound + k_eps);
                }
            }
        }
    }
}

// The plan's smoke scenario (no app entry point yet): every main twin, along every row's jet.
TEST(ThrusterSlideSmoke, EveryRowsJetDirectionGivesThatJetsSlide) {
    for (JetSlide const& row : k_jet_slides) {
        for (ThrusterSide const side : k_sides) {
            expectNear(thrusterSlideMm(row.suit, row.role, side, jetDirection(row.jet, side)),
                       thrusterJetSlideMm(row.suit, row.role, side, jetIndex(row.jet)), k_eps);
        }
    }
}

}  // namespace
}  // namespace unbound
