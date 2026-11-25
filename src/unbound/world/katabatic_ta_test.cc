// The hand-edited default `katabatic_ta`, probed through loadMap and structureContainsPoint: each
// base is one plate bevelled into the ground under a solid flag building with four quarter-pyramid
// corner pylons; the side tower is one tapered box whose top band is cut into four corner columns
// under a block and a pyramid; a tilted bridge deck runs from the tower's arch floor to the roof on
// four posts; the vehicle pads are flat discs bevelled into the ground.
// Points are given in metres in each base's local frame (u, v, z), z absolute; team 2's frame is
// team 1's turned +90 degrees. The map turns two quarter turns, so world = (-x, -y, z) of the
// manifest point.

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
    return Vec3<double>{-x, -y, z};
}

class KatabaticTaTest : public ::testing::Test {
   protected:
    static void SetUpTestSuite() { map = new GameMap(loadMap("maps/katabatic_ta.fpsmap")); }
    static void TearDownTestSuite() {
        delete map;
        map = nullptr;
    }

    /// Whether some structure of the map contains the local point (metres) of frame `f`.
    static bool solid(Frame const& f, double u, double v, double z) {
        Vec3<double> const p = toWorld(f, u * 1000.0, v * 1000.0, z * 1000.0);
        for (StructurePrimitive const& s : map->structures) {
            if (structureContainsPoint(s, p)) {
                return true;
            }
        }
        return false;
    }

    static GameMap const* map;
};

GameMap const* KatabaticTaTest::map = nullptr;

// Base frames, centres in manifest millimetres.
Frame const k_bases[] = {{312300.0, 540300.0, 0.0}, {-185133.535, -209868.730, 90.0}};

constexpr double k_ut = -43.15;
constexpr double k_ua = -32.441667;

double towerHalf(double z) { return 13.4 - 0.158333 * (z - 21.0); }
double pylonEdge(double z) { return 20.0 - 0.2 * (z - 21.0); }
double pyramidHalf(double z) { return 6.5 - 0.625 * (z - 56.0); }
double deckTop(double u) { return 38.0 - 0.364927 * (u - k_ua); }

TEST_F(KatabaticTaTest, PlateTopIsFlat) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u : {-60.0, -25.0, 23.0}) {
            for (double v : {-20.0, 0.0, 20.0}) {
                EXPECT_TRUE(solid(f, u, v, 20.9)) << "u " << u << " v " << v;
                EXPECT_FALSE(solid(f, u, v, 21.1)) << "u " << u << " v " << v;
            }
        }
    }
}

TEST_F(KatabaticTaTest, PlateIsBevelledIntoTheGround) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double d : {0.25, 2.75}) {
            double const z = 21.0 - d;
            double const pts[][2] = {
                {26.0 + d, 0.0}, {-62.0 - d, 0.0}, {-18.0, 22.0 + d}, {-18.0, -22.0 - d}};
            for (auto const& p : pts) {
                EXPECT_TRUE(solid(f, p[0], p[1], z - 0.1)) << "u " << p[0] << " v " << p[1];
                EXPECT_FALSE(solid(f, p[0], p[1], z + 0.1)) << "u " << p[0] << " v " << p[1];
            }
        }
    }
}

TEST_F(KatabaticTaTest, BuildingIsClosed) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u : {-12.0, 0.0, 12.0}) {
            for (double v : {-12.0, 0.0, 12.0}) {
                for (double z : {21.5, 26.0, 31.5}) {
                    EXPECT_TRUE(solid(f, u, v, z)) << "u " << u << " v " << v << " z " << z;
                }
            }
        }
    }
}

TEST_F(KatabaticTaTest, BuildingWallsArePlanes) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double w : {-13.0, -10.0, -7.0, 7.0, 10.0, 13.0}) {
            for (double z = 21.5; z <= 31.5; z += 2.0) {
                for (double s : {-1.0, 1.0}) {
                    EXPECT_TRUE(solid(f, s * 15.9, w, z)) << "v " << w << " z " << z;
                    EXPECT_FALSE(solid(f, s * 16.1, w, z)) << "v " << w << " z " << z;
                    EXPECT_TRUE(solid(f, w, s * 15.9, z)) << "u " << w << " z " << z;
                    EXPECT_FALSE(solid(f, w, s * 16.1, z)) << "u " << w << " z " << z;
                }
            }
        }
    }
}

TEST_F(KatabaticTaTest, BuildingRoofIsClear) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u = -12.0; u <= 12.0; u += 6.0) {
            for (double v = -12.0; v <= 12.0; v += 6.0) {
                EXPECT_FALSE(solid(f, u, v, 32.1)) << "u " << u << " v " << v;
            }
        }
    }
}

TEST_F(KatabaticTaTest, CornerPylonsAreQuarterPyramids) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double su : {-1.0, 1.0}) {
            for (double sv : {-1.0, 1.0}) {
                for (double z = 21.5; z <= 35.5; z += 2.0) {
                    double const e = pylonEdge(z);
                    EXPECT_TRUE(solid(f, su * (e - 0.1), sv * 17.0, z))
                        << su << " " << sv << " z " << z;
                    EXPECT_FALSE(solid(f, su * (e + 0.1), sv * 17.0, z))
                        << su << " " << sv << " z " << z;
                }
                EXPECT_TRUE(solid(f, su * 15.5, sv * 15.5, 35.9)) << su << " " << sv;
                EXPECT_FALSE(solid(f, su * 15.5, sv * 15.5, 36.1)) << su << " " << sv;
            }
        }
    }
}

TEST_F(KatabaticTaTest, TowerFacesArePlanesTaperingUp) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double z = 21.5; z <= 55.5; z += 1.0) {
            double const h = towerHalf(z);
            for (double s : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(f, k_ut + s * (h - 0.1), 7.0, z)) << "u in, z " << z;
                EXPECT_FALSE(solid(f, k_ut + s * (h + 0.1), 7.0, z)) << "u out, z " << z;
                EXPECT_TRUE(solid(f, k_ut + 7.0, s * (h - 0.1), z)) << "v in, z " << z;
                EXPECT_FALSE(solid(f, k_ut + 7.0, s * (h + 0.1), z)) << "v out, z " << z;
            }
        }
    }
}

TEST_F(KatabaticTaTest, TowerArchesAreOpenOverASolidFloor) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double s = -12.0; s <= 12.0; s += 1.0) {
            for (double z : {38.5, 41.5, 44.5}) {
                EXPECT_FALSE(solid(f, k_ut + s, 0.0, z)) << "s " << s << " z " << z;
                EXPECT_FALSE(solid(f, k_ut, s, z)) << "s " << s << " z " << z;
            }
        }
        for (double s : {-12.0, -9.0, -6.7, 6.7, 9.0, 12.0}) {
            for (double z : {46.0, 50.5, 55.5}) {
                EXPECT_FALSE(solid(f, k_ut + s, 0.0, z)) << "beside block s " << s << " z " << z;
                EXPECT_FALSE(solid(f, k_ut, s, z)) << "beside block s " << s << " z " << z;
            }
        }
        for (double s = -10.0; s <= 10.0; s += 1.0) {
            EXPECT_TRUE(solid(f, k_ut + s, 0.0, 37.9)) << "s " << s;
            EXPECT_TRUE(solid(f, k_ut, s, 37.9)) << "s " << s;
        }
    }
}

TEST_F(KatabaticTaTest, TowerCornerColumnsAreSolid) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double su : {-1.0, 1.0}) {
            for (double sv : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(f, k_ut + su * 8.0, sv * 8.0, 41.5)) << su << " " << sv;
                EXPECT_TRUE(solid(f, k_ut + su * 7.0, sv * 7.0, 55.5)) << su << " " << sv;
                EXPECT_FALSE(solid(f, k_ut + su * 8.1, sv * 8.1, 55.5)) << su << " " << sv;
            }
        }
    }
}

TEST_F(KatabaticTaTest, TowerPillarsStandOutsideTheBlockUpToThePyramid) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double z : {46.0, 50.5, 55.5}) {
            double const h = towerHalf(z);
            ASSERT_GT(h - 0.3, 6.5) << "pillar corner beyond the block, z " << z;
            for (double su : {-1.0, 1.0}) {
                for (double sv : {-1.0, 1.0}) {
                    EXPECT_TRUE(solid(f, k_ut + su * (h - 0.3), sv * (h - 0.3), z))
                        << su << " " << sv << " z " << z;
                    EXPECT_FALSE(solid(f, k_ut + su * (h + 0.1), sv * (h + 0.1), z))
                        << su << " " << sv << " z " << z;
                }
            }
        }
    }
}

TEST_F(KatabaticTaTest, TowerBlockIsSolidBetweenThePillars) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double z : {46.0, 50.5, 55.5}) {
            for (double a = -6.0; a <= 6.0; a += 3.0) {
                for (double b = -6.0; b <= 6.0; b += 3.0) {
                    EXPECT_TRUE(solid(f, k_ut + a, b, z)) << a << " " << b << " z " << z;
                }
            }
        }
    }
}

TEST_F(KatabaticTaTest, TowerBlockCarriesAPyramid) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double s : {-1.0, 1.0}) {
            EXPECT_TRUE(solid(f, k_ut + s * 6.4, 0.0, 50.0));
            EXPECT_FALSE(solid(f, k_ut + s * 6.6, 0.0, 50.0));
            EXPECT_TRUE(solid(f, k_ut, s * 6.4, 55.9));
            EXPECT_FALSE(solid(f, k_ut, s * 6.6, 55.9));
            EXPECT_FALSE(solid(f, k_ut + s * 6.6, s * 6.6, 56.1));
        }
        for (double z = 56.5; z <= 65.5; z += 1.0) {
            double const p = pyramidHalf(z);
            EXPECT_TRUE(solid(f, k_ut + p - 0.1, 0.0, z)) << "z " << z;
            EXPECT_FALSE(solid(f, k_ut + p + 0.1, 0.0, z)) << "z " << z;
        }
        EXPECT_FALSE(solid(f, k_ut, 0.0, 66.1));
    }
}

TEST_F(KatabaticTaTest, BridgeDeckIsOneTiltedSlab) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u : {-28.0, -25.0, -22.0, -19.5}) {
            double const t = deckTop(u);
            for (double v : {-3.0, 0.0, 3.0}) {
                EXPECT_TRUE(solid(f, u, v, t - 0.1)) << "u " << u << " v " << v;
                EXPECT_FALSE(solid(f, u, v, t + 0.1)) << "u " << u << " v " << v;
            }
            for (double s : {-1.0, 1.0}) {
                EXPECT_FALSE(solid(f, u, s * 5.6, t - 0.5)) << "side u " << u;
            }
            EXPECT_FALSE(solid(f, u, 0.0, t - 1.75)) << "underside u " << u;
        }
    }
}

TEST_F(KatabaticTaTest, PassageUnderTheBridgeIsOpen) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u : {-28.0, -24.0, -20.0}) {
            double const under = deckTop(u) - 1.75;
            for (double z = 21.5; z <= under; z += 1.0) {
                EXPECT_FALSE(solid(f, u, 0.0, z)) << "u " << u << " z " << z;
            }
        }
    }
}

TEST_F(KatabaticTaTest, BridgePostsStandOnTheDeckCorners) {
    double const posts[][2] = {{-30.941667, 41.035}, {-16.5, 36.13}};
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (auto const& p : posts) {
            for (double s : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(f, p[0], s * 4.0, p[1])) << "u " << p[0] << " v " << s;
                EXPECT_FALSE(solid(f, p[0], s * 4.0, p[1] + 0.2)) << "u " << p[0] << " v " << s;
            }
        }
    }
}

struct Pad {
    Frame frame;
    double top;
    double drop;
};

// Pads in the manifest frame: centre in millimetres, top and edge drop in metres.
Pad const k_pads[] = {{{321940.0, 620820.0, 0.0}, 16.727, 1.0},
                      {{-237040.0, -160180.0, 0.0}, 11.0, 2.0}};

TEST_F(KatabaticTaTest, PadIsAFlatDiscBevelledIntoTheGround) {
    for (Pad const& pad : k_pads) {
        Frame const& f = pad.frame;
        SCOPED_TRACE(f.cx);
        for (int i = 0; i < 8; ++i) {
            double const a = i * std::numbers::pi / 4.0;
            double const c = std::cos(a);
            double const sn = std::sin(a);
            for (double r : {0.0, 8.0, 15.3}) {
                EXPECT_TRUE(solid(f, r * c, r * sn, pad.top - 0.1)) << "r " << r << " i " << i;
                EXPECT_FALSE(solid(f, r * c, r * sn, pad.top + 0.1)) << "r " << r << " i " << i;
            }
            for (double d : {0.25, pad.drop - 0.25}) {
                double const r = 15.5 + d;
                double const z = pad.top - d;
                EXPECT_TRUE(solid(f, r * c, r * sn, z - 0.1)) << "edge r " << r << " i " << i;
                EXPECT_FALSE(solid(f, r * c, r * sn, z + 0.1)) << "edge r " << r << " i " << i;
            }
        }
    }
}

TEST_F(KatabaticTaTest, NothingIsLeftOfTheOldShellsOrTheArtefact) {
    for (Frame const& f : k_bases) {
        SCOPED_TRACE(f.yaw_deg);
        for (double u : {-80.0, -50.0}) {
            for (double v : {-50.0, -35.0}) {
                for (double z = 19.5; z <= 35.5; z += 1.0) {
                    EXPECT_FALSE(solid(f, u, v, z)) << "u " << u << " v " << v << " z " << z;
                }
            }
        }
        EXPECT_FALSE(solid(f, 10.0, -91.0, 10.0));
    }
}

}  // namespace
}  // namespace unbound
