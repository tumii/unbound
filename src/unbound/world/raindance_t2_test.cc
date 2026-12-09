/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hand-edited default `raindance_t2`, probed through loadMap and structureContainsPoint: each
// base is one closed block with a round back; each flag tower is one frustum with a room, a door,
// a flat, clear deck and a railing; the pagodas have a roof floating over a bevelled base; the side
// tower stands on four one-piece legs with nothing between them; the bridge pillars are one piece
// each side, slanted outside, with no lintel across the deck.
// Points are given in each piece's local frame (u, v, z) in the manifest; the map turns two quarter
// turns, so world = (-x, -y, z) of the manifest point.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <numbers>
#include <utility>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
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

class RaindanceT2Test : public ::testing::Test {
   protected:
    static void SetUpTestSuite() { map = new GameMap(loadMap("maps/raindance_t2.map.ubd")); }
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

    static GameMap const* map;
};

GameMap const* RaindanceT2Test::map = nullptr;

constexpr double k_uc = -44876.06;

struct Base {
    char const* name;
    Frame frame;
    double z_bottom;
    double z_top;
    double z_c;
    double z_c_top;  // round back's top, just under the block top
};

Base const k_bases[] = {
    {"baseA", {-159936.056075, 349165.754590, -89.9544}, 71628.7, 93628.7, 70628.7, 93578.7},
    {"baseB", {91206.641391, -390051.121550, 89.9544}, 63829.2, 85829.2, 63829.2, 85779.2},
};

struct Tower {
    char const* name;
    Frame frame;
    double z_f;
    double h(double z) const { return 7000.0 - 2500.0 * (z - (z_f - 24000.0)) / 45000.0; }
};

Tower const k_towers[] = {
    {"towerA", {-198825.034, 357089.165, -89.9544}, 97098.0},
    {"towerB", {143537.506, -438733.526, 90.1369}, 92883.7},
};

struct Pagoda {
    char const* name;
    Frame frame;
    double z_b;
    double z_r;
    double d;
};

Pagoda const k_pagodas[] = {
    {"pagodaA", {-95434.944, 392245.302, 141.13}, 74900.0, 80900.0, 1000.0},
    {"pagodaB", {18733.445, -437082.110, -30.3668}, 70000.0, 76000.0, 2000.0},
};

Frame const k_side{152150.4, 376697.0, 0.0};
Frame const k_bridge{-37866.0, 0.0, 0.0};  // u = o, v = y
double const k_stations[] = {40947.0, -2053.0, -50053.0, -93053.0};

/// Outer pillar face at height z.
double pillarOuter(double z) { return 10000.0 - 2000.0 * (z - 102862.0) / 27000.0; }

TEST_F(RaindanceT2Test, BaseIsClosedThroughTheOldHall) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double u = -44000.0; u <= 3500.0; u += 2000.0) {
            for (double z : {b.z_bottom + 1000.0, b.z_bottom + 11000.0, b.z_top - 1000.0}) {
                EXPECT_TRUE(solid(b.frame, u, 0.0, z)) << "u " << u << " z " << z;
            }
        }
    }
}

TEST_F(RaindanceT2Test, BaseFrontIsAPlaneWall) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double v = -9500.0; v <= 9500.0; v += 1000.0) {
            for (double z = b.z_bottom + 500.0; z <= b.z_top - 500.0; z += 1000.0) {
                EXPECT_TRUE(solid(b.frame, 4023.9, v, z)) << "v " << v << " z " << z;
                EXPECT_FALSE(solid(b.frame, 4223.9, v, z)) << "v " << v << " z " << z;
            }
        }
    }
}

TEST_F(RaindanceT2Test, BaseRoundBackIsOneCylinder) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double a_deg = 90.0; a_deg <= 270.0; a_deg += 15.0) {
            double const a = a_deg * std::numbers::pi / 180.0;
            for (double z = b.z_c + 500.0; z <= b.z_c_top - 500.0; z += 1000.0) {
                EXPECT_TRUE(solid(b.frame, k_uc + 19650.0 * std::cos(a), 19650.0 * std::sin(a), z))
                    << "a " << a_deg << " z " << z;
                EXPECT_FALSE(solid(b.frame, k_uc + 19850.0 * std::cos(a), 19850.0 * std::sin(a), z))
                    << "a " << a_deg << " z " << z;
            }
        }
    }
}

TEST_F(RaindanceT2Test, BaseRoundBackTopsOutBelowTheBlockTop) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        ASSERT_LT(b.z_c_top, b.z_top);
        double const mid = 0.5 * (b.z_c_top + b.z_top);
        for (double a_deg = 120.0; a_deg <= 240.0; a_deg += 15.0) {
            double const a = a_deg * std::numbers::pi / 180.0;
            double const u = k_uc + 15000.0 * std::cos(a);
            double const v = 15000.0 * std::sin(a);
            if (u <= k_uc && std::abs(v) > 10000.0) {
                continue;  // over the wings, which keep their own top
            }
            if (u < k_uc - 1.0) {
                EXPECT_TRUE(solid(b.frame, u, v, b.z_c_top - 10.0)) << "a " << a_deg;
                EXPECT_FALSE(solid(b.frame, u, v, mid)) << "a " << a_deg;
            }
        }
    }
}

TEST_F(RaindanceT2Test, BaseTopIsFlat) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double u : {-40000.0, -20000.0, 0.0}) {
            for (double v = -9000.0; v <= 9000.0; v += 3000.0) {
                EXPECT_TRUE(solid(b.frame, u, v, b.z_top - 100.0)) << "u " << u << " v " << v;
                EXPECT_FALSE(solid(b.frame, u, v, b.z_top + 100.0)) << "u " << u << " v " << v;
            }
        }
    }
}

TEST_F(RaindanceT2Test, TowerIsOneFrustumFromFootToTop) {
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        for (double z = t.z_f - 23500.0; z <= t.z_f + 20500.0; z += 1000.0) {
            if (z >= t.z_f - 1600.0 && z <= t.z_f + 850.0) {
                continue;
            }
            double const h = t.h(z);
            for (double s : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(t.frame, s * (h - 100.0), 3500.0, z)) << "u in, z " << z;
                EXPECT_FALSE(solid(t.frame, s * (h + 100.0), 3500.0, z)) << "u out, z " << z;
                EXPECT_TRUE(solid(t.frame, 0.0, s * (h - 100.0), z)) << "v in, z " << z;
                EXPECT_FALSE(solid(t.frame, 0.0, s * (h + 100.0), z)) << "v out, z " << z;
            }
        }
    }
}

TEST_F(RaindanceT2Test, TowerRoomIsOpenInsideSolidWallsAndCeiling) {
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        EXPECT_FALSE(solid(t.frame, 0.0, 0.0, t.z_f + 500.0));
        for (double su : {-1.0, 1.0}) {
            for (double sv : {-1.0, 1.0}) {
                EXPECT_FALSE(solid(t.frame, su * 2500.0, sv * 2500.0, t.z_f + 3500.0));
            }
            EXPECT_TRUE(solid(t.frame, 0.0, su * 3500.0, t.z_f + 2000.0)) << "side wall";
        }
        EXPECT_TRUE(solid(t.frame, 0.0, 0.0, t.z_f + 4500.0)) << "ceiling";
        EXPECT_TRUE(solid(t.frame, -3500.0, 0.0, t.z_f + 2000.0)) << "back wall";
    }
}

TEST_F(RaindanceT2Test, TowerDoorOpensTheRoomTowardTheFlag) {
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        for (double u = 0.0; u <= 6500.0; u += 500.0) {
            EXPECT_FALSE(solid(t.frame, u, 0.0, t.z_f + 500.0)) << "u " << u;
            EXPECT_FALSE(solid(t.frame, u, 0.0, t.z_f + 3500.0)) << "u " << u;
        }
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(t.frame, 4500.0, s * 2500.0, t.z_f + 2000.0)) << "beside door";
        }
    }
}

TEST_F(RaindanceT2Test, TowerDeckIsSolidUnderTheFlagAndEndsAtItsEdge) {
    double const corners[] = {-11500.0, -8000.0, 8000.0, 11500.0};
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        for (double u : corners) {
            for (double v : corners) {
                EXPECT_TRUE(solid(t.frame, u, v, t.z_f - 100.0)) << "u " << u << " v " << v;
            }
        }
        EXPECT_TRUE(solid(t.frame, 8254.0, 0.0, t.z_f - 100.0)) << "under the flag";
        for (double s : {-1.0, 1.0}) {
            EXPECT_FALSE(solid(t.frame, s * 12100.0, 0.0, t.z_f - 500.0));
        }
    }
}

TEST_F(RaindanceT2Test, TowerDeckIsClear) {
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        for (double u = -11000.0; u <= 11000.0; u += 500.0) {
            for (double v = -11000.0; v <= 11000.0; v += 500.0) {
                double const m = std::max(std::abs(u), std::abs(v));
                if (m < 6500.0 || m > 11100.0) {
                    continue;
                }
                for (double dz : {100.0, 1500.0, 3000.0}) {
                    EXPECT_FALSE(solid(t.frame, u, v, t.z_f + dz))
                        << "u " << u << " v " << v << " dz " << dz;
                }
            }
        }
    }
}

TEST_F(RaindanceT2Test, TowerRailingRunsRoundTheDeck) {
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(t.frame, s * 11600.0, 0.0, t.z_f + 600.0));
            EXPECT_TRUE(solid(t.frame, 0.0, s * 11600.0, t.z_f + 600.0));
            EXPECT_FALSE(solid(t.frame, s * 11600.0, 0.0, t.z_f + 900.0));
        }
    }
}

TEST_F(RaindanceT2Test, PagodaRoofFloatsOverAnOpenBevelledBase) {
    double const top_half = 10950.0;
    for (Pagoda const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        for (double u : {-9000.0, 0.0, 9000.0}) {
            for (double v : {-9000.0, 0.0, 9000.0}) {
                for (double z = p.z_b + 250.0; z <= p.z_r - 250.0; z += 500.0) {
                    EXPECT_FALSE(solid(p.frame, u, v, z)) << "u " << u << " v " << v << " z " << z;
                }
            }
        }
        EXPECT_TRUE(solid(p.frame, 0.0, 0.0, p.z_r + 500.0));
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

TEST_F(RaindanceT2Test, PagodaBaseTopClearsTheTerrain) {
    double const top_half = 10950.0;
    for (Pagoda const& p : k_pagodas) {
        SCOPED_TRACE(p.name);
        for (double a = -1.0; a <= 1.0; a += 0.25) {
            for (double s : {-1.0, 1.0}) {
                for (auto [u, v] : {std::pair{a * top_half, s * top_half},
                                    std::pair{s * top_half, a * top_half}}) {
                    Vec3<double> const w = toWorld(p.frame, u, v, 0.0);
                    MilliMeterF64 const g = sampleGround(*map, w.x * mm, w.y * mm).height_mm;
                    EXPECT_LT(g, p.z_b * mm) << "top outline u " << u << " v " << v;
                }
            }
        }
    }
}

TEST_F(RaindanceT2Test, SideTowerStandsOnFourLegsWithNothingBetween) {
    for (double z = 113900.0; z <= 139900.0; z += 1000.0) {
        for (double su : {-1.0, 1.0}) {
            for (double sv : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(k_side, su * 4500.0, sv * 4500.0, z)) << "leg z " << z;
            }
            EXPECT_FALSE(solid(k_side, su * 4500.0, 0.0, z)) << "bar z " << z;
            EXPECT_FALSE(solid(k_side, 0.0, su * 4500.0, z)) << "bar z " << z;
        }
        EXPECT_FALSE(solid(k_side, 0.0, 0.0, z)) << "strut z " << z;
    }
}

TEST_F(RaindanceT2Test, SideTowerLegLeansInOnItsOuterFace) {
    EXPECT_TRUE(solid(k_side, 5900.0, 4500.0, 113900.0));
    EXPECT_FALSE(solid(k_side, 6100.0, 4500.0, 113900.0));
    EXPECT_TRUE(solid(k_side, 5150.0, 4500.0, 139900.0));
    EXPECT_FALSE(solid(k_side, 5350.0, 4500.0, 139900.0));
}

TEST_F(RaindanceT2Test, BridgePillarsAreOnePieceSlantedOutsideAndNoLintel) {
    for (std::size_t i = 0; i < std::size(k_stations); ++i) {
        double const ys = k_stations[i];
        SCOPED_TRACE(ys);
        for (double s : {-1.0, 1.0}) {
            for (double z = 103400.0; z <= 129400.0; z += 1000.0) {
                EXPECT_TRUE(solid(k_bridge, s * 6100.0, ys, z)) << "inner face, z " << z;
                EXPECT_FALSE(solid(k_bridge, s * 5900.0, ys, z)) << "inner face, z " << z;
                if (z >= 105400.0) {
                    double const q = pillarOuter(z);
                    EXPECT_TRUE(solid(k_bridge, s * (q - 100.0), ys, z)) << "outer face, z " << z;
                    EXPECT_FALSE(solid(k_bridge, s * (q + 100.0), ys, z)) << "outer face, z " << z;
                }
            }
            if (i < 3) {
                EXPECT_FALSE(solid(k_bridge, s * 8200.0, ys, 130900.0)) << "fin";
            }
        }
        for (double z = 103400.0; z <= 129400.0; z += 1000.0) {
            EXPECT_FALSE(solid(k_bridge, 0.0, ys, z)) << "lintel z " << z;
        }
        EXPECT_TRUE(solid(k_bridge, 0.0, ys, 130400.0)) << "crossbar";
    }
}

}  // namespace
}  // namespace unbound
