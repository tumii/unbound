/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hand-edited default `arx_novena_ta`, probed through loadMap and structureContainsPoint: each
// base is one podium with a chamfered top edge under a solid main building with a passage under
// the flag; two inner buildings with frustum roofs and a corridor through both at flag level; four
// corner turrets; three slim towers; the annex, its link and a back block; a house and a kiosk with
// frustum roofs; pagoda roofs over bevelled bases; a flat vehicle pad with a bevelled edge.
// Points are team-1 manifest metres. The map turns two quarter turns, so team 1's world point is
// (-x, -y, z); team 2's piece is team 1's under P(x, y) = (19.766 - x, 101.172 - y) mm, so its
// twin of the same point lies at world (x - 19.766, y - 101.172, z) mm.
// The aqueduct tests take whole-map manifest millimetres, world (-x, -y, z): a 7.5 m half pipe
// with flat ledges and vertical walls on block piers with one tube arch per bay, four bends with
// chord walls, both ends running into the hill, and four gates of block towers and a bridge.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/top_surface.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

class ArxNovenaTaTest : public ::testing::Test {
   protected:
    static void SetUpTestSuite() {
        map = new GameMap(loadMap("maps/arx_novena_ta.ubdmap"));
        buildRegionIndex(map);
    }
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

    /// Whether some structure contains the manifest point (mm).
    static bool solidM(double x, double y, double z) { return solidWorld(Vec3<double>{-x, -y, z}); }

    static GameMap* map;

   public:
    /// Whether some structure contains the manifest point (metres).
    static bool solidManifest(double x, double y, double z) {
        return solidWorld(Vec3<double>{-x * 1000.0, -y * 1000.0, z * 1000.0});
    }

    /// The terrain height under the manifest point (metres).
    static MilliMeterF64 groundManifest(double x, double y) {
        return sampleGround(*map, -x * 1000.0 * mm, -y * 1000.0 * mm).height_mm;
    }
};

GameMap* ArxNovenaTaTest::map = nullptr;

constexpr int k_teams[] = {1, 2};

TEST_F(ArxNovenaTaTest, PlateTopIsFlat) {
    double const pts[][2] = {{-180, 276},   {-160, 276},   {-200, 283},  {-221.5, 290},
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
            double const pts[][2] = {{-170, 273.4 - d}, {-210, 332.8 + d},  {-222.7 - d, 290},
                                     {-115.2 + d, 290}, {-199.35 - d, 277}, {-138.55 + d, 277}};
            for (auto const& p : pts) {
                EXPECT_TRUE(solid(t, p[0], p[1], 36 - d - 0.1)) << p[0] << " " << p[1];
                EXPECT_FALSE(solid(t, p[0], p[1], 36 - d + 0.1)) << p[0] << " " << p[1];
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, PlateSidesAreVertical) {
    // Bottom outline points and their outward normals.
    double const pts[][4] = {{-170, 271.4, 0, -1}, {-210, 334.8, 0, 1},   {-224.7, 290, -1, 0},
                             {-113.2, 290, 1, 0},  {-201.35, 276, -1, 0}, {-136.55, 276, 1, 0}};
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
        // The walls stand up to 44.41 m; above that the deck bevel falls to them.
        for (double z : {40.0, 44.3}) {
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
            // The notch between the inner buildings: two side faces and a back face.
            EXPECT_TRUE(solid(t, -176.6 - 0.1, 290, z)) << "notch left z " << z;
            EXPECT_FALSE(solid(t, -176.6 + 0.1, 290, z)) << "notch left z " << z;
            EXPECT_TRUE(solid(t, -161.3 + 0.1, 290, z)) << "notch right z " << z;
            EXPECT_FALSE(solid(t, -161.3 - 0.1, 290, z)) << "notch right z " << z;
        }
        // The back face, sampled beside and above the passage under the flag.
        for (auto const& p : {std::pair{-176.0, 40.0}, std::pair{-169.0, 43.0}}) {
            EXPECT_TRUE(solid(t, p.first, 297.0 + 0.1, p.second)) << "notch back " << p.first;
            EXPECT_FALSE(solid(t, p.first, 297.0 - 0.1, p.second)) << "notch back " << p.first;
        }
    }
}

TEST_F(ArxNovenaTaTest, MainBuildingDeckIsFlat) {
    // 0.1 m inside each flat edge of the back piece, the front-left and the front-right piece,
    // away from the turrets, inner buildings and towers standing on them.
    double const pts[][2] = {{-215.48, 305}, {-122.49, 305}, {-165, 297.1},  {-169, 325.51},
                             {-205, 325.51}, {-215.48, 296}, {-181.29, 292}, {-200, 288.89},
                             {-200, 296.9},  {-156.61, 292}, {-122.49, 296}, {-140, 288.89},
                             {-140, 296.9},  {-190, 292},    {-150, 292}};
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
    double const centres[][2] = {{-311.68, 386.24}};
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

TEST_F(ArxNovenaTaTest, FrontCornersOfThePlateAreOpen) {
    double const pts[][3] = {{-210, 275, 34.5}, {-125, 275, 34.5}, {-170, 270.5, 35.5}};
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (auto const& p : pts) {
            EXPECT_FALSE(solid(t, p[0], p[1], p[2])) << p[0] << " " << p[1];
        }
    }
}

TEST_F(ArxNovenaTaTest, DeckRimIsBevelledAtFortyFiveDegrees) {
    // Each band falls 4.59 m from a flat edge out to the walls over its width w; at e outside the
    // edge the surface is 49 - 4.59 e / w.
    struct Band {
        double x0, y0;  ///< a point on the flat edge
        double dx, dy;  ///< outward direction
        double w;
    };
    Band const bands[] = {
        {-215.58, 292, -1, 0, 4.57}, {-215.58, 310, -1, 0, 4.57}, {-122.39, 292, 1, 0, 4.64},
        {-122.39, 310, 1, 0, 4.64},  {-200, 288.79, 0, -1, 4.59}, {-140, 288.79, 0, -1, 4.59},
        {-169, 325.61, 0, 1, 4.59},  {-205, 325.61, 0, 1, 4.59},  {-181.19, 292, 1, 0, 4.59},
        {-181.19, 289, 1, 0, 4.59},  {-181.19, 296, 1, 0, 4.59},  {-156.71, 292, -1, 0, 4.59},
        {-156.71, 289, -1, 0, 4.59}, {-156.71, 296, -1, 0, 4.59},
    };
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (Band const& b : bands) {
            for (double f : {0.25, 0.5, 0.75}) {
                double const e = f * b.w;
                double const x = b.x0 + e * b.dx;
                double const y = b.y0 + e * b.dy;
                double const z = 49.0 - 4.59 * e / b.w;
                EXPECT_TRUE(solid(t, x, y, z - 0.1)) << x << " " << y << " f " << f;
                EXPECT_FALSE(solid(t, x, y, z + 0.1)) << x << " " << y << " f " << f;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, DeckNotchIsOpenDownToThePlate) {
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (double x : {-176.5, -169.0, -161.4}) {
            for (double y : {284.3, 290.0, 296.9}) {
                for (double z = 36.1; z <= 49.5 + 1e-9; z += 0.5) {
                    EXPECT_FALSE(solid(t, x, y, z)) << x << " " << y << " z " << z;
                }
            }
        }
        for (double z : {40.0, 44.2}) {
            EXPECT_TRUE(solid(t, -176.7, 290, z)) << "left z " << z;
            EXPECT_TRUE(solid(t, -161.2, 290, z)) << "right z " << z;
            EXPECT_TRUE(solid(t, -176.0, 297.1, z)) << "back z " << z;
        }
    }
}

TEST_F(ArxNovenaTaTest, BackTowersAndTurretsStandOnTheDeck) {
    double const turrets[][2] = {
        {-212.52, 291.85}, {-212.52, 322.55}, {-125.45, 291.85}, {-125.45, 322.55}};
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        EXPECT_TRUE(solid(t, -188.8, 326.5, 48.5)) << "tower L over the back bevel";
        EXPECT_TRUE(solid(t, -144.32, 326.5, 48.5)) << "tower R over the back bevel";
        for (auto const& c : turrets) {
            EXPECT_TRUE(solid(t, c[0], c[1], 49.1)) << c[0] << " " << c[1];
        }
    }
}

// ISSUE 26-11-30-16 arx_novena_ta: the plaza pagoda roof floats with no visible support
TEST_F(ArxNovenaTaTest, PlazaHouseIsABoxWithAFrustumRoofAndNoPagodaLeft) {
    constexpr double k_cx = -231.68;
    constexpr double k_cy = 383.36;
    for (int t : k_teams) {
        SCOPED_TRACE(t);
        for (double z : {57.0, 60.0, 64.9}) {
            EXPECT_TRUE(solid(t, k_cx, k_cy, z)) << "body z " << z;
            for (double s : {-1.0, 1.0}) {
                EXPECT_TRUE(solid(t, k_cx + s * 5.93, k_cy, z)) << s << " z " << z;
                EXPECT_FALSE(solid(t, k_cx + s * 6.13, k_cy, z)) << s << " z " << z;
                EXPECT_TRUE(solid(t, k_cx, k_cy + s * 5.93, z)) << s << " z " << z;
                EXPECT_FALSE(solid(t, k_cx, k_cy + s * 6.13, z)) << s << " z " << z;
            }
        }
        for (double h : {0.5, 2.5}) {
            double const e = 6.03 - 0.977199 * h;
            EXPECT_TRUE(solid(t, k_cx + e - 0.1, k_cy, 65 + h)) << "h " << h;
            EXPECT_FALSE(solid(t, k_cx + e + 0.1, k_cy, 65 + h)) << "h " << h;
        }
        EXPECT_TRUE(solid(t, k_cx, k_cy, 67.97));
        EXPECT_FALSE(solid(t, k_cx, k_cy, 68.17));
        // The old pagoda's wider roof eave and bevelled base rim are gone.
        EXPECT_FALSE(solid(t, k_cx + 6.4, k_cy, 63.3));
        EXPECT_FALSE(solid(t, k_cx + 6.5, k_cy, 56.4));
    }
}

/// Plaza skip zones in team-1 manifest metres: the pad, pagoda A and the plaza house.
bool onPlazaFurniture(double x, double y) {
    if (std::hypot(x + 285.12, y - 384.64) < 16.5) {
        return true;
    }
    if (std::abs(x + 311.68) < 8.0 && std::abs(y - 386.24) < 8.0) {
        return true;
    }
    return std::abs(x + 231.68) < 6.6 && std::abs(y - 383.36) < 6.6;
}

constexpr double k_bend_cx = -307.2;
constexpr double k_bend_cy = 389.12;

TEST_F(ArxNovenaTaTest, PlazaIsOneFlatDeckWithoutHoles) {
    for (double sg : {1.0, -1.0}) {
        SCOPED_TRACE(sg);
        for (double x = -316.6; x <= -224.5; x += 2.3) {
            for (double y = 366.5; y <= 398.5; y += 2.0) {
                if (onPlazaFurniture(x, y)) {
                    continue;
                }
                if (x < k_bend_cx && y > k_bend_cy &&
                    std::hypot(x - k_bend_cx, y - k_bend_cy) >= 9.8) {
                    continue;
                }
                for (double z = 55.0; z <= 55.91; z += 0.1) {
                    EXPECT_TRUE(solidManifest(sg * x, sg * y, z)) << x << " " << y << " z " << z;
                }
                EXPECT_FALSE(solidManifest(sg * x, sg * y, 56.1)) << x << " " << y;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, BendPlateIsARoundFlatPlateAtPlazaHeight) {
    for (double sg : {1.0, -1.0}) {
        SCOPED_TRACE(sg);
        for (int i = 0; i < 16; ++i) {
            double const a = i * std::numbers::pi / 8.0;
            for (double r : {0.0, 4.0, 9.8, 12.9}) {
                double const x = k_bend_cx + r * std::cos(a);
                double const y = k_bend_cy + r * std::sin(a);
                for (double z : {46.5, 55.0, 55.5, 55.9}) {
                    EXPECT_TRUE(solidManifest(sg * x, sg * y, z))
                        << "r " << r << " i " << i << " z " << z;
                }
                if (r <= 9.8 && !onPlazaFurniture(x, y)) {
                    EXPECT_FALSE(solidManifest(sg * x, sg * y, 56.1)) << "r " << r << " i " << i;
                }
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, CornerHouseProtrusionsAreGone) {
    for (double sg : {1.0, -1.0}) {
        for (double y : {421.429, 413.522}) {
            EXPECT_FALSE(solidManifest(sg * -331.879, sg * y, 66.09)) << sg << " " << y;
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

// ---- Aqueduct (manifest mm, whole map) ----

enum class Line { k_c, k_n, k_s, k_w, k_e };

/// One arc piece of the ride: along range [a0, a1], floor f(s) = f0 + g (s - s0).
struct RidePiece {
    Line line;
    double a0;
    double a1;
    double f0;
    double g;
    double s0;
};

constexpr RidePiece k_ride[] = {
    {Line::k_c, -307200.012, 307199.890, 49951.569, 0, 0},
    {Line::k_n, -307200.012, -224950.012, 48681.850, 0, 0},
    {Line::k_n, -224950.012, 31049.988, 56676.709, 0.06246, -96950.012},
    {Line::k_n, 31049.988, 40000, 64671.569, 0, 0},
    {Line::k_s, -40000, -29949.932, 64647.790, 0, 0},
    {Line::k_s, -29949.932, 226050.068, 56659.680, -0.062407, 98050.068},
    {Line::k_s, 226050.068, 307199.799, 48671.570, 0, 0},
    {Line::k_w, 20480.007, 205230.007, 44198.584, -0.062278, 112855.007},
    {Line::k_w, 205230.007, 225730.007, 38445.634, 0, 0},
    {Line::k_w, 225730.007, 389119.999, 43558.603, 0.062586, 307425.003},
    {Line::k_e, -389119.922, -224869.922, 43558.268, -0.062262, -306994.922},
    {Line::k_e, -224869.922, -204369.922, 38445.003, 0, 0},
    {Line::k_e, -204369.922, -20479.962, 44198.287, 0.062573, -112424.942},
};

double lineAxis(Line l) {
    switch (l) {
        case Line::k_c:
            return 0.054;
        case Line::k_n:
            return 409600.067;
        case Line::k_s:
            return -409599.976;
        case Line::k_w:
            return -327680.42;
        case Line::k_e:
            return 327679.871;
    }
    return 0;
}

std::string lineName(Line l) {
    constexpr char const* k_names[] = {"C", "N", "S", "W", "E"};
    return k_names[static_cast<int>(l)];
}

double pieceFloor(RidePiece const& p, double s) { return p.f0 + p.g * (s - p.s0); }

/// The ride floor of line `l` at along `s` (first piece whose range, grown by 1 mm, holds it).
double rideFloor(Line l, double s) {
    for (RidePiece const& p : k_ride) {
        if (p.line == l && s >= p.a0 - 1 && s <= p.a1 + 1) {
            return pieceFloor(p, s);
        }
    }
    ADD_FAILURE() << "no piece on " << lineName(l) << " at " << s;
    return 0;
}

constexpr double k_pipe_r = 7500;

/// Trough surface height across d (|d| <= 7500) under rim `rim`.
double troughSurface(double rim, double d) { return rim - std::sqrt(k_pipe_r * k_pipe_r - d * d); }

struct Plan {
    double x;
    double y;
};

/// Manifest plan point at along `s`, across `d` from line `l`'s axis.
Plan onLine(Line l, double s, double d) {
    if (l == Line::k_w || l == Line::k_e) {
        return {lineAxis(l) + d, s};
    }
    return {s, lineAxis(l) + d};
}

struct Station {
    Line line;
    double s;
};

constexpr Station k_stations[] = {
    {Line::k_c, -150000}, {Line::k_c, -60000},  {Line::k_c, 70000},   {Line::k_c, 150000},
    {Line::k_n, -290000}, {Line::k_n, -150000}, {Line::k_n, -50000},  {Line::k_n, 10000},
    {Line::k_s, 290000},  {Line::k_s, 150000},  {Line::k_s, 50000},   {Line::k_s, -10000},
    {Line::k_w, 60000},   {Line::k_w, 150000},  {Line::k_w, 260000},  {Line::k_w, 350000},
    {Line::k_e, -60000},  {Line::k_e, -150000}, {Line::k_e, -260000}, {Line::k_e, -350000},
};

TEST_F(ArxNovenaTaTest, AqueductTroughIsAHalfPipeOpenUpToTheRim) {
    for (Station const& st : k_stations) {
        SCOPED_TRACE(lineName(st.line) + " " + std::to_string(st.s));
        double const rim = rideFloor(st.line, st.s) + k_pipe_r;
        for (double d : {0.0, 4000.0, -4000.0, 7300.0, -7300.0}) {
            Plan const p = onLine(st.line, st.s, d);
            double const surf = troughSurface(rim, d);
            EXPECT_TRUE(solidM(p.x, p.y, surf - 100)) << "d " << d;
            for (double z = surf + 100; z <= rim + 200; z += 500) {
                EXPECT_FALSE(solidM(p.x, p.y, z)) << "d " << d << " z " << z;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, AqueductLedgeIsFlatAtTheRim) {
    for (Station const& st : k_stations) {
        SCOPED_TRACE(lineName(st.line) + " " + std::to_string(st.s));
        double const rim = rideFloor(st.line, st.s) + k_pipe_r;
        for (double d : {9000.0, -9000.0}) {
            Plan const p = onLine(st.line, st.s, d);
            EXPECT_TRUE(solidM(p.x, p.y, rim - 100)) << "d " << d;
            EXPECT_FALSE(solidM(p.x, p.y, rim + 100)) << "d " << d;
        }
    }
}

TEST_F(ArxNovenaTaTest, AqueductWallsRunStraightDownFromTheLedge) {
    for (Station const& st : k_stations) {
        SCOPED_TRACE(lineName(st.line) + " " + std::to_string(st.s));
        double const f = rideFloor(st.line, st.s);
        double const rim = f + k_pipe_r;
        for (double d : {10460.0, -10460.0}) {
            Plan const p = onLine(st.line, st.s, d);
            for (double z : {rim - 1000, f - 1000, f - 4500}) {
                EXPECT_TRUE(solidM(p.x, p.y, z)) << "d " << d << " z " << z;
            }
        }
    }
}

/// Whether along `s` on line `l` lies on a jump span or an end block (C within 20.6 m of x 0, N and
/// S jump spans and end blocks).
bool onKeptRamp(Line l, double s) {
    switch (l) {
        case Line::k_c:
            return std::abs(s) <= 20600;
        case Line::k_n:
            return (s >= -281100 && s <= -239900) || s >= 31000;
        case Line::k_s:
            return (s >= 239900 && s <= 281100) || s <= -29900;
        default:
            return false;
    }
}

TEST_F(ArxNovenaTaTest, AqueductTroughIsClearAlongTheWholeRide) {
    for (RidePiece const& p : k_ride) {
        SCOPED_TRACE(lineName(p.line) + " from " + std::to_string(p.a0));
        for (double s = p.a0; s <= p.a1; s += 2000) {
            if (onKeptRamp(p.line, s)) {
                continue;
            }
            double const f = pieceFloor(p, s);
            Plan const c = onLine(p.line, s, 0);
            EXPECT_FALSE(solidM(c.x, c.y, f + 1000)) << "s " << s;
            for (double d : {6000.0, -6000.0}) {
                Plan const q = onLine(p.line, s, d);
                EXPECT_FALSE(solidM(q.x, q.y, troughSurface(f + k_pipe_r, d) + 300))
                    << "s " << s << " d " << d;
            }
        }
    }
}

/// A pier run: piers at along sign * 20480 k for k in [k0, k1].
struct PierRun {
    Line line;
    int k0;
    int k1;
    double sign;
};

constexpr PierRun k_pier_runs[] = {
    {Line::k_c, -12, 12, 1}, {Line::k_n, -11, 1, 1}, {Line::k_s, -1, 11, 1},  {Line::k_w, 1, 9, 1},
    {Line::k_w, 11, 19, 1},  {Line::k_e, 1, 9, -1},  {Line::k_e, 11, 19, -1},
};

constexpr double k_pitch = 20480;

TEST_F(ArxNovenaTaTest, AqueductStandsOnFullWidthBlockPiers) {
    for (PierRun const& run : k_pier_runs) {
        for (int k = run.k0; k <= run.k1; ++k) {
            double const s = run.sign * k_pitch * k;
            SCOPED_TRACE(lineName(run.line) + " k " + std::to_string(k));
            double const z = rideFloor(run.line, s) - 6000;
            Plan const c = onLine(run.line, s, 0);
            EXPECT_TRUE(solidM(c.x, c.y, z));
            for (double ds : {-2100.0, 2100.0}) {
                for (double d : {-10400.0, 10400.0}) {
                    Plan const q = onLine(run.line, s + ds, d);
                    EXPECT_TRUE(solidM(q.x, q.y, z)) << ds << " " << d;
                }
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, AqueductBaysAreOpenUnderASemicircularArch) {
    for (PierRun const& run : k_pier_runs) {
        for (int k = run.k0; k < run.k1; ++k) {
            double const sm = run.sign * k_pitch * (k + 0.5);
            SCOPED_TRACE(lineName(run.line) + " bay " + std::to_string(sm));
            double const f = rideFloor(run.line, sm);
            for (double d : {-10400.0, 0.0, 10400.0}) {
                for (double t : {-7800.0, 0.0, 7800.0}) {
                    Plan const q = onLine(run.line, sm + t, d);
                    // The central block fills the C line within |x| 11820 below the deck.
                    if (run.line == Line::k_c && std::abs(q.x) <= 11920) {
                        continue;
                    }
                    double const top = f - 12660 + std::sqrt(8000.0 * 8000.0 - t * t) - 100;
                    for (double z = f - 12460; z < top; z += 1000) {
                        EXPECT_FALSE(solidM(q.x, q.y, z)) << "t " << t << " d " << d << " z " << z;
                    }
                    EXPECT_FALSE(solidM(q.x, q.y, top)) << "t " << t << " d " << d << " top";
                }
                Plan const c = onLine(run.line, sm, d);
                EXPECT_TRUE(solidM(c.x, c.y, f - 4500)) << "deck d " << d;
            }
        }
    }
}

/// A bend: centre, rim, and unit vectors toward its first and second line.
struct Bend {
    double cx;
    double cy;
    double rim;
    double e1x;
    double e1y;
    double e2x;
    double e2y;
};

constexpr Bend k_bends[] = {
    {307199.808, -389119.913, 56171.552, 1, 0, 0, -1},
    {-307200.24, 20480.234, 57451.552, -1, 0, 0, -1},
    {307199.872, -20479.945, 57451.570, 1, 0, 0, 1},
    {-307200.182, 389119.829, 56176.711, -1, 0, 0, 1},
};

TEST_F(ArxNovenaTaTest, AqueductBendsAreOpenTroughsBetweenSolidWalls) {
    for (Bend const& b : k_bends) {
        SCOPED_TRACE(std::to_string(b.cx) + " " + std::to_string(b.cy));
        for (double phi_deg : {10.0, 45.0, 80.0}) {
            double const phi = phi_deg * std::numbers::pi / 180.0;
            double const ux = std::cos(phi) * b.e1x + std::sin(phi) * b.e2x;
            double const uy = std::cos(phi) * b.e1y + std::sin(phi) * b.e2y;
            for (double r : {-7300.0, 0.0, 7300.0}) {
                double const rad = 20480 + r;
                double const bottom = b.rim - std::sqrt(k_pipe_r * k_pipe_r - r * r) + 100;
                for (double z = bottom; z <= b.rim + 200; z += 500) {
                    EXPECT_FALSE(solidM(b.cx + rad * ux, b.cy + rad * uy, z))
                        << "phi " << phi_deg << " r " << r << " z " << z;
                }
            }
            for (double rad : {29510.0, 11387.5}) {
                for (double z : {0.0, b.rim - 500}) {
                    // The plaza bends' inner plate stands on the terrain, so their inner wall is
                    // only sampled near the rim.
                    if (rad < 20480 && b.rim < 57000 && z < b.rim - 10000) {
                        continue;
                    }
                    EXPECT_TRUE(solidM(b.cx + rad * ux, b.cy + rad * uy, z))
                        << "phi " << phi_deg << " wall " << rad << " z " << z;
                }
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, AqueductEndsRunIntoTheHill) {
    for (double sg : {1.0, -1.0}) {
        SCOPED_TRACE(sg);
        Line const l = sg > 0 ? Line::k_n : Line::k_s;
        double const y = sg * 409600;
        for (double z = 60000; z <= 80000; z += 1000) {
            EXPECT_FALSE(solidM(sg * 45000, y, z)) << "beyond the end z " << z;
        }
        EXPECT_TRUE(solidM(sg * 39800, y, rideFloor(l, sg * 39800) - 100)) << "shell at the end";
        EXPECT_TRUE(solidM(sg * 35660, y, 69000)) << "end block";

        // World is manifest (-x, -y).
        auto const top = [&](double x) { return topSurfaceHeight(*map, -x * mm, -y * mm); };
        auto const ground = [&](double x) {
            return sampleGround(*map, -x * mm, -y * mm).height_mm;
        };
        EXPECT_QUANTITY_EQ(ground(sg * 45000), top(sg * 45000)) << "no carve beyond the end";
        EXPECT_LT(top(sg * 38000) + 1000.0 * mm, ground(sg * 38000)) << "trough carve inside";
    }
}

TEST_F(ArxNovenaTaTest, PlazaDeckRunsDownToTheLedgeWithoutAGap) {
    // Team 1 over the W line's ledge, team 2 its manifest negation over the E line's.
    for (double sg : {1.0, -1.0}) {
        Line const l = sg > 0 ? Line::k_w : Line::k_e;
        for (double y : {366.5, 380.0}) {
            SCOPED_TRACE(::testing::Message() << sg << " y " << y);
            double const ledge = (rideFloor(l, sg * y * 1000.0) + k_pipe_r) / 1000.0;
            for (double z = ledge - 0.1; z <= 55.95 + 1e-9; z += 0.1) {
                EXPECT_TRUE(solidManifest(sg * -318.6, sg * y, z)) << "z " << z;
            }
            EXPECT_TRUE(solidManifest(sg * -318.6, sg * y, 55.95));
            EXPECT_FALSE(solidManifest(sg * -318.6, sg * y, 56.1));
        }
    }
}

// --- Terrain carves stay inside the aqueduct footprint (world frame throughout). ---

constexpr double k_deg = std::numbers::pi / 180.0;

/// The map's bend structures.
std::vector<StructurePrimitive> bendsOf(GameMap const& m) {
    std::vector<StructurePrimitive> out;
    for (StructurePrimitive const& s : m.structures) {
        if (s.kind == StructureKind::k_bend && s.bend_radius_mm > 0) {
            out.push_back(s);
        }
    }
    return out;
}

double bendInner(StructurePrimitive const& b) {
    return b.bend_radius_mm - (b.radius_mm + b.thickness_mm);
}
double bendOuter(StructurePrimitive const& b) {
    return b.bend_radius_mm + b.radius_mm + b.thickness_mm;
}

/// Revolution angle of (x, y) about bend `b`, counter-clockwise from its yaw, in (-pi, pi].
double bendPhi(StructurePrimitive const& b, double x, double y) {
    double const a = std::atan2(y - b.center_y_mm, x - b.center_x_mm) - b.yaw_rad;
    return std::remainder(a, 2 * std::numbers::pi);
}

bool isVoidZSpanPolygon(Region const& r) {
    return r.shape == RegionShape::k_polygon && r.sign == RegionSign::k_void &&
           r.extent == RegionExtent::k_z_span;
}

/// Even-odd point-in-polygon over the region's vertices in `m.region_points`.
bool insidePolygon(GameMap const& m, Region const& r, double x, double y) {
    bool in = false;
    std::uint32_t const n = r.point_count;
    for (std::uint32_t i = 0, j = n - 1; i < n; j = i++) {
        RegionPoint const& a = m.region_points[r.first_point + i];
        RegionPoint const& b = m.region_points[r.first_point + j];
        if ((a.y_mm > y) != (b.y_mm > y) &&
            x < (b.x_mm - a.x_mm) * (y - a.y_mm) / (b.y_mm - a.y_mm) + a.x_mm) {
            in = !in;
        }
    }
    return in;
}

bool insideSomeVoidCarve(GameMap const& m, double x, double y) {
    for (Region const& r : m.regions) {
        if (isVoidZSpanPolygon(r) && insidePolygon(m, r, x, y)) {
            return true;
        }
    }
    return false;
}

TEST_F(ArxNovenaTaTest, MapHasFourBendsOfOneWidth) {
    std::vector<StructurePrimitive> const bends = bendsOf(*map);
    ASSERT_EQ(bends.size(), 4u);
    for (StructurePrimitive const& b : bends) {
        EXPECT_DOUBLE_EQ(b.radius_mm + b.thickness_mm, bends[0].radius_mm + bends[0].thickness_mm);
        EXPECT_GT(bendInner(b), 0);
    }
}

// ISSUE 26-11-28-19 Arx Novena TA: sky spot on a bend's far rim
TEST_F(ArxNovenaTaTest, BendCarvesStayTwoCentimetresInsideTheFootprint) {
    for (StructurePrimitive const& b : bendsOf(*map)) {
        SCOPED_TRACE(std::to_string(b.center_x_mm) + " " + std::to_string(b.center_y_mm));
        double const r_in = bendInner(b);
        double const r_out = bendOuter(b);
        int sectors = 0;
        for (Region const& reg : map->regions) {
            if (!isVoidZSpanPolygon(reg)) {
                continue;
            }
            bool near = true;
            for (std::uint32_t i = 0; i < reg.point_count && near; ++i) {
                RegionPoint const& p = map->region_points[reg.first_point + i];
                double const r = std::hypot(p.x_mm - b.center_x_mm, p.y_mm - b.center_y_mm);
                double const phi = bendPhi(b, p.x_mm, p.y_mm);
                near = r <= r_out + 300 && phi >= -1e-9 && phi <= b.bend_rad + 1e-9;
            }
            if (!near || reg.point_count == 0) {
                continue;
            }
            ++sectors;
            for (std::uint32_t i = 0; i < reg.point_count; ++i) {
                RegionPoint const& p = map->region_points[reg.first_point + i];
                double const r = std::hypot(p.x_mm - b.center_x_mm, p.y_mm - b.center_y_mm);
                EXPECT_GE(r, r_in + 20 - 1) << "vertex " << i;
                EXPECT_LE(r, r_out - 20 + 1) << "vertex " << i;
            }
        }
        EXPECT_GT(sectors, 0) << "no carve found on this bend";
    }
}

TEST_F(ArxNovenaTaTest, BendCarvesCoverTheWholeTrough) {
    for (StructurePrimitive const& b : bendsOf(*map)) {
        SCOPED_TRACE(std::to_string(b.center_x_mm) + " " + std::to_string(b.center_y_mm));
        double const r_in = bendInner(b);
        double const r_out = bendOuter(b);
        for (double r : {r_in + 25, (r_in + r_out) / 2, r_out - 25}) {
            for (double phi_deg = 0; phi_deg <= b.bend_rad / k_deg + 1e-9; phi_deg += 0.5) {
                double const a = b.yaw_rad + phi_deg * k_deg;
                EXPECT_TRUE(insideSomeVoidCarve(*map, b.center_x_mm + r * std::cos(a),
                                                b.center_y_mm + r * std::sin(a)))
                    << "r " << r << " phi " << phi_deg;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, GroundBesideTheBendsIsNotCut) {
    for (StructurePrimitive const& b : bendsOf(*map)) {
        SCOPED_TRACE(std::to_string(b.center_x_mm) + " " + std::to_string(b.center_y_mm));
        for (double r : {bendOuter(b) + 30, bendInner(b) - 30}) {
            for (double phi_deg = 3; phi_deg <= 87 + 1e-9; phi_deg += 0.25) {
                double const a = b.yaw_rad + phi_deg * k_deg;
                MilliMeterF64 const x = (b.center_x_mm + r * std::cos(a)) * mm;
                MilliMeterF64 const y = (b.center_y_mm + r * std::sin(a)) * mm;
                EXPECT_QUANTITY_EQ(sampleGround(*map, x, y).height_mm, topSurfaceHeight(*map, x, y))
                    << "r " << r << " phi " << phi_deg;
            }
        }
    }
}

/// Signed across offset of world point (x, y) from line `l`'s axis, in the manifest frame
/// (world is manifest negated).
double acrossOffset(Line l, double x, double y) {
    double const across = (l == Line::k_w || l == Line::k_e) ? -x : -y;
    return across - lineAxis(l);
}

TEST_F(ArxNovenaTaTest, LineCarvesStayTwoCentimetresInsideTheFaces) {
    std::vector<StructurePrimitive> const bends = bendsOf(*map);
    ASSERT_FALSE(bends.empty());
    double const w = bends[0].radius_mm + bends[0].thickness_mm;
    for (Line l : {Line::k_c, Line::k_n, Line::k_s, Line::k_w, Line::k_e}) {
        SCOPED_TRACE(lineName(l));
        int found = 0;
        for (Region const& reg : map->regions) {
            if (!isVoidZSpanPolygon(reg) || reg.point_count != 4) {
                continue;
            }
            int pos = 0;
            int neg = 0;
            for (std::uint32_t i = 0; i < 4; ++i) {
                RegionPoint const& p = map->region_points[reg.first_point + i];
                double const d = acrossOffset(l, p.x_mm, p.y_mm);
                if (std::abs(d) >= w - 300 && std::abs(d) <= w + 300) {
                    (d > 0 ? pos : neg) += 1;
                }
            }
            if (pos != 2 || neg != 2) {
                continue;
            }
            ++found;
            for (std::uint32_t i = 0; i < 4; ++i) {
                RegionPoint const& p = map->region_points[reg.first_point + i];
                EXPECT_NEAR(std::abs(acrossOffset(l, p.x_mm, p.y_mm)), w - 20, 1) << "vertex " << i;
            }
        }
        EXPECT_GT(found, 0) << "no line rectangle found";
    }
}

TEST_F(ArxNovenaTaTest, GroundBesideTheLinesIsNotCut) {
    std::vector<StructurePrimitive> const bends = bendsOf(*map);
    ASSERT_FALSE(bends.empty());
    double const w = bends[0].radius_mm + bends[0].thickness_mm;
    for (Station const& st : k_stations) {
        SCOPED_TRACE(lineName(st.line) + " " + std::to_string(st.s));
        for (double d : {w + 5, -(w + 5)}) {
            Plan const p = onLine(st.line, st.s, d);
            MilliMeterF64 const x = -p.x * mm;
            MilliMeterF64 const y = -p.y * mm;
            EXPECT_QUANTITY_EQ(sampleGround(*map, x, y).height_mm, topSurfaceHeight(*map, x, y))
                << "d " << d;
        }
    }
}

/// A W gate (E gates are its negation): tower y and mid z, roof bottom, bridge, floor under it.
struct Gate {
    double y;
    double tower_z;
    double roof_bottom;
    double bridge_y;
    double bridge_z;
    double floor;
    double bridge_bottom;
};

constexpr Gate k_gates[] = {
    {33280, 58730, 68700, 33280, 64760, 49154, 62200},
    {220160, 48490, 58460, 220800, 54520, 38446, 51960},
};

TEST_F(ArxNovenaTaTest, GatesAreRoofedTowersWithABridgeOverAnOpenPipe) {
    for (double sg : {1.0, -1.0}) {
        for (Gate const& g : k_gates) {
            SCOPED_TRACE(std::to_string(sg) + " gate " + std::to_string(g.y));
            for (double tx : {-342560.0, -312320.0}) {
                EXPECT_TRUE(solidM(sg * tx, sg * g.y, g.tower_z)) << "tower " << tx;
                for (double h : {500.0, 3200.0}) {
                    double const e = tx + 6030 - 0.81081 * h;
                    double const z = g.roof_bottom + h;
                    EXPECT_TRUE(solidM(sg * (e - 100), sg * g.y, z)) << "roof " << tx << " h " << h;
                    EXPECT_FALSE(solidM(sg * (e + 100), sg * g.y, z))
                        << "roof " << tx << " h " << h;
                }
            }
            EXPECT_TRUE(solidM(sg * -327440, sg * g.bridge_y, g.bridge_z)) << "bridge";
            for (double z = g.floor + 200; z < g.bridge_bottom - 100; z += 500) {
                EXPECT_FALSE(solidM(sg * -327680, sg * g.bridge_y, z))
                    << "under the bridge z " << z;
            }
            EXPECT_FALSE(solidM(sg * -327680, sg * g.bridge_y, g.bridge_bottom - 100));
        }
    }
}

// The jumps, bridges, blocks, towers and side arcades of the centre strip (manifest mm).

/// A jump: its line, rim, centre along the line and the up-wedge's low end.
struct Jump {
    Line line;
    double rim;
    double centre;
    double low_end;
};

constexpr Jump k_jumps[] = {
    {Line::k_n, 56181.850, -260480, -280987.5},
    {Line::k_s, 56171.570, 260480, 239972.5},
    {Line::k_c, 57451.569, 0, -20507.5},
};

TEST_F(ArxNovenaTaTest, JumpFlatPartIsLevelBelowTheRim) {
    for (Jump const& j : k_jumps) {
        SCOPED_TRACE(lineName(j.line));
        double const y = lineAxis(j.line);
        for (double t : {-7800.0, 0.0, 7800.0}) {
            EXPECT_TRUE(solidM(j.centre + t, y, j.rim - 430)) << "t " << t;
            EXPECT_FALSE(solidM(j.centre + t, y, j.rim - 230)) << "t " << t;
        }
    }
}

TEST_F(ArxNovenaTaTest, JumpRampsSlopeUpToTheFlatFromBothSides) {
    for (Jump const& j : k_jumps) {
        SCOPED_TRACE(lineName(j.line));
        double const y = lineAxis(j.line);
        double const high_end = 2 * j.centre - j.low_end;
        for (double u : {500.0, 3800.0, 7100.0, 10000.0, 12000.0}) {
            double const z = j.rim - k_pipe_r + 0.571429 * u;
            for (double x : {j.low_end + u, high_end - u}) {
                EXPECT_TRUE(solidM(x, y, z - 100)) << "x " << x << " u " << u;
                EXPECT_FALSE(solidM(x, y, z + 100)) << "x " << x << " u " << u;
            }
        }
    }
}

/// The jump's top at along `x` on its centreline: f + 4/7 (x - x0) up, the flat at rim - 330,
/// f + 4/7 (x1 - x) down, with x1 the down-wedge's low end (the mirror of x0 about the centre).
double jumpTop(Jump const& j, double x) {
    double const f = j.rim - k_pipe_r;
    double const x1 = 2 * j.centre - j.low_end;
    return std::min({f + 0.571429 * (x - j.low_end), j.rim - 330, f + 0.571429 * (x1 - x)});
}

TEST_F(ArxNovenaTaTest, JumpIsSolidDownToTheFloor) {
    for (Jump const& j : k_jumps) {
        SCOPED_TRACE(lineName(j.line));
        double const f = j.rim - k_pipe_r;
        double const x1 = 2 * j.centre - j.low_end;
        for (double x = j.low_end + 500; x <= x1 - 500; x += 500) {
            double const top = jumpTop(j, x) - 100;
            for (double d : {0.0, 3000.0, -3000.0}) {
                Plan const p = onLine(j.line, x, d);
                for (double z = f + 100; z < top; z += 500) {
                    EXPECT_TRUE(solidM(p.x, p.y, z)) << "x " << x << " d " << d << " z " << z;
                }
                EXPECT_TRUE(solidM(p.x, p.y, top)) << "x " << x << " d " << d << " top";
            }
            Plan const c = onLine(j.line, x, 0);
            EXPECT_FALSE(solidM(c.x, c.y, jumpTop(j, x) + 100)) << "x " << x << " above";
        }
    }
}

TEST_F(ArxNovenaTaTest, JumpRampsStartOnTheFloor) {
    for (Jump const& j : k_jumps) {
        SCOPED_TRACE(lineName(j.line));
        double const f = j.rim - k_pipe_r;
        double const x1 = 2 * j.centre - j.low_end;
        for (double x : {j.low_end - 500, x1 + 500}) {
            Plan const c = onLine(j.line, x, 0);
            EXPECT_FALSE(solidM(c.x, c.y, f + 500)) << "x " << x;
        }
    }
}

/// An end block: its line, the along of its centre, its trough-side face, its far face, the rim.
struct EndBlock {
    Line line;
    double centre;
    double face;
    double far_face;
    double rim;
};

constexpr EndBlock k_end_blocks[] = {
    {Line::k_n, 35775, 31049.988, 40500, 72171.569},
    {Line::k_s, -35225, -29949.932, -40500, 72147.79},
};

/// The end blocks' top, above the hill over the end carve.
constexpr double k_end_block_top = 74500;

TEST_F(ArxNovenaTaTest, AqueductEndBlocksStandOverTheHillCut) {
    for (EndBlock const& b : k_end_blocks) {
        SCOPED_TRACE(lineName(b.line));
        double const sg = b.far_face > 0 ? 1.0 : -1.0;
        double const y = lineAxis(b.line);
        EXPECT_TRUE(solidM(sg * 40300, y, 74400));
        EXPECT_TRUE(solidM(sg * 35000, y, 74400));
        EXPECT_FALSE(solidM(sg * 40300, y, 74600));
        EXPECT_FALSE(solidM(sg * 40700, y, 74000));
        double const lo = std::min(b.face, b.far_face);
        double const hi = std::max(b.face, b.far_face);
        for (double x = lo; x <= hi + 1e-6; x += 500) {
            for (double d = -10540; d <= 10540 + 1e-6; d += 500) {
                EXPECT_LE(sampleGround(*map, -x * mm, -(y + d) * mm).height_mm,
                          (k_end_block_top - 200) * mm)
                    << "x " << x << " d " << d;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, AqueductEndBlocksAreSolidUpToTheRim) {
    for (EndBlock const& b : k_end_blocks) {
        SCOPED_TRACE(lineName(b.line));
        double const in = b.far_face > b.face ? 500 : -500;
        for (double s : {b.centre, b.face + in, b.far_face - in}) {
            Plan const c = onLine(b.line, s, 0);
            for (double z = b.rim - 7400; z < b.rim - 100; z += 1000) {
                EXPECT_TRUE(solidM(c.x, c.y, z)) << "s " << s << " z " << z;
            }
            EXPECT_TRUE(solidM(c.x, c.y, b.rim - 100)) << "s " << s << " under the rim";
            EXPECT_TRUE(solidM(c.x, c.y, b.rim + 100)) << "s " << s << " over the rim";
            EXPECT_FALSE(solidM(c.x, c.y, k_end_block_top + 100)) << "s " << s << " over the top";
        }
        double const before = b.face - in;
        Plan const t = onLine(b.line, before, 0);
        EXPECT_FALSE(solidM(t.x, t.y, rideFloor(b.line, before) + 3000))
            << "trough before the face";
    }
}

/// Flank samples away from buildings, gates, the plaza and bridges.
constexpr Station k_flank_stations[] = {
    {Line::k_n, -100000}, {Line::k_n, -60000}, {Line::k_s, 60000},   {Line::k_s, 100000},
    {Line::k_w, 100000},  {Line::k_w, 300000}, {Line::k_e, -100000}, {Line::k_e, -300000},
};

TEST_F(ArxNovenaTaTest, AqueductOuterFacesHaveNothingStickingOut) {
    for (Station const& st : k_flank_stations) {
        SCOPED_TRACE(lineName(st.line) + " " + std::to_string(st.s));
        double const rim = rideFloor(st.line, st.s) + k_pipe_r;
        for (double d : {10660.0, -10660.0, 11060.0, -11060.0}) {
            Plan const p = onLine(st.line, st.s, d);
            double const ground =
                sampleGround(*map, -p.x * mm, -p.y * mm).height_mm.numerical_value_in(mm);
            EXPECT_LT(ground + 500, rim) << "d " << d;
            for (double z = ground + 500; z <= rim; z += 1000) {
                EXPECT_FALSE(solidM(p.x, p.y, z)) << "d " << d << " z " << z;
            }
            EXPECT_FALSE(solidM(p.x, p.y, rim)) << "d " << d << " rim";
        }
    }
}

TEST_F(ArxNovenaTaTest, JumpOldArcsAreGone) {
    for (Jump const& j : k_jumps) {
        SCOPED_TRACE(lineName(j.line));
        for (double t : {-17000.0, 17000.0}) {
            EXPECT_FALSE(solidM(j.centre + t, lineAxis(j.line), j.rim - 230)) << "t " << t;
        }
    }
}

/// Whether |x| lies in one of the bridge spans over the C trough (grown by 100).
bool overCBridge(double x) {
    double const a = std::abs(x);
    return (a >= 197620 && a <= 213260) || (a >= 260340 && a <= 275980);
}

TEST_F(ArxNovenaTaTest, NothingStandsOverTheCentreTroughButTheBridges) {
    for (double x = -306000; x <= 306000; x += 4000) {
        if (overCBridge(x)) {
            EXPECT_TRUE(solidM(x, 0, 61000)) << "bridge x " << x;
            continue;
        }
        for (double z = 57751.569 + 1000; z <= 100000; z += 2000) {
            EXPECT_FALSE(solidM(x, 0, z)) << "x " << x << " z " << z;
        }
    }
}

/// A box in manifest mm, [lo, hi] per axis.
struct Box {
    double x0, x1, y0, y1, z0, z1;
};

/// The west strip blocks; the east ones are their negation in x and y.
constexpr Box k_west_blocks[] = {
    {-298910, -290090, 7500, 16470, 53480, 76520},
    {-298910, -290090, -16470, -7500, 53480, 76520},
    {-293940, -285900, 11340, 21150, 53550, 89320},
    {-293940, -285900, -21150, -11340, 53550, 89320},
    {-286080, -280960, 10790, 19930, 53620, 71160},
    {-286080, -280960, -19930, -10790, 53620, 71160},
    {-280960, -275840, 11440, 19440, 54060, 81400},
    {-280960, -275840, -19440, -11440, 54060, 77560},
    {-275920, -268240, 11200, 19040, 54600, 77720},
    {-275920, -268240, -19200, -11360, 54600, 77720},
    {-268240, -260560, 11200, 19040, 54570, 77720},
    {-268240, -260560, -19200, -11360, 54570, 77720},
    {-260480, -243200, 11490, 15390, 52010, 63480},
    {-260480, -243200, -15390, -11490, 52010, 63480},
    {-243360, -237920, 10850, 19870, 55160, 75000},
    {-243200, -238080, -19930, -10790, 55160, 71160},
    {-238080, -232960, -19930, -10790, 55160, 71160},
    {-238080, -232960, 10790, 19930, 55160, 71160},
    {-233120, -227680, 10850, 19870, 55160, 75000},
    {-232960, -227840, -19440, -11440, 55160, 78840},
    {-226080, -220640, -19870, -10850, 55160, 77560},
    {-225920, -220800, 11440, 19440, 55160, 81400},
    {-220880, -213200, -19520, -11680, 55160, 75160},
    {-220880, -213200, 11520, 19360, 55160, 75160},
    {-213120, -208000, -19930, -10790, 55160, 73720},
    {-213120, -208000, 10790, 19930, 55160, 73720},
    {-208000, -202880, -19930, -10790, 55160, 71160},
    {-208000, -202880, 10790, 19930, 55160, 71160},
    {-202880, -197760, -19930, -10790, 55160, 70520},
    {-202880, -197760, 10790, 19930, 55160, 70520},
    {-197920, -192480, -19870, -10850, 55160, 71160},
    {-197920, -192480, 10850, 19870, 55160, 71160},
    {-192800, -187360, -19870, -10850, 55160, 69110},
    {-192800, -187360, 10850, 19870, 55160, 69110},
    {-188630, -178530, -17310, -8490, 55160, 74380},
    {-188630, -178530, 8490, 17310, 55160, 74380},
};

TEST_F(ArxNovenaTaTest, StripBlocksAreSolidUpToTheirTop) {
    for (Box const& b : k_west_blocks) {
        for (double sg : {1.0, -1.0}) {
            double const x = sg * (b.x0 + b.x1) / 2;
            double const y = sg * (b.y0 + b.y1) / 2;
            SCOPED_TRACE(std::to_string(x) + " " + std::to_string(y));
            EXPECT_TRUE(solidM(x, y, (b.z0 + b.z1) / 2));
            EXPECT_FALSE(solidM(x, y, b.z1 + 100));
        }
    }
}

TEST_F(ArxNovenaTaTest, CentralBlockAndTowersAreSolid) {
    for (double sx : {1.0, -1.0}) {
        for (double sy : {1.0, -1.0}) {
            EXPECT_TRUE(solidM(sx * 16320, sy * 16640, 34140)) << "tower " << sx << " " << sy;
        }
    }
    for (double y : {13750.0, -13750.0}) {
        EXPECT_TRUE(solidM(0, y, (5850 + 51080) / 2.0)) << "central side piece " << y;
    }
    EXPECT_TRUE(solidM(0, 0, (5850 + 45341.569) / 2)) << "central middle piece";
}

TEST_F(ArxNovenaTaTest, TowerRoofsTaperUp) {
    for (double sx : {1.0, -1.0}) {
        for (double sy : {1.0, -1.0}) {
            double const xc = sx * 16320;
            double const yc = sy * 16640;
            SCOPED_TRACE(std::to_string(xc) + " " + std::to_string(yc));
            for (double h : {500.0, 3200.0}) {
                double const e = xc + 6030 - 0.81301 * h;
                EXPECT_TRUE(solidM(e - 100, yc, 64860 + h)) << "h " << h;
                EXPECT_FALSE(solidM(e + 100, yc, 64860 + h)) << "h " << h;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, SideArcadesArePiersWithOpenArchesUnderADeck) {
    for (double sg : {1.0, -1.0}) {
        for (double side : {13040.0, -13040.0}) {
            SCOPED_TRACE(std::to_string(sg) + " " + std::to_string(side));
            for (double xk : {-245760.0, -225280.0, -204800.0, -183440.0}) {
                EXPECT_TRUE(solidM(sg * xk, sg * side, 20000)) << "pier " << xk;
            }
            for (double xm : {-235520.0, -215040.0, -194560.0}) {
                for (double z = 29391.569; z <= 45191.569; z += 1000) {
                    EXPECT_FALSE(solidM(sg * xm, sg * side, z)) << "arch " << xm << " z " << z;
                }
                EXPECT_TRUE(solidM(sg * xm, sg * side, 50000)) << "deck " << xm;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, StripIsClearBetweenTheBlocks) {
    for (double y : {17500.0, -17500.0}) {
        EXPECT_FALSE(solidM(-252000, y, 66000)) << y;
    }
    for (double x : {-150000.0, 150000.0}) {
        for (double y : {18000.0, -18000.0}) {
            EXPECT_FALSE(solidM(x, y, 60000)) << x << " " << y;
        }
    }
}

// Scatter: houses, mini bridges, ruins and puddles. Values in the manifest frame, metres.

/// Whether some structure contains the manifest point at (u, v) in the frame centred on (cx, cy)
/// with u along `yaw_deg`, at height z (metres).
bool solidLocal(double cx, double cy, double yaw_deg, double u, double v, double z) {
    double const a = yaw_deg * std::numbers::pi / 180.0;
    double const x = cx + u * std::cos(a) - v * std::sin(a);
    double const y = cy + u * std::sin(a) + v * std::cos(a);
    return ArxNovenaTaTest::solidManifest(x, y, z);
}

/// \brief One house: a box body under a gable roof, in the manifest frame (metres, degrees).
struct House {
    /// Body centre, yaw of its u axis, half extents and z range.
    double bx, by, byaw, hu, hv, zlo, zhi;
    /// Roof centre, yaw of its u axis (the ridge), half extent across the ridge and top; its bottom
    /// is `zhi`.
    double rx, ry, ryaw, rv, rtop;
};

constexpr House k_houses[] = {
    {-345.600, 420.960, -90, 11.856, 11.817, 47.480, 69.240, -345.600, 420.960, -90, 10.656,
     73.030},
    {-225.280, 432.177, -90, 11.856, 11.817, 43.000, 64.760, -225.280, 432.017, 90, 10.656, 68.550},
    {-209.920, 603.040, -90, 11.856, 11.817, 43.640, 59.960, -209.920, 603.200, 180, 11.248,
     63.750},
    {345.600, -420.960, 90, 11.856, 11.817, 47.480, 69.240, 345.600, -420.960, 90, 10.656, 73.030},
    {225.280, -432.177, 90, 11.856, 11.817, 43.000, 64.760, 225.280, -432.017, -90, 10.656, 68.550},
    {209.920, -603.040, 90, 11.856, 11.817, 43.640, 59.960, 209.920, -603.200, 0, 11.248, 63.750},
};

TEST_F(ArxNovenaTaTest, HouseBodiesAreBoxes) {
    for (House const& h : k_houses) {
        SCOPED_TRACE(::testing::Message() << h.bx << " " << h.by);
        EXPECT_TRUE(solidLocal(h.bx, h.by, h.byaw, 0, 0, (h.zlo + h.zhi) / 2));
        double const z = h.zlo + 1;
        for (double sgn : {-1.0, 1.0}) {
            EXPECT_TRUE(solidLocal(h.bx, h.by, h.byaw, sgn * (h.hu - 0.1), 0, z)) << sgn;
            EXPECT_TRUE(solidLocal(h.bx, h.by, h.byaw, 0, sgn * (h.hv - 0.1), z)) << sgn;
            EXPECT_FALSE(solidLocal(h.bx, h.by, h.byaw, sgn * (h.hu + 0.1), 0, z)) << sgn;
            EXPECT_FALSE(solidLocal(h.bx, h.by, h.byaw, 0, sgn * (h.hv + 0.1), z)) << sgn;
        }
    }
}

TEST_F(ArxNovenaTaTest, HouseRoofsAreGablesWithANarrowRidge) {
    for (House const& h : k_houses) {
        SCOPED_TRACE(::testing::Message() << h.rx << " " << h.ry);
        double const bottom = h.zhi;
        double const height = h.rtop - bottom;
        for (double sgn : {-1.0, 1.0}) {
            for (double dz : {0.5, 3.0}) {
                double const v = h.rv - (h.rv - 0.125) * dz / height - 0.1;
                EXPECT_TRUE(solidLocal(h.rx, h.ry, h.ryaw, 0, sgn * v, bottom + dz))
                    << dz << " " << sgn;
                EXPECT_FALSE(solidLocal(h.rx, h.ry, h.ryaw, 0, sgn * (v + 0.2), bottom + dz))
                    << dz << " " << sgn;
            }
            EXPECT_FALSE(solidLocal(h.rx, h.ry, h.ryaw, 0, sgn * (h.rv - 0.5), h.rtop - 0.3))
                << sgn;
        }
        EXPECT_TRUE(solidLocal(h.rx, h.ry, h.ryaw, 0, 0, h.rtop - 0.1));
        EXPECT_FALSE(solidLocal(h.rx, h.ry, h.ryaw, 0, 0, h.rtop + 0.1));
    }
}

/// The + mini bridge's deck centre and axis; the - bridge is its negative, its axis turned by 180
/// degrees.
/// The arch's axis lies under the deck centre.
constexpr double k_bridge_deck[] = {124.89064, 684.40742};
constexpr double k_bridge_yaw = -34.14;
constexpr double k_arch_inner_radius = 24.0;
constexpr double k_arch_centre_z = -6.01;

/// The arch's inner surface height at s along the bridge from its crown.
double archInner(double s) {
    return k_arch_centre_z + std::sqrt(k_arch_inner_radius * k_arch_inner_radius - s * s);
}

TEST_F(ArxNovenaTaTest, MiniBridgeDecksAreFlat) {
    for (double sgn : {1.0, -1.0}) {
        SCOPED_TRACE(sgn);
        double const yaw = k_bridge_yaw + (sgn < 0 ? 180.0 : 0.0);
        double const cx = sgn * k_bridge_deck[0];
        double const cy = sgn * k_bridge_deck[1];
        for (double u : {-31.9, -20.0, 0.0, 20.0, 31.9}) {
            for (double v : {0.0, -4.9, 4.9}) {
                for (double z : {18.1, 19.0, 19.9}) {
                    EXPECT_TRUE(solidLocal(cx, cy, yaw, u, v, z)) << u << " " << v << " z " << z;
                }
                EXPECT_FALSE(solidLocal(cx, cy, yaw, u, v, 20.2)) << u << " " << v;
            }
        }
        EXPECT_FALSE(solidLocal(cx, cy, yaw, 0, 0, 17.8)) << "under the crown";
    }
}

TEST_F(ArxNovenaTaTest, MiniBridgeArchesAreOpenUnderneathWithASolidRing) {
    for (double sgn : {1.0, -1.0}) {
        SCOPED_TRACE(sgn);
        double const yaw = k_bridge_yaw + (sgn < 0 ? 180.0 : 0.0);
        double const cx = sgn * k_bridge_deck[0];
        double const cy = sgn * k_bridge_deck[1];
        for (double s : {-15.0, -6.0, 0.0, 6.0, 15.0}) {
            double const inner = archInner(s);
            for (double z = 12.5; z <= inner - 0.1 + 1e-9; z += 0.5) {
                EXPECT_FALSE(solidLocal(cx, cy, yaw, s, 0, z)) << s << " " << z;
            }
            EXPECT_FALSE(solidLocal(cx, cy, yaw, s, 0, inner - 0.1)) << s;
            EXPECT_TRUE(solidLocal(cx, cy, yaw, s, 0, inner + 1.0)) << s << " ring";
        }
    }
}

TEST_F(ArxNovenaTaTest, MiniBridgeArchEndsRunIntoTheGround) {
    // Outer and inner ring ends: along s from the crown and their height.
    double const ends[][2] = {{20.0, 10.77}, {18.39, 9.42}};
    for (double sgn : {1.0, -1.0}) {
        SCOPED_TRACE(sgn);
        double const a = (k_bridge_yaw + (sgn < 0 ? 180.0 : 0.0)) * std::numbers::pi / 180.0;
        for (auto const& e : ends) {
            for (double side : {-1.0, 1.0}) {
                for (double v : {-4.96, 0.0, 4.96}) {
                    double const s = side * e[0];
                    double const x = sgn * k_bridge_deck[0] + s * std::cos(a) - v * std::sin(a);
                    double const y = sgn * k_bridge_deck[1] + s * std::sin(a) + v * std::cos(a);
                    EXPECT_GE(groundManifest(x, y), (e[1] + 1.0) * 1000.0 * mm)
                        << "s " << s << " v " << v;
                }
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, MiniBridgeRuinWallStandsOnTheBankBesideTheDeck) {
    constexpr double k_wall[] = {108.5677, 708.0946};
    constexpr double k_old[] = {102.675, 699.404, 23.468};
    for (double sgn : {1.0, -1.0}) {
        SCOPED_TRACE(sgn);
        EXPECT_TRUE(solidManifest(sgn * k_wall[0], sgn * k_wall[1], 23.0));
        EXPECT_FALSE(solidManifest(sgn * k_old[0], sgn * k_old[1], k_old[2])) << "old place";
        double const yaw = 59.06 + (sgn < 0 ? 180.0 : 0.0);
        double const a = yaw * std::numbers::pi / 180.0;
        for (double u : {-5.02, -2.51, 0.0, 2.51, 5.02}) {
            for (double v : {-1.134, 0.0, 1.134}) {
                double const x = sgn * k_wall[0] + u * std::cos(a) - v * std::sin(a);
                double const y = sgn * k_wall[1] + u * std::sin(a) + v * std::cos(a);
                EXPECT_GT(groundManifest(x, y), 17850.0 * mm) << u << " " << v;
            }
        }
    }
}

/// Centre (x, y, mid z) of every ruin piece that is not part of a mini bridge, from the scatter
/// probe rows.
constexpr double k_ruin_centres[][3] = {
    {108.568, 708.095, 22.969},   {97.200, -684.760, 74.468},   {117.467, -683.914, 71.163},
    {111.253, -682.178, 71.880},  {40.925, 79.281, 10.777},     {37.442, 77.799, 11.010},
    {37.742, 82.337, 11.400},     {40.079, 84.864, 10.857},     {44.463, 80.566, 11.244},
    {43.629, 83.731, 10.438},     {24.811, 78.323, 17.321},     {24.801, 78.335, 12.747},
    {24.767, 81.079, 21.871},     {27.420, 81.012, 17.321},     {27.460, 80.993, 12.747},
    {21.614, 81.592, 17.321},     {21.602, 81.583, 12.747},     {19.544, 83.591, 21.748},
    {18.767, 84.734, 17.241},     {18.755, 84.725, 12.668},     {46.440, 99.205, 17.001},
    {46.428, 99.196, 12.427},     {43.683, 99.162, 21.551},     {43.751, 101.815, 17.001},
    {43.769, 101.855, 12.427},    {43.170, 96.009, 17.001},     {43.179, 95.997, 12.427},
    {41.171, 93.939, 21.428},     {40.029, 93.162, 16.921},     {40.038, 93.150, 12.348},
    {37.085, 90.134, 14.636},     {37.080, 90.140, 11.788},     {8.814, 94.392, 17.321},
    {8.802, 94.383, 12.747},      {7.384, 96.071, 21.748},      {5.967, 97.534, 17.241},
    {5.955, 97.525, 12.668},      {26.502, 115.466, 17.961},    {26.493, 115.478, 13.387},
    {28.181, 116.896, 22.387},    {29.644, 118.313, 17.881},    {29.635, 118.325, 13.308},
    {19.522, 112.999, 13.890},    {145.400, 236.200, 20.456},   {148.029, 244.703, 19.160},
    {142.922, 242.531, 23.093},   {141.601, 242.545, 19.776},   {148.185, 248.921, 22.961},
    {162.531, 243.718, 21.084},   {161.996, 232.000, 19.160},   {154.430, 232.283, 19.788},
    {-40.925, -79.281, 10.777},   {-37.442, -77.799, 11.010},   {-37.742, -82.337, 11.400},
    {-40.079, -84.864, 10.857},   {-44.463, -80.566, 11.244},   {-43.629, -83.731, 10.438},
    {-24.811, -78.323, 17.321},   {-24.801, -78.335, 12.747},   {-24.767, -81.079, 21.871},
    {-27.420, -81.012, 17.321},   {-27.460, -80.993, 12.747},   {-21.614, -81.592, 17.321},
    {-21.602, -81.583, 12.747},   {-19.544, -83.591, 21.748},   {-18.767, -84.734, 17.241},
    {-18.755, -84.725, 12.668},   {-108.568, -708.095, 22.969}, {-145.400, -236.200, 20.456},
    {-148.029, -244.703, 19.160}, {-142.922, -242.531, 23.093}, {-141.601, -242.545, 19.776},
    {-148.185, -248.921, 22.961}, {-162.531, -243.718, 21.084}, {-161.996, -232.000, 19.160},
    {-154.430, -232.282, 19.788}, {-97.200, 684.760, 74.468},   {-117.467, 683.914, 71.163},
    {-111.253, 682.178, 71.880},  {-491.440, 677.720, 61.667},  {-505.947, 676.874, 57.724},
    {-499.732, 675.138, 58.770},  {-282.480, 474.840, 72.868},  {-300.827, 469.834, 69.883},
    {-46.440, -99.205, 17.001},   {-46.428, -99.196, 12.427},   {-43.683, -99.162, 21.551},
    {-43.751, -101.815, 17.001},  {-43.769, -101.855, 12.427},  {-43.170, -96.009, 17.001},
    {-43.179, -95.997, 12.427},   {-41.171, -93.939, 21.428},   {-40.029, -93.162, 16.921},
    {-40.038, -93.150, 12.348},   {-37.085, -90.133, 14.636},   {-37.080, -90.140, 11.788},
    {169.360, 337.240, 54.388},   {180.783, 322.071, 51.084},   {491.440, -677.720, 61.667},
    {505.947, -676.874, 57.724},  {499.732, -675.138, 58.769},  {-8.814, -94.392, 17.321},
    {-8.802, -94.383, 12.747},    {-7.384, -96.071, 21.748},    {-5.967, -97.534, 17.241},
    {-5.955, -97.525, 12.668},    {-26.502, -115.465, 17.961},  {-26.493, -115.478, 13.387},
    {-28.181, -116.896, 22.387},  {-29.644, -118.313, 17.881},  {-29.635, -118.325, 13.308},
    {-19.522, -112.999, 13.890},  {282.480, -474.840, 72.868},  {300.827, -469.834, 69.883},
    {-169.360, -337.240, 54.388}, {-180.783, -322.071, 51.084},
};

// ISSUE 26-11-25-24 Arx Novena TA ruins lose their arch openings
TEST_F(ArxNovenaTaTest, EveryRuinPieceIsSolidAtItsCentre) {
    for (auto const& r : k_ruin_centres) {
        EXPECT_TRUE(solidLocal(r[0], r[1], 0, 0, 0, r[2])) << r[0] << " " << r[1] << " " << r[2];
    }
}

/// Puddle patch centres more than 15 m from every aqueduct axis and away from the bases, at 0.5 m
/// over the patch top.
constexpr double k_puddle_tops[][3] = {
    {74.609, 240.422, 12.140},    {-118.752, 392.066, 12.140},  {-35.129, 272.126, 12.140},
    {142.555, 113.079, 1.900},    {99.874, 191.195, 12.833},    {115.712, 192.477, 11.582},
    {105.499, 190.459, 11.981},   {113.952, 195.481, 12.879},   {104.924, 171.216, 2.220},
    {125.569, 175.228, 2.220},    {-102.803, 568.468, 12.140},  {94.958, 663.483, 12.140},
    {-159.119, 17.797, 1.900},    {-229.101, 134.889, 1.900},   {-258.346, 137.164, 1.900},
    {-421.001, 164.453, 1.900},   {-423.070, 145.592, 1.900},   {-545.314, 300.409, 1.900},
    {-74.609, -240.422, 12.140},  {118.752, -392.066, 12.140},  {35.129, -272.125, 12.140},
    {-142.554, -113.079, 1.900},  {-99.874, -191.194, 12.839},  {-115.712, -192.476, 11.587},
    {-105.499, -190.459, 11.986}, {-113.952, -195.481, 12.886}, {-104.924, -171.216, 2.220},
    {-125.569, -175.228, 2.220},  {102.803, -568.467, 12.140},  {-94.958, -663.483, 12.140},
    {159.119, -17.797, 1.900},    {229.101, -134.889, 1.900},   {258.346, -137.164, 1.900},
    {421.001, -164.453, 1.900},   {545.314, -300.409, 1.900},   {423.069, -145.592, 1.900},
};

/// One point inside each cluster of voxel rims the puddles left behind (manifest metres).
constexpr double k_puddle_rims[][3] = {
    {-423, 147, 3},  {-545, 294, 3},  {-147, -117, 3}, {-257, 145, 3}, {-96, -675, 13},
    {101, -567, 12}, {-82, -246, 12}, {33, -272, 13},  {-33, 281, 12}, {76, 249, 13},
    {-100, 560, 13}, {92, 672, 13},   {259, -147, 3},  {147, 115, 2},  {559, -309, 3},
    {415, -171, 3},  {427, -143, 2},
};

TEST_F(ArxNovenaTaTest, PuddleVoxelRimsAreGone) {
    for (auto const& p : k_puddle_rims) {
        EXPECT_FALSE(solidManifest(p[0], p[1], p[2])) << p[0] << " " << p[1] << " " << p[2];
    }
}

TEST_F(ArxNovenaTaTest, PuddlePatchesAreGone) {
    for (auto const& p : k_puddle_tops) {
        EXPECT_FALSE(solidLocal(p[0], p[1], 0, 0, 0, p[2])) << p[0] << " " << p[1] << " " << p[2];
    }
}

// --- Side towns: the +x town (manifest x 337..400) and the -x town, its point image. ---

/// The alley ramp surface (manifest metres): 58.0 at y 9 rising 30 m over 48 m to 88.0 at y 57.
double rampSurface(double y) { return 58.0 + (y - 9.0) * 0.625; }

TEST_F(ArxNovenaTaTest, TownCrawlSpaceIsOneSolidBlock) {
    for (double sg : {1.0, -1.0}) {
        for (double x : {342.3, 350.0, 358.5, 366.0, 374.7}) {
            for (double y : {-42.7, -30.0, -19.0, -5.0, 4.7}) {
                SCOPED_TRACE(::testing::Message() << sg << " x " << x << " y " << y);
                double const ground =
                    groundManifest(sg * x, sg * y).numerical_value_in(mm) / 1000.0;
                for (double z = ground + 0.1; z <= 57.9 + 1e-9; z += 0.25) {
                    EXPECT_TRUE(solidManifest(sg * x, sg * y, z)) << "z " << z;
                }
                EXPECT_TRUE(solidManifest(sg * x, sg * y, 57.9));
            }
        }
        for (auto const& [x, y] :
             {std::pair{350.0, -10.0}, std::pair{366.0, -10.0}, std::pair{358.5, 0.0}}) {
            SCOPED_TRACE(::testing::Message() << sg << " x " << x << " y " << y);
            EXPECT_TRUE(solidManifest(sg * x, sg * y, 57.9));
            EXPECT_FALSE(solidManifest(sg * x, sg * y, 58.1));
        }
    }
}

TEST_F(ArxNovenaTaTest, TownAlleyIsOneRampFromThePlazaToTheDeck) {
    for (double sg : {1.0, -1.0}) {
        for (double x : {369.5, 370.5, 371.5}) {
            for (double y : {12.0, 20.0, 33.0, 45.0, 56.0}) {
                SCOPED_TRACE(::testing::Message() << sg << " x " << x << " y " << y);
                double const s = rampSurface(y);
                EXPECT_TRUE(solidManifest(sg * x, sg * y, s - 0.05));
                EXPECT_FALSE(solidManifest(sg * x, sg * y, s + 0.05));
                EXPECT_FALSE(solidManifest(sg * x, sg * y, s + 2.0)) << "headroom";
            }
        }
        for (double y : {12.0, 33.0, 56.0}) {
            SCOPED_TRACE(::testing::Message() << sg << " body y " << y);
            for (double z = 57.1; z <= rampSurface(y) - 0.05 + 1e-9; z += 0.5) {
                EXPECT_TRUE(solidManifest(sg * 370.5, sg * y, z)) << "z " << z;
            }
        }
        SCOPED_TRACE(::testing::Message() << sg << " ends");
        EXPECT_TRUE(solidManifest(sg * 370.5, sg * 8.0, 57.95)) << "plaza";
        EXPECT_FALSE(solidManifest(sg * 370.5, sg * 8.0, 58.05)) << "plaza";
        EXPECT_TRUE(solidManifest(sg * 370.5, sg * 58.0, 87.95)) << "deck";
        EXPECT_FALSE(solidManifest(sg * 370.5, sg * 58.0, 88.05)) << "deck";
    }
}

TEST_F(ArxNovenaTaTest, TownPocketsBesideTheAlleyAreFilled) {
    for (double sg : {1.0, -1.0}) {
        EXPECT_TRUE(solidManifest(sg * 376.75, sg * 13.75, 58.0)) << sg;
        EXPECT_TRUE(solidManifest(sg * 377.0, sg * 39.0, 72.875)) << sg;
    }
}

TEST_F(ArxNovenaTaTest, MinusXTownIsThePointImageOfThePlusXTown) {
    int differences = 0;
    std::string shown;
    for (double x = 340.37; x <= 398.0; x += 2.0) {
        for (double y = -57.63; y <= 88.0; y += 2.0) {
            for (double z = 55.29; z <= 115.0; z += 1.0) {
                bool const east = solidManifest(x, y, z);
                if (east != solidManifest(-x, -y, z)) {
                    if (++differences <= 20) {
                        shown += " (" + std::to_string(x) + ", " + std::to_string(y) + ", " +
                                 std::to_string(z) + (east ? ") +x only" : ") -x only");
                    }
                }
            }
        }
    }
    EXPECT_EQ(differences, 0) << shown;
}

/// Floor of the town alley ramp at manifest y (metres): rises from the plaza edge to the deck.
double alleyRampFloor(double y) { return 58.0 + (y - 9.0) * 0.625; }

TEST_F(ArxNovenaTaTest, TownAlleyRampFillsTheAlleyFromWallToWall) {
    struct Column {
        double x;
        std::vector<double> ys;
    };
    std::vector<Column> const columns = {
        {367.25, {10, 14, 18, 22, 26, 30}},
        {374.5, {10, 12, 14, 18, 20, 22, 24}},
        {374.9, {10, 12, 14, 18, 20, 22, 24}},
    };
    for (double sg : {1.0, -1.0}) {
        for (Column const& c : columns) {
            for (double y : c.ys) {
                SCOPED_TRACE(::testing::Message() << sg << " x " << c.x << " y " << y);
                double const s = alleyRampFloor(y);
                EXPECT_TRUE(solidManifest(sg * c.x, sg * y, s - 0.05)) << "under the ramp";
                EXPECT_FALSE(solidManifest(sg * c.x, sg * y, s + 0.05)) << "on the ramp";
                EXPECT_FALSE(solidManifest(sg * c.x, sg * y, s + 2.0)) << "above the ramp";
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, TownAlleyLintelReachesTheEastWall) {
    for (double sg : {1.0, -1.0}) {
        EXPECT_TRUE(solidManifest(sg * 367.25, sg * 9.5, 68.5)) << sg << " west end";
        EXPECT_TRUE(solidManifest(sg * 374.9, sg * 9.5, 68.5)) << sg << " east end";
    }
}

TEST_F(ArxNovenaTaTest, TownFrontToThePlazaIsOneBlock) {
    for (double sg : {1.0, -1.0}) {
        for (double x : {330.5, 338.0, 349.0, 360.0, 366.5}) {
            for (double y : {5.5, 10.0, 15.5}) {
                for (double z : {57.5, 64.0, 66.0, 70.9}) {
                    EXPECT_TRUE(solidManifest(sg * x, sg * y, z))
                        << sg << " x " << x << " y " << y << " z " << z;
                }
            }
            for (double z : {60.0, 66.0, 70.5}) {
                EXPECT_FALSE(solidManifest(sg * x, sg * 4.9, z))
                    << sg << " x " << x << " in front, z " << z;
            }
        }
    }
}

TEST_F(ArxNovenaTaTest, EachBendHasOneCarvePolygonCoveringItsTrough) {
    for (StructurePrimitive const& b : bendsOf(*map)) {
        SCOPED_TRACE(std::to_string(b.center_x_mm) + " " + std::to_string(b.center_y_mm));
        double const r_in = bendInner(b);
        double const r_out = bendOuter(b);
        std::vector<Region const*> carves;
        for (Region const& reg : map->regions) {
            if (!isVoidZSpanPolygon(reg) || reg.point_count == 0) {
                continue;
            }
            bool belongs = true;
            for (std::uint32_t i = 0; i < reg.point_count && belongs; ++i) {
                RegionPoint const& p = map->region_points[reg.first_point + i];
                double const r = std::hypot(p.x_mm - b.center_x_mm, p.y_mm - b.center_y_mm);
                double const phi = bendPhi(b, p.x_mm, p.y_mm);
                belongs = r <= r_out + 300 && phi >= -1e-6 && phi <= b.bend_rad + 1e-6;
            }
            if (belongs) {
                carves.push_back(&reg);
            }
        }
        ASSERT_EQ(carves.size(), 1u) << "carve polygons on this bend";
        Region const& carve = *carves[0];
        for (std::uint32_t i = 0; i < carve.point_count; ++i) {
            RegionPoint const& p = map->region_points[carve.first_point + i];
            double const r = std::hypot(p.x_mm - b.center_x_mm, p.y_mm - b.center_y_mm);
            EXPECT_GE(r, r_in + 20 - 1) << "vertex " << i;
            EXPECT_LE(r, r_out - 20 + 1) << "vertex " << i;
        }
        for (double phi_deg = 0.5; phi_deg <= 89.5 + 1e-9; phi_deg += 1.0) {
            double const a = b.yaw_rad + phi_deg * k_deg;
            EXPECT_TRUE(insidePolygon(*map, carve, b.center_x_mm + b.bend_radius_mm * std::cos(a),
                                      b.center_y_mm + b.bend_radius_mm * std::sin(a)))
                << "phi " << phi_deg;
        }
    }
}

}  // namespace
}  // namespace unbound
