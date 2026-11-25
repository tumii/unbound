// The hand-edited default `arx_novena_ta`, probed through loadMap and structureContainsPoint: each
// base is one podium with a chamfered top edge under a solid main building with a passage under
// the flag; two inner buildings with frustum roofs and a corridor through both at flag level; four
// corner turrets; three slim towers; the annex, its link and a back block; a house and a kiosk with
// frustum roofs; pagoda roofs over bevelled bases; a flat vehicle pad with a bevelled edge.
// Points are team-1 manifest metres. The map turns two quarter turns, so team 1's world point is
// (-x, -y, z); team 2's piece is team 1's under P(x, y) = (19.766 - x, 101.172 - y) mm, so its
// twin of the same point lies at world (x - 19.766, y - 101.172, z) mm.

#include <cmath>
#include <numbers>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

class ArxNovenaTaTest : public ::testing::Test {
   protected:
    static void SetUpTestSuite() { map = new GameMap(loadMap("maps/arx_novena_ta.fpsmap")); }
    static void TearDownTestSuite() {
        delete map;
        map = nullptr;
    }

    static bool solidWorld(Vec3<double> const& p) {
        for (StructurePrimitive const& s : map->structures) {
            if (structureContainsPoint(s, p)) {
                return true;
            }
        }
        return false;
    }

    /// Whether some structure contains team `team`'s image of the team-1 manifest point (metres).
    static bool solid(int team, double x, double y, double z) {
        double const xm = x * 1000.0;
        double const ym = y * 1000.0;
        if (team == 1) {
            return solidWorld(Vec3<double>{-xm, -ym, z * 1000.0});
        }
        return solidWorld(Vec3<double>{xm - 19.766, ym - 101.172, z * 1000.0});
    }

    static GameMap const* map;
};

GameMap const* ArxNovenaTaTest::map = nullptr;

constexpr int k_teams[] = {1, 2};

TEST_F(ArxNovenaTaTest, PlateTopIsFlat) {
    double const pts[][2] = {{-200, 272},   {-140, 272},   {-221.5, 290},
                             {-116.0, 290}, {-200, 331.5}, {-140, 331.5}};
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (auto const& p : pts) {
            EXPECT_TRUE(solid(t, p[0], p[1], 35.9)) << p[0] << " " << p[1];
            EXPECT_FALSE(solid(t, p[0], p[1], 36.1)) << p[0] << " " << p[1];
        }
    }
}

TEST_F(ArxNovenaTaTest, PlateTopEdgeIsChamfered) {
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (double d : {0.25, 1.75}) {
            double const pts[][2] = {
                {-170, 268.8 - d}, {-210, 332.8 + d}, {-222.7 - d, 280}, {-115.2 + d, 280}};
            for (auto const& p : pts) {
                EXPECT_TRUE(solid(t, p[0], p[1], 36 - d - 0.1)) << p[0] << " " << p[1];
                EXPECT_FALSE(solid(t, p[0], p[1], 36 - d + 0.1)) << p[0] << " " << p[1];
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, PlateSidesAreVertical) {
    // Bottom outline points and their outward normals.
    double const pts[][4] = {
        {-170, 266.8, 0, -1}, {-210, 334.8, 0, 1}, {-224.7, 280, -1, 0}, {-113.2, 280, 1, 0}};
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (double z : {33.9, 25.5}) {
            for (auto const& p : pts) {
                EXPECT_TRUE(solid(t, p[0] - 0.1 * p[2], p[1] - 0.1 * p[3], z))
                    << p[0] << " " << p[1] << " z " << z;
                EXPECT_FALSE(solid(t, p[0] + 0.1 * p[2], p[1] + 0.1 * p[3], z))
                    << p[0] << " " << p[1] << " z " << z;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, MainBuildingIsClosed) {
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (double x : {-205.0, -135.0}) {
            for (double y : {300.0, 320.0}) {
                for (double z : {37.0, 42.0, 48.5}) {
                    EXPECT_TRUE(solid(t, x, y, z)) << x << " " << y << " z " << z;
                }
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, MainBuildingWallsArePlanes) {
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (double z : {43.0, 48.5}) {
            for (double y : {290.0, 320.0}) {
                EXPECT_TRUE(solid(t, -220.15 + 0.1, y, z)) << "west y " << y << " z " << z;
                EXPECT_FALSE(solid(t, -220.15 - 0.1, y, z)) << "west y " << y << " z " << z;
                EXPECT_TRUE(solid(t, -117.75 - 0.1, y, z)) << "east y " << y << " z " << z;
                EXPECT_FALSE(solid(t, -117.75 + 0.1, y, z)) << "east y " << y << " z " << z;
            }
            for (double x : {-200.0, -140.0}) {
                EXPECT_TRUE(solid(t, x, 284.2 + 0.1, z)) << "front x " << x << " z " << z;
                EXPECT_FALSE(solid(t, x, 284.2 - 0.1, z)) << "front x " << x << " z " << z;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, MainBuildingDeckIsFlat) {
    double const pts[][2] = {{-210, 305}, {-128, 305}, {-169, 290}, {-169, 328}};
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (auto const& p : pts) {
            EXPECT_TRUE(solid(t, p[0], p[1], 48.9)) << p[0] << " " << p[1];
            EXPECT_FALSE(solid(t, p[0], p[1], 49.1)) << p[0] << " " << p[1];
        }
    }
}

TEST_F(ArxNovenaTaTest, PassageUnderTheFlagIsOpenThroughTheBuilding) {
    constexpr double k_cx = -168.95;
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (double s : {-6.4, 0.0, 6.4}) {
            for (double y = 285.0; y <= 329.0; y += 4.0) {
                for (double z : {36.1, 39.0, 41.9}) {
                    EXPECT_FALSE(solid(t, k_cx + s, y, z)) << "s " << s << " y " << y << " z " << z;
                }
            }
        }
        for (double s : {-6.6, 6.6}) {
            EXPECT_TRUE(solid(t, k_cx + s, 300, 39.0)) << "side s " << s;
        }
        EXPECT_TRUE(solid(t, k_cx, 300, 42.1)) << "ceiling";
        EXPECT_TRUE(solid(t, k_cx, 300, 35.9)) << "floor";
    }
}

constexpr double k_inner_cx[] = {-189.4, -148.5};

TEST_F(ArxNovenaTaTest, InnerBuildingWallsArePlanes) {
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (double cx : k_inner_cx) {
            for (double s : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(t, cx + s * 12.7, 300, 55)) << cx << " " << s;
                EXPECT_FALSE(solid(t, cx + s * 12.9, 300, 55)) << cx << " " << s;
            }
            EXPECT_TRUE(solid(t, cx, 297.1, 55)) << cx;
            EXPECT_FALSE(solid(t, cx, 296.9, 55)) << cx;
        }
    }
}

TEST_F(ArxNovenaTaTest, CorridorRunsOpenThroughBothInnerBuildings) {
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (double x = -202.0; x <= -136.0; x += 2.0) {
            for (double dy : {-3.75, 0.0, 3.75}) {
                for (double z : {49.1, 51.0, 52.9}) {
                    EXPECT_FALSE(solid(t, x, 311.05 + dy, z)) << x << " " << dy << " z " << z;
                }
            }
        }
        for (double cx : k_inner_cx) {
            EXPECT_TRUE(solid(t, cx, 311.05, 53.1)) << "ceiling " << cx;
            EXPECT_TRUE(solid(t, cx, 307.1, 51)) << "front wall " << cx;
            EXPECT_TRUE(solid(t, cx, 315.0, 51)) << "back wall " << cx;
        }
    }
}

TEST_F(ArxNovenaTaTest, InnerRoofsSlopeInAtFortyFiveDegrees) {
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (double cx : k_inner_cx) {
            for (double h : {0.25, 2.25}) {
                EXPECT_TRUE(solid(t, cx + 12.8 - h - 0.1, 300, 57.1 + h)) << cx << " h " << h;
                EXPECT_FALSE(solid(t, cx + 12.8 - h + 0.1, 300, 57.1 + h)) << cx << " h " << h;
            }
            EXPECT_FALSE(solid(t, cx, 311.05, 59.7)) << cx;
        }
    }
}

struct Tower {
    double cx;
    double cy;
    double top;
};
constexpr Tower k_towers[] = {
    {-188.8, 321.6, 73.72}, {-144.32, 321.6, 73.72}, {-99.52, 286.4, 53.24}};

TEST_F(ArxNovenaTaTest, TowersAndPillarCarryAFrustumRoof) {
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (Tower const& w : k_towers) {
            SCOPED_TRACE(w.cx);
            EXPECT_TRUE(solid(t, w.cx + 5.02, w.cy, w.top - 1));
            EXPECT_FALSE(solid(t, w.cx + 5.22, w.cy, w.top - 1));
            for (double h : {0.5, 3.5}) {
                EXPECT_TRUE(solid(t, w.cx + 5.12 - h - 0.1, w.cy, w.top + h)) << "h " << h;
                EXPECT_FALSE(solid(t, w.cx + 5.12 - h + 0.1, w.cy, w.top + h)) << "h " << h;
            }
            EXPECT_FALSE(solid(t, w.cx, w.cy, w.top + 4.1));
        }
    }
}

TEST_F(ArxNovenaTaTest, TurretsTaperUp) {
    double const centres[][2] = {
        {-212.52, 291.85}, {-212.52, 322.55}, {-125.45, 291.85}, {-125.45, 322.55}};
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (auto const& c : centres) {
            for (double z : {49.5, 51.0, 53.0}) {
                double const e = 3.06 - 0.444444 * (z - 49.0);
                EXPECT_TRUE(solid(t, c[0] + e - 0.1, c[1], z)) << c[0] << " " << c[1] << " " << z;
                EXPECT_FALSE(solid(t, c[0] + e + 0.1, c[1], z)) << c[0] << " " << c[1] << " " << z;
            }
            EXPECT_FALSE(solid(t, c[0], c[1], 53.6)) << c[0] << " " << c[1];
        }
    }
}

TEST_F(ArxNovenaTaTest, AnnexLinkAndBackBlock) {
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        EXPECT_TRUE(solid(t, -248.3, 307.2, 30));
        EXPECT_TRUE(solid(t, -227.85, 307.2, 30));
        for (double h : {0.25, 2.25}) {
            EXPECT_TRUE(solid(t, -248.3 + 17.9 - h - 0.1, 307.2, 34 + h)) << "h " << h;
            EXPECT_FALSE(solid(t, -248.3 + 17.9 - h + 0.1, 307.2, 34 + h)) << "h " << h;
        }
        EXPECT_FALSE(solid(t, -248.3, 307.2, 36.6));
        double const tops[][2] = {{-226.0, 307.2}, {-168.95, 340}};
        for (auto const& p : tops) {
            EXPECT_TRUE(solid(t, p[0], p[1], 33.9)) << p[0];
            EXPECT_FALSE(solid(t, p[0], p[1], 34.1)) << p[0];
        }
    }
}

TEST_F(ArxNovenaTaTest, HouseAndKioskAreBoxesWithFrustumRoofs) {
    double const centres[][3] = {{-138.4, 371.04, 30.62}, {-112.64, 225.44, 41.82}};
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (auto const& c : centres) {
            SCOPED_TRACE(c[0]);
            double const z = c[2] - 1;
            for (double s : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(t, c[0] + s * 5.93, c[1], z)) << s;
                EXPECT_FALSE(solid(t, c[0] + s * 6.13, c[1], z)) << s;
                EXPECT_TRUE(solid(t, c[0], c[1] + s * 5.93, z)) << s;
                EXPECT_FALSE(solid(t, c[0], c[1] + s * 6.13, z)) << s;
            }
            for (double h : {0.5, 2.5}) {
                double const e = 6.03 - 0.977199 * h;
                EXPECT_TRUE(solid(t, c[0] + e - 0.1, c[1], c[2] + h)) << "h " << h;
                EXPECT_FALSE(solid(t, c[0] + e + 0.1, c[1], c[2] + h)) << "h " << h;
            }
            EXPECT_FALSE(solid(t, c[0], c[1], c[2] + 3.17));
        }
    }
}

TEST_F(ArxNovenaTaTest, PagodaRoofsFloatOverBevelledBases) {
    double const centres[][2] = {{-311.68, 386.24}, {-231.68, 383.36}};
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (auto const& c : centres) {
            SCOPED_TRACE(c[0]);
            for (double u : {-5.0, 0.0, 5.0}) {
                for (double v : {-5.0, 0.0, 5.0}) {
                    for (double z = 57.25; z <= 62.75; z += 0.5) {
                        EXPECT_FALSE(solid(t, c[0] + u, c[1] + v, z))
                            << "gap " << u << " " << v << " z " << z;
                    }
                }
            }
            for (double s : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(t, c[0] + s * 6.5, c[1], 56.4)) << "base " << s;
                EXPECT_TRUE(solid(t, c[0], c[1] + s * 6.5, 56.4)) << "base " << s;
            }
            EXPECT_FALSE(solid(t, c[0], c[1], 57.1));
            EXPECT_TRUE(solid(t, c[0], c[1], 63.5));
            EXPECT_FALSE(solid(t, c[0], c[1], 67.7));
            for (double h : {0.5, 4.1}) {
                double const e = 6.9 - 0.6 * h;
                EXPECT_TRUE(solid(t, c[0] + e - 0.1, c[1], 63 + h)) << "h " << h;
                EXPECT_FALSE(solid(t, c[0] + e + 0.1, c[1], 63 + h)) << "h " << h;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, PadIsAFlatDiscWithABevelledEdge) {
    constexpr double k_px = -285.12;
    constexpr double k_py = 384.64;
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (int i = 0; i < 8; ++i) {
            double const a = i * std::numbers::pi / 4.0;
            double const c = std::cos(a);
            double const sn = std::sin(a);
            for (double r : {0.0, 8.0, 14.8}) {
                EXPECT_TRUE(solid(t, k_px + r * c, k_py + r * sn, 56.4)) << "r " << r << " i " << i;
                EXPECT_FALSE(solid(t, k_px + r * c, k_py + r * sn, 56.6))
                    << "r " << r << " i " << i;
            }
            for (double d : {0.1, 0.4}) {
                double const r = 15.0 + d;
                double const z = 56.5 - d;
                EXPECT_TRUE(solid(t, k_px + r * c, k_py + r * sn, z - 0.05)) << "edge d " << d;
                if (std::abs(k_py + r * sn - 409.6) > 10.56) {
                    EXPECT_FALSE(solid(t, k_px + r * c, k_py + r * sn, z + 0.05)) << "edge d " << d;
                }
            }
            EXPECT_FALSE(solid(t, k_px + 16.5 * c, k_py + 16.5 * sn, 57.0)) << "old ring i " << i;
        }
    }
}

TEST_F(ArxNovenaTaTest, NothingIsLeftOfTheVoxelShells) {
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        EXPECT_FALSE(solid(t, -169, 284.0, 44));
        EXPECT_FALSE(solid(t, -169, 330.4, 44));
    }
}

}  // namespace
}  // namespace unbound
