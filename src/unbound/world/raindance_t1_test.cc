/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hand-edited default `raindance_t1`, probed through loadMap and structureContainsPoint: each
// base is one block with a round back and no foundation sticking out; each flag tower is one
// frustum with a flat, clear balcony, a railing and a room with a door; the pagodas P2 and P3 have
// a roof floating over an open bevelled base and P1 keeps only its roof; the bridge pillars are one
// piece each side, slanted with the roof, with no lintel across the deck.
// Points are given in each piece's local frame (u, v, z) in the manifest; the map has no quarter
// turns, so manifest and world coincide.

#include <algorithm>
#include <cmath>
#include <numbers>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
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
    return Vec3<double>{x, y, z};
}

class RaindanceT1Test : public ::testing::Test {
   protected:
    static void SetUpTestSuite() { map = new GameMap(loadMap("maps/raindance_t1.map.ubd")); }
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

GameMap const* RaindanceT1Test::map = nullptr;

// Base: block |u| <= 16 m, -9 m <= v <= vc, joined to a circle of radius 16 m about (0, vc).
constexpr double k_vc = 24992.455;
constexpr double k_base_half = 16000.0;

struct Base {
    char const* name;
    Frame frame;
    double z_bottom;
    double z_top;
    bool back_full_height;  // false where kept boxes crowd the round back lower down
};

Base const k_bases[] = {
    {"base1", {19998.931424875595, -330999.9999184391, 179.991254}, 17000.0, 34875.0, true},
    {"base2", {-68000.0, 270398.0, 0.0}, 24437.5, 42312.5, false},
};

// Tower: one frustum z_f - 22.75 m to z_f + 21 m, room and door at deck level, deck and rails.
struct Tower {
    char const* name;
    Frame frame;
    double z_f;
    double bottom() const { return z_f - 22750.0; }
    double h(double z) const { return 6838.235294 - 2838.235294 * (z - bottom()) / 43750.0; }
};

Tower const k_towers[] = {
    {"tower1", {54186.0, -333008.6, 0.0}, 38666.4},
    {"tower2", {-103025.0, 300393.0, 178.937011}, 52769.0},
};

struct Pagoda {
    char const* name;
    Frame frame;
    double z_b;  // base top
    double z_r;  // roof underside
    double d;    // bevel depth
};

Pagoda const k_pagodas[] = {
    {"pagoda2", {-13672.0, -334401.0, 88.241803}, 22312.5, 29312.5, 1000.0},
    {"pagoda3", {-29568.0, 296687.0, -143.7511}, 39036.3, 46036.3, 2000.0},
};

Frame const k_bridge{-15564.0, -51320.0, -15.998815};
double const k_stations[] = {62000.0, 22000.0, -22500.0, -62000.0};

/// Outer pillar face half-width at height z, on the roof's slanted plane.
double pillarOuter(double z) { return 7909.09 - 0.181818 * (z - 42000.0); }

TEST_F(RaindanceT1Test, BaseSideAndFrontFacesArePlaneWalls) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double z = b.z_bottom + 500.0; z <= b.z_top - 500.0; z += 1000.0) {
            for (double s : {-1.0, 1.0}) {
                for (double v = -8500.0; v <= k_vc; v += 1000.0) {
                    EXPECT_TRUE(solid(b.frame, s * 15900.0, v, z)) << "v " << v << " z " << z;
                    // Where the side face meets the round back (within 1 m of vc), the same kept
                    // boxes that crowd base 2's round back crowd the face below its top.
                    bool const at_back = v > k_vc - 1000.0;
                    if (b.back_full_height || !at_back || z >= b.z_top - 500.0) {
                        EXPECT_FALSE(solid(b.frame, s * 16100.0, v, z)) << "v " << v << " z " << z;
                    }
                }
            }
            for (double u = -15000.0; u <= 15000.0; u += 1000.0) {
                EXPECT_TRUE(solid(b.frame, u, -8900.0, z)) << "front u " << u << " z " << z;
                if (z >= b.z_bottom + 17500.0) {
                    EXPECT_FALSE(solid(b.frame, u, -9100.0, z)) << "front u " << u << " z " << z;
                }
            }
        }
    }
}

TEST_F(RaindanceT1Test, BaseRoundBackIsOneCylinder) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        double const z_from = b.back_full_height ? b.z_bottom + 500.0 : b.z_top - 500.0;
        for (double z = z_from; z <= b.z_top - 500.0; z += 1000.0) {
            for (double a_deg = 0.0; a_deg <= 180.0; a_deg += 15.0) {
                double const a = a_deg * std::numbers::pi / 180.0;
                EXPECT_TRUE(solid(b.frame, 15900.0 * std::cos(a), k_vc + 15900.0 * std::sin(a), z))
                    << "a " << a_deg << " z " << z;
                EXPECT_FALSE(solid(b.frame, 16100.0 * std::cos(a), k_vc + 16100.0 * std::sin(a), z))
                    << "a " << a_deg << " z " << z;
            }
        }
    }
}

TEST_F(RaindanceT1Test, BaseTopIsFlatOverTheWholeFootprint) {
    double const in = k_base_half - 500.0;
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double u = -14000.0; u <= 14000.0; u += 2000.0) {
            for (double v = -8000.0; v <= k_vc + in; v += 2000.0) {
                bool const in_block = v <= k_vc;
                bool const in_circle = u * u + (v - k_vc) * (v - k_vc) <= in * in;
                if (!in_block && !in_circle) {
                    continue;
                }
                EXPECT_TRUE(solid(b.frame, u, v, b.z_top - 100.0)) << "u " << u << " v " << v;
                EXPECT_FALSE(solid(b.frame, u, v, b.z_top + 100.0)) << "u " << u << " v " << v;
            }
        }
    }
}

TEST_F(RaindanceT1Test, BaseHasNoFoundationCornerOutsideTheCircle) {
    for (Base const& b : k_bases) {
        SCOPED_TRACE(b.name);
        for (double s : {-1.0, 1.0}) {
            EXPECT_FALSE(solid(b.frame, s * 15500.0, k_vc + 13000.0, b.z_bottom + 3000.0));
        }
    }
}

TEST_F(RaindanceT1Test, TowerIsOneFrustumFromFootToTop) {
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        for (double z = t.z_f - 22250.0; z <= t.z_f + 20500.0; z += 1000.0) {
            if (z > t.z_f - 1100.0 && z < t.z_f + 1100.0) {
                continue;
            }
            double const h = t.h(z);
            for (double s : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(t.frame, s * (h - 100.0), 0.0, z)) << "u in, z " << z;
                EXPECT_FALSE(solid(t.frame, s * (h + 100.0), 0.0, z)) << "u out, z " << z;
                for (double su : {-1.0, 1.0}) {
                    EXPECT_TRUE(solid(t.frame, su * 3500.0, s * (h - 100.0), z)) << "v in, z " << z;
                    EXPECT_FALSE(solid(t.frame, su * 3500.0, s * (h + 100.0), z))
                        << "v out, z " << z;
                }
            }
        }
    }
}

TEST_F(RaindanceT1Test, TowerRoomIsOpenInsideSolidWallsAndCeiling) {
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        EXPECT_FALSE(solid(t.frame, 0.0, 0.0, t.z_f + 500.0));
        for (double su : {-1.0, 1.0}) {
            for (double sv : {-1.0, 1.0}) {
                EXPECT_FALSE(solid(t.frame, su * 2500.0, sv * 2500.0, t.z_f + 3500.0));
            }
            EXPECT_TRUE(solid(t.frame, su * 3500.0, 0.0, t.z_f + 2000.0)) << "side wall";
        }
        EXPECT_FALSE(solid(t.frame, 0.0, -2500.0, t.z_f + 2000.0));
        EXPECT_TRUE(solid(t.frame, 0.0, 0.0, t.z_f + 4500.0)) << "ceiling";
        EXPECT_TRUE(solid(t.frame, 0.0, -3500.0, t.z_f + 2000.0)) << "back wall";
    }
}

TEST_F(RaindanceT1Test, TowerDoorOpensTheRoomOntoTheBalcony) {
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        for (double v = 0.0; v <= 6000.0; v += 500.0) {
            EXPECT_FALSE(solid(t.frame, 0.0, v, t.z_f + 500.0)) << "v " << v;
            EXPECT_FALSE(solid(t.frame, 0.0, v, t.z_f + 3500.0)) << "v " << v;
        }
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(t.frame, s * 2500.0, 4500.0, t.z_f + 2000.0)) << "beside door";
        }
    }
}

TEST_F(RaindanceT1Test, TowerBalconyIsADeckThatIsFlatAndClear) {
    double const corners[] = {-9500.0, -7000.0, 7000.0, 9500.0};
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        for (double u : corners) {
            for (double v : corners) {
                EXPECT_TRUE(solid(t.frame, u, v, t.z_f - 100.0)) << "u " << u << " v " << v;
            }
        }
        for (double s : {-1.0, 1.0}) {
            EXPECT_FALSE(solid(t.frame, s * 10100.0, 0.0, t.z_f - 500.0));
        }
        for (double u = -8500.0; u <= 8500.0; u += 500.0) {
            for (double v = -8500.0; v <= 8500.0; v += 500.0) {
                double const m = std::max(std::abs(u), std::abs(v));
                if (m < 6000.0 || m > 8900.0) {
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

TEST_F(RaindanceT1Test, TowerRailingRunsRoundTheBalconyOneMetreHigh) {
    for (Tower const& t : k_towers) {
        SCOPED_TRACE(t.name);
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(t.frame, 0.0, s * 9500.0, t.z_f + 900.0));
            EXPECT_TRUE(solid(t.frame, s * 9500.0, 0.0, t.z_f + 900.0));
            EXPECT_FALSE(solid(t.frame, 0.0, s * 9500.0, t.z_f + 1100.0));
        }
    }
}

TEST_F(RaindanceT1Test, PagodaRoofFloatsOverAnOpenBevelledBase) {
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

TEST_F(RaindanceT1Test, PagodaOneKeepsOnlyItsRoof) {
    Frame const p1{-13323.0, -318327.5, 0.0};
    EXPECT_TRUE(solid(p1, 0.0, 0.0, 20940.1 + 500.0));
    for (double z = 13500.0; z <= 20500.0; z += 500.0) {
        EXPECT_FALSE(solid(p1, 0.0, 0.0, z)) << "z " << z;
    }
}

TEST_F(RaindanceT1Test, BridgePillarsAreOnePieceSlantedWithTheRoofAndNoLintel) {
    for (double vs : k_stations) {
        SCOPED_TRACE(vs);
        for (double s : {-1.0, 1.0}) {
            for (double z = 42500.0; z <= 58500.0; z += 1000.0) {
                EXPECT_TRUE(solid(k_bridge, s * 4100.0, vs, z)) << "inner face, z " << z;
                EXPECT_FALSE(solid(k_bridge, s * 3900.0, vs, z)) << "inner face, z " << z;
                if (z >= 43500.0) {
                    double const o = pillarOuter(z);
                    EXPECT_TRUE(solid(k_bridge, s * (o - 100.0), vs, z)) << "outer face, z " << z;
                    EXPECT_FALSE(solid(k_bridge, s * (o + 100.0), vs, z)) << "outer face, z " << z;
                }
            }
            for (double sv : {-1.0, 1.0}) {
                EXPECT_FALSE(solid(k_bridge, s * 4500.0, vs + sv * 2500.0, 50000.0))
                    << "beside pillar";
            }
        }
        for (double z = 42500.0; z <= 58500.0; z += 1000.0) {
            EXPECT_FALSE(solid(k_bridge, 0.0, vs, z)) << "lintel z " << z;
        }
        EXPECT_TRUE(solid(k_bridge, 0.0, vs, 59500.0)) << "roof";
    }
}

}  // namespace
}  // namespace unbound
