/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hand-edited default `dangerous_crossing_ta`, probed through loadMap and
// structureContainsPoint: each base is a lower frustum, a box and a roof frustum with an open plus
// tunnel, a shaft and a roof tunnel down to the flag, two wedge balconies and corner buttresses;
// the pagoda roofs float over bevelled bases; each pier is one straight piece under the kept deck.
// Points are given as offsets (u, v, z) from a centre in the manifest, then turned to world by the
// map's three quarter turns: manifest (x, y) -> world (y, -x), z unchanged.

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

struct Centre {
    char const* name;
    double cx;
    double cy;
};

Vec3<double> toWorld(Centre const& c, double u, double v, double z) {
    double const x = c.cx + u;
    double const y = c.cy + v;
    return Vec3<double>{y, -x, z};
}

class DangerousCrossingTaTest : public ::testing::Test {
   protected:
    static void SetUpTestSuite() {
        map = new GameMap(loadMap("maps/dangerous_crossing_ta.map.ubd"));
    }
    static void TearDownTestSuite() {
        delete map;
        map = nullptr;
    }

    /// Whether some structure of the map contains the point at offset (u, v, z) from `c`.
    static bool solid(Centre const& c, double u, double v, double z) {
        Vec3<double> const p = toWorld(c, u, v, z);
        for (StructurePrimitive const& s : map->structures) {
            if (structureContainsPoint(s, p)) {
                return true;
            }
        }
        return false;
    }

    static GameMap const* map;
};

GameMap const* DangerousCrossingTaTest::map = nullptr;

Centre const k_bases[] = {{"team1", 347680.0, 56320.0}, {"team2", -348320.0, 56320.0}};

// Flag floor; the plus arms span z 116 m to 124 m, the shaft to 126 m, the roof tunnel to 132 m.
double const k_z_f = 116000.0;

// Lower frustum F, z 84 m to 112 m: its half x narrows from 24 m to 20 m.
double hxF(double z) { return 24000.0 - 4000.0 * (z - 84000.0) / 28000.0; }
// Roof frustum R, z 126 m to 152 m: both halves narrow by 7 m.
double hxR(double z) { return 15000.0 - 7000.0 * (z - 126000.0) / 26000.0; }
double hyR(double z) { return 16000.0 - 7000.0 * (z - 126000.0) / 26000.0; }
// Balcony underside at distance a from the wall face.
double underside(double a) { return 100000.0 + 16000.0 * a / 5000.0; }

Centre const k_pagodas[] = {{"pagodaW", -450320.0, 204320.0}, {"pagodaE", 449680.0, 204320.0}};
double const k_z_b = 150000.0;  // pagoda base top
double const k_z_r = 156000.0;  // pagoda roof underside
double const k_pagoda_top_half = 6900.0;

struct Pier {
    Centre centre;
    double z_bot;
};

Pier const k_piers[] = {
    {{"pier1", -245570.0, 46820.0}, 48000.0},
    {{"pier2", -95341.0, 46820.0}, 49000.0},
    {{"pier3", 94701.0, 46820.0}, 49000.0},
    {{"pier4", 244930.0, 46820.0}, 47000.0},
};

TEST_F(DangerousCrossingTaTest, PlusTunnelIsOpenBothWays) {
    for (Centre const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double z : {116500.0, 123500.0}) {
            for (double w : {-4000.0, 0.0, 4000.0}) {
                for (double v = -16500.0; v <= 16500.0; v += 500.0) {
                    EXPECT_FALSE(solid(b, w, v, z)) << "y arm u " << w << " v " << v << " z " << z;
                }
                for (double u = -14500.0; u <= 14500.0; u += 500.0) {
                    EXPECT_FALSE(solid(b, u, w, z)) << "x arm u " << u << " v " << w << " z " << z;
                }
            }
        }
    }
}

TEST_F(DangerousCrossingTaTest, PlusTunnelHasCoveEndsFloorAndSolidBetweenArms) {
    for (Centre const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(b, s * 15500.0, 0.0, 120000.0)) << "cove end " << s;
            for (double t : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(b, s * 10000.0, t * 10000.0, 120000.0))
                    << "between arms " << s << " " << t;
            }
        }
        for (double u = -14000.0; u <= 14000.0; u += 1000.0) {
            EXPECT_TRUE(solid(b, u, 0.0, k_z_f - 100.0)) << "floor u " << u;
        }
    }
}

TEST_F(DangerousCrossingTaTest, ShaftAndRoofTunnelOpenTheDropToTheFlag) {
    for (Centre const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double z = 116500.0; z <= 131500.0; z += 500.0) {
            EXPECT_FALSE(solid(b, 0.0, 0.0, z)) << "drop z " << z;
        }
        for (double z : {126500.0, 131500.0}) {
            for (double u : {-4000.0, 0.0, 4000.0}) {
                for (double v = -16500.0; v <= 16500.0; v += 500.0) {
                    EXPECT_FALSE(solid(b, u, v, z))
                        << "roof tunnel u " << u << " v " << v << " z " << z;
                }
            }
        }
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(b, 0.0, s * 6000.0, 125900.0)) << "roof tunnel floor " << s;
        }
        EXPECT_TRUE(solid(b, 0.0, 0.0, 132500.0)) << "above the roof tunnel";
        EXPECT_FALSE(solid(b, 0.0, 0.0, 152500.0)) << "above the roof";
    }
}

TEST_F(DangerousCrossingTaTest, FrustumBoxAndRoofXFacesAreWhereTheirHalvesSay) {
    for (Centre const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double s : {-1.0, 1.0}) {
            for (double z = 84500.0; z <= 111500.0; z += 1000.0) {
                EXPECT_TRUE(solid(b, s * (hxF(z) - 100.0), 0.0, z)) << "F in z " << z;
                EXPECT_FALSE(solid(b, s * (hxF(z) + 100.0), 0.0, z)) << "F out z " << z;
            }
            for (double z = 112500.0; z <= 125500.0; z += 1000.0) {
                EXPECT_TRUE(solid(b, s * 17900.0, 0.0, z)) << "B in z " << z;
                EXPECT_FALSE(solid(b, s * 18100.0, 0.0, z)) << "B out z " << z;
            }
            for (double z = 126500.0; z <= 151500.0; z += 1000.0) {
                EXPECT_TRUE(solid(b, s * (hxR(z) - 100.0), 0.0, z)) << "R in z " << z;
                EXPECT_FALSE(solid(b, s * (hxR(z) + 100.0), 0.0, z)) << "R out z " << z;
            }
        }
    }
}

TEST_F(DangerousCrossingTaTest, YFacesAreFlushForFrustumAndBoxAndTaperOnTheRoof) {
    for (Centre const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double su : {-1.0, 1.0}) {
            for (double sv : {-1.0, 1.0}) {
                for (double z = 84500.0; z <= 125500.0; z += 1000.0) {
                    EXPECT_TRUE(solid(b, su * 8000.0, sv * 15900.0, z)) << "F/B in z " << z;
                    EXPECT_FALSE(solid(b, su * 8000.0, sv * 16100.0, z)) << "F/B out z " << z;
                }
                for (double z = 126500.0; z <= 151500.0; z += 1000.0) {
                    EXPECT_TRUE(solid(b, su * 4800.0, sv * (hyR(z) - 100.0), z)) << "R in z " << z;
                    EXPECT_FALSE(solid(b, su * 4800.0, sv * (hyR(z) + 100.0), z))
                        << "R out z " << z;
                }
            }
        }
    }
}

TEST_F(DangerousCrossingTaTest, BalconiesHaveAFlatTopAtTheArmFloorAndARisingUnderside) {
    for (Centre const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double s : {-1.0, 1.0}) {
            SCOPED_TRACE(s < 0.0 ? "front" : "back");
            EXPECT_TRUE(solid(b, 0.0, s * 16500.0, k_z_f - 100.0));
            EXPECT_TRUE(solid(b, 4500.0, s * 20500.0, k_z_f - 100.0));
            EXPECT_TRUE(solid(b, -4500.0, s * 20500.0, k_z_f - 100.0));
            EXPECT_FALSE(solid(b, 0.0, s * 21500.0, k_z_f - 100.0)) << "beyond the edge";
            EXPECT_FALSE(solid(b, 0.0, s * 18000.0, k_z_f + 100.0)) << "above the top";
            for (double a : {1000.0, 2500.0, 4000.0}) {
                EXPECT_TRUE(solid(b, 0.0, s * (16000.0 + a), underside(a) + 100.0)) << "a " << a;
                EXPECT_FALSE(solid(b, 0.0, s * (16000.0 + a), underside(a) - 100.0)) << "a " << a;
            }
        }
    }
}

TEST_F(DangerousCrossingTaTest, ButtressesRunAlongEveryCornerEdge) {
    for (Centre const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double sx : {-1.0, 1.0}) {
            for (double sy : {-1.0, 1.0}) {
                SCOPED_TRACE(::testing::Message() << "corner " << sx << " " << sy);
                for (double z = 85000.0; z <= 111000.0; z += 2000.0) {
                    EXPECT_TRUE(solid(b, sx * (hxF(z) + 500.0), sy * 16500.0, z))
                        << "lower in z " << z;
                    EXPECT_FALSE(solid(b, sx * (hxF(z) + 1000.0), sy * 17000.0, z))
                        << "lower out z " << z;
                }
                for (double z = 127000.0; z <= 151000.0; z += 2000.0) {
                    EXPECT_TRUE(solid(b, sx * (hxR(z) + 500.0), sy * (hyR(z) + 500.0), z))
                        << "roof in z " << z;
                    EXPECT_FALSE(solid(b, sx * (hxR(z) + 1000.0), sy * (hyR(z) + 1000.0), z))
                        << "roof out z " << z;
                }
            }
        }
    }
}

TEST_F(DangerousCrossingTaTest, PagodaRoofFloatsOverABevelledBase) {
    for (Centre const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        for (double u : {-6000.0, 0.0, 6000.0}) {
            for (double v : {-6000.0, 0.0, 6000.0}) {
                for (double z = k_z_b + 250.0; z <= k_z_r - 250.0; z += 500.0) {
                    EXPECT_FALSE(solid(p, u, v, z)) << "u " << u << " v " << v << " z " << z;
                }
            }
        }
        EXPECT_TRUE(solid(p, 0.0, 0.0, k_z_r + 500.0)) << "roof";
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(p, s * 6500.0, 0.0, k_z_b - 100.0));
            EXPECT_TRUE(solid(p, 0.0, s * 6500.0, k_z_b - 100.0));
            for (double d : {250.0, 2750.0}) {
                double const r = s * (k_pagoda_top_half + d);
                EXPECT_TRUE(solid(p, r, 0.0, k_z_b - d - 100.0)) << "bevel u " << r;
                EXPECT_FALSE(solid(p, r, 0.0, k_z_b - d + 100.0)) << "bevel u " << r;
                EXPECT_TRUE(solid(p, 0.0, r, k_z_b - d - 100.0)) << "bevel v " << r;
                EXPECT_FALSE(solid(p, 0.0, r, k_z_b - d + 100.0)) << "bevel v " << r;
            }
        }
    }
}

TEST_F(DangerousCrossingTaTest, EachPierIsOneStraightPieceUnderTheKeptDeck) {
    for (Pier const& p : k_piers) {
        SCOPED_TRACE(p.centre.name);
        for (double z = p.z_bot + 500.0; z <= 71500.0; z += 1000.0) {
            EXPECT_TRUE(solid(p.centre, 0.0, 0.0, z)) << "pier z " << z;
        }
        for (double s : {-1.0, 1.0}) {
            EXPECT_FALSE(solid(p.centre, s * 6000.0, 0.0, 60000.0)) << "beside " << s;
        }
        EXPECT_TRUE(solid(p.centre, 0.0, 0.0, 73500.0)) << "deck";
    }
}

}  // namespace
}  // namespace unbound
