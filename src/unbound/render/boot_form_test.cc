/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/boot_form.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

// boot_form.hpp against its documented closed forms and relations: the profile rings, the boot
// solid, the heel orbs' carve (sockets and cones), the grid, the carve test, the carved mesh and
// its skin ring. Synthetic boxes and pods only; no shipped geometry.
namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;
using render::MeshQuality;

V3 v3(std::array<float, 3> const& a) { return {a[0], a[1], a[2]}; }
double len(V3 const& a) { return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }

constexpr double k_eps = 1e-9;
double const k_theta = k_heel_carve_cone_deg * std::numbers::pi / 180.0;

BootBox testBox() { return BootBox{{5.0, 60.0, 20.0}, {70.0, 55.0, 160.0}}; }

double sole(BootBox const& b) { return b.center[1] - b.half[1]; }
double heel(BootBox const& b) { return b.center[2] - b.half[2]; }

double mmOf(MilliMeterI32 q) { return static_cast<double>(q.numerical_value_in(mm)); }

ThrusterGeometry pod(int right, int forward, int up, ThrusterRole role, int radius = 40) {
    return ThrusterGeometry{FrameOffsetMm{right * mm, forward * mm, up * mm}, radius * mm,
                            right > 0 ? ThrusterSide::k_right : ThrusterSide::k_left, role};
}

V3 centreOf(ThrusterGeometry const& p) {
    return {mmOf(p.center.right), mmOf(p.center.forward), mmOf(p.center.up)};
}

Vec3<double> at(V3 const& c, double d, V3 const& dir) {
    return Vec3<double>{c[0] + d * dir[0], c[1] + d * dir[1], c[2] + d * dir[2]};
}

// The ring point at angle t of the ring at `along`.
V3 ringPoint(BootBox const& b, double along, double t) {
    BootRing const r = bootRingAt(b, along);
    return {r.center[0] + r.half_width * std::cos(t), r.center[1] + r.half_height * std::sin(t),
            r.center[2]};
}

// --- bootRingAt ---

TEST(BootRingAtTest, EachProfileRingGivesItsSemiAxesAndCentre) {
    BootBox const b = testBox();
    for (BootProfileRing const& p : k_boot_profile) {
        SCOPED_TRACE(p.along);
        BootRing const r = bootRingAt(b, p.along);
        EXPECT_NEAR(r.half_width, b.half[0] * p.width, k_eps);
        EXPECT_NEAR(r.half_height, b.half[1] * p.depth, k_eps);
        EXPECT_NEAR(r.center[0], b.center[0], k_eps);
        EXPECT_NEAR(r.center[1], sole(b) + r.half_height, k_eps);
        EXPECT_NEAR(r.center[2], heel(b) + 2.0 * b.half[2] * p.along, k_eps);
    }
}

TEST(BootRingAtTest, HalfwayBetweenTwoProfileRingsIsTheirMean) {
    BootBox const b = testBox();
    for (std::size_t i = 0; i + 1 < k_boot_profile.size(); ++i) {
        SCOPED_TRACE(i);
        BootRing const lo = bootRingAt(b, k_boot_profile[i].along);
        BootRing const hi = bootRingAt(b, k_boot_profile[i + 1].along);
        BootRing const mid =
            bootRingAt(b, 0.5 * (k_boot_profile[i].along + k_boot_profile[i + 1].along));
        EXPECT_NEAR(mid.half_width, 0.5 * (lo.half_width + hi.half_width), 1e-9);
        EXPECT_NEAR(mid.half_height, 0.5 * (lo.half_height + hi.half_height), 1e-9);
        for (int a = 0; a < 3; ++a) {
            EXPECT_NEAR(mid.center[a], 0.5 * (lo.center[a] + hi.center[a]), 1e-9);
        }
    }
}

TEST(BootRingAtTest, AlongOutsideZeroToOneClamps) {
    BootBox const b = testBox();
    for (auto const [outside, edge] : {std::pair{-0.5, 0.0}, std::pair{1.5, 1.0}}) {
        BootRing const o = bootRingAt(b, outside);
        BootRing const e = bootRingAt(b, edge);
        EXPECT_EQ(o.half_width, e.half_width);
        EXPECT_EQ(o.half_height, e.half_height);
        EXPECT_EQ(o.center, e.center);
    }
}

// --- bootSolidOutsideMm ---

class BootSolidTest : public ::testing::TestWithParam<BootSection> {};

INSTANTIATE_TEST_SUITE_P(EverySection, BootSolidTest,
                         ::testing::Values(BootSection::k_round, BootSection::k_octagon,
                                           BootSection::k_nosed));

// The octagon runs through the linear rings everywhere; the round solid's rings are eased across
// each inner profile ring, so its surface runs through the linear ring's points only outside
// those stretches (0.5 lies in the middle of one between two rings).
TEST_P(BootSolidTest, RingPointsAtEighthsAreOnTheSurface) {
    BootBox const b = testBox();
    if (GetParam() == BootSection::k_nosed) return;  // its end rims are rounded; see below
    double const inner = GetParam() == BootSection::k_octagon ? 0.35 : 0.5;
    for (double const along : {0.0, inner, 1.0}) {
        for (int j = 0; j < 8; ++j) {
            SCOPED_TRACE(::testing::Message() << "along " << along << " j " << j);
            V3 const p = ringPoint(b, along, 2.0 * std::numbers::pi * j / 8.0);
            EXPECT_NEAR(bootSolidOutsideMm(b, GetParam(), p), 0.0, 1e-9);
        }
    }
}

TEST_P(BootSolidTest, TheRingCentreIsInside) {
    BootBox const b = testBox();
    EXPECT_LT(bootSolidOutsideMm(b, GetParam(), bootRingAt(b, 0.5).center), 0.0);
}

TEST_P(BootSolidTest, OneMillimetreBehindTheHeelOrPastTheToeIsOutside) {
    BootBox const b = testBox();
    V3 behind = bootRingAt(b, 0.0).center;
    behind[2] -= 1.0;
    V3 past = bootRingAt(b, 1.0).center;
    past[2] += 1.0;
    EXPECT_GT(bootSolidOutsideMm(b, GetParam(), behind), 0.0);
    EXPECT_GT(bootSolidOutsideMm(b, GetParam(), past), 0.0);
}

TEST_P(BootSolidTest, BeyondTheRingsHalfWidthIsOutside) {
    BootBox const b = testBox();
    for (double const along : {0.1, 0.5, 0.9}) {
        BootRing const r = bootRingAt(b, along);
        for (double const s : {-1.0, 1.0}) {
            V3 const p{r.center[0] + s * (r.half_width + 0.5), r.center[1], r.center[2]};
            EXPECT_GT(bootSolidOutsideMm(b, GetParam(), p), 0.0) << along;
        }
    }
}

TEST_P(BootSolidTest, TheValueIsEvenInXAboutTheCentre) {
    BootBox const b = testBox();
    for (V3 const off : {V3{10.0, 3.0, -100.0}, V3{65.0, 40.0, 30.0}, V3{90.0, -70.0, 170.0},
                         V3{33.0, 0.0, 0.0}}) {
        V3 const p{b.center[0] + off[0], b.center[1] + off[1], b.center[2] + off[2]};
        V3 const q{b.center[0] - off[0], b.center[1] + off[1], b.center[2] + off[2]};
        EXPECT_NEAR(bootSolidOutsideMm(b, GetParam(), p), bootSolidOutsideMm(b, GetParam(), q),
                    1e-9);
    }
}

TEST(BootSolidOctagonTest, TheEllipseBetweenTwoOctagonPointsIsOutsideAndTheChordOnIt) {
    BootBox const b = testBox();
    for (double const along : {0.0, 0.35, 0.5, 1.0}) {
        SCOPED_TRACE(along);
        V3 const between = ringPoint(b, along, std::numbers::pi / 8.0);
        EXPECT_GT(bootSolidOutsideMm(b, BootSection::k_octagon, between), 0.0);
        V3 const p0 = ringPoint(b, along, 0.0);
        V3 const p1 = ringPoint(b, along, std::numbers::pi / 4.0);
        V3 const mid{0.5 * (p0[0] + p1[0]), 0.5 * (p0[1] + p1[1]), 0.5 * (p0[2] + p1[2])};
        EXPECT_NEAR(bootSolidOutsideMm(b, BootSection::k_octagon, mid), 0.0, 1e-9);
    }
}

// --- bootEasedRingAt ---

double widthOf(BootRing const& r, BootBox const& b) { return r.half_width / b.half[0]; }
double depthOf(BootRing const& r, BootBox const& b) { return r.half_height / b.half[1]; }

TEST(BootEasedRingAtTest, EqualsTheLinearRingAtTheEndsAndMidwayBetweenRings) {
    BootBox const b = testBox();
    std::vector<double> alongs{0.0, 1.0};
    for (std::size_t i = 0; i + 1 < k_boot_profile.size(); ++i) {
        alongs.push_back(0.5 * (k_boot_profile[i].along + k_boot_profile[i + 1].along));
    }
    for (double const a : alongs) {
        SCOPED_TRACE(a);
        BootRing const e = bootEasedRingAt(b, a);
        BootRing const l = bootRingAt(b, a);
        EXPECT_NEAR(e.half_width, l.half_width, 1e-9);
        EXPECT_NEAR(e.half_height, l.half_height, 1e-9);
        for (int k = 0; k < 3; ++k) EXPECT_NEAR(e.center[k], l.center[k], 1e-9);
    }
}

// The slopes of `value(width or depth share)` before and after inner ring i.
std::pair<double, double> slopes(std::size_t i, bool width) {
    auto const v = [&](std::size_t j) {
        return width ? k_boot_profile[j].width : k_boot_profile[j].depth;
    };
    double const before =
        (v(i) - v(i - 1)) / (k_boot_profile[i].along - k_boot_profile[i - 1].along);
    double const after =
        (v(i + 1) - v(i)) / (k_boot_profile[i + 1].along - k_boot_profile[i].along);
    return {before, after};
}

TEST(BootEasedRingAtTest, AtEachInnerRingTheValueIsOffByAQuarterOfTheSlopeChangeTimesTheEase) {
    BootBox const b = testBox();
    for (std::size_t i = 1; i + 1 < k_boot_profile.size(); ++i) {
        SCOPED_TRACE(i);
        BootRing const e = bootEasedRingAt(b, k_boot_profile[i].along);
        for (bool const width : {true, false}) {
            auto const [sm, sp] = slopes(i, width);
            double const v = width ? k_boot_profile[i].width : k_boot_profile[i].depth;
            double const got = width ? widthOf(e, b) : depthOf(e, b);
            EXPECT_NEAR(got, v + (sp - sm) * k_boot_ease_along / 4.0, 1e-9) << width;
            EXPECT_LE(std::fabs(got - v), std::fabs(sp - sm) * k_boot_ease_along / 4.0 + 1e-9);
        }
        EXPECT_NEAR(e.center[1], sole(b) + e.half_height, 1e-9);
        EXPECT_NEAR(e.center[2], heel(b) + 2.0 * b.half[2] * k_boot_profile[i].along, 1e-9);
    }
}

TEST(BootEasedRingAtTest, WidthAndDepthRunWithAContinuousSlope) {
    // Finite differences over [0, 1]: no jump in value, and the slope just left of any point
    // matches the slope just right of it (the linear ring's kinks are gone).
    BootBox const b = testBox();
    double const h = 1e-5;
    auto const share = [&](double a, bool width) {
        BootRing const r = bootEasedRingAt(b, a);
        return width ? widthOf(r, b) : depthOf(r, b);
    };
    std::vector<double> probes;
    for (std::size_t i = 1; i + 1 < k_boot_profile.size(); ++i) {
        double const a = k_boot_profile[i].along;
        for (double const d : {-k_boot_ease_along, -0.5 * k_boot_ease_along, 0.0,
                               0.5 * k_boot_ease_along, k_boot_ease_along}) {
            probes.push_back(a + d);
        }
    }
    for (double const a : probes) {
        for (bool const width : {true, false}) {
            SCOPED_TRACE(::testing::Message() << "along " << a << " width " << width);
            double const left = (share(a, width) - share(a - h, width)) / h;
            double const right = (share(a + h, width) - share(a, width)) / h;
            EXPECT_NEAR(left, right, 1e-3);
            EXPECT_NEAR(share(a - h, width), share(a + h, width), 1e-3);
        }
    }
    // The linear ring does kink at an inner ring, so the probe can see a kink.
    double const a = k_boot_profile[1].along;
    double const lin_left = (bootRingAt(b, a).half_width - bootRingAt(b, a - h).half_width) / h;
    double const lin_right = (bootRingAt(b, a + h).half_width - bootRingAt(b, a).half_width) / h;
    EXPECT_GT(std::fabs(lin_left - lin_right) / b.half[0], 1e-2);
}

TEST(BootEasedRingAtTest, AlongOutsideZeroToOneClamps) {
    BootBox const b = testBox();
    EXPECT_EQ(bootEasedRingAt(b, -0.5).half_width, bootEasedRingAt(b, 0.0).half_width);
    EXPECT_EQ(bootEasedRingAt(b, 1.5).half_height, bootEasedRingAt(b, 1.0).half_height);
    EXPECT_EQ(bootEasedRingAt(b, 1.5).center, bootEasedRingAt(b, 1.0).center);
}

TEST(BootSolidRoundTest, TheEasedRingsPointsAreOnTheSurfaceEverywhere) {
    BootBox const b = testBox();
    std::vector<double> alongs{0.0, 1.0};
    for (std::size_t i = 1; i + 1 < k_boot_profile.size(); ++i) {
        alongs.push_back(k_boot_profile[i].along);
        alongs.push_back(k_boot_profile[i].along + 0.5 * k_boot_ease_along);
    }
    for (double const along : alongs) {
        BootRing const r = bootEasedRingAt(b, along);
        for (int j = 0; j < 8; ++j) {
            double const t = 2.0 * std::numbers::pi * j / 8.0;
            V3 const p{r.center[0] + r.half_width * std::cos(t),
                       r.center[1] + r.half_height * std::sin(t), r.center[2]};
            EXPECT_NEAR(bootSolidOutsideMm(b, BootSection::k_round, p), 0.0, 1e-9)
                << along << " " << j;
        }
    }
}

// --- bootSolidOutsideMm, k_nosed ---

std::vector<V3> samplePoints(BootBox const& b) {
    std::vector<V3> out;
    for (double x = -1.2; x <= 1.21; x += 0.3) {
        for (double y = -1.2; y <= 1.21; y += 0.3) {
            for (double z = -1.1; z <= 1.11; z += 0.1) {
                out.push_back({b.center[0] + x * b.half[0], b.center[1] + y * b.half[1],
                               b.center[2] + z * b.half[2]});
            }
        }
    }
    return out;
}

TEST(BootSolidNosedTest, NeverBelowTheRoundSolidSoItLiesInsideIt) {
    BootBox const b = testBox();
    for (V3 const& p : samplePoints(b)) {
        EXPECT_GE(bootSolidOutsideMm(b, BootSection::k_nosed, p),
                  bootSolidOutsideMm(b, BootSection::k_round, p) - 1e-12);
    }
}

TEST(BootSolidNosedTest, AwayFromTheEndsItIsTheRoundSolid) {
    // Mid-boot the end faces lie far beyond the toe ring's half height, so the smooth maximum is
    // the plain one.
    BootBox const b = testBox();
    double const k = b.half[1] * k_boot_profile.back().depth;
    for (double const along : {0.35, 0.5, 0.65}) {
        BootRing const r = bootEasedRingAt(b, along);
        for (double const s : {0.0, 0.5, 1.0, 1.3}) {
            V3 const p{r.center[0] + s * r.half_width, r.center[1], r.center[2]};
            double const ends = std::max(heel(b) - p[2], p[2] - (heel(b) + 2.0 * b.half[2]));
            double const round = bootSolidOutsideMm(b, BootSection::k_round, p);
            ASSERT_GE(std::fabs(round - ends), k);
            EXPECT_NEAR(bootSolidOutsideMm(b, BootSection::k_nosed, p), round, 1e-9);
        }
    }
}

TEST(BootSolidNosedTest, ReachesTheHeelAndToePlanesAtTheEndRingsCentres) {
    BootBox const b = testBox();
    for (double const along : {0.0, 1.0}) {
        EXPECT_NEAR(bootSolidOutsideMm(b, BootSection::k_nosed, bootRingAt(b, along).center), 0.0,
                    1e-9)
            << along;
    }
}

TEST(BootSolidNosedTest, TheRimsOfTheEndFacesAreRoundedOff) {
    // A rim point of the heel or toe face is on the round solid but outside the nosed one.
    BootBox const b = testBox();
    for (double const along : {0.0, 1.0}) {
        for (int j = 0; j < 8; ++j) {
            V3 const p = ringPoint(b, along, 2.0 * std::numbers::pi * j / 8.0);
            EXPECT_NEAR(bootSolidOutsideMm(b, BootSection::k_round, p), 0.0, 1e-9);
            EXPECT_GT(bootSolidOutsideMm(b, BootSection::k_nosed, p), 0.0) << along << " " << j;
        }
    }
}

// --- heelColumnRadiusMm ---

TEST(HeelColumnRadiusTest, IsTheOutletRadiusPlusTheExhaustMarginAndCarveExtra) {
    for (int const r : {30, 40, 55}) {
        ThrusterGeometry const p = pod(100, 0, 0, ThrusterRole::k_heel_outer, r);
        EXPECT_NEAR(
            heelColumnRadiusMm(p),
            k_pod_outlet_radius_share * r + mmOf(k_thruster_exhaust_margin) + k_pack_carve_extra_mm,
            1e-9);
    }
}

// --- heelConeCarveMm ---

ThrusterGeometry const k_outer = pod(120, -40, 30, ThrusterRole::k_heel_outer);

TEST(HeelConeCarveTest, AlongEachMainDirectionTheValueIsDSinThetaPlusR) {
    V3 const c = centreOf(k_outer);
    double const r = heelColumnRadiusMm(k_outer);
    double const d = 100.0;
    for (V3 const dir : {V3{0, 0, -1}, V3{0, -1, 0}, V3{1, 0, 0}}) {
        EXPECT_NEAR(heelConeCarveMm(k_outer, at(c, d, dir)), d * std::sin(k_theta) + r, 1e-9);
    }
}

TEST(HeelConeCarveTest, InsideTheHullTheValueIsDSinThetaPlusR) {
    V3 const c = centreOf(k_outer);
    double const k = 1.0 / std::sqrt(3.0);
    double const d = 100.0;
    EXPECT_NEAR(heelConeCarveMm(k_outer, at(c, d, V3{k, -k, -k})),
                d * std::sin(k_theta) + heelColumnRadiusMm(k_outer), 1e-9);
}

TEST(HeelConeCarveTest, TheConesEdgeIsThetaFromStraightDown) {
    V3 const c = centreOf(k_outer);
    double const r = heelColumnRadiusMm(k_outer);
    double const d = 100.0;
    double const deg = std::numbers::pi / 180.0;
    auto const dir_at = [](double a) { return V3{0.0, std::sin(a), -std::cos(a)}; };
    EXPECT_GT(heelConeCarveMm(k_outer, at(c, d, dir_at(k_theta - deg))), r);
    EXPECT_LT(heelConeCarveMm(k_outer, at(c, d, dir_at(k_theta + deg))), r);
    EXPECT_NEAR(heelConeCarveMm(k_outer, at(c, d, dir_at(k_theta))), r, 1e-9);
}

TEST(HeelConeCarveTest, StraightUpOrForwardTheValueIsRMinusD) {
    V3 const c = centreOf(k_outer);
    double const r = heelColumnRadiusMm(k_outer);
    double const d = 100.0;
    EXPECT_NEAR(heelConeCarveMm(k_outer, at(c, d, V3{0, 1, 0})), r - d, 1e-9);
    EXPECT_NEAR(heelConeCarveMm(k_outer, at(c, d, V3{0, 0, 1})), r - d, 1e-9);
}

TEST(HeelConeCarveTest, OnlyTheOuterHeelOrbsHullReachesOutward) {
    ThrusterGeometry const inner = pod(120, -40, 30, ThrusterRole::k_heel_inner);
    V3 const c = centreOf(inner);
    double const d = 100.0;
    EXPECT_NEAR(heelConeCarveMm(inner, at(c, d, V3{1, 0, 0})), heelColumnRadiusMm(inner) - d, 1e-9);
    EXPECT_NEAR(heelConeCarveMm(k_outer, at(c, d, V3{1, 0, 0})),
                d * std::sin(k_theta) + heelColumnRadiusMm(k_outer), 1e-9);
}

TEST(HeelConeCarveTest, TheLeftTwinIsTheRightMirrored) {
    for (ThrusterRole const role : {ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner}) {
        ThrusterGeometry const right = pod(120, -40, 30, role);
        ThrusterGeometry const left = pod(-120, -40, 30, role);
        for (V3 const q : {V3{200, -90, -40}, V3{60, 30, 10}, V3{-50, -200, 90}, V3{120, -40, 30},
                           V3{300, 50, -300}}) {
            EXPECT_NEAR(heelConeCarveMm(left, Vec3<double>{-q[0], q[1], q[2]}),
                        heelConeCarveMm(right, Vec3<double>{q[0], q[1], q[2]}), 1e-9);
        }
    }
}

// --- bootCarveMm ---

TEST(BootCarveTest, NoPodsIsMinusInfinity) {
    double const v = bootCarveMm({}, Vec3<double>{0.0, 0.0, 0.0});
    EXPECT_TRUE(std::isinf(v) && v < 0.0);
}

TEST(BootCarveTest, ANonHeelPodCarvesItsSocketOnly) {
    ThrusterGeometry const p = pod(80, 10, 200, ThrusterRole::k_shoulder);
    std::array<ThrusterGeometry, 1> const pods{p};
    V3 const c = centreOf(p);
    double const s = mmOf(p.radius) + k_pack_orb_gap_mm;
    V3 const dir{0.6, 0.0, -0.8};
    EXPECT_GT(bootCarveMm(pods, at(c, 0.0, dir)), 0.0);
    EXPECT_NEAR(bootCarveMm(pods, at(c, s, dir)), 0.0, 1e-9);
    EXPECT_LT(bootCarveMm(pods, at(c, s + 1.0, dir)), 0.0);
}

TEST(BootCarveTest, AHeelPodIsTheMaxOfItsSocketAndCone) {
    std::array<ThrusterGeometry, 1> const pods{k_outer};
    V3 const c = centreOf(k_outer);
    double const s = mmOf(k_outer.radius) + k_pack_orb_gap_mm;
    for (V3 const q : {V3{120, -40, 30}, V3{120, -40, -200}, V3{130, 0, 40}, V3{120, 200, 30},
                       V3{120, -40, 300}, V3{400, -40, 30}}) {
        Vec3<double> const p{q[0], q[1], q[2]};
        double const socket = s - len(V3{q[0] - c[0], q[1] - c[1], q[2] - c[2]});
        EXPECT_NEAR(bootCarveMm(pods, p), std::max(socket, heelConeCarveMm(k_outer, p)), 1e-9);
    }
}

TEST(BootCarveTest, TwoPodsGiveTheMaxOfEach) {
    ThrusterGeometry const a = pod(80, 10, 200, ThrusterRole::k_shoulder);
    std::array<ThrusterGeometry, 2> const both{a, k_outer};
    for (V3 const q : {V3{80, 10, 200}, V3{120, -40, -100}, V3{0, 0, 0}, V3{100, 50, 120}}) {
        Vec3<double> const p{q[0], q[1], q[2]};
        double const va = bootCarveMm(std::span(both).first(1), p);
        double const vb = bootCarveMm(std::span(both).last(1), p);
        EXPECT_NEAR(bootCarveMm(both, p), std::max(va, vb), 1e-9);
    }
}

// --- bootGrid ---

TEST(BootGridTest, IsTheBoxGrownByTwoCellsInWholeCells) {
    BootBox const b = testBox();
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        SurfaceNetsGrid const g = bootGrid(b, q);
        double const c = k_boot_cell_mm * render::meshCellScale(q);
        EXPECT_NEAR(g.cell_mm, c, 1e-12);
        for (int a = 0; a < 3; ++a) {
            EXPECT_NEAR(g.min_mm[a], b.center[a] - b.half[a] - 2.0 * c, 1e-9);
            EXPECT_EQ(g.cells[a],
                      static_cast<int>(std::ceil((2.0 * b.half[a] + 4.0 * c) / c - 1e-9)));
        }
    }
}

// --- bootCarved and buildCarvedBootMesh: a box with one right outer heel pod on its corner ---

constexpr FrameOffsetMm k_zero_joint{0 * mm, 0 * mm, 0 * mm};

// The right outer heel pod of radius 40 centred on the box's heel-bottom-outer edge, body frame.
ThrusterGeometry cornerPod(BootBox const& b) {
    return pod(static_cast<int>(b.center[0] + b.half[0]), static_cast<int>(heel(b)),
               static_cast<int>(sole(b)), ThrusterRole::k_heel_outer);
}

TEST(BootCarvedTest, FalseWithNoPods) {
    for (BootSection const s : {BootSection::k_round, BootSection::k_octagon}) {
        EXPECT_FALSE(bootCarved(testBox(), s, k_zero_joint, {}, MeshQuality::k_high));
    }
}

TEST(BootCarvedTest, FalseWithAHeelPodFarFromTheBoxConePointingAway) {
    // Left of, behind and below the box: the box lies ahead of, above and inward of the pod, off
    // every main direction of its hull.
    std::array<ThrusterGeometry, 1> const far{pod(-1000, -1000, -1000, ThrusterRole::k_heel_outer)};
    for (BootSection const s : {BootSection::k_round, BootSection::k_octagon}) {
        EXPECT_FALSE(bootCarved(testBox(), s, k_zero_joint, far, MeshQuality::k_high));
    }
}

TEST(BootCarvedTest, TrueWithAHeelPodOnTheHeelBottomOuterEdge) {
    BootBox const b = testBox();
    std::array<ThrusterGeometry, 1> const pods{cornerPod(b)};
    for (BootSection const s : {BootSection::k_round, BootSection::k_octagon}) {
        for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
            EXPECT_TRUE(bootCarved(b, s, k_zero_joint, pods, q));
        }
    }
}

TEST(BootCarvedTest, TheJointMovesTheBoxIntoTheBodyFrame) {
    // The same box and pod with the box's centre moved into the joint: the carve still reaches.
    BootBox const b = testBox();
    BootBox moved = b;
    moved.center = {0.0, 0.0, 0.0};
    FrameOffsetMm const joint{static_cast<int>(b.center[0]) * mm,
                              static_cast<int>(b.center[2]) * mm,
                              static_cast<int>(b.center[1]) * mm};
    std::array<ThrusterGeometry, 1> const pods{cornerPod(b)};
    EXPECT_TRUE(bootCarved(moved, BootSection::k_round, joint, pods, MeshQuality::k_high));
}

using SectionAndQuality = std::tuple<BootSection, MeshQuality>;

class CarvedBootMeshTest : public ::testing::TestWithParam<SectionAndQuality> {
   protected:
    static BootSection section() { return std::get<0>(GetParam()); }
    static MeshQuality quality() { return std::get<1>(GetParam()); }
    static double cell() { return k_boot_cell_mm * render::meshCellScale(quality()); }
    static std::array<ThrusterGeometry, 1> pods() { return {cornerPod(testBox())}; }
    static EntityMeshData build() {
        auto const p = pods();
        return buildCarvedBootMesh(testBox(), section(), k_zero_joint, p, quality(),
                                   MeshTone::k_secondary);
    }
};

INSTANTIATE_TEST_SUITE_P(
    EverySectionBothQualities, CarvedBootMeshTest,
    ::testing::Combine(::testing::Values(BootSection::k_round, BootSection::k_octagon,
                                         BootSection::k_nosed),
                       ::testing::Values(MeshQuality::k_high, MeshQuality::k_ultra)));

// Closed by geometry: every directed edge between positions (rounded to 1e-3 mm) is matched by its
// reverse.
void expectClosed(EntityMeshData const& m) {
    using Key = std::tuple<long long, long long, long long>;
    auto const key = [&](std::uint32_t i) {
        V3 const p = v3(m.vertices[i].position);
        return Key{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                   std::llround(p[2] * 1000.0)};
    };
    ASSERT_EQ(m.indices.size() % 3, 0u);
    for (std::uint32_t const i : m.indices) ASSERT_LT(i, m.vertices.size());
    std::map<std::pair<Key, Key>, int> edges;
    for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
        for (int k = 0; k < 3; ++k) {
            ++edges[{key(m.indices[3 * t + k]), key(m.indices[3 * t + (k + 1) % 3])}];
        }
    }
    for (auto const& [edge, count] : edges) {
        auto const reverse = edges.find({edge.second, edge.first});
        ASSERT_TRUE(reverse != edges.end()) << "an open edge";
        EXPECT_EQ(reverse->second, count);
    }
}

void expectUnitNormals(EntityMeshData const& m) {
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        EXPECT_NEAR(len(v3(m.vertices[i].normal)), 1.0, 1e-5) << "vertex " << i;
    }
}

// Six times the signed volume: positive for a closed counter-clockwise-from-outside mesh.
double signedVolume6(EntityMeshData const& m) {
    double v = 0.0;
    for (std::size_t t = 0; t < m.indices.size() / 3; ++t) {
        V3 const a = v3(m.vertices[m.indices[3 * t]].position);
        V3 const b = v3(m.vertices[m.indices[3 * t + 1]].position);
        V3 const c = v3(m.vertices[m.indices[3 * t + 2]].position);
        v += a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) +
             a[2] * (b[0] * c[1] - b[1] * c[0]);
    }
    return v;
}

TEST_P(CarvedBootMeshTest, IsClosedNonEmptyOutwardWithUnitNormals) {
    EntityMeshData const m = build();
    ASSERT_FALSE(m.vertices.empty());
    ASSERT_FALSE(m.indices.empty());
    expectClosed(m);
    expectUnitNormals(m);
    EXPECT_GT(signedVolume6(m), 0.0);
}

TEST_P(CarvedBootMeshTest, EveryVertexHasTheGivenTone) {
    for (EntityVertex const& v : build().vertices) {
        EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_secondary));
    }
}

TEST_P(CarvedBootMeshTest, NoVertexLiesWithinTheSocketLessOneCell) {
    ThrusterGeometry const p = pods()[0];
    V3 const c = centreOf(p);
    double const bound = mmOf(p.radius) + k_pack_orb_gap_mm - cell();
    for (EntityVertex const& v : build().vertices) {
        // Joint zero: body(p) = (x, z, y).
        V3 const b{v.position[0] - c[0], v.position[2] - c[1], v.position[1] - c[2]};
        EXPECT_GE(len(b), bound - 1e-3);
    }
}

TEST_P(CarvedBootMeshTest, EveryVertexLiesInAGridCellWhereTheValueChangesSign) {
    // The grid start is moved back by one of 27 thirds-of-a-cell shifts, the same for the whole
    // mesh; some shift has every vertex in a cell with a corner inside and a corner outside.
    EntityMeshData const m = build();
    BootBox const box = testBox();
    auto const p = pods();
    SurfaceNetsGrid const g = bootGrid(box, quality());
    auto const value = [&](V3 const& q) {
        return std::max(bootSolidOutsideMm(box, section(), q),
                        bootCarveMm(p, Vec3<double>{q[0], q[2], q[1]}));
    };
    bool some_shift = false;
    for (int s = 0; s < 27 && !some_shift; ++s) {
        std::array<double, 3> const shift{(s % 3) / 3.0, ((s / 3) % 3) / 3.0, (s / 9) / 3.0};
        bool all = true;
        for (std::size_t i = 0; i < m.vertices.size() && all; ++i) {
            V3 const v = v3(m.vertices[i].position);
            V3 lo{};
            for (int a = 0; a < 3; ++a) {
                double const start = g.min_mm[a] - shift[a] * g.cell_mm;
                lo[a] = start + std::floor((v[a] - start) / g.cell_mm) * g.cell_mm;
            }
            bool inside = false;
            bool outside = false;
            for (int k = 0; k < 8; ++k) {
                V3 const corner{lo[0] + (k & 1) * g.cell_mm, lo[1] + ((k >> 1) & 1) * g.cell_mm,
                                lo[2] + ((k >> 2) & 1) * g.cell_mm};
                (value(corner) < 0.0 ? inside : outside) = true;
            }
            all = inside && outside;
        }
        some_shift = all;
    }
    EXPECT_TRUE(some_shift);
}

TEST_P(CarvedBootMeshTest, StaysWithinTheSuitMeshVertexCap) {
    EXPECT_LE(build().vertices.size(), k_suit_mesh_vertex_max);
}

TEST_P(CarvedBootMeshTest, TwoCallsGiveTheSameMesh) {
    EntityMeshData const a = build();
    EntityMeshData const b = build();
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
}

TEST_P(CarvedBootMeshTest, WithoutACarveItIsTheWholeSolidStillWellFormed) {
    EntityMeshData const m =
        buildCarvedBootMesh(testBox(), section(), k_zero_joint, {}, quality(), MeshTone::k_primary);
    ASSERT_FALSE(m.vertices.empty());
    expectClosed(m);
    expectUnitNormals(m);
    EXPECT_GT(signedVolume6(m), 0.0);
}

// --- bootSkinRing ---

double ramanujan(double a, double b) {
    return std::numbers::pi * (3.0 * (a + b) - std::sqrt((3.0 * a + b) * (a + 3.0 * b)));
}

TEST(BootSkinRingTest, RingsAreUnitAndGirthIsTheLargestProfilePerimeter) {
    BootBox const b = testBox();
    auto const p = std::array<ThrusterGeometry, 1>{cornerPod(b)};
    EntityMeshData mesh = buildCarvedBootMesh(b, BootSection::k_round, k_zero_joint, p,
                                              MeshQuality::k_high, MeshTone::k_primary);
    EntityMeshData const before = mesh;
    bootSkinRing(b, mesh);
    double largest = 0.0;
    for (BootProfileRing const& r : k_boot_profile) {
        BootRing const ring = bootRingAt(b, r.along);
        largest = std::max(largest, ramanujan(ring.half_width, ring.half_height));
    }
    ASSERT_EQ(mesh.vertices.size(), before.vertices.size());
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        EntityVertex const& v = mesh.vertices[i];
        EXPECT_NEAR(std::hypot(v.skin_ring[0], v.skin_ring[1]), 1.0, 1e-5) << i;
        EXPECT_GT(v.skin_girth_mm, 0.0f);
        EXPECT_EQ(v.skin_girth_mm, mesh.vertices[0].skin_girth_mm) << i;
        EXPECT_EQ(v.position, before.vertices[i].position) << i;
        EXPECT_EQ(v.normal, before.vertices[i].normal) << i;
        EXPECT_EQ(v.tone, before.vertices[i].tone) << i;
        EXPECT_EQ(v.skin_t_mm, before.vertices[i].skin_t_mm) << i;
    }
    EXPECT_NEAR(mesh.vertices[0].skin_girth_mm, largest, 1e-5 * largest);
}

TEST(BootSkinRingTest, ARingsOuterAndUpperPointsHavePhiZeroAndAQuarterTurn) {
    BootBox const b = testBox();
    EntityMeshData mesh;
    for (double const along : {0.0, 0.2, 0.5, 0.9}) {
        for (double const t : {0.0, std::numbers::pi / 2.0}) {
            V3 const p = ringPoint(b, along, t);
            EntityVertex v{};
            v.position = {static_cast<float>(p[0]), static_cast<float>(p[1]),
                          static_cast<float>(p[2])};
            v.normal = {1.0f, 0.0f, 0.0f};
            mesh.vertices.push_back(v);
        }
    }
    bootSkinRing(b, mesh);
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        double const phi = std::atan2(mesh.vertices[i].skin_ring[1], mesh.vertices[i].skin_ring[0]);
        EXPECT_NEAR(phi, i % 2 == 0 ? 0.0 : std::numbers::pi / 2.0, 1e-5) << i;
    }
}

}  // namespace
}  // namespace unbound::render3d
