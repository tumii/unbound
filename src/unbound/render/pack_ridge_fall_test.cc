/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// packRidgeOutsideMm's fall below the stow floor, against its Doxygen, on every suit. Relations
// only: the fall's width is read from packSpinePart, never pinned.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound::render3d {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_t = k_pack_shell_mm;

double whole(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
double floorOf(suit::SuitType suit) { return whole(suitGeometry(suit).stow_floor_up); }
double rearPlane(suit::SuitType suit) {
    return whole(bodyLandmarks(suitGeometry(suit).body_proportions).backpack_rear);
}

// `w_b` as the header defines it.
double bottomHalfWidth(suit::SuitType suit) {
    BodyPart const spine = packSpinePart(suit);
    double const taper = whole(spine.taper_bottom_half_right);
    return taper != 0.0 ? taper : whole(spine.half_extents.right);
}

struct Orb {
    Vec3<double> centre;
    double radius;
};

// Every chest orb (`thrusterBone == k_chest`), signed `right`.
std::vector<Orb> chestOrbs(suit::SuitType suit) {
    std::vector<Orb> orbs;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_chest) continue;
        orbs.push_back({{whole(pod.center.right), whole(pod.center.forward), whole(pod.center.up)},
                        whole(pod.radius)});
    }
    return orbs;
}

// Calls `check(r, f, u)` over the pack's bounds grown by a margin, `u` limited to `[low, high]`.
template <typename Check>
void forBand(suit::SuitType suit, double low, double high, double step, Check const& check) {
    constexpr double k_margin = 60.0;
    PackBounds const box = packShellBounds(suit);
    for (double u = low; u <= high; u += step) {
        for (double r = box.low[0] - k_margin; r <= box.high[0] + k_margin; r += step) {
            for (double f = box.low[1] - k_margin; f <= box.high[1] + k_margin; f += step) {
                check(r, f, u);
            }
        }
    }
}

class PackRidgeFallTest : public ::testing::TestWithParam<suit::SuitType> {};

INSTANTIATE_TEST_SUITE_P(EverySuit, PackRidgeFallTest, ::testing::ValuesIn(k_suits));

TEST_P(PackRidgeFallTest, BelowTheFloorAndTwoWallsUpEveryPointBehindTheRearPlaneIsOutside) {
    suit::SuitType const suit = GetParam();
    double const plane = rearPlane(suit);
    double const top = floorOf(suit) + (2.0 * k_t);
    int checked = 0;
    forBand(suit, spineRidgeBottomMm(suit) - 10.0, top - 0.5, 4.0,
            [&](double r, double f, double u) {
                if (f >= plane) return;
                ++checked;
                ASSERT_GT(packRidgeOutsideMm(suit, r, f, u), 0.0) << r << " " << f << " " << u;
            });
    EXPECT_GT(checked, 0);
}

TEST_P(PackRidgeFallTest, BelowTheFloorAndTwoWallsUpEveryPointInAFirableColumnIsOutside) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    ASSERT_FALSE(rays.empty());
    double const top = floorOf(suit) + (2.0 * k_t);
    int checked = 0;
    forBand(suit, spineRidgeBottomMm(suit) - 10.0, top - 0.5, 4.0,
            [&](double r, double f, double u) {
                if (exhaustCarveMm(rays, Vec3<double>{r, f, u}) <= 0.0) return;
                ++checked;
                ASSERT_GT(packRidgeOutsideMm(suit, r, f, u), 0.0) << r << " " << f << " " << u;
            });
    EXPECT_GT(checked, 0);
}

TEST_P(PackRidgeFallTest, AWallBelowTheFloorNothingAWallPastTheBottomHalfWidthIsInside) {
    suit::SuitType const suit = GetParam();
    double const limit = bottomHalfWidth(suit) + k_t;
    int checked = 0;
    forBand(suit, spineRidgeBottomMm(suit) - 10.0, floorOf(suit) - k_t, 3.0,
            [&](double r, double f, double u) {
                if (std::fabs(r) < limit) return;
                ++checked;
                ASSERT_GT(packRidgeOutsideMm(suit, r, f, u), 0.0) << r << " " << f << " " << u;
            });
    EXPECT_GT(checked, 0);
    // On the limit itself.
    for (double u = spineRidgeBottomMm(suit); u <= floorOf(suit) - k_t; u += 1.0) {
        for (double f = rearPlane(suit); f <= rearPlane(suit) + 200.0; f += 2.0) {
            ASSERT_GT(packRidgeOutsideMm(suit, limit, f, u), 0.0) << f << " " << u;
        }
    }
}

TEST_P(PackRidgeFallTest, TheFallIsSolidOneMillimetreInsideItsRearAcrossTheBottomWidth) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    std::vector<Orb> const orbs = chestOrbs(suit);
    double const half = bottomHalfWidth(suit) - (2.0 * k_t);
    ASSERT_GT(half, 0.0);
    int checked = 0;
    for (double u = spineRidgeBottomMm(suit) + k_t; u <= floorOf(suit) - k_t; u += 1.0) {
        double const f = spineRidgeRearMm(suit, u, 0.0) + 1.0;
        for (double r = -half; r <= half; r += 2.0) {
            Vec3<double> const p{r, f, u};
            if (exhaustCarveMm(rays, p) > -(k_pack_cell_mm + (2.0 * k_t))) continue;
            bool near_orb = false;
            for (Orb const& orb : orbs) {
                if (magnitude(p - orb.centre) < orb.radius + k_pack_orb_gap_mm + (2.0 * k_t)) {
                    near_orb = true;
                }
            }
            if (near_orb) continue;
            ++checked;
            EXPECT_LT(packRidgeOutsideMm(suit, r, f, u), 0.0) << r << " " << u;
        }
    }
    EXPECT_GT(checked, 0) << "the fall has an unexcepted rear";
}

TEST_P(PackRidgeFallTest, EveryPointInsideAChestOrbsCavityIsOutside) {
    suit::SuitType const suit = GetParam();
    std::vector<Orb> const orbs = chestOrbs(suit);
    ASSERT_FALSE(orbs.empty());
    constexpr int k_rings = 24;
    constexpr int k_around = 48;
    for (Orb const& orb : orbs) {
        for (double const radius :
             {0.0, orb.radius, orb.radius + k_pack_orb_gap_mm - 1.0,
              orb.radius + k_pack_orb_gap_mm - 0.5, orb.radius + k_pack_orb_gap_mm - 0.05}) {
            for (int i = 0; i <= k_rings; ++i) {
                double const polar = std::numbers::pi * i / k_rings;
                for (int j = 0; j < k_around; ++j) {
                    double const azimuth = 2.0 * std::numbers::pi * j / k_around;
                    Vec3<double> const p =
                        orb.centre + Vec3<double>{radius * std::sin(polar) * std::cos(azimuth),
                                                  radius * std::sin(polar) * std::sin(azimuth),
                                                  radius * std::cos(polar)};
                    ASSERT_GT(packRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0)
                        << p.x << " " << p.y << " " << p.z;
                }
            }
        }
    }
}

// `h` of the header: the largest `R + k_pack_orb_gap_mm - |p - c|` over the chest orbs.
double cavityClip(std::vector<Orb> const& orbs, Vec3<double> const& p) {
    double h = -std::numeric_limits<double>::infinity();
    for (Orb const& orb : orbs) {
        h = std::max(h, orb.radius + k_pack_orb_gap_mm - magnitude(p - orb.centre));
    }
    return h;
}

TEST_P(PackRidgeFallTest, AtEveryHeightTheValueIsAtLeastTheCavityClip) {
    suit::SuitType const suit = GetParam();
    std::vector<Orb> const orbs = chestOrbs(suit);
    ASSERT_FALSE(orbs.empty());
    PackBounds const box = packShellBounds(suit);
    int above_floor = 0;
    forBand(suit, spineRidgeBottomMm(suit) - 10.0, box.high[2] + 40.0, 7.0,
            [&](double r, double f, double u) {
                Vec3<double> const p{r, f, u};
                double const h = cavityClip(orbs, p);
                if (h > 0.0 && u > floorOf(suit)) ++above_floor;
                ASSERT_GE(packRidgeOutsideMm(suit, r, f, u), h - 1e-9) << r << " " << f << " " << u;
            });
    // Near every orb, densely, whatever its height.
    for (Orb const& orb : orbs) {
        double const reach = orb.radius + k_pack_orb_gap_mm + 2.0;
        for (double dr = -reach; dr <= reach; dr += 1.5) {
            for (double df = -reach; df <= reach; df += 1.5) {
                for (double du = -reach; du <= reach; du += 1.5) {
                    Vec3<double> const p = orb.centre + Vec3<double>{dr, df, du};
                    ASSERT_GE(packRidgeOutsideMm(suit, p.x, p.y, p.z), cavityClip(orbs, p) - 1e-9)
                        << p.x << " " << p.y << " " << p.z;
                }
            }
        }
    }
    RecordProperty("cavity_points_above_floor", above_floor);
}

TEST_P(PackRidgeFallTest, TheFallMirrorsExactlyAndIsDeterministic) {
    suit::SuitType const suit = GetParam();
    forBand(suit, spineRidgeBottomMm(suit) - 10.0, floorOf(suit) + (3.0 * k_t), 5.0,
            [&](double r, double f, double u) {
                double const value = packRidgeOutsideMm(suit, r, f, u);
                ASSERT_EQ(value, packRidgeOutsideMm(suit, -r, f, u));
                ASSERT_EQ(value, packRidgeOutsideMm(suit, r, f, u));
            });
}

}  // namespace
}  // namespace unbound::render3d
