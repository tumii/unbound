/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hand-edited default `raindance_ta`, probed through loadMap and structureContainsPoint: each
// base is one closed block running into a round back, with two side ramps up to the roof, a flatter
// front ramp up to the closed front and six one-piece antennas; each flag tower is one tapered box
// with a room, a door, a one-slab clear deck and a flat railing; the pagodas have a roof floating
// over a bevelled base; the vehicle pads are flat discs bevelled into the ground.
// Points are given in each piece's local frame (u, v, z) in the manifest; the map turns two quarter
// turns, so world = (-x, -y, z) of the manifest point.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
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
    return Vec3<double>{-x, -y, z};
}

class RaindanceTaTest : public ::testing::Test {
   protected:
    static void SetUpTestSuite() { map = new GameMap(loadMap("maps/raindance_ta.map.ubd")); }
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

GameMap const* RaindanceTaTest::map = nullptr;

Frame const k_bases[] = {{-143360.0, 511900.0, 0.0}, {143360.0, -511900.0, 180.0}};
Frame const k_towers[] = {{-209920.0, 519720.0, 0.0}, {209920.0, -519720.0, 180.0}};
Frame const k_pagodas[] = {{-74240.0, 512000.0, 0.0}, {74240.0, -512000.0, 0.0}};
Frame const k_pads[] = {{-70720.0, 471165.0, 0.0}, {71160.0, -471740.5, 0.0}};

constexpr double k_base_bottom = 62000.0;
constexpr double k_roof = 84000.0;
constexpr double k_ramp_toe = -78566.667;
constexpr double k_ramp_run = 36666.667;
double const k_antennas[][2] = {{-21000.0, -20200.0}, {21000.0, -20200.0}, {-21000.0, -100.0},
                                {21000.0, -100.0},    {-10000.0, 17100.0}, {10000.0, 17100.0}};

double sideRampTop(double v) { return k_base_bottom + 22000.0 * (v - k_ramp_toe) / k_ramp_run; }
double frontRampTop(double v) { return k_base_bottom + 9000.0 * (v - k_ramp_toe) / k_ramp_run; }

constexpr double k_zf = 87000.0;

/// Half width of the tapered tower at height z.
double towerHalf(double z) { return 7700.0 - 3700.0 * (z - 61000.0) / 48600.0; }

constexpr double k_pagoda_base_top = 61000.0;
constexpr double k_pagoda_roof_under = 67000.0;
constexpr double k_pad_top = 58907.0;

TEST_F(RaindanceTaTest, BaseSideWallsArePlanes) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double v = -41000.0; v <= -1000.0; v += 2000.0) {
            for (double z = 62500.0; z <= 83500.0; z += 1000.0) {
                for (double s : {-1.0, 1.0}) {
                    EXPECT_TRUE(solid(f, s * 21900.0, v, z)) << "v " << v << " z " << z;
                    EXPECT_FALSE(solid(f, s * 22100.0, v, z)) << "v " << v << " z " << z;
                }
            }
        }
    }
}

TEST_F(RaindanceTaTest, BaseRoundBackIsOneHalfCylinder) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double a_deg = 0.0; a_deg <= 180.0; a_deg += 15.0) {
            double const a = a_deg * std::numbers::pi / 180.0;
            for (double z = 62500.0; z <= 83500.0; z += 1000.0) {
                EXPECT_TRUE(solid(f, 21900.0 * std::cos(a), 21900.0 * std::sin(a), z))
                    << "a " << a_deg << " z " << z;
                bool const antenna = (a_deg == 60.0 || a_deg == 120.0) && z > k_roof;
                if (!antenna) {
                    EXPECT_FALSE(solid(f, 22100.0 * std::cos(a), 22100.0 * std::sin(a), z))
                        << "a " << a_deg << " z " << z;
                }
            }
        }
    }
}

TEST_F(RaindanceTaTest, BaseIsClosedInside) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double v : {-40000.0, -20000.0, 0.0, 15000.0}) {
            for (double z : {63000.0, 70000.0, 77000.0, 83500.0}) {
                EXPECT_TRUE(solid(f, 0.0, v, z)) << "v " << v << " z " << z;
            }
        }
    }
}

TEST_F(RaindanceTaTest, BaseFrontIsAClosedWallAboveTheFrontRamp) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u : {-6000.0, 0.0, 6000.0}) {
            for (double z = 71500.0; z <= 83500.0; z += 1000.0) {
                EXPECT_TRUE(solid(f, u, -41800.0, z)) << "u " << u << " z " << z;
                EXPECT_FALSE(solid(f, u, -42100.0, z)) << "u " << u << " z " << z;
            }
        }
    }
}

TEST_F(RaindanceTaTest, BaseRoofIsFlat) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u = -20000.0; u <= 20000.0; u += 4000.0) {
            for (double v = -40000.0; v <= 20000.0; v += 4000.0) {
                bool const over = v <= 0.0 || std::hypot(u, v) <= 21000.0;
                bool const near_antenna = std::ranges::any_of(k_antennas, [&](auto const& c) {
                    return std::hypot(u - c[0], v - c[1]) < 2000.0;
                });
                if (!over || near_antenna) {
                    continue;
                }
                EXPECT_TRUE(solid(f, u, v, k_roof - 100.0)) << "u " << u << " v " << v;
                EXPECT_FALSE(solid(f, u, v, k_roof + 100.0)) << "u " << u << " v " << v;
            }
        }
    }
}

TEST_F(RaindanceTaTest, BaseRampsRiseToTheirDocumentedTops) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double v : {-46000.0, -52000.0, -58000.0}) {
            for (double s : {-1.0, 1.0}) {
                double const top = sideRampTop(v);
                EXPECT_TRUE(solid(f, s * 15000.0, v, top - 100.0)) << "side v " << v;
                EXPECT_FALSE(solid(f, s * 15000.0, v, top + 100.0)) << "side v " << v;
            }
            double const top = frontRampTop(v);
            EXPECT_TRUE(solid(f, 0.0, v, top - 100.0)) << "front v " << v;
            EXPECT_FALSE(solid(f, 0.0, v, top + 100.0)) << "front v " << v;
        }
    }
}

TEST_F(RaindanceTaTest, BaseAntennasAreSlimOnePieceMasts) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (auto const& c : k_antennas) {
            for (double z = 84500.0; z <= 93500.0; z += 1000.0) {
                EXPECT_TRUE(solid(f, c[0], c[1], z)) << "u " << c[0] << " v " << c[1] << " z " << z;
            }
            for (double s : {-1.0, 1.0}) {
                EXPECT_FALSE(solid(f, c[0] + s * 1200.0, c[1], 90000.0)) << "u " << c[0];
            }
            EXPECT_FALSE(solid(f, c[0], c[1], 94100.0)) << "u " << c[0] << " v " << c[1];
        }
    }
}

TEST_F(RaindanceTaTest, TowerIsOneTaperedBoxFromFootToTop) {
    for (Frame const& f : k_towers) {
        SCOPED_TRACE(f.yaw_deg);
        for (double z = 61500.0; z <= 109100.0; z += 1000.0) {
            if (z >= 84900.0 && z <= 87600.0) {
                continue;
            }
            double const h = towerHalf(z);
            for (double s : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(f, s * (h - 100.0), 0.0, z)) << "u in, z " << z;
                EXPECT_FALSE(solid(f, s * (h + 100.0), 0.0, z)) << "u out, z " << z;
                EXPECT_TRUE(solid(f, 3500.0, s * (h - 100.0), z)) << "v in, z " << z;
                EXPECT_FALSE(solid(f, 3500.0, s * (h + 100.0), z)) << "v out, z " << z;
            }
        }
    }
}

TEST_F(RaindanceTaTest, TowerRoomIsOpenInsideSolidWallsAndCeiling) {
    for (Frame const& f : k_towers) {
        SCOPED_TRACE(f.yaw_deg);
        EXPECT_FALSE(solid(f, 0.0, 0.0, k_zf + 500.0));
        for (double su : {-1.0, 1.0}) {
            for (double sv : {-1.0, 1.0}) {
                EXPECT_FALSE(solid(f, su * 2500.0, sv * 2500.0, k_zf + 3500.0));
            }
            EXPECT_TRUE(solid(f, su * 3500.0, 0.0, k_zf + 2000.0)) << "side wall";
        }
        EXPECT_TRUE(solid(f, 0.0, 3500.0, k_zf + 2000.0)) << "back wall";
        EXPECT_TRUE(solid(f, 0.0, 0.0, k_zf + 4500.0)) << "ceiling";
    }
}

TEST_F(RaindanceTaTest, TowerDoorOpensTheRoomTowardTheFlag) {
    for (Frame const& f : k_towers) {
        SCOPED_TRACE(f.yaw_deg);
        for (double v = 0.0; v >= -7000.0; v -= 500.0) {
            EXPECT_FALSE(solid(f, 0.0, v, k_zf + 500.0)) << "v " << v;
            EXPECT_FALSE(solid(f, 0.0, v, k_zf + 3500.0)) << "v " << v;
        }
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(f, s * 2500.0, -4500.0, k_zf + 2000.0)) << "beside door";
        }
    }
}

TEST_F(RaindanceTaTest, TowerDeckIsOneSlabEndingAtItsEdge) {
    double const corners[] = {-12500.0, -9000.0, 9000.0, 12500.0};
    for (Frame const& f : k_towers) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u : corners) {
            for (double v : corners) {
                EXPECT_TRUE(solid(f, u, v, k_zf - 100.0)) << "u " << u << " v " << v;
            }
        }
        for (double s : {-1.0, 1.0}) {
            EXPECT_FALSE(solid(f, s * 12900.0, 0.0, k_zf - 500.0));
        }
    }
}

TEST_F(RaindanceTaTest, TowerDeckIsClear) {
    for (Frame const& f : k_towers) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u = -11900.0; u <= 11900.0; u += 500.0) {
            for (double v = -11900.0; v <= 11900.0; v += 500.0) {
                if (std::max(std::abs(u), std::abs(v)) < 6500.0) {
                    continue;
                }
                for (double z : {87100.0, 88500.0, 90000.0}) {
                    EXPECT_FALSE(solid(f, u, v, z)) << "u " << u << " v " << v << " z " << z;
                }
            }
        }
    }
}

TEST_F(RaindanceTaTest, TowerRailingIsFlatAtTheDeckEdge) {
    for (Frame const& f : k_towers) {
        SCOPED_TRACE(f.yaw_deg);
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(f, 0.0, s * 12400.0, k_zf + 400.0));
            EXPECT_FALSE(solid(f, 0.0, s * 12400.0, k_zf + 600.0));
        }
    }
}

TEST_F(RaindanceTaTest, PagodaRoofFloatsOverAnOpenBevelledBase) {
    for (Frame const& f : k_pagodas) {
        SCOPED_TRACE(f.cx);
        for (double u : {-6000.0, 0.0, 6000.0}) {
            for (double v : {-6000.0, 0.0, 6000.0}) {
                for (double z = 61250.0; z <= 66750.0; z += 500.0) {
                    EXPECT_FALSE(solid(f, u, v, z)) << "u " << u << " v " << v << " z " << z;
                }
            }
        }
        EXPECT_TRUE(solid(f, 0.0, 0.0, k_pagoda_roof_under + 500.0));
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(f, s * 7000.0, 0.0, k_pagoda_base_top - 100.0));
            EXPECT_TRUE(solid(f, 0.0, s * 7000.0, k_pagoda_base_top - 100.0));
            for (double d : {250.0, 1750.0}) {
                double const r = s * (7600.0 + d);
                double const z = k_pagoda_base_top - d;
                EXPECT_TRUE(solid(f, r, 0.0, z - 100.0)) << "bevel u " << r;
                EXPECT_FALSE(solid(f, r, 0.0, z + 100.0)) << "bevel u " << r;
                EXPECT_TRUE(solid(f, 0.0, r, z - 100.0)) << "bevel v " << r;
                EXPECT_FALSE(solid(f, 0.0, r, z + 100.0)) << "bevel v " << r;
            }
        }
    }
}

TEST_F(RaindanceTaTest, PadIsAFlatDiscBevelledIntoTheGround) {
    for (Frame const& f : k_pads) {
        SCOPED_TRACE(f.cx);
        for (int k = 0; k < 8; ++k) {
            double const a = k * std::numbers::pi / 4.0;
            double const c = std::cos(a);
            double const sn = std::sin(a);
            for (double r : {0.0, 8000.0, 15300.0}) {
                EXPECT_TRUE(solid(f, r * c, r * sn, 58800.0)) << "r " << r << " k " << k;
                EXPECT_FALSE(solid(f, r * c, r * sn, 59000.0)) << "r " << r << " k " << k;
            }
            for (double d : {250.0, 1750.0}) {
                double const r = 15500.0 + d;
                double const z = k_pad_top - d;
                EXPECT_TRUE(solid(f, r * c, r * sn, z - 100.0)) << "edge r " << r << " k " << k;
                EXPECT_FALSE(solid(f, r * c, r * sn, z + 100.0)) << "edge r " << r << " k " << k;
            }
        }
    }
}

TEST_F(RaindanceTaTest, NothingIsLeftBesideTheBlock) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u : {-30000.0, 30000.0}) {
            for (double v : {-30000.0, 0.0}) {
                for (double z = 70000.0; z <= 83000.0; z += 1000.0) {
                    EXPECT_FALSE(solid(f, u, v, z)) << "u " << u << " v " << v << " z " << z;
                }
            }
        }
    }
}

TEST_F(RaindanceTaTest, NothingIsLeftOnTheDeckInFrontOfTheDoor) {
    for (Frame const& f : k_towers) {
        SCOPED_TRACE(f.yaw_deg);
        for (double v = -10000.0; v >= -12000.0; v -= 500.0) {
            EXPECT_FALSE(solid(f, 0.0, v, 89000.0)) << "v " << v;
        }
    }
}

// Mid-field pieces, given in the manifest frame: copy 1 as is, copy 2 turned 180 degrees about the
// origin.
Frame const k_mid[] = {{0.0, 0.0, 0.0}, {0.0, 0.0, 180.0}};

/// Top of the forward tower's slanted roof at manifest x.
double fwdRoof(double x) { return 180000.0 + 16000.0 * (x + 238000.0) / 17000.0; }
/// Top of the forward side tower's slanted roof at manifest y.
double fwdSide(double y) { return 138000.0 + 34000.0 * (-112000.0 - y) / 13000.0; }

constexpr double k_heap_cx = -62720.0;
constexpr double k_heap_cy = 95220.0;
double const k_stations[] = {66900.0, 26100.0, -25300.0, -66100.0};

bool nearStation(double y, double d) {
    return std::ranges::any_of(k_stations, [&](double ys) { return std::abs(y - ys) <= d; });
}

TEST_F(RaindanceTaTest, ForwardTowerMainFacesArePlanes) {
    for (Frame const& f : k_mid) {
        SCOPED_TRACE(f.yaw_deg);
        for (double z = 138500.0; z <= 179500.0; z += 1000.0) {
            EXPECT_TRUE(solid(f, -237900.0, -133000.0, z)) << "z " << z;
            EXPECT_TRUE(solid(f, -221100.0, -133000.0, z)) << "z " << z;
            EXPECT_FALSE(solid(f, -238100.0, -133000.0, z)) << "z " << z;
            if (z < 143900.0 || z > 148100.0) {
                EXPECT_FALSE(solid(f, -220900.0, -133000.0, z)) << "z " << z;
            }
            EXPECT_TRUE(solid(f, -230000.0, -140900.0, z)) << "z " << z;
            EXPECT_FALSE(solid(f, -230000.0, -141100.0, z)) << "z " << z;
        }
    }
}

TEST_F(RaindanceTaTest, ForwardTowerTopRoofRisesTowardTheAntenna) {
    for (Frame const& f : k_mid) {
        SCOPED_TRACE(f.yaw_deg);
        for (double x : {-236000.0, -230000.0, -224000.0}) {
            EXPECT_TRUE(solid(f, x, -138000.0, fwdRoof(x) - 100.0)) << "x " << x;
            EXPECT_FALSE(solid(f, x, -138000.0, fwdRoof(x) + 100.0)) << "x " << x;
        }
    }
}

TEST_F(RaindanceTaTest, ForwardSideTowerRoofSlantsUpToTheMainTower) {
    for (Frame const& f : k_mid) {
        SCOPED_TRACE(f.yaw_deg);
        for (double y : {-114000.0, -118000.0, -122000.0}) {
            EXPECT_TRUE(solid(f, -229000.0, y, fwdSide(y) - 100.0)) << "y " << y;
            EXPECT_FALSE(solid(f, -229000.0, y, fwdSide(y) + 100.0)) << "y " << y;
        }
        EXPECT_FALSE(solid(f, -236100.0, -118000.0, 150000.0));
        EXPECT_FALSE(solid(f, -221900.0, -118000.0, 150000.0));
    }
}

TEST_F(RaindanceTaTest, ForwardTowerHasOneSlimAntenna) {
    for (Frame const& f : k_mid) {
        SCOPED_TRACE(f.yaw_deg);
        for (double z = 196500.0; z <= 211500.0; z += 1000.0) {
            EXPECT_TRUE(solid(f, -222500.0, -133000.0, z)) << "z " << z;
        }
        EXPECT_FALSE(solid(f, -222500.0, -133000.0, 212100.0));
        EXPECT_FALSE(solid(f, -220400.0, -133000.0, 205000.0));
    }
}

TEST_F(RaindanceTaTest, ForwardTowerLedgeIsAThinSlab) {
    for (Frame const& f : k_mid) {
        SCOPED_TRACE(f.yaw_deg);
        EXPECT_TRUE(solid(f, -205000.0, -132500.0, 146000.0));
        EXPECT_FALSE(solid(f, -205000.0, -132500.0, 148100.0));
        EXPECT_FALSE(solid(f, -205000.0, -132500.0, 143900.0));
    }
}

TEST_F(RaindanceTaTest, HeapIsOneRoundFrustum) {
    for (Frame const& f : k_mid) {
        SCOPED_TRACE(f.yaw_deg);
        for (int k = 0; k < 8; ++k) {
            double const a = k * std::numbers::pi / 4.0;
            double const c = std::cos(a);
            double const sn = std::sin(a);
            auto at = [&](double r, double z) {
                return solid(f, k_heap_cx + r * c, k_heap_cy + r * sn, z);
            };
            EXPECT_TRUE(at(9900.0, 123100.0)) << "k " << k;
            EXPECT_TRUE(at(5900.0, 129900.0)) << "k " << k;
            EXPECT_FALSE(at(10100.0, 123100.0)) << "k " << k;
            EXPECT_FALSE(at(6100.0, 129900.0)) << "k " << k;
        }
        EXPECT_FALSE(solid(f, k_heap_cx, k_heap_cy, 130100.0));
    }
}

TEST_F(RaindanceTaTest, BridgeDeckIsOneFlatSlab) {
    Frame const& f = k_mid[0];
    for (double x : {-10500.0, 0.0, 10500.0}) {
        for (double y = -81500.0; y <= 82500.0; y += 5000.0) {
            EXPECT_TRUE(solid(f, x, y, 124900.0)) << "x " << x << " y " << y;
        }
    }
    for (double s : {-1.0, 1.0}) {
        EXPECT_FALSE(solid(f, s * 10900.0, 400.0, 124000.0));
    }
}

TEST_F(RaindanceTaTest, BridgeRailsAreLowAndFlatAtTheDeckEdge) {
    Frame const& f = k_mid[0];
    for (double y = -81500.0; y <= 82500.0; y += 5000.0) {
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(f, s * 10400.0, y, 125900.0)) << "y " << y;
            if (!nearStation(y, 5500.0)) {
                EXPECT_FALSE(solid(f, s * 10400.0, y, 126100.0)) << "y " << y;
                EXPECT_FALSE(solid(f, s * 9900.0, y, 125500.0)) << "y " << y;
            }
        }
    }
}

TEST_F(RaindanceTaTest, BridgePillarsAreSymmetricAndLeaveTheSpanOpen) {
    Frame const& f = k_mid[0];
    for (double ys : k_stations) {
        for (double s : {-1.0, 1.0}) {
            for (double z = 126500.0; z <= 152500.0; z += 2000.0) {
                EXPECT_TRUE(solid(f, s * 7600.0, ys, z)) << "y " << ys << " z " << z;
                EXPECT_TRUE(solid(f, s * 10400.0, ys, z)) << "y " << ys << " z " << z;
                EXPECT_FALSE(solid(f, s * 7400.0, ys, z)) << "y " << ys << " z " << z;
            }
        }
    }
}

TEST_F(RaindanceTaTest, BridgeSpanIsClearBetweenDeckAndRoof) {
    Frame const& f = k_mid[0];
    for (std::size_t i = 0; i < std::size(k_stations); ++i) {
        double ys[] = {k_stations[i], 0.0};
        int n = 1;
        if (i + 1 < std::size(k_stations)) {
            ys[1] = (k_stations[i] + k_stations[i + 1]) / 2.0;
            n = 2;
        }
        for (int j = 0; j < n; ++j) {
            for (double x = -7400.0; x <= 7400.0; x += 1850.0) {
                for (double z = 125100.0; z <= 152900.0; z += 1000.0) {
                    EXPECT_FALSE(solid(f, x, ys[j], z))
                        << "x " << x << " y " << ys[j] << " z " << z;
                }
                EXPECT_FALSE(solid(f, x, ys[j], 152900.0)) << "x " << x << " y " << ys[j];
            }
        }
    }
}

TEST_F(RaindanceTaTest, BridgeRoofIsTwoBarsWithCrossbarsOverThePillars) {
    Frame const& f = k_mid[0];
    for (double y = -71000.0; y <= 72000.0; y += 5000.0) {
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(f, s * 8250.0, y, 155000.0)) << "y " << y;
        }
    }
    for (std::size_t i = 0; i < std::size(k_stations); ++i) {
        double const ys = k_stations[i];
        EXPECT_TRUE(solid(f, 0.0, ys, 155000.0)) << "y " << ys;
        for (double s : {-1.0, 1.0}) {
            EXPECT_FALSE(solid(f, s * 10700.0, ys, 155000.0)) << "y " << ys;
        }
        if (i + 1 < std::size(k_stations)) {
            double const mid = (ys + k_stations[i + 1]) / 2.0;
            EXPECT_FALSE(solid(f, 0.0, mid, 155000.0)) << "y " << mid;
        }
    }
}

TEST_F(RaindanceTaTest, NothingIsLeftUnderOrAcrossTheBridge) {
    Frame const& f = k_mid[0];
    EXPECT_FALSE(solid(f, 0.0, 400.0, 120000.0));
    for (double s : {-1.0, 1.0}) {
        EXPECT_FALSE(solid(f, s * 8000.0, 0.0, 140000.0));
    }
}

}  // namespace
}  // namespace unbound
