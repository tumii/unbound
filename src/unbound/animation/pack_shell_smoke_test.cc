/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numbers>
#include <span>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/thruster_slide.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

V centerOf(ThrusterGeometry const& pod) {
    return {mmOf(pod.center.right), mmOf(pod.center.forward), mmOf(pod.center.up)};
}

bool nearChestOrb(suit::SuitType suit, V const& p, double extra) {
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_chest) continue;
        if (magnitude(p - centerOf(pod)) < mmOf(pod.radius) + extra) return true;
    }
    return false;
}

TEST(PackShellSmokeTest, PointsDeepInsideTheDrawnPackAreInsideThePackBody) {
    for (suit::SuitType const suit : k_suits) {
        BodyPart pack{};
        for (BodyPart const& part : suitBody(suit)) {
            if (part.kind == BodyPartKind::k_backpack) pack = part;
        }
        V const a{mmOf(pack.a.right), mmOf(pack.a.forward), mmOf(pack.a.up)};
        BodyPart const spine = packSpinePart(suit);
        double const spine_bottom = mmOf(spine.a.up) - mmOf(spine.half_extents.up);
        V const half{std::max(mmOf(pack.half_extents.right), mmOf(pack.taper_bottom_half_right)),
                     mmOf(pack.half_extents.forward), mmOf(pack.half_extents.up)};
        std::size_t checked = 0;
        for (double r = -half.x; r <= half.x; r += 7.0) {
            for (double f = -half.y; f <= half.y; f += 3.0) {
                for (double u = -half.z; u <= half.z; u += 7.0) {
                    V const p = a + V{r, f, u};
                    if (bodyPartOutsideMm(pack, p.x, p.y, p.z) > -k_pack_shell_mm) continue;
                    if (nearChestOrb(suit, p, k_pack_orb_gap_mm + (2.0 * k_pack_shell_mm)))
                        continue;
                    if (p.z < spine_bottom + k_pack_shell_mm) continue;
                    ++checked;
                    EXPECT_LT(packBodyOutsideMm(suit, p.x, p.y, p.z), 0.0)
                        << "suit " << static_cast<int>(suit) << " at " << p.x << ", " << p.y << ", "
                        << p.z;
                }
            }
        }
        EXPECT_GT(checked, 0U);
    }
}

TEST(PackShellSmokeTest, EveryChestOrbSitsInAnOpenCavity) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            if (thrusterBone(pod) != Bone::k_chest) continue;
            V const c = centerOf(pod);
            double const reach = mmOf(pod.radius) + k_pack_orb_gap_mm - 0.5;
            for (int i = 0; i <= 12; ++i) {
                double const theta = std::numbers::pi * i / 12.0;
                for (int j = 0; j < 24; ++j) {
                    double const phi = 2.0 * std::numbers::pi * j / 24.0;
                    V const p = c + (V{std::sin(theta) * std::cos(phi),
                                       std::sin(theta) * std::sin(phi), std::cos(theta)} *
                                     reach);
                    EXPECT_GT(packBodyOutsideMm(suit, p.x, p.y, p.z), 0.0)
                        << "suit " << static_cast<int>(suit);
                }
            }
        }
    }
}

TEST(PackShellSmokeTest, EveryAllowedJetOfAChestOrbRunsThroughACut) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            if (thrusterBone(pod) != Bone::k_chest) continue;
            U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
            double const radius = mmOf(pod.radius);
            double const sigma = pod.side == ThrusterSide::k_left ? -1.0 : 1.0;
            double const column = (k_pod_outlet_radius_share * radius) +
                                  mmOf(k_thruster_exhaust_margin) + k_pack_carve_extra_mm;
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (U32{1} << k)) != 0) continue;
                JetDirection const& g = k_jet_directions[k];
                V const d = normalized(
                    V{sigma * g.out, static_cast<double>(g.forward), static_cast<double>(g.up)});
                V const outlet = centerOf(pod) + thrusterJetSlideMm(suit, pod.role, pod.side, k) +
                                 (d * (k_pod_outlet_depth_share * radius));
                for (double along = 0.0; along <= 3000.0; along += 10.0) {
                    V const p = outlet + (d * along);
                    EXPECT_GE(packBodyOutsideMm(suit, p.x, p.y, p.z), column - 1e-9)
                        << "suit " << static_cast<int>(suit) << " jet " << k;
                }
            }
        }
    }
}

// The pack-body broad phase is exact: for every orb and every clearance cell's representative,
// exhaustClearsPack agrees with exhaustClearsSolid over packBodyOutsideMm on a box that holds every
// sample of the column (the bounds grown by the flame and the orb), so no sample is skipped there.
TEST(PackShellSmokeTest, ThePackBodyClearanceSkipsNoSampleThatMatters) {
    MilliMeterF64 const length{k_thruster_flame_length};
    for (suit::SuitType const suit : k_suits) {
        PackBounds const b = packShellBounds(suit);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::function<double(V const&)> const body = [suit](V const& p) {
            return packBodyOutsideMm(suit, p.x, p.y, p.z);
        };
        for (std::size_t i = 0; i < pods.size(); ++i) {
            V const c = centerOf(pods[i]);
            double const reach = mmOf(k_thruster_flame_length) + (2.0 * mmOf(pods[i].radius));
            std::array<double, 3> const cc{c.x, c.y, c.z};
            std::array<double, 3> low{};
            std::array<double, 3> high{};
            for (std::size_t k = 0; k < 3; ++k) {
                low[k] = std::min(b.low[k], cc[k] - reach);
                high[k] = std::max(b.high[k], cc[k] + reach);
            }
            for (std::size_t cell = 0; cell < k_thruster_clearance_cells; ++cell) {
                V const d = thrusterClearanceCellRepresentative(cell);
                V const slid = c + thrusterSlideMm(suit, pods[i].role, pods[i].side, d);
                EXPECT_EQ(exhaustClearsPack(suit, i, d, length),
                          exhaustClearsSolid(slid, pods[i].radius, d, length, low, high, body))
                    << static_cast<int>(suit) << " pod " << i << " cell " << cell;
            }
        }
    }
}

// Every point closer than `R + k_pack_orb_gap_mm` to a chest orb's rest centre is outside, at
// every depth of the cavity (the cavities stay at the rest centres).
TEST(PackShellSmokeTest, EveryPointInsideAChestOrbsCavityIsOutside) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            if (thrusterBone(pod) != Bone::k_chest) continue;
            V const c = centerOf(pod);
            double const cavity = mmOf(pod.radius) + k_pack_orb_gap_mm;
            for (double const share : {0.0, 0.3, 0.6, 0.9, 0.999}) {
                for (int i = 0; i <= 6; ++i) {
                    double const theta = std::numbers::pi * i / 6.0;
                    for (int j = 0; j < 12; ++j) {
                        double const phi = 2.0 * std::numbers::pi * j / 12.0;
                        V const p = c + (V{std::sin(theta) * std::cos(phi),
                                           std::sin(theta) * std::sin(phi), std::cos(theta)} *
                                         (share * cavity));
                        EXPECT_GT(packBodyOutsideMm(suit, p.x, p.y, p.z), 0.0)
                            << suit::name(suit) << " share " << share;
                    }
                }
            }
        }
    }
}

// The cut rays of a chest main's allowed jets start at the slid outlets: sampled from
// `suitExhaustRays`, every point of such a ray, the outlet included, has the pack body at least the
// ray's column radius away, and the exhaust along the jet clears the pack.
TEST(PackShellSmokeTest, EverySlidJetRayOfAChestMainRunsThroughACut) {
    MilliMeterF64 const length = MilliMeterF64{k_thruster_flame_length};
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::size_t checked = 0;
        std::size_t slid = 0;
        for (ExhaustRay const& ray : suitExhaustRays(suit)) {
            ThrusterGeometry const& pod = pods[ray.pod];
            if (thrusterBone(pod) != Bone::k_chest || !isMainThruster(pod.role)) continue;
            U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
            bool jet = false;
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (U32{1} << k)) != 0) continue;
                V const d = thrusterJetDirection(k, pod.side);
                if (magnitude(d - ray.direction) < 1e-12) jet = true;
            }
            if (!jet) continue;
            ++checked;
            V const rest =
                centerOf(pod) + (ray.direction * (k_pod_outlet_depth_share * mmOf(pod.radius)));
            if (magnitude(ray.origin - rest) > 1e-6) ++slid;
            EXPECT_TRUE(exhaustClearsPack(suit, ray.pod, ray.direction, length)) << ray.pod;
            for (double along = 0.0; along <= ray.length; along += 25.0) {
                V const p = ray.origin + (ray.direction * along);
                EXPECT_GE(packBodyOutsideMm(suit, p.x, p.y, p.z), ray.radius_mm - 1e-9)
                    << "pod " << ray.pod << " along " << along;
            }
            for (double const along : {0.0, 100.0, 500.0, 3000.0}) {
                V const p = ray.origin + (ray.direction * along);
                EXPECT_GE(packBodyOutsideMm(suit, p.x, p.y, p.z),
                          ray.radius_mm - k_pack_carve_extra_mm - 1e-6)
                    << "pod " << ray.pod << " along " << along;
            }
        }
        EXPECT_GT(checked, 0U);
        EXPECT_GT(slid, 0U);
    }
}

}  // namespace
}  // namespace unbound
