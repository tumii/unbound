/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// thruster_housing.hpp and suitExhaustRays (thruster_firing.hpp): the rest exhaust columns, their
// carve and the orb housings, from the headers' Doxygen.

#include "src/unbound/animation/thruster_housing.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_slide.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_tol = 1e-9;
constexpr double k_inf = std::numeric_limits<double>::infinity();

using V = Vec3<double>;

V centreOf(ThrusterGeometry const& pod) {
    return {static_cast<double>(pod.center.right.numerical_value_in(mm)),
            static_cast<double>(pod.center.forward.numerical_value_in(mm)),
            static_cast<double>(pod.center.up.numerical_value_in(mm))};
}
double radiusOf(ThrusterGeometry const& pod) {
    return static_cast<double>(pod.radius.numerical_value_in(mm));
}
V mirrored(V const& v) { return {-v.x, v.y, v.z}; }
double len(V const& v) { return std::sqrt(dot(v, v)); }
bool isFoot(ThrusterRole role) {
    return role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner;
}
void expectNear(V const& a, V const& b, double tol = 1e-6) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

// Mirror pairs: entries 2q and 2q + 1 of the same role with negated `right`.
bool isMirrorPair(std::span<ThrusterGeometry const> pods, std::size_t q) {
    if (2 * q + 1 >= pods.size()) return false;
    ThrusterGeometry const& a = pods[2 * q];
    ThrusterGeometry const& b = pods[2 * q + 1];
    return a.role == b.role && a.side != b.side && a.center.right == -b.center.right &&
           a.center.forward == b.center.forward && a.center.up == b.center.up;
}

std::vector<ExhaustRay> raysOf(std::span<ExhaustRay const> rays, std::size_t pod) {
    std::vector<ExhaustRay> out;
    for (ExhaustRay const& r : rays) {
        if (r.pod == pod) out.push_back(r);
    }
    return out;
}

bool sameDir(V const& a, V const& b) { return len(a - b) < 1e-9; }

// --- exhaustCarveMm ---

ExhaustRay ray(V origin, V direction, double length, double radius) {
    return {.origin = origin, .direction = direction, .length = length, .radius_mm = radius};
}

TEST(ExhaustCarveTest, NoRaysGiveMinusInfinity) {
    EXPECT_EQ(exhaustCarveMm({}, V{1, 2, 3}), -k_inf);
}

TEST(ExhaustCarveTest, OnTheAxisBetweenThePlanesIsTheRadius) {
    std::array const rays{ray({10, 20, 30}, {0, 0, -1}, 500, 25)};
    for (double const s : {0.0, 1.0, 250.0, 500.0}) {
        EXPECT_NEAR(exhaustCarveMm(rays, V{10, 20, 30 - s}), 25.0, k_tol) << s;
    }
}

TEST(ExhaustCarveTest, OneMillimetrePastTheRadiusIsMinusOne) {
    std::array const rays{ray({10, 20, 30}, {1, 0, 0}, 500, 25)};
    EXPECT_NEAR(exhaustCarveMm(rays, V{110, 20, 30 + 26}), -1.0, k_tol);
    EXPECT_NEAR(exhaustCarveMm(rays, V{110, 20 - 26, 30}), -1.0, k_tol);
}

TEST(ExhaustCarveTest, BehindTheOriginOrPastTheFarPlaneIsUnaffected) {
    std::array const rays{ray({0, 0, 0}, {0, 1, 0}, 100, 25)};
    EXPECT_EQ(exhaustCarveMm(rays, V{0, -0.5, 0}), -k_inf);
    EXPECT_EQ(exhaustCarveMm(rays, V{0, 100.5, 0}), -k_inf);
    EXPECT_GT(exhaustCarveMm(rays, V{0, 100, 0}), 0.0) << "the far plane is included";
}

TEST(ExhaustCarveTest, IsTheMaxOverTheRays) {
    ExhaustRay const a = ray({0, 0, 0}, {1, 0, 0}, 100, 10);
    ExhaustRay const b = ray({0, 0, 0}, {0, 1, 0}, 100, 30);
    std::array const both{a, b};
    for (V const p : {V{50, 5, 0}, V{5, 50, 0}, V{20, 20, 3}, V{-5, 50, 0}}) {
        double const ea = exhaustCarveMm(std::span{&a, 1}, p);
        double const eb = exhaustCarveMm(std::span{&b, 1}, p);
        EXPECT_EQ(exhaustCarveMm(both, p), std::max(ea, eb));
    }
}

// --- suitExhaustRays ---

MilliMeterF64 flameLength() {
    return static_cast<double>(k_thruster_flame_length.numerical_value_in(mm)) * mm;
}

double expectedRayRadius(double r) {
    return (k_pod_outlet_radius_share * r) +
           static_cast<double>(k_thruster_exhaust_margin.numerical_value_in(mm)) +
           k_pack_carve_extra_mm;
}

TEST(SuitExhaustRaysTest, EveryRayHasAUnitDirectionAndTheDocumentedOriginLengthAndRadius) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        ASSERT_FALSE(rays.empty());
        std::size_t last_pod = 0;
        for (ExhaustRay const& r : rays) {
            ASSERT_LT(r.pod, pods.size());
            EXPECT_GE(r.pod, last_pod) << "orbs in order";
            last_pod = r.pod;
            double const radius = radiusOf(pods[r.pod]);
            EXPECT_NEAR(len(r.direction), 1.0, 1e-12);
            expectNear(r.origin,
                       centreOf(pods[r.pod]) +
                           thrusterSlideMm(suit, pods[r.pod].role, pods[r.pod].side, r.direction) +
                           (r.direction * (k_pod_outlet_depth_share * radius)),
                       k_tol);
            EXPECT_DOUBLE_EQ(r.length,
                             static_cast<double>(k_thruster_flame_length.numerical_value_in(mm)));
            EXPECT_DOUBLE_EQ(r.radius_mm, expectedRayRadius(radius));
        }
    }
}

TEST(SuitExhaustRaysTest, AnOrbsAllowedJetsComeFirstInJetOrder) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            std::vector<ExhaustRay> const own = raysOf(rays, i);
            U32 const forbidden = thrusterForbiddenMask(suit, pods[i].role);
            std::vector<V> jets;
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (U32{1} << k)) == 0) {
                    jets.push_back(thrusterJetDirection(k, pods[i].side));
                }
            }
            ASSERT_GE(own.size(), jets.size()) << i;
            if (2 * (i / 2) + 1 == i && isMirrorPair(pods, i / 2)) continue;  // order: the twin's
            for (std::size_t j = 0; j < jets.size(); ++j) {
                expectNear(own[j].direction, jets[j], 1e-12);
            }
        }
    }
}

TEST(SuitExhaustRaysTest, TheCountIsTheJetsPlusTheOpenClearCellsLessDuplicates) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        ThrusterClearance const table = buildThrusterClearance(suit, flameLength());
        for (std::size_t i = 0; i < pods.size(); ++i) {
            U32 const forbidden = thrusterForbiddenMask(suit, pods[i].role);
            std::vector<V> dirs;
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (U32{1} << k)) == 0) {
                    dirs.push_back(thrusterJetDirection(k, pods[i].side));
                }
            }
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                if (!thrusterCellOpen(suit, pods[i].role, pods[i].side, c)) continue;
                if (!table.clear[i].test(c)) continue;
                V const e = thrusterClearanceCellRepresentative(c);
                if (std::none_of(dirs.begin(), dirs.end(),
                                 [&](V const& d) { return sameDir(d, e); })) {
                    dirs.push_back(e);
                }
            }
            std::vector<ExhaustRay> const own = raysOf(rays, i);
            EXPECT_EQ(own.size(), dirs.size()) << "orb " << i;
            for (ExhaustRay const& r : own) {
                EXPECT_TRUE(std::any_of(dirs.begin(), dirs.end(),
                                        [&](V const& d) { return len(d - r.direction) < 1e-9; }))
                    << "orb " << i;
            }
        }
    }
}

TEST(SuitExhaustRaysTest, EveryJetOfAHeelOrbIsKept) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (!isFoot(pods[i].role)) continue;
            U32 const forbidden = thrusterForbiddenMask(suit, pods[i].role);
            std::vector<ExhaustRay> const own = raysOf(rays, i);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (U32{1} << k)) != 0) continue;
                V const j = thrusterJetDirection(k, pods[i].side);
                EXPECT_TRUE(
                    std::any_of(own.begin(), own.end(),
                                [&](ExhaustRay const& r) { return sameDir(r.direction, j); }))
                    << "orb " << i << " lost a jet";
            }
        }
    }
}

/// \brief The angle (degrees) from bone-axes direction `d` of a heel orb on `side` to its role's
///   main-direction hull, through `heelHullNearest` in the pod's `(out, forward, up)` axes.
double heelHullAngleDeg(ThrusterRole role, ThrusterSide side, V const& d) {
    V const w{side == ThrusterSide::k_left ? -d.x : d.x, d.y, d.z};
    V const p = heelHullNearest(role, w);
    return std::acos(std::clamp(len(p) / len(w), 0.0, 1.0)) * 180.0 / std::numbers::pi;
}

/// \brief The boot's carve half-angle: render/boot_form.hpp `k_heel_carve_cone_deg`, which its
///   `static_assert` ties to `k_heel_fire_cone + 5`; animation may not include render.
double carveConeDeg() {
    return static_cast<double>(k_heel_fire_cone.numerical_value_in(deg)) + 5.0;
}

TEST(SuitExhaustRaysTest, EveryHeelRayLiesWithinTheCarveConeOfItsHull) {
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        int heel_rays = 0;
        for (ExhaustRay const& r : suitExhaustRays(suit)) {
            ThrusterGeometry const& pod = pods[r.pod];
            if (!isFoot(pod.role)) continue;
            ++heel_rays;
            EXPECT_LE(heelHullAngleDeg(pod.role, pod.side, r.direction), carveConeDeg())
                << "orb " << r.pod;
        }
        EXPECT_GT(heel_rays, 0);
    }
}

TEST(SuitExhaustRaysTest, EveryRisingOpenClearInnerHeelCellGivesARayInsideTheCarveCone) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    ThrusterClearance const table = buildThrusterClearance(suit, flameLength());
    int rising = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (pods[i].role != ThrusterRole::k_heel_inner) continue;
        if (pods[i].side != ThrusterSide::k_right) continue;
        std::vector<ExhaustRay> const own = raysOf(rays, i);
        for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
            if (!thrusterCellOpen(suit, pods[i].role, pods[i].side, c)) continue;
            if (!table.clear[i].test(c)) continue;
            V const e = thrusterClearanceCellRepresentative(c);
            if (e.z <= 0.0) continue;
            ++rising;
            EXPECT_TRUE(std::any_of(own.begin(), own.end(),
                                    [&](ExhaustRay const& r) { return sameDir(r.direction, e); }))
                << "cell " << c;
            EXPECT_LE(heelHullAngleDeg(pods[i].role, pods[i].side, e), carveConeDeg())
                << "cell " << c;
        }
    }
    EXPECT_GT(rising, 0) << "the heavy's right inner heel orb has a rising open clear cell";
}

TEST(SuitExhaustRaysTest, EveryCellRayClearsTheBodyAndThePack) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        MilliMeterF64 const length = flameLength();
        for (ExhaustRay const& r : suitExhaustRays(suit)) {
            U32 const forbidden = thrusterForbiddenMask(suit, pods[r.pod].role);
            bool jet = false;
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (U32{1} << k)) == 0 &&
                    sameDir(thrusterJetDirection(k, pods[r.pod].side), r.direction)) {
                    jet = true;
                }
            }
            if (jet) continue;
            EXPECT_TRUE(exhaustClearsBody(suit, r.pod, r.direction, length)) << r.pod;
            EXPECT_TRUE(exhaustClearsPack(suit, r.pod, r.direction, length)) << r.pod;
        }
    }
}

TEST(SuitExhaustRaysTest, AMirrorPairsRaysAreMirroredInTheSameOrder) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        std::size_t pairs = 0;
        for (std::size_t q = 0; 2 * q + 1 < pods.size(); ++q) {
            if (!isMirrorPair(pods, q)) continue;
            ++pairs;
            std::vector<ExhaustRay> const a = raysOf(rays, 2 * q);
            std::vector<ExhaustRay> const b = raysOf(rays, 2 * q + 1);
            ASSERT_EQ(a.size(), b.size()) << q;
            for (std::size_t j = 0; j < a.size(); ++j) {
                expectNear(b[j].origin, mirrored(a[j].origin));
                expectNear(b[j].direction, mirrored(a[j].direction), 1e-12);
                EXPECT_DOUBLE_EQ(b[j].length, a[j].length);
                EXPECT_DOUBLE_EQ(b[j].radius_mm, a[j].radius_mm);
            }
        }
        EXPECT_GT(pairs, 0u);
    }
}

// A main with a row in the slide table has at least one ray whose origin is slid off the rest
// outlet (a non-zero `thrusterSlideMm` along the ray).
TEST(SuitExhaustRaysTest, EveryMainWithASlideRowHasASlidRay) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            bool const has_row = std::any_of(
                k_jet_slides.begin(), k_jet_slides.end(),
                [&](JetSlide const& row) { return row.suit == suit && row.role == pods[i].role; });
            if (!has_row) continue;
            std::size_t slid = 0;
            for (ExhaustRay const& r : raysOf(rays, i)) {
                V const rest = centreOf(pods[i]) +
                               (r.direction * (k_pod_outlet_depth_share * radiusOf(pods[i])));
                if (len(r.origin - rest) > 1e-6) ++slid;
            }
            EXPECT_GT(slid, 0u) << "pod " << i;
        }
    }
}

TEST(SuitExhaustRaysTest, IsDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ExhaustRay> const a = suitExhaustRays(suit);
        std::vector<ExhaustRay> const b = suitExhaustRays(suit);
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t j = 0; j < a.size(); ++j) {
            expectNear(a[j].origin, b[j].origin, 0.0);
            expectNear(a[j].direction, b[j].direction, 0.0);
            EXPECT_EQ(a[j].length, b[j].length);
            EXPECT_EQ(a[j].radius_mm, b[j].radius_mm);
            EXPECT_EQ(a[j].pod, b[j].pod);
        }
    }
}

// --- thrusterHousing ---

double drawnBodyOutside(suit::SuitType suit, V const& p) {
    double best = k_inf;
    for (BodyPart const& part : suitBody(suit)) {
        best = std::min(best, bodyPartOutsideMm(part, p.x, p.y, p.z));
    }
    return best;
}

TEST(ThrusterHousingTest, EveryOrbsHousingFollowsTheRule) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ThrusterStalk> const stalks = thrusterStalks(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            ThrusterHousing const h = thrusterHousing(suit, i);
            EXPECT_EQ(h.pod, i);
            expectNear(h.center, centreOf(pods[i]), k_tol);
            EXPECT_DOUBLE_EQ(h.ball_radius_mm, radiusOf(pods[i]));
            expectNear(h.anchor, V{stalks[i].to[0], stalks[i].to[1], stalks[i].to[2]}, k_tol);
            EXPECT_LT(drawnBodyOutside(suit, h.anchor), 0.0) << "anchor inside the body, orb " << i;
            EXPECT_DOUBLE_EQ(h.bridge_radius_mm, k_housing_bridge_share * h.ball_radius_mm);
            EXPECT_NEAR(len(h.cup_axis), 1.0, 1e-12);
            V sum{};
            U32 const forbidden = thrusterForbiddenMask(suit, pods[i].role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (U32{1} << k)) != 0) {
                    sum = sum + thrusterJetDirection(k, pods[i].side);
                }
            }
            expectNear(h.cup_axis, sum / len(sum), 1e-9);
            EXPECT_GT(dot(h.cup_axis, sum), 0.0);
        }
    }
}

TEST(ThrusterHousingTest, AMirrorPairsHousingsAreMirrored) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t q = 0; 2 * q + 1 < pods.size(); ++q) {
            if (!isMirrorPair(pods, q)) continue;
            ThrusterHousing const a = thrusterHousing(suit, 2 * q);
            ThrusterHousing const b = thrusterHousing(suit, 2 * q + 1);
            expectNear(b.center, mirrored(a.center), k_tol);
            expectNear(b.anchor, mirrored(a.anchor), k_tol);
            expectNear(b.cup_axis, mirrored(a.cup_axis), 1e-12);
            EXPECT_DOUBLE_EQ(b.ball_radius_mm, a.ball_radius_mm);
            EXPECT_DOUBLE_EQ(b.bridge_radius_mm, a.bridge_radius_mm);
        }
    }
}

// --- thrusterHousingOutsideMm ---

// A spread of unit directions: the 26 jet directions of the right side.
std::vector<V> sampleDirections() {
    std::vector<V> out;
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        out.push_back(thrusterJetDirection(k, ThrusterSide::k_right));
    }
    return out;
}

struct FootHousing {
    suit::SuitType suit;
    std::size_t pod;
};

std::vector<FootHousing> footHousings() {
    std::vector<FootHousing> out;
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (isFoot(pods[i].role)) out.push_back({suit, i});
        }
    }
    return out;
}

double cupTerm(ThrusterHousing const& h, V const& p) {
    double const r = h.ball_radius_mm;
    double const h_lip = k_housing_lip_share * r;
    V const d = p - h.center;
    return std::max(len(d) - (r + k_pack_orb_gap_mm + k_pack_shell_mm),
                    -dot(d, h.cup_axis) - h_lip);
}

double bridgeTerm(ThrusterHousing const& h, V const& p) {
    V const ab = h.anchor - h.center;
    double const t = std::clamp(dot(p - h.center, ab) / dot(ab, ab), 0.0, 1.0);
    return len(p - (h.center + (ab * t))) - h.bridge_radius_mm;
}

TEST(ThrusterHousingOutsideTest, TheFootOrbsOfTheMediumAndHeavyHaveHousings) {
    EXPECT_FALSE(footHousings().empty());
}

TEST(ThrusterHousingOutsideTest, TheCavityAroundTheOrbIsOutside) {
    for (FootHousing const& f : footHousings()) {
        ThrusterHousing const h = thrusterHousing(f.suit, f.pod);
        std::vector<ExhaustRay> const rays = suitExhaustRays(f.suit);
        double const cavity = h.ball_radius_mm + k_pack_orb_gap_mm;
        for (V const& u : sampleDirections()) {
            for (double const s : {0.0, 0.5, 0.9, 0.999}) {
                V const p = h.center + (u * (s * cavity));
                EXPECT_GT(thrusterHousingOutsideMm(h, rays, p), 0.0)
                    << suit::name(f.suit) << " pod " << f.pod;
            }
        }
    }
}

TEST(ThrusterHousingOutsideTest, PointsInsideAnyColumnAreOutside) {
    for (FootHousing const& f : footHousings()) {
        ThrusterHousing const h = thrusterHousing(f.suit, f.pod);
        std::vector<ExhaustRay> const rays = suitExhaustRays(f.suit);
        for (ExhaustRay const& r : rays) {
            for (double const s : {0.0, 5.0, 20.0, 60.0, 150.0}) {
                V const p = r.origin + (r.direction * s);
                ASSERT_GT(exhaustCarveMm(rays, p), 0.0);
                EXPECT_GT(thrusterHousingOutsideMm(h, rays, p), 0.0)
                    << suit::name(f.suit) << " pod " << f.pod << " ray of " << r.pod;
            }
        }
    }
}

TEST(ThrusterHousingOutsideTest, CupAndBridgePointsClearOfCavityAndColumnsAreInside) {
    double const e = k_housing_carve_round_mm;
    for (FootHousing const& f : footHousings()) {
        SCOPED_TRACE(suit::name(f.suit));
        ThrusterHousing const h = thrusterHousing(f.suit, f.pod);
        std::vector<ExhaustRay> const rays = suitExhaustRays(f.suit);
        double const cavity = h.ball_radius_mm + k_pack_orb_gap_mm;
        std::vector<V> samples;
        for (V const& u : sampleDirections()) {
            for (double const w : {0.1, 0.5, 0.9}) {
                samples.push_back(h.center + (u * (cavity + (w * k_pack_shell_mm))));
            }
        }
        for (double const t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            V const axis = h.center + ((h.anchor - h.center) * t);
            samples.push_back(axis);
            for (V const& u : sampleDirections()) {
                samples.push_back(axis + (u * (0.5 * h.bridge_radius_mm)));
            }
        }
        std::size_t checked = 0;
        for (V const& p : samples) {
            if (len(p - h.center) <= cavity) continue;
            if (exhaustCarveMm(rays, p) > -e) continue;
            if (cupTerm(h, p) > 0.0 && bridgeTerm(h, p) > 0.0) continue;
            ++checked;
            EXPECT_LE(thrusterHousingOutsideMm(h, rays, p), 0.0) << "pod " << f.pod;
        }
        EXPECT_GT(checked, 0u) << "pod " << f.pod;
    }
}

TEST(ThrusterHousingOutsideTest, PointsBeyondBothTermsByAQuarterWallAreOutside) {
    double const margin = (k_pack_shell_mm / 4.0) + 1.0;
    for (FootHousing const& f : footHousings()) {
        ThrusterHousing const h = thrusterHousing(f.suit, f.pod);
        std::vector<ExhaustRay> const rays = suitExhaustRays(f.suit);
        double const shell = h.ball_radius_mm + k_pack_orb_gap_mm + k_pack_shell_mm;
        std::size_t checked = 0;
        for (V const& u : sampleDirections()) {
            for (double const extra : {margin, margin + 5.0, margin + 40.0}) {
                V const p = h.center + (u * (shell + extra));
                if (std::min(cupTerm(h, p), bridgeTerm(h, p)) < margin) continue;
                ++checked;
                EXPECT_GT(thrusterHousingOutsideMm(h, rays, p), 0.0)
                    << suit::name(f.suit) << " pod " << f.pod;
            }
        }
        EXPECT_GT(checked, 0u);
    }
}

TEST(ThrusterHousingOutsideTest, ACupAloneHasNoBridge) {
    for (FootHousing const& f : footHousings()) {
        ThrusterHousing h = thrusterHousing(f.suit, f.pod);
        h.bridge_radius_mm = 0.0;
        // A point on the bridge axis well past the cup is outside without the bridge.
        V const p = h.anchor;
        if (cupTerm(h, p) <= k_pack_shell_mm) continue;
        EXPECT_GT(thrusterHousingOutsideMm(h, {}, p), 0.0);
    }
}

TEST(ThrusterHousingOutsideTest, IsDeterministic) {
    for (FootHousing const& f : footHousings()) {
        ThrusterHousing const h = thrusterHousing(f.suit, f.pod);
        std::vector<ExhaustRay> const rays = suitExhaustRays(f.suit);
        for (V const& u : sampleDirections()) {
            V const p = h.center + (u * 50.0);
            EXPECT_EQ(thrusterHousingOutsideMm(h, rays, p), thrusterHousingOutsideMm(h, rays, p));
        }
    }
}

}  // namespace
}  // namespace unbound
