/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hand-edited default `dangerous_crossing_t2`, probed through loadMap and
// structureContainsPoint: each base roof carries an open tunnel with a drop to the flag; the
// pagoda roofs float over an open 45-degree bevelled base; the bridge decks run straight, open and
// continuous between railings, with the round head discs below the deck at both ends.
// Points are given in each piece's local frame (u, v, z) in the manifest, then turned to world by
// the map's one quarter turn: manifest (x, y) -> world (-y, x), z unchanged.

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
    return Vec3<double>{-y, x, z};
}

class DangerousCrossingT2Test : public ::testing::Test {
   protected:
    static void SetUpTestSuite() {
        auto* loaded = new GameMap(loadMap("maps/dangerous_crossing_t2.map.ubd"));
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

GameMap const* DangerousCrossingT2Test::map = nullptr;

// Base frame and flag floor z; the roof tunnel spans z_f + 18 m to z_f + 24 m.
struct Base {
    char const* name;
    Frame frame;
    double z_f;
};

Base const k_bases[] = {
    {"team1", {-281909.0, 201460.94919243112, -30.0}, 104206.0},
    {"team2", {217192.0, -129175.05080756888, -30.0}, 110772.0},
};

struct Pagoda {
    char const* name;
    Frame frame;
    double z_b;  // base top
    double z_r;  // roof underside
    double d;    // bevel depth
};

Pagoda const k_pagodas[] = {
    {"pagodaA", {343635.0801968008, -86395.00653851763, -179.909}, 143270.0, 149270.0, 1000.0},
    {"pagodaB", {-387673.12701892224, 269153.56813566457, -60.0}, 157180.0, 163180.0, 2000.0},
};

struct Bridge {
    char const* name;
    Frame frame;    // origin; the deck runs along local +u (s)
    double z_d;     // deck top
    double s0;      // deck start
    double s1;      // deck end
    double length;  // s of the far head disc
};

Bridge const k_bridges[] = {
    {"bridgeA",
     {-218157.5563769099, 148782.71928024778, -32.287399},
     76953.0,
     -10000.0,
     176000.0,
     160979.6},
    {"bridgeB",
     {158642.81956731208, -92667.75225841635, 147.139729},
     78597.0,
     -8000.0,
     170000.0,
     160980.0},
};

TEST_F(DangerousCrossingT2Test, RoofTunnelIsOpenEndToEnd) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double v = -8000.0; v <= 8000.0; v += 500.0) {
            for (double u : {-3500.0, 0.0, 3500.0}) {
                for (double dz : {18500.0, 23500.0}) {
                    EXPECT_FALSE(solid(b.frame, u, v, b.z_f + dz))
                        << "u " << u << " v " << v << " dz " << dz;
                }
            }
        }
    }
}

TEST_F(DangerousCrossingT2Test, DropFromRoofTunnelToFlagIsOpen) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double dz = 500.0; dz <= 23500.0; dz += 500.0) {
            EXPECT_FALSE(solid(b.frame, 0.0, 0.0, b.z_f + dz)) << "dz " << dz;
        }
    }
}

TEST_F(DangerousCrossingT2Test, RoofTunnelHasFloorRidgeAndRoofPlanesAround) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(b.frame, 0.0, s * 5000.0, b.z_f + 17900.0)) << "floor " << s;
            EXPECT_TRUE(solid(b.frame, s * 5000.0, 0.0, b.z_f + 21000.0)) << "roof plane " << s;
        }
        EXPECT_TRUE(solid(b.frame, 0.0, 0.0, b.z_f + 24500.0)) << "ridge";
    }
}

TEST_F(DangerousCrossingT2Test, PagodaRoofFloatsOverAnOpenBevelledBase) {
    double const top_half = 10950.0;
    for (Pagoda const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        for (double u : {-8000.0, 0.0, 8000.0}) {
            for (double v : {-8000.0, 0.0, 8000.0}) {
                for (double z = p.z_b + 250.0; z <= p.z_r - 250.0; z += 500.0) {
                    EXPECT_FALSE(solid(p.frame, u, v, z)) << "u " << u << " v " << v << " z " << z;
                }
            }
        }
        EXPECT_TRUE(solid(p.frame, 0.0, 0.0, p.z_r + 500.0)) << "roof";
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(p.frame, s * 10500.0, 0.0, p.z_b - 100.0));
            EXPECT_TRUE(solid(p.frame, 0.0, s * 10500.0, p.z_b - 100.0));
            for (double d : {250.0, p.d - 250.0}) {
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

TEST_F(DangerousCrossingT2Test, PagodaFloorClearsTheTerrainUnderTheWholeBottomFootprint) {
    for (Pagoda const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        std::vector<double> const t = footprintSamples(10950.0 + p.d);
        for (double u : t) {
            for (double v : t) {
                EXPECT_LT(terrain(p.frame, u, v), p.z_b * mm) << "u " << u << " v " << v;
            }
        }
    }
}

// A readable platform: along at least one whole side (the downhill one) the platform top stands
// at least 1 m over the terrain at the bottom footprint's edge, so its bevel shows.
TEST_F(DangerousCrossingT2Test, PagodaPlatformShowsARaisedEdgeAlongAWholeSide) {
    constexpr double k_readable_edge_mm = 1000.0;
    for (Pagoda const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        double const bottom_half = 10950.0 + p.d;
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

TEST_F(DangerousCrossingT2Test,
       PagodaSkirtFillsTheBottomFootprintFromUnderTheTerrainToTheBevelFoot) {
    for (Pagoda const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        double const bottom_half = 10950.0 + p.d;
        std::vector<double> const t = footprintSamples(bottom_half);
        MilliMeterF64 lowest = terrain(p.frame, 0.0, 0.0);
        for (double u : t) {
            for (double v : t) {
                lowest = std::min(lowest, terrain(p.frame, u, v));
            }
        }
        // The skirt's foot lies at least 1 m under the lowest terrain of the footprint.
        double const z_lo = lowest.numerical_value_in(mm) - 900.0;
        double const z_hi = p.z_b - p.d - 100.0;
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

TEST_F(DangerousCrossingT2Test, BridgeDeckIsOpenContinuousAndRailed) {
    for (Bridge const& b : k_bridges) {
        SCOPED_TRACE(b.name);
        for (double s = b.s0 + 250.0; s <= b.s1 - 250.0; s += 500.0) {
            for (double v : {-3900.0, 0.0, 3900.0}) {
                for (double dz : {250.0, 2500.0}) {
                    EXPECT_FALSE(solid(b.frame, s, v, b.z_d + dz))
                        << "s " << s << " v " << v << " dz " << dz;
                }
            }
            EXPECT_TRUE(solid(b.frame, s, 0.0, b.z_d - 100.0)) << "deck s " << s;
            EXPECT_TRUE(solid(b.frame, s, 4250.0, b.z_d + 250.0)) << "rail s " << s;
            EXPECT_TRUE(solid(b.frame, s, -4250.0, b.z_d + 250.0)) << "rail s " << s;
        }
    }
}

TEST_F(DangerousCrossingT2Test, HeadDiscsSitUnderTheDeckAtBothEnds) {
    for (Bridge const& b : k_bridges) {
        SCOPED_TRACE(b.name);
        for (double s : {0.0, b.length}) {
            for (double v : {-6000.0, 6000.0}) {
                EXPECT_TRUE(solid(b.frame, s, v, b.z_d - 600.0)) << "disc s " << s << " v " << v;
                EXPECT_FALSE(solid(b.frame, s, v, b.z_d + 100.0)) << "top s " << s << " v " << v;
            }
        }
    }
}

}  // namespace
}  // namespace unbound
