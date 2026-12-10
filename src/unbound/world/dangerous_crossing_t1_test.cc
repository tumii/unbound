/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hand-edited default `dangerous_crossing_t1`, probed through loadMap and
// structureContainsPoint: each base is one frustum with a flag tunnel, two niches, a shaft and a
// roof tunnel; the pagoda roofs float over an open 45-degree bevelled base; the bridge decks run
// open and continuous from slab to slab with a pole either side at each end.
// Points are given in each piece's local frame (u, v, z) in the manifest, then turned to world by
// the map's two quarter turns: manifest (x, y) -> world (-x, -y), z unchanged.

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/top_surface.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

struct Frame {
    double cx;
    double cy;
    double yaw_deg;
};

Vec3<double> toWorld(Frame const& f, double u, double v, double z) {
    double const yaw = f.yaw_deg * std::numbers::pi / 180.0;
    double const x = f.cx + std::cos(yaw) * u - std::sin(yaw) * v;
    double const y = f.cy + std::sin(yaw) * u + std::cos(yaw) * v;
    return Vec3<double>{-x, -y, z};
}

class DangerousCrossingT1Test : public ::testing::Test {
   protected:
    static void SetUpTestSuite() {
        auto* loaded = new GameMap(loadMap("maps/dangerous_crossing_t1.map.ubd"));
        buildRegionIndex(loaded);
        map = loaded;
    }
    static void TearDownTestSuite() {
        delete map;
        map = nullptr;
    }

    /// Whether some structure of the map contains the local point of frame `f`.
    static bool solid(Frame const& f, double u, double v, double z) {
        Vec3<double> const p = toWorld(f, u, v, z);
        for (StructurePrimitive const& s : map->structures) {
            if (structureContainsPoint(s, p)) {
                return true;
            }
        }
        return false;
    }

    /// The terrain's top surface under the local point (u, v) of frame `f`.
    static MilliMeterF64 terrain(Frame const& f, double u, double v) {
        Vec3<double> const p = toWorld(f, u, v, 0.0);
        return topSurfaceHeight(*map, p.x * mm, p.y * mm);
    }

    static GameMap const* map;
};

GameMap const* DangerousCrossingT1Test::map = nullptr;

// Base frame and floor z (the team's flag z); the host frustum spans z_f - 22 m to z_f + 32 m.
struct Base {
    char const* name;
    Frame frame;
    double z_f;
    double bottom() const { return z_f - 22000.0; }
    double top() const { return z_f + 32000.0; }
    double hx(double z) const { return 18000.0 - 13924.0 * (z - bottom()) / 54000.0; }
    double hy(double z) const { return 18750.0 - 10750.0 * (z - bottom()) / 54000.0; }
};

Base const k_bases[] = {
    {"team1", {168375.0017678073, 163277.3031676729, -119.164908}, 119485.5},
    {"team2", {-54184.99792475498, -153124.99702465927, -124.895059}, 124272.0},
};

struct Pagoda {
    char const* name;
    Frame frame;
    double z_b;  // base top
    double z_r;  // roof underside
};

Pagoda const k_pagodas[] = {
    {"pagoda1", {204183.0, 239544.0, -43.543647}, 141100.0, 148100.0},
    {"pagoda2", {-23848.0, -240641.0, -4.583553}, 135740.0, 142740.0},
};

struct Bridge {
    char const* name;
    Frame frame;  // start-slab centre; the deck runs along local +v
    double z_d;   // deck top
    double length;
};

Bridge const k_bridges[] = {
    {"bridge1", {-24892.663742117806, -122499.97412503538, -27.500886}, 99381.3, 113980.8},
    {"bridge2", {55764.1264827312, 20275.03460755011, -35.52218}, 99963.2, 113996.5},
};

TEST_F(DangerousCrossingT1Test, FlagTunnelIsOpenMouthToMouthOverASolidFloor) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double v = -16000.0; v <= 16000.0; v += 500.0) {
            for (double u : {-2500.0, 0.0, 2500.0}) {
                for (double dz : {500.0, 5500.0}) {
                    EXPECT_FALSE(solid(b.frame, u, v, b.z_f + dz))
                        << "u " << u << " v " << v << " dz " << dz;
                }
            }
            if (std::abs(v) <= 14000.0) {
                EXPECT_TRUE(solid(b.frame, 0.0, v, b.z_f - 250.0)) << "floor v " << v;
            }
        }
        for (double u : {-3500.0, 3500.0}) {
            for (double v : {-10000.0, 10000.0}) {
                EXPECT_TRUE(solid(b.frame, u, v, b.z_f + 3000.0)) << "wall u " << u << " v " << v;
            }
        }
    }
}

TEST_F(DangerousCrossingT1Test, NichesAreFourDeepEightLongFourHigh) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double su : {-1.0, 1.0}) {
            EXPECT_FALSE(solid(b.frame, su * 5000.0, 0.0, b.z_f + 2000.0)) << "niche " << su;
            EXPECT_TRUE(solid(b.frame, su * 5000.0, 5000.0, b.z_f + 2000.0)) << "end " << su;
            EXPECT_TRUE(solid(b.frame, su * 5000.0, -5000.0, b.z_f + 2000.0)) << "end " << su;
            EXPECT_TRUE(solid(b.frame, su * 7500.0, 0.0, b.z_f + 2000.0)) << "depth " << su;
            EXPECT_TRUE(solid(b.frame, su * 5000.0, 0.0, b.z_f + 4500.0)) << "height " << su;
        }
    }
}

TEST_F(DangerousCrossingT1Test, ShaftRisesFromFlagIntoAnOpenRoofTunnelUnderASolidRidge) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double dz = 500.0; dz <= 26500.0; dz += 500.0) {
            EXPECT_FALSE(solid(b.frame, 0.0, 0.0, b.z_f + dz)) << "shaft dz " << dz;
        }
        for (double v = -12000.0; v <= 12000.0; v += 500.0) {
            for (double u : {-2500.0, 0.0, 2500.0}) {
                for (double dz : {21500.0, 26500.0}) {
                    EXPECT_FALSE(solid(b.frame, u, v, b.z_f + dz))
                        << "u " << u << " v " << v << " dz " << dz;
                }
            }
        }
        EXPECT_TRUE(solid(b.frame, 0.0, 6000.0, b.z_f + 20750.0));
        EXPECT_TRUE(solid(b.frame, 0.0, -6000.0, b.z_f + 20750.0));
        EXPECT_TRUE(solid(b.frame, 0.0, 0.0, b.z_f + 27500.0));
        EXPECT_FALSE(solid(b.frame, 0.0, 0.0, b.z_f + 32500.0));
    }
}

TEST_F(DangerousCrossingT1Test, EveryBaseFaceIsOnePlaneWithoutLedgeOrOverhang) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double z = b.bottom() + 500.0; z <= b.top() - 500.0; z += 1000.0) {
            double const hx = b.hx(z);
            double const hy = b.hy(z);
            for (double s : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(b.frame, s * (hx - 100.0), 0.0, z)) << "x in, z " << z;
                EXPECT_FALSE(solid(b.frame, s * (hx + 100.0), 0.0, z)) << "x out, z " << z;
                for (double su : {-1.0, 1.0}) {
                    EXPECT_TRUE(solid(b.frame, su * 3500.0, s * (hy - 100.0), z))
                        << "y in, z " << z;
                    EXPECT_FALSE(solid(b.frame, su * 3500.0, s * (hy + 100.0), z))
                        << "y out, z " << z;
                }
            }
        }
    }
}

TEST_F(DangerousCrossingT1Test, PagodaRoofFloatsOverAnOpenBevelledBase) {
    double const top_half = 6666.665;
    for (Pagoda const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        for (double u : {-6000.0, 0.0, 6000.0}) {
            for (double v : {-6000.0, 0.0, 6000.0}) {
                for (double z = p.z_b + 250.0; z <= p.z_r - 250.0; z += 500.0) {
                    EXPECT_FALSE(solid(p.frame, u, v, z)) << "u " << u << " v " << v << " z " << z;
                }
            }
        }
        EXPECT_TRUE(solid(p.frame, 0.0, 0.0, p.z_r + 500.0));
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(p.frame, s * 6500.0, 0.0, p.z_b - 100.0));
            EXPECT_TRUE(solid(p.frame, 0.0, s * 6500.0, p.z_b - 100.0));
            for (double d : {250.0, 750.0}) {
                double const r = s * (top_half + d);
                EXPECT_TRUE(solid(p.frame, r, 0.0, p.z_b - d - 100.0)) << "bevel u " << r;
                EXPECT_FALSE(solid(p.frame, r, 0.0, p.z_b - d + 100.0)) << "bevel u " << r;
                EXPECT_TRUE(solid(p.frame, 0.0, r, p.z_b - d - 100.0)) << "bevel v " << r;
                EXPECT_FALSE(solid(p.frame, 0.0, r, p.z_b - d + 100.0)) << "bevel v " << r;
            }
        }
    }
}

// A pagoda's bottom footprint (the top square grown by the bevel depth) on a 0.5 m grid that
// includes both edges.
std::vector<double> footprintSamples(double bottom_half) {
    std::vector<double> out;
    for (double t = -bottom_half; t < bottom_half; t += 500.0) {
        out.push_back(t);
    }
    out.push_back(bottom_half);
    return out;
}

TEST_F(DangerousCrossingT1Test, PagodaFloorClearsTheTerrainUnderTheWholeBottomFootprint) {
    double const bottom_half = 6666.665 + 1000.0;
    for (Pagoda const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        std::vector<double> const t = footprintSamples(bottom_half);
        for (double u : t) {
            for (double v : t) {
                EXPECT_LT(terrain(p.frame, u, v), p.z_b * mm) << "u " << u << " v " << v;
            }
        }
    }
}

// A readable platform: along at least one whole side (the downhill one) the platform top stands
// at least 1 m over the terrain at the bottom footprint's edge, so its bevel shows.
TEST_F(DangerousCrossingT1Test, PagodaPlatformShowsARaisedEdgeAlongAWholeSide) {
    constexpr double k_readable_edge_mm = 1000.0;
    for (Pagoda const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        double const bottom_half = 6666.665 + 1000.0;
        std::vector<double> const t = footprintSamples(bottom_half);
        double best_edge_mm = 0.0;
        for (int side = 0; side < 4; ++side) {
            double const s = side % 2 == 0 ? 1.0 : -1.0;
            double highest_mm = std::numeric_limits<double>::lowest();
            for (double along : t) {
                double const u = side < 2 ? s * bottom_half : along;
                double const v = side < 2 ? along : s * bottom_half;
                highest_mm = std::max(highest_mm, terrain(p.frame, u, v).numerical_value_in(mm));
            }
            best_edge_mm = std::max(best_edge_mm, p.z_b - highest_mm);
        }
        EXPECT_GE(best_edge_mm, k_readable_edge_mm);
    }
}

TEST_F(DangerousCrossingT1Test,
       PagodaSkirtFillsTheBottomFootprintFromUnderTheTerrainToTheBevelFoot) {
    double const d = 1000.0;
    double const bottom_half = 6666.665 + d;
    for (Pagoda const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        std::vector<double> const t = footprintSamples(bottom_half);
        MilliMeterF64 lowest = terrain(p.frame, 0.0, 0.0);
        for (double u : t) {
            for (double v : t) {
                lowest = std::min(lowest, terrain(p.frame, u, v));
            }
        }
        // The skirt's foot lies at least 1 m under the lowest terrain of the footprint.
        double const z_lo = lowest.numerical_value_in(mm) - 900.0;
        double const z_hi = p.z_b - d - 100.0;
        ASSERT_LT(z_lo, z_hi);
        double const c = bottom_half - 100.0;
        for (double su : {-1.0, 1.0}) {
            for (double sv : {-1.0, 1.0}) {
                for (double z = z_lo; z < z_hi; z += 250.0) {
                    EXPECT_TRUE(solid(p.frame, su * c, sv * c, z))
                        << "corner " << su << " " << sv << " z " << z;
                }
                EXPECT_TRUE(solid(p.frame, su * c, sv * c, z_hi)) << "corner top";
            }
        }
        double const z_mid = 0.5 * (z_lo + z_hi);
        double const out = bottom_half + 100.0;
        for (double s : {-1.0, 1.0}) {
            EXPECT_FALSE(solid(p.frame, s * out, 0.0, z_mid)) << "outside u " << s;
            EXPECT_FALSE(solid(p.frame, 0.0, s * out, z_mid)) << "outside v " << s;
            EXPECT_FALSE(solid(p.frame, s * out, s * out, z_mid)) << "outside corner " << s;
        }
    }
}

TEST_F(DangerousCrossingT1Test, BridgeDeckIsOpenAndContinuousWithPolesAtBothEnds) {
    for (Bridge const& b : k_bridges) {
        SCOPED_TRACE(b.name);
        for (double v = -5750.0; v <= b.length + 5750.0; v += 500.0) {
            for (double u : {-4900.0, 0.0, 4900.0}) {
                for (double dz : {500.0, 2500.0}) {
                    EXPECT_FALSE(solid(b.frame, u, v, b.z_d + dz))
                        << "u " << u << " v " << v << " dz " << dz;
                }
            }
            EXPECT_TRUE(solid(b.frame, 0.0, v, b.z_d - 100.0)) << "deck v " << v;
        }
        for (double u : {-5500.0, 5500.0}) {
            for (double v : {8000.0, b.length - 8000.0}) {
                EXPECT_TRUE(solid(b.frame, u, v, b.z_d + 2900.0)) << "pole u " << u << " v " << v;
            }
        }
    }
}

}  // namespace
}  // namespace unbound
