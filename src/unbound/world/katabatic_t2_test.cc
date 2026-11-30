// The hand-edited default `katabatic_t2`, probed through loadMap, structureContainsPoint and
// sampleGround: each main base is a diagonal-cut plate bevelled 45 degrees on a straight skirt
// with a uniform fence, two point-symmetric buildings (lower room, door, ramp and tunnel under the
// flag, drop hole, upper room in a symmetric roof, entry, window, porch); each vehicle pad has one
// ramp, rails with teeth and a back wall; each side tower has a top deck and two half-disc
// balconies; the old basements, porch posts, pad steps and railing stubs are gone.
// Points are given in metres in a team's base frame B (origin the flag stand, z relative to the
// flag), pad frame or tower frame; frame (u, v) maps to manifest `centre + Rz(yaw) (u, v)` and the
// map turns three quarter turns, so world (x, y) = manifest (y, -x). The base relations hold for
// every point and its point image P(x, y) = (-x, -y).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

struct Frame {
    double cx_mm;
    double cy_mm;
    double z_mm;
    double yaw_deg;
};

struct Team {
    char const* name;
    Frame base;
    Frame pad;
    Frame tower;
};

Team const k_teams[] = {
    {"team1",
     {463373.0, -177553.0, 96036.0, -89.9544},
     {391987.0, -246184.0, 78101.3, 30.3667},
     {296976.0, -274011.0, 97879.3, -68.7549}},
    {"team2",
     {-438399.1476877343, 380518.58754203335, 89545.5, -179.909},
     {-465436.0, 534968.0, 77354.0, -115.92},
     {-354498.0, 581022.0, 106448.0, -33.2315}},
};

Vec3<double> toWorld(Frame const& f, double u, double v, double z) {
    double const yaw = f.yaw_deg * std::numbers::pi / 180.0;
    double const mx = f.cx_mm + 1000.0 * (std::cos(yaw) * u - std::sin(yaw) * v);
    double const my = f.cy_mm + 1000.0 * (std::sin(yaw) * u + std::cos(yaw) * v);
    return Vec3<double>{my, -mx, f.z_mm + 1000.0 * z};
}

// The plate outline, counter-clockwise; edge i runs from k_outline[i] to k_outline[i + 1].
struct P2 {
    double x;
    double y;
};
P2 const k_outline[] = {{-21, 48}, {-21, -2}, {-31, -12}, {-31, -40}, {-23, -48},
                        {21, -48}, {21, 2},   {31, 12},   {31, 40},   {23, 48}};
constexpr int k_edges = 10;
bool const k_convex[k_edges] = {true, false, true, true, true, true, false, true, true, true};

P2 vertex(int i) { return k_outline[((i % k_edges) + k_edges) % k_edges]; }

P2 outwardNormal(int e) {
    P2 const a = vertex(e);
    P2 const b = vertex(e + 1);
    double const dx = b.x - a.x;
    double const dy = b.y - a.y;
    double const len = std::hypot(dx, dy);
    return {dy / len, -dx / len};
}

P2 edgePoint(int e, double t) {
    P2 const a = vertex(e);
    P2 const b = vertex(e + 1);
    return {a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)};
}

class KatabaticT2Test : public ::testing::Test {
   protected:
    static void SetUpTestSuite() { map = new GameMap(loadMap("maps/katabatic_t2.ubdmap")); }
    static void TearDownTestSuite() {
        delete map;
        map = nullptr;
    }

    static bool solidAt(Vec3<double> const& p) {
        for (StructurePrimitive const& s : map->structures) {
            if (structureContainsPoint(s, p)) {
                return true;
            }
        }
        return false;
    }

    static bool solid(Frame const& f, double u, double v, double z) {
        return solidAt(toWorld(f, u, v, z));
    }

    static MilliMeterF64 ground(Frame const& f, double u, double v) {
        Vec3<double> const w = toWorld(f, u, v, 0.0);
        return sampleGround(*map, w.x * mm, w.y * mm).height_mm;
    }

    static GameMap const* map;
};

GameMap const* KatabaticT2Test::map = nullptr;

// Expects `want` at B point (x, y, z) and at its image (-x, -y, z), for both teams.
#define EXPECT_BASE(want, x, y, z)                                                           \
    for (Team const& t : k_teams) {                                                          \
        for (double s : {1.0, -1.0}) {                                                       \
            EXPECT_EQ(solid(t.base, s * (x), s * (y), (z)), (want))                          \
                << t.name << (s > 0 ? "" : " image") << " B (" << s * (x) << ", " << s * (y) \
                << ", " << (z) << ")";                                                       \
        }                                                                                    \
    }

#define EXPECT_PAD(want, u, v, z)                                              \
    for (Team const& t : k_teams) {                                            \
        EXPECT_EQ(solid(t.pad, (u), (v), (z)), (want))                         \
            << t.name << " pad (" << (u) << ", " << (v) << ", " << (z) << ")"; \
    }

#define EXPECT_TOWER(want, u, v, z)                                              \
    for (Team const& t : k_teams) {                                              \
        EXPECT_EQ(solid(t.tower, (u), (v), (z)), (want))                         \
            << t.name << " tower (" << (u) << ", " << (v) << ", " << (z) << ")"; \
    }

TEST_F(KatabaticT2Test, PlateTopIsFlatOverTheWholeOutline) {
    for (P2 const p : {P2{0, 10}, P2{0, -10}, P2{25, 30}, P2{18, 45}, P2{-18, 45}, P2{18, -45},
                       P2{-18, -45}, P2{0, 0}}) {
        EXPECT_BASE(true, p.x, p.y, -0.1);
        EXPECT_BASE(false, p.x, p.y, 0.1);
    }
}

TEST_F(KatabaticT2Test, BevelFallsAt45DegreesFromEveryEdge) {
    std::vector<std::pair<int, double>> samples;
    for (int e = 0; e < k_edges; ++e) {
        samples.emplace_back(e, 0.5);
    }
    for (int e : {0, 2, 4, 5, 7, 9}) {
        samples.emplace_back(e, 0.25);
        samples.emplace_back(e, 0.75);
    }
    for (Team const& t : k_teams) {
        SCOPED_TRACE(t.name);
        int taken = 0;
        for (auto [e, f] : samples) {
            P2 const q = edgePoint(e, f);
            P2 const n = outwardNormal(e);
            for (double off : {1.5, 3.0, 4.5}) {
                ASSERT_GT(off, 0.0);
                ASSERT_LT(off, 6.0);
                for (double s : {1.0, -1.0}) {
                    double const x = s * (q.x + off * n.x);
                    double const y = s * (q.y + off * n.y);
                    if (ground(t.base, x, y) > (t.base.z_mm + 1000.0 * (-off + 0.1)) * mm) {
                        continue;  // the hill buries the bevel here
                    }
                    ++taken;
                    EXPECT_TRUE(solid(t.base, x, y, -off - 0.1))
                        << "edge " << e << " at " << f << " offset " << off << " s " << s;
                    EXPECT_FALSE(solid(t.base, x, y, -off + 0.1))
                        << "edge " << e << " at " << f << " offset " << off << " s " << s;
                }
            }
        }
        EXPECT_GE(taken, 20);
    }
}

TEST_F(KatabaticT2Test, SkirtIsAStraightWallUnderTheBevel) {
    std::vector<double> zs;
    for (double z = -13.9; z <= -6.1 + 1e-9; z += 1.0) {
        zs.push_back(z);
    }
    zs.push_back(-6.1);
    for (int e = 0; e < k_edges; ++e) {
        P2 const q = edgePoint(e, 0.5);
        P2 const n = outwardNormal(e);
        for (double z : zs) {
            EXPECT_BASE(true, q.x + 5.9 * n.x, q.y + 5.9 * n.y, z);
        }
    }
}

TEST_F(KatabaticT2Test, ConvexCornersTurnOnAQuarterRound) {
    for (int i = 0; i < k_edges; ++i) {
        if (!k_convex[i]) {
            continue;
        }
        P2 const c = vertex(i);
        P2 const n0 = outwardNormal(i - 1);
        P2 const n1 = outwardNormal(i);
        double const len = std::hypot(n0.x + n1.x, n0.y + n1.y);
        P2 const b{(n0.x + n1.x) / len, (n0.y + n1.y) / len};
        SCOPED_TRACE(i);
        EXPECT_BASE(false, c.x + 6.1 * b.x, c.y + 6.1 * b.y, -5.9);
        EXPECT_BASE(true, c.x + 2.9 * b.x, c.y + 2.9 * b.y, -3.1);
    }
}

TEST_F(KatabaticT2Test, FenceIsHalfAMetreThickAndOneMetreTallOnEveryEdge) {
    for (int e = 0; e < k_edges; ++e) {
        P2 const q = edgePoint(e, 0.5);
        P2 const n = outwardNormal(e);
        SCOPED_TRACE(e);
        EXPECT_BASE(true, q.x - 0.25 * n.x, q.y - 0.25 * n.y, 0.5);
        EXPECT_BASE(false, q.x - 0.75 * n.x, q.y - 0.75 * n.y, 0.5);
        EXPECT_BASE(false, q.x - 0.25 * n.x, q.y - 0.25 * n.y, 1.1);
    }
}

TEST_F(KatabaticT2Test, LowerRoomIsOpenUnderItsSlab) {
    EXPECT_BASE(false, 0.5, 15.0, 1.0);
    EXPECT_BASE(false, -12.0, 10.0, 5.9);
    EXPECT_BASE(false, 13.0, 38.0, 5.9);
    EXPECT_BASE(true, 0.5, 15.0, 6.5);
}

TEST_F(KatabaticT2Test, DoorOpensTheLowerRoomUnderThePorch) {
    EXPECT_BASE(true, 14.0, 15.0, 2.0);
    EXPECT_BASE(false, 14.0, 24.0, 2.0);
    EXPECT_BASE(false, 14.0, 24.0, 3.4);
    EXPECT_BASE(true, 14.0, 24.0, 3.6);
    for (double x = 13.0; x <= 17.0; x += 0.5) {
        EXPECT_BASE(false, x, 24.0, 1.0);
    }
}

TEST_F(KatabaticT2Test, RampFallsFromTheLowerRoomIntoTheTunnel) {
    for (double y : {21.0, 24.0, 27.0}) {
        double const zr = -4.5 + 4.5 * (y - 20.0) / 8.0;
        EXPECT_BASE(true, 0.0, y, zr - 0.1);
        for (double z = zr + 0.1; z <= zr + 2.3 + 1e-9; z += 0.2) {
            EXPECT_BASE(false, 0.0, y, z);
        }
        EXPECT_BASE(false, 0.0, y, zr + 2.3);
    }
}

TEST_F(KatabaticT2Test, TunnelRunsUnderTheFlagWithSupportAbove) {
    for (double y : {-19.0, 0.0, 19.0}) {
        for (double z = -4.4; z <= -1.1 + 1e-9; z += 0.3) {
            EXPECT_BASE(false, 0.0, y, z);
        }
        EXPECT_BASE(false, 0.0, y, -1.1);
        EXPECT_BASE(true, 0.0, y, -0.9);
        EXPECT_BASE(true, 0.0, y, -4.6);
    }
    EXPECT_BASE(true, 2.1, 0.0, -2.5);
    EXPECT_BASE(true, 0.0, 0.0, -0.5);
}

TEST_F(KatabaticT2Test, DropHoleOpensTheSlabNearTheFarWall) {
    EXPECT_BASE(false, 0.5, 34.5, 6.5);
    EXPECT_BASE(true, 0.5, 31.5, 6.5);
}

TEST_F(KatabaticT2Test, UpperRoomIsOpenUnderTheRoof) {
    for (double z = 7.5; z <= 11.9 + 1e-9; z += 0.4) {
        EXPECT_BASE(false, 0.5, 24.0, z);
    }
    EXPECT_BASE(false, 0.5, 24.0, 11.9);
    EXPECT_BASE(true, 0.5, 24.0, 12.1);
}

TEST_F(KatabaticT2Test, EntryCutsThroughTheSlopedRoofFace) {
    EXPECT_BASE(false, -12.0, 24.0, 8.0);
    EXPECT_BASE(false, -9.0, 24.0, 10.4);
    EXPECT_BASE(true, -12.0, 21.5, 8.0);
    EXPECT_BASE(true, -10.0, 24.0, 10.6);  // inside the face, which is at x -10.4 here
}

TEST_F(KatabaticT2Test, RoofFaceOffTheEntrySlopesAt45Degrees) {
    for (double z : {9.0, 13.0, 16.0}) {
        double const x = -14.0 + (z - 7.0);
        EXPECT_BASE(true, x + 0.1, 15.0, z);
        EXPECT_BASE(false, x - 0.1, 15.0, z);
    }
}

TEST_F(KatabaticT2Test, WindowIsAnOpenSlotInTheVerticalWall) {
    for (double y : {20.5, 24.0, 27.5}) {
        for (double z : {8.35, 9.32}) {
            EXPECT_BASE(false, 14.0, y, z);
        }
    }
    EXPECT_BASE(true, 14.0, 24.0, 8.15);
    EXPECT_BASE(true, 14.0, 24.0, 9.52);
    EXPECT_BASE(true, 14.0, 19.5, 9.0);
    EXPECT_BASE(true, 14.0, 28.5, 9.0);
}

TEST_F(KatabaticT2Test, PorchRoofIsAThinDeck) {
    EXPECT_BASE(true, 19.0, 24.0, 7.5);
    EXPECT_BASE(false, 19.0, 24.0, 8.1);
    EXPECT_BASE(false, 19.0, 24.0, 6.9);
}

TEST_F(KatabaticT2Test, PadDeckTopIsFlat) {
    for (P2 const p : {P2{0, 0}, P2{-18, -35}, P2{18, 20}}) {
        EXPECT_PAD(true, p.x, p.y, 1.9);
        EXPECT_PAD(false, p.x, p.y, 2.1);
    }
}

TEST_F(KatabaticT2Test, PadRampIsOnePlaneDownToTheGround) {
    for (double u : {-9.0, 0.0, 9.0}) {
        for (double v : {27.0, 33.0, 39.0}) {
            double const zp = 2.0 - 4.5 * (v - 25.0) / 16.0;
            EXPECT_PAD(true, u, v, zp - 0.1);
            EXPECT_PAD(false, u, v, zp + 0.1);
        }
    }
    for (Team const& t : k_teams) {
        for (double u = -10.0; u <= 10.0; u += 1.0) {
            EXPECT_GT(ground(t.pad, u, 41.0), (t.pad.z_mm - 2500.0) * mm)
                << t.name << " ramp foot u " << u;
        }
    }
}

TEST_F(KatabaticT2Test, PadRailsCarryThreeTeethAndABackWall) {
    for (double s : {1.0, -1.0}) {
        EXPECT_PAD(true, s * 20.0, -20.0, 3.9);
        EXPECT_PAD(false, s * 20.0, -20.0, 4.1);
        EXPECT_PAD(false, s * 20.0, -10.0, 5.1);
        for (double v : {5.88, -2.0, -10.0}) {
            EXPECT_PAD(true, s * 20.0, v, 4.9);
        }
        EXPECT_PAD(false, s * 20.0, -6.0, 4.5);
    }
    EXPECT_PAD(true, 0.0, -40.0, 3.9);
}

TEST_F(KatabaticT2Test, TowerTopDeckCarriesTwoHalfDiscBalconies) {
    EXPECT_TOWER(true, 0.0, 0.0, 52.0);
    for (double s : {1.0, -1.0}) {
        EXPECT_TOWER(true, s * 16.0, -0.25, 53.9);
        EXPECT_TOWER(false, s * 16.0, -0.25, 54.1);
        EXPECT_TOWER(false, s * 17.9, -0.25, 53.0);
        // 7 m off the deck side and 8.25 m off the disc centre's v: outside both.
        for (double v : {-0.25 + 8.25, -0.25 - 8.25}) {
            EXPECT_TOWER(false, s * 14.0, v, 53.0);
        }
    }
}

TEST_F(KatabaticT2Test, BalconiesAreClearAboveAndTheRoomWallStandsAtTheDeckEdge) {
    for (double s : {1.0, -1.0}) {
        for (double z : {54.5, 55.0, 56.0}) {
            EXPECT_TOWER(false, s * 8.5, 0.0, z);
            for (double v : {5.0, -5.0}) {
                EXPECT_TOWER(false, s * 9.5, v, z);
            }
            // The room wall beside the balcony opening stands inside u = +-7 and ends there.
            for (double v : {8.0, -8.0}) {
                EXPECT_TOWER(true, s * 6.5, v, z);
                EXPECT_TOWER(false, s * 7.5, v, z);
            }
        }
    }
}

TEST_F(KatabaticT2Test, OldBasementPorchPostPadStepsAndRailingStubAreGone) {
    for (P2 const local : {P2{-24.0, 0.0}, P2{4.0, -53.0}}) {
        double const x = local.x - 3.016;
        double const y = local.y + 24.168;
        for (Team const& t : k_teams) {
            EXPECT_FALSE(solid(t.base, x, y, -13.25 - 3.0)) << t.name << " basement " << x;
        }
    }
    for (Team const& t : k_teams) {
        EXPECT_FALSE(solid(t.base, 21.5, 32.2, 1.5)) << t.name << " porch post";
    }
    EXPECT_PAD(false, 0.0, 37.4, -0.5);
    EXPECT_TOWER(false, -13.75, 3.0, 54.5);
}

TEST_F(KatabaticT2Test, ClassicBoxesOnTheBaseFenceEdgeAndTheYawedStubAreGone) {
    for (P2 const p : {P2{0.48, -47.33}, P2{-16.02, -46.83}, P2{3.98, -46.83}, P2{15.98, -46.83},
                       P2{-24.69, -42.51}}) {
        for (Team const& t : k_teams) {
            EXPECT_FALSE(solid(t.base, p.x, p.y, 0.5))
                << t.name << " B (" << p.x << ", " << p.y << ")";
        }
    }
}

TEST_F(KatabaticT2Test, ClassicBoxesAboveThePadBackWallAreGone) {
    for (double s : {1.0, -1.0}) {
        EXPECT_PAD(false, s * 8.0, -40.25, 6.25);
    }
    EXPECT_PAD(false, 6.0, -40.0, 4.5);
}

TEST_F(KatabaticT2Test, ClassicTerrainHolesAreGone) {
    GameMap const classic = loadMap("maps/t2_katabatic.ubdmap");
    ASSERT_FALSE(classic.regions.empty());
    auto same = [&](Region const& a, Region const& b) {
        if (a.shape != b.shape || a.sign != b.sign || a.extent != b.extent ||
            a.z_min_mm != b.z_min_mm || a.z_max_mm != b.z_max_mm ||
            a.point_count != b.point_count) {
            return false;
        }
        for (std::uint32_t i = 0; i < a.point_count; ++i) {
            RegionPoint const& pa = map->region_points[a.first_point + i];
            RegionPoint const& pb = classic.region_points[b.first_point + i];
            if (std::abs(pa.x_mm - pb.x_mm) > 1.0 || std::abs(pa.y_mm - pb.y_mm) > 1.0) {
                return false;
            }
        }
        return true;
    };
    for (std::size_t c = 0; c < classic.regions.size(); ++c) {
        for (Region const& r : map->regions) {
            EXPECT_FALSE(same(r, classic.regions[c])) << "classic region " << c << " kept";
        }
    }
}

TEST_F(KatabaticT2Test, FlagStandsAreTheClassics) {
    GameMap const classic = loadMap("maps/t2_katabatic.ubdmap");
    std::vector<MapObjective> const mine = flagStandObjectives(*map);
    std::vector<MapObjective> const theirs = flagStandObjectives(classic);
    ASSERT_EQ(mine.size(), 2u);
    ASSERT_EQ(theirs.size(), mine.size());
    for (MapObjective const& c : theirs) {
        bool found = false;
        for (MapObjective const& m : mine) {
            if (m.team_id == c.team_id) {
                found = true;
                EXPECT_NEAR(m.x_mm, c.x_mm, 1.0) << int{c.team_id};
                EXPECT_NEAR(m.y_mm, c.y_mm, 1.0) << int{c.team_id};
            }
        }
        EXPECT_TRUE(found) << int{c.team_id};
    }
}

}  // namespace
}  // namespace unbound
