/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/female_form.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// female_form.hpp against its Doxygen, on every suit: the three forms by their closed-form rules on
// the female proportions and core body, the egg value's sign, surface, symmetry and distance bound,
// the seat and seat join as smooth unions, the bounds, and the rest relations of glutes and flares
// to stows, orbs and exhaust columns. No share or millimetre literal is pinned.
namespace unbound::render3d {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

using V3 = std::array<double, 3>;

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

double dist(V3 const& a, V3 const& b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

BodyProportions const& female(suit::SuitType suit) {
    return genderProportions(suit, Gender::k_female);
}

// The right (or, for a centre kind, the only) part of `kind` of the female core body.
BodyPart femalePart(suit::SuitType suit, BodyPartKind kind) {
    for (BodyPart const& part : genderCoreBody(suit, Gender::k_female)) {
        if (part.kind == kind && part.side != BodySide::k_left) return part;
    }
    ADD_FAILURE() << "no part";
    return {};
}

V3 hipCentre(suit::SuitType suit) {
    BodyPart const hip = femalePart(suit, BodyPartKind::k_hip_joint);
    return {mmOf(hip.a.right), mmOf(hip.a.forward), mmOf(hip.a.up)};
}

double packRear(suit::SuitType suit) {
    BodyPart const pack = femalePart(suit, BodyPartKind::k_backpack);
    return mmOf(pack.a.forward) - mmOf(pack.half_extents.forward);
}

double bustSize(suit::SuitType suit) {
    return k_bust_stature_share[static_cast<std::size_t>(suit)] * mmOf(female(suit).stature);
}

double bustUp(suit::SuitType suit) {
    BodyProportions const& p = female(suit);
    double const c = mmOf(p.chest_joint_up);
    return std::round(c + (0.35 * (mmOf(p.shoulder_up) - c)));
}

double chestFront(suit::SuitType suit) {
    return mmOf(torsoHalfForwardAt(female(suit), static_cast<int>(bustUp(suit)) * mm));
}

void expectForm(EggForm const& got, V3 const& center, V3 const& radii, double down) {
    for (std::size_t k = 0; k < 3; ++k) {
        EXPECT_NEAR(got.center[k], center[k], 1e-9) << "centre " << k;
        EXPECT_NEAR(got.radii[k], radii[k], 1e-9) << "radius " << k;
    }
    EXPECT_NEAR(got.radius_down, down, 1e-9);
}

std::array<EggForm, 3> formsOf(suit::SuitType suit) {
    return {femaleGluteForm(suit), hipFlareForm(suit), bustForm(suit)};
}

double egg(EggForm const& e, V3 const& p) { return eggFormOutsideMm(e, p[0], p[1], p[2]); }

// Points on both mirrors of an egg's surface, by latitude and longitude; `radius_down` below. With
// `outer_only`, only the points on each mirror's own side of `right = 0` (where the two mirrors
// overlap, the rest lie inside the other mirror and so off the union's surface).
std::vector<V3> eggSurface(EggForm const& e, int lat = 32, int lon = 64, bool outer_only = false) {
    std::vector<V3> out;
    for (double const mirror : {1.0, -1.0}) {
        for (int i = 0; i <= lat; ++i) {
            double const theta = std::numbers::pi * i / lat;
            double const ru = std::cos(theta) >= 0.0 ? e.radii[2] : e.radius_down;
            for (int j = 0; j < lon; ++j) {
                double const phi = 2.0 * std::numbers::pi * j / lon;
                double const r = e.center[0] + (e.radii[0] * std::sin(theta) * std::cos(phi));
                if (outer_only && r < 0.0) continue;
                out.push_back({mirror * r,
                               e.center[1] + (e.radii[1] * std::sin(theta) * std::sin(phi)),
                               e.center[2] + (ru * std::cos(theta))});
            }
        }
    }
    return out;
}

// A `step` lattice over `b` grown by `margin`.
std::vector<V3> lattice(SeatBounds const& b, double margin, double step) {
    std::vector<V3> out;
    for (double x = b.low[0] - margin; x <= b.high[0] + margin; x += step) {
        for (double y = b.low[1] - margin; y <= b.high[1] + margin; y += step) {
            for (double z = b.low[2] - margin; z <= b.high[2] + margin; z += step) {
                out.push_back({x, y, z});
            }
        }
    }
    return out;
}

// The box both mirrors of an egg lie in.
SeatBounds eggBox(EggForm const& e) {
    double const outer = e.center[0] + e.radii[0];
    return {.low = {-outer, e.center[1] - e.radii[1], e.center[2] - e.radius_down},
            .high = {outer, e.center[1] + e.radii[1], e.center[2] + e.radii[2]}};
}

// --- forms by rule ---

TEST(FemaleFormTest, TheHipRadiusIsTheRoundedShareOfTheThighStart) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_NEAR(femaleHipRadiusMm(suit),
                    std::round(k_female_hip_share * mmOf(female(suit).thigh_radius.start)), 1e-9);
    }
}

TEST(FemaleFormTest, TheGluteFollowsItsRule) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        double const t = femaleHipRadiusMm(suit);
        V3 const h = hipCentre(suit);
        expectForm(femaleGluteForm(suit),
                   {0.5 * (h[0] + (0.9 * 0.95 * t)), packRear(suit) + k_glute_pack_inset_mm + t,
                    h[2] - (0.1 * t)},
                   {0.95 * t, t, t}, 1.15 * t);
    }
}

TEST(FemaleFormTest, TheHipFlareFollowsItsRule) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        double const t = femaleHipRadiusMm(suit);
        V3 const h = hipCentre(suit);
        double const o = (1.0 + k_flare_hip_share) * (mmOf(female(suit).hip_half_width) + t);
        expectForm(hipFlareForm(suit), {o - (0.6 * t), h[1] - (0.15 * t), h[2] - (0.3 * t)},
                   {0.6 * t, 0.75 * t, 1.4 * t}, 1.4 * t);
    }
}

TEST(FemaleFormTest, TheBustFollowsItsRule) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        double const s = bustSize(suit);
        expectForm(bustForm(suit),
                   {0.42 * mmOf(female(suit).chest.top_half_right), chestFront(suit) - (0.2 * s),
                    bustUp(suit)},
                   {0.8 * s, 0.75 * s, 0.85 * s}, 0.85 * s);
        EXPECT_NEAR(bustBlendMm(suit), k_bust_blend_share * s, 1e-9);
    }
}

// --- glute, flare, bust relations ---

TEST(FemaleGluteFormTest, TheRearmostPointLiesTheInsetInFrontOfThePacksRearFace) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const g = femaleGluteForm(suit);
        EXPECT_NEAR(g.center[1] - g.radii[1], packRear(suit) + k_glute_pack_inset_mm, 1e-9);
    }
}

TEST(FemaleGluteFormTest, IsLongerBelowThanAbove) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const g = femaleGluteForm(suit);
        EXPECT_GT(g.radius_down, g.radii[2]) << static_cast<int>(suit);
    }
}

TEST(HipFlareFormTest, TheOutermostPointIsTheWidenedOuterHip) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const f = hipFlareForm(suit);
        double const t = femaleHipRadiusMm(suit);
        EXPECT_NEAR(f.center[0] + f.radii[0],
                    (1.0 + k_flare_hip_share) * (mmOf(female(suit).hip_half_width) + t), 1e-9);
    }
}

TEST(BustFormTest, TheApexLiesInFrontOfTheChest) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const b = bustForm(suit);
        EXPECT_GT(b.center[1] + b.radii[1], chestFront(suit)) << static_cast<int>(suit);
    }
}

TEST(BustFormTest, SizeAndApexGrowFromTheLightToTheHeavy) {
    for (std::size_t i = 0; i + 1 < k_suits.size(); ++i) {
        EggForm const small = bustForm(k_suits[i]);
        EggForm const large = bustForm(k_suits[i + 1]);
        EXPECT_LT(bustSize(k_suits[i]), bustSize(k_suits[i + 1]));
        for (std::size_t k = 0; k < 3; ++k) EXPECT_LT(small.radii[k], large.radii[k]) << k;
        EXPECT_LT(small.center[1] + small.radii[1], large.center[1] + large.radii[1]);
    }
}

// --- eggFormOutsideMm ---

TEST(EggFormOutsideMmTest, IsNegativeAtEitherCentre) {
    for (suit::SuitType const suit : k_suits) {
        for (EggForm const& e : formsOf(suit)) {
            EXPECT_LT(egg(e, e.center), 0.0);
            EXPECT_LT(egg(e, {-e.center[0], e.center[1], e.center[2]}), 0.0);
        }
    }
}

// The inner axis point is skipped where it crosses `right = 0` into the other mirror.
TEST(EggFormOutsideMmTest, IsZeroOnTheSixAxisPointsOfEitherMirrorUsingTheLowerRadiusBelow) {
    for (suit::SuitType const suit : k_suits) {
        for (EggForm const& e : formsOf(suit)) {
            std::array<V3, 6> points{};
            for (std::size_t k = 0; k < 3; ++k) {
                V3 lo = e.center;
                V3 hi = e.center;
                lo[k] -= k == 2 ? e.radius_down : e.radii[k];
                hi[k] += e.radii[k];
                points[2 * k] = lo;
                points[(2 * k) + 1] = hi;
            }
            for (V3 const& p : points) {
                if (p[0] < 0.0) continue;
                EXPECT_NEAR(egg(e, p), 0.0, 1e-9);
                EXPECT_NEAR(egg(e, {-p[0], p[1], p[2]}), 0.0, 1e-9);
            }
        }
    }
}

TEST(EggFormOutsideMmTest, IsZeroOnEverySurfaceSample) {
    for (suit::SuitType const suit : k_suits) {
        for (EggForm const& e : formsOf(suit)) {
            for (V3 const& p : eggSurface(e, 32, 64, true)) ASSERT_NEAR(egg(e, p), 0.0, 1e-6);
        }
    }
}

TEST(EggFormOutsideMmTest, IsPositiveOutsideAndNeverAboveTheDistanceToTheSurface) {
    for (suit::SuitType const suit : k_suits) {
        for (EggForm const& e : formsOf(suit)) {
            SCOPED_TRACE(static_cast<int>(suit));
            std::vector<V3> const surface = eggSurface(e, 48, 96);
            int checked = 0;
            for (V3 const& p : lattice(eggBox(e), 50.0, 12.0)) {
                double const ru = p[2] >= e.center[2] ? e.radii[2] : e.radius_down;
                double const q =
                    std::hypot((std::fabs(p[0]) - e.center[0]) / e.radii[0],
                               (p[1] - e.center[1]) / e.radii[1], (p[2] - e.center[2]) / ru);
                if (q <= 1.0 + 1e-3) continue;
                ++checked;
                double nearest = std::numeric_limits<double>::infinity();
                for (V3 const& x : surface) nearest = std::min(nearest, dist(p, x));
                double const value = egg(e, p);
                EXPECT_GT(value, 0.0);
                // The sampled nearest distance is never below the true one.
                EXPECT_LE(value, nearest + 1e-9);
            }
            EXPECT_GT(checked, 0);
        }
    }
}

TEST(EggFormOutsideMmTest, IsEvenInRight) {
    for (suit::SuitType const suit : k_suits) {
        for (EggForm const& e : formsOf(suit)) {
            for (V3 const& p : lattice(eggBox(e), 30.0, 10.0)) {
                ASSERT_DOUBLE_EQ(egg(e, p), egg(e, {-p[0], p[1], p[2]}));
            }
        }
    }
}

TEST(EggFormOutsideMmTest, IsContinuousAcrossTheCentrePlane) {
    for (suit::SuitType const suit : k_suits) {
        for (EggForm const& e : formsOf(suit)) {
            for (double const dr : {-30.0, 0.0, 12.0, 60.0}) {
                for (double const df : {-40.0, 0.0, 25.0}) {
                    V3 const at{e.center[0] + dr, e.center[1] + df, e.center[2]};
                    double const above = egg(e, {at[0], at[1], at[2] + 1e-7});
                    double const below = egg(e, {at[0], at[1], at[2] - 1e-7});
                    EXPECT_NEAR(egg(e, at), above, 1e-6);
                    EXPECT_NEAR(egg(e, at), below, 1e-6);
                }
            }
        }
    }
}

// --- femaleSeatOutsideMm, femaleSeatJoinOutsideMm ---

SeatBounds seatBox(suit::SuitType suit) {
    SeatBounds const g = eggBox(femaleGluteForm(suit));
    SeatBounds const f = eggBox(hipFlareForm(suit));
    SeatBounds out{};
    for (std::size_t k = 0; k < 3; ++k) {
        out.low[k] = std::min(g.low[k], f.low[k]);
        out.high[k] = std::max(g.high[k], f.high[k]);
    }
    return out;
}

double seat(suit::SuitType suit, V3 const& p) {
    return femaleSeatOutsideMm(suit, p[0], p[1], p[2]);
}
double seatJoin(suit::SuitType suit, V3 const& p) {
    return femaleSeatJoinOutsideMm(suit, p[0], p[1], p[2]);
}

// `B` of the header: the signed distance to the female hip ball.
double hipBallMm(suit::SuitType suit, V3 const& p) {
    double const b = std::min(mmOf(femalePart(suit, BodyPartKind::k_hip_joint).radius),
                              mmOf(femalePart(suit, BodyPartKind::k_thigh).radius));
    return dist({std::fabs(p[0]), p[1], p[2]}, hipCentre(suit)) - b;
}

TEST(FemaleSeatOutsideMmTest, IsTheSmoothUnionOfJoinedCheeksAndFlare) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const g = femaleGluteForm(suit);
        EggForm const f = hipFlareForm(suit);
        for (V3 const& p : lattice(seatBox(suit), 30.0, 10.0)) {
            double const right = egg(g, p);
            double const left = egg(g, {std::fabs(p[0]) + (2.0 * g.center[0]), p[1], p[2]});
            double const near = std::min(right, left);
            double const far = std::max(right, left);
            double const hm = std::max(k_glute_midline_blend_mm - (far - near), 0.0);
            double const a = near - (hm * hm / (4.0 * k_glute_midline_blend_mm));
            double const b = egg(f, p);
            double const h = std::max(k_flare_blend_mm - std::fabs(a - b), 0.0);
            ASSERT_NEAR(seat(suit, p), std::min(a, b) - (h * h / (4.0 * k_flare_blend_mm)), 1e-9);
        }
    }
}

TEST(FemaleSeatOutsideMmTest, NeitherSeatNorJoinIsEverAboveEitherEgg) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const g = femaleGluteForm(suit);
        EggForm const f = hipFlareForm(suit);
        for (V3 const& p : lattice(seatBox(suit), 30.0, 10.0)) {
            double const lowest = std::min(egg(g, p), egg(f, p));
            ASSERT_LE(seat(suit, p), lowest + 1e-9);
            ASSERT_LE(seatJoin(suit, p), seat(suit, p) + 1e-9);
        }
    }
}

TEST(FemaleSeatOutsideMmTest, SeatAndJoinAreEvenInRight) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : lattice(seatBox(suit), 30.0, 10.0)) {
            V3 const m{-p[0], p[1], p[2]};
            ASSERT_DOUBLE_EQ(seat(suit, p), seat(suit, m));
            ASSERT_DOUBLE_EQ(seatJoin(suit, p), seatJoin(suit, m));
        }
    }
}

TEST(FemaleSeatJoinOutsideMmTest, EqualsTheSeatAwayFromTheHipBallCrease) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        int away = 0;
        int near = 0;
        for (V3 const& p : lattice(seatBox(suit), 30.0, 10.0)) {
            double const s = seat(suit, p);
            if (std::fabs(s - hipBallMm(suit, p)) < k_seat_hip_blend_mm) {
                ++near;
                continue;
            }
            ++away;
            ASSERT_DOUBLE_EQ(seatJoin(suit, p), s);
        }
        EXPECT_GT(away, 0);
        EXPECT_GT(near, 0);
    }
}

// --- femaleSeatJoinBounds, bustBounds ---

void expectHolds(SeatBounds const& b, V3 const& p) {
    for (std::size_t k = 0; k < 3; ++k) {
        ASSERT_GE(p[k], b.low[k] - 1e-9) << k;
        ASSERT_LE(p[k], b.high[k] + 1e-9) << k;
    }
}

TEST(FemaleSeatJoinBoundsTest, HoldsEveryGridPointInsideTheSeatJoin) {
    for (suit::SuitType const suit : k_suits) {
        SeatBounds const b = femaleSeatJoinBounds(suit);
        int inside = 0;
        for (V3 const& p : lattice(b, 40.0, 10.0)) {
            if (seatJoin(suit, p) > 0.0) continue;
            ++inside;
            expectHolds(b, p);
        }
        EXPECT_GT(inside, 0);
    }
}

TEST(FemaleSeatJoinBoundsTest, IsSymmetricInRightAndHoldsBothGlutesAndFlares) {
    for (suit::SuitType const suit : k_suits) {
        SeatBounds const b = femaleSeatJoinBounds(suit);
        EXPECT_DOUBLE_EQ(b.low[0], -b.high[0]);
        for (EggForm const& e : {femaleGluteForm(suit), hipFlareForm(suit)}) {
            for (V3 const& p : eggSurface(e, 16, 32)) expectHolds(b, p);
        }
    }
}

TEST(BustBoundsTest, HoldsEveryGridPointInsideEitherBreast) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const e = bustForm(suit);
        SeatBounds const b = bustBounds(suit);
        EXPECT_DOUBLE_EQ(b.low[0], -b.high[0]);
        int inside = 0;
        for (V3 const& p : lattice(b, 40.0, 10.0)) {
            if (egg(e, p) > 0.0) continue;
            ++inside;
            expectHolds(b, p);
        }
        EXPECT_GT(inside, 0);
        for (V3 const& p : eggSurface(e, 16, 32)) expectHolds(b, p);
    }
}

// --- the midline gap between the cheeks ---

TEST(FemaleGluteFormTest, TheCheeksOverlapOnTheHeavyAndLeaveAtMostThreeMillimetresElsewhere) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const g = femaleGluteForm(suit);
        double const gap = 2.0 * (g.center[0] - g.radii[0]);
        if (suit == suit::SuitType::k_heavy) {
            EXPECT_LT(gap, 0.0);
        } else {
            EXPECT_LE(gap, 3.0) << static_cast<int>(suit);
        }
    }
}

TEST(FemaleSeatOutsideMmTest, TheSeatClosesTheMidlineBetweenTheCheeks) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const g = femaleGluteForm(suit);
        EXPECT_LT(seat(suit, {0.0, g.center[1], g.center[2]}), 0.0) << static_cast<int>(suit);
    }
}

TEST(FemaleSeatOutsideMmTest, TheJoinedCheeksAreTheGluteEggAwayFromTheMidline) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const g = femaleGluteForm(suit);
        EggForm const f = hipFlareForm(suit);
        int away = 0;
        for (V3 const& p : lattice(seatBox(suit), 30.0, 10.0)) {
            double const right = egg(g, p);
            double const left = egg(g, {std::fabs(p[0]) + (2.0 * g.center[0]), p[1], p[2]});
            if (std::fabs(right - left) < k_glute_midline_blend_mm) continue;
            double const b = egg(f, p);
            if (std::fabs(right - b) < k_flare_blend_mm) continue;
            ++away;
            ASSERT_NEAR(seat(suit, p), std::min(right, b), 1e-9);
        }
        EXPECT_GT(away, 0);
    }
}

// --- per-axis growth of the bounds ---

SeatBounds grownBox(std::span<EggForm const> eggs, double drop) {
    SeatBounds out{.low = {1e300, 1e300, 1e300}, .high = {-1e300, -1e300, -1e300}};
    for (EggForm const& e : eggs) {
        double const m = std::min({e.radii[0], e.radii[1], e.radii[2], e.radius_down});
        std::array<double, 3> const lo_r{e.radii[0], e.radii[1], e.radius_down};
        for (double const side : {1.0, -1.0}) {
            for (std::size_t k = 0; k < 3; ++k) {
                double const c = k == 0 ? side * e.center[0] : e.center[k];
                out.low[k] = std::min(out.low[k], c - (lo_r[k] * (1.0 + (drop / m))));
                out.high[k] = std::max(out.high[k], c + (e.radii[k] * (1.0 + (drop / m))));
            }
        }
    }
    return out;
}

TEST(FemaleSeatJoinBoundsTest, IsEachEggGrownPerAxisByTheLargestDrop) {
    double const drop = (k_flare_blend_mm + k_glute_midline_blend_mm + k_seat_hip_blend_mm +
                         k_female_seat_blend_mm) /
                        4.0;
    for (suit::SuitType const suit : k_suits) {
        std::array<EggForm, 2> const eggs{femaleGluteForm(suit), hipFlareForm(suit)};
        SeatBounds const want = grownBox(eggs, drop);
        SeatBounds const b = femaleSeatJoinBounds(suit);
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_NEAR(b.low[k], want.low[k], 1e-9) << k;
            EXPECT_NEAR(b.high[k], want.high[k], 1e-9) << k;
        }
    }
}

TEST(BustBoundsTest, IsEachBreastGrownPerAxisByAQuarterOfTheBlend) {
    for (suit::SuitType const suit : k_suits) {
        std::array<EggForm, 1> const eggs{bustForm(suit)};
        SeatBounds const want = grownBox(eggs, bustBlendMm(suit) / 4.0);
        SeatBounds const b = bustBounds(suit);
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_NEAR(b.low[k], want.low[k], 1e-9) << k;
            EXPECT_NEAR(b.high[k], want.high[k], 1e-9) << k;
        }
    }
}

// smin by k lies at most k / 4 below the smaller value, so the region a blend with any solid can
// reach is where the value is at most k / 4.
TEST(FemaleSeatJoinBoundsTest, HoldsEveryGridPointTheSeatBlendCanReach) {
    for (suit::SuitType const suit : k_suits) {
        SeatBounds const b = femaleSeatJoinBounds(suit);
        int reached = 0;
        for (V3 const& p : lattice(b, 40.0, 10.0)) {
            if (seatJoin(suit, p) > k_female_seat_blend_mm / 4.0) continue;
            ++reached;
            expectHolds(b, p);
        }
        EXPECT_GT(reached, 0);
    }
}

TEST(BustBoundsTest, HoldsEveryGridPointTheBustBlendCanReach) {
    for (suit::SuitType const suit : k_suits) {
        EggForm const e = bustForm(suit);
        SeatBounds const b = bustBounds(suit);
        int reached = 0;
        for (V3 const& p : lattice(b, 40.0, 10.0)) {
            if (egg(e, p) > bustBlendMm(suit) / 4.0) continue;
            ++reached;
            expectHolds(b, p);
        }
        EXPECT_GT(reached, 0);
    }
}

// --- rest relations of glutes and flares ---

std::vector<V3> seatSurface(suit::SuitType suit) {
    std::vector<V3> out = eggSurface(femaleGluteForm(suit));
    std::vector<V3> const flare = eggSurface(hipFlareForm(suit));
    out.insert(out.end(), flare.begin(), flare.end());
    return out;
}

TEST(FemaleSeatRestTest, EveryStowSolidStaysTheSeatClearanceOff) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<V3> const surface = seatSurface(suit);
        std::vector<ArmLayoutStow> const stows =
            armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up);
        for (std::size_t n = 0; n < stows.size(); ++n) {
            for (std::size_t k = 0; k < stows[n].solid_count; ++k) {
                SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " stow "
                                                  << n << " solid " << k);
                double nearest = std::numeric_limits<double>::infinity();
                for (V3 const& p : surface) {
                    nearest = std::min(nearest, weaponBoxOutsideMm(stows[n].solids[k],
                                                                   Vec3<double>{p[0], p[1], p[2]}));
                }
                EXPECT_GE(nearest, k_seat_clear_mm);
            }
        }
    }
}

TEST(FemaleSeatRestTest, NoOrbEntersAGluteOrFlareByMoreThanTwoMillimetres) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<V3> const surface = seatSurface(suit);
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            V3 const c{mmOf(pod.center.right), mmOf(pod.center.forward), mmOf(pod.center.up)};
            SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " orb at "
                                              << c[0] << ", " << c[1] << ", " << c[2]);
            double nearest = std::numeric_limits<double>::infinity();
            for (V3 const& p : surface) nearest = std::min(nearest, dist(p, c));
            EXPECT_GE(nearest - mmOf(pod.radius), -2.0);
        }
    }
}

TEST(FemaleSeatRestTest, NoSurfacePointLiesDeeperThanTheAcceptedOverlapInAnExhaustColumn) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        double deepest = -std::numeric_limits<double>::infinity();
        for (V3 const& p : seatSurface(suit)) {
            deepest = std::max(deepest, exhaustCarveMm(rays, Vec3<double>{p[0], p[1], p[2]}));
        }
        EXPECT_LE(deepest, k_female_seat_column_overlap_mm) << static_cast<int>(suit);
    }
}

}  // namespace
}  // namespace unbound::render3d
