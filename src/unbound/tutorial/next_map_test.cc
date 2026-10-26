// The baked maps/tutorial_next.fpsmap against the layout's relations: the extruded 2D strip and
// its profile bands, the trench, the volcano's terrace, cliff and crater, the bowl, the C-D band,
// the building sites, the East building's rooms and doorways, pillars A-D with their stoppers,
// the leg B gap, the course and spawn zones; then the per-suit physics: the volcano and the
// trench cannot be climbed, the light suit's jet-held jump-jet misses B and a disc jump
// reaches it.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "tools/course_dims/maneuvers.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"

namespace unbound {
namespace {

constexpr double k_crater_x = -254.0;
constexpr double k_crater_y = 224.0;
constexpr double k_terrace_z = 50.0;
constexpr double k_rim_z = 130.0;
constexpr double k_lowland_z = 1.0;
constexpr double k_x_b = 40.0;
constexpr double k_leg_b_gap = 103.0;
constexpr double k_r_a = 5.0;
constexpr double k_r_cap = 10.0;
constexpr double k_x_a = k_x_b + k_r_cap + k_leg_b_gap + k_r_a;
constexpr double k_y_n = 70.0;
constexpr double k_top_z = 36.0;
constexpr double k_hill_z = 26.0;
constexpr double k_floor_z = 7.0;
constexpr double k_quantum = 0.002;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

/// \brief The baked generated tutorial map, loaded once.
GameMap const& nextMap() {
    static GameMap const k_map = loadMap("maps/tutorial_next.fpsmap");
    return k_map;
}

/// \brief The baked old tutorial map, loaded once.
GameMap const& oldMap() {
    static GameMap const k_map = loadMap("maps/tutorial.fpsmap");
    return k_map;
}

/// \brief Whether (x, y, z) in metres is inside the column's solid intervals or any
///   structure of `map`.
bool solidAt(GameMap const& map, double x_m, double y_m, double z_m) {
    if (pointInSolidColumn(map, x_m * 1000.0 * mm, y_m * 1000.0 * mm, z_m * 1000.0 * mm)) {
        return true;
    }
    Vec3<double> const p{x_m * 1000.0, y_m * 1000.0, z_m * 1000.0};
    return std::any_of(map.structures.begin(), map.structures.end(),
                       [&](StructurePrimitive const& s) { return structureContainsPoint(s, p); });
}

/// \brief solidAt on the generated map.
bool solidAt(double x_m, double y_m, double z_m) { return solidAt(nextMap(), x_m, y_m, z_m); }

/// \brief The highest solid surface at (x, y) at or below `from_z_m`, metres, to 1 mm.
/// \pre Some z at or below `from_z_m` is solid.
double surfaceBelow(GameMap const& map, double x_m, double y_m, double from_z_m) {
    double z = from_z_m;
    while (!solidAt(map, x_m, y_m, z)) z -= 0.25;
    double lo = z;
    double hi = z + 0.25;
    while (hi - lo > 0.001) {
        double const mid = (lo + hi) / 2.0;
        (solidAt(map, x_m, y_m, mid) ? lo : hi) = mid;
    }
    return lo;
}

/// \brief surfaceBelow on the generated map.
double surface(double x_m, double y_m, double from_z_m = 200.0) {
    return surfaceBelow(nextMap(), x_m, y_m, from_z_m);
}

/// \brief Layer 0's terrain height at (x, y) of `map`, metres (regions and structures
///   ignored).
double layer0(GameMap const& map, double x_m, double y_m) {
    return layerSurfaceAt(map, 0, x_m * 1000.0 * mm, y_m * 1000.0 * mm)
               .height_mm.numerical_value_in(mm) /
           1000.0;
}

// -- Strip -----------------------------------------------------------------------------------

TEST(TutorialNextMapTest, StripIsExtrudedAcrossItsCore) {
    for (double x = -260.0; x <= 16.0; x += 2.0) {
        double const mid = surface(x, 0.0);
        EXPECT_NEAR(surface(x, 6.0), mid, 0.001) << "x=" << x;
        EXPECT_NEAR(surface(x, -6.0), mid, 0.001) << "x=" << x;
    }
}

TEST(TutorialNextMapTest, StripEqualsTheOldCourseRowWithinOneQuantum) {
    for (double x = -270.0; x <= 18.0; x += 2.0) {
        EXPECT_NEAR(layer0(nextMap(), x, 0.0), layer0(oldMap(), x, 0.0), k_quantum) << "x=" << x;
    }
}

TEST(TutorialNextMapTest, ProfileKnotsSampleWithinTheirBands) {
    struct Knot {
        double x;
        double z;
        double tol;
    };
    std::vector<Knot> const knots = {
        {-164.0, 20.0, 3.1}, {-150.0, 20.0, 3.1}, {-120.0, 12.0, 3.1},
        {-90.0, 12.0, 3.1},  {-70.0, 18.0, 3.1},  {-26.0, 18.0, 0.6},
        {6.0, -2.0, 0.6},    {16.0, 3.0, 0.6},    {24.0, -49.0, 0.6},
    };
    for (Knot const& k : knots) {
        EXPECT_NEAR(layer0(nextMap(), k.x, 0.0), k.z, k.tol) << "x=" << k.x;
    }
    EXPECT_GT(layer0(nextMap(), 16.0, 0.0) - surface(40.0, 0.0), 50.0);
    for (double x = 16.0; x < 24.0; x += 2.0) {
        EXPECT_GT(surface(x, 0.0, 10.0), surface(x + 2.0, 0.0, 10.0)) << "x=" << x;
    }
}

// -- Trench ----------------------------------------------------------------------------------

TEST(TutorialNextMapTest, TrenchFloorIsTheOldValleyFloor) {
    for (double x = 26.0; x <= 56.0; x += 2.0) {
        EXPECT_NEAR(surface(x, 0.0, 6.0), -49.0, 0.6) << "x=" << x;
    }
    EXPECT_GE(surface(40.0, 5.0), -1.0);
    EXPECT_GE(surface(40.0, -5.0), -1.0);
}

// -- Volcano ---------------------------------------------------------------------------------

std::array<double, 3> const k_terrace_angles = {-0.25 * std::numbers::pi, -0.1 * std::numbers::pi,
                                                -0.4 * std::numbers::pi};

TEST(TutorialNextMapTest, VolcanoTerraceCliffAndCrater) {
    for (double a : k_terrace_angles) {
        double const x = k_crater_x + 45.0 * std::cos(a);
        double const y = k_crater_y + 45.0 * std::sin(a);
        EXPECT_NEAR(surface(x, y, k_terrace_z + 10.0), k_terrace_z, 1.0) << "a=" << a;
        double const cx = k_crater_x + 30.0 * std::cos(a);
        double const cy = k_crater_y + 30.0 * std::sin(a);
        for (double z = k_terrace_z; z <= k_rim_z; z += 5.0) {
            EXPECT_TRUE(solidAt(cx, cy, z)) << "a=" << a << " z=" << z;
        }
        double const px = k_crater_x + 10.0 * std::cos(a);
        double const py = k_crater_y + 10.0 * std::sin(a);
        for (double z = k_terrace_z + 0.5; z <= k_rim_z; z += 5.0) {
            EXPECT_FALSE(solidAt(px, py, z)) << "a=" << a << " z=" << z;
        }
    }
}

// -- Bowl, band, sites -----------------------------------------------------------------------

TEST(TutorialNextMapTest, BowlRisesFromTheValleyToTheHills) {
    for (double sign : {1.0, -1.0}) {
        double previous = layer0(nextMap(), k_x_b, sign * 6.0);
        for (double ay = 8.0; ay <= 60.0; ay += 2.0) {
            double const z = layer0(nextMap(), k_x_b, sign * ay);
            EXPECT_GE(z, previous) << "y=" << sign * ay;
            EXPECT_LE(std::abs(z - previous), 2.0) << "y=" << sign * ay;
            previous = z;
        }
        EXPECT_NEAR(layer0(nextMap(), k_x_b, sign * 60.0), k_hill_z, 1.0);
        for (double ay = 4.0; ay <= 6.0; ay += 2.0) {
            EXPECT_NEAR(layer0(nextMap(), k_x_b, sign * ay), 0.0, 1.0) << "y=" << sign * ay;
        }
    }
}

TEST(TutorialNextMapTest, CdBandIsNearlyFlat) {
    for (double x = 60.0; x <= 138.0; x += 2.0) {
        EXPECT_NEAR(surface(x, -k_y_n), k_lowland_z, 0.6) << "x=" << x;
    }
}

TEST(TutorialNextMapTest, BuildingSitesAreFlatLowland) {
    for (double x = -260.0; x <= -6.0; x += 8.0) {
        for (double y = -230.0; y <= -20.0; y += 8.0) {
            EXPECT_NEAR(layer0(nextMap(), x, y), k_lowland_z, k_quantum) << x << "," << y;
        }
    }
    for (double x = 60.0; x <= 166.0; x += 2.0) {
        for (double y = -24.0; y <= 24.0; y += 8.0) {
            EXPECT_NEAR(layer0(nextMap(), x, y), k_lowland_z, k_quantum) << x << "," << y;
        }
    }
}

// -- East building ---------------------------------------------------------------------------

struct Room {
    double probe_x;
};
std::array<Room, 4> const k_rooms = {Room{77.0}, Room{90.0}, Room{102.0}, Room{132.0}};
std::array<double, 4> const k_cross_walls = {70.5, 83.5, 96.5, 117.5};

TEST(TutorialNextMapTest, SlabRoomsAndDoorways) {
    for (double x : {59.0, 64.0, 69.0, 148.0, 155.0, 159.0}) {
        EXPECT_NEAR(surface(x, 0.0, 20.0), k_floor_z, 0.001) << "x=" << x;
    }
    for (Room const& r : k_rooms) {
        EXPECT_FALSE(solidAt(r.probe_x, 0.0, k_floor_z + 1.0)) << r.probe_x;
        EXPECT_NEAR(surface(r.probe_x, 0.0, k_floor_z + 1.0), k_floor_z, 0.001) << r.probe_x;
    }
    for (std::size_t i = 0; i < k_cross_walls.size(); ++i) {
        double const w = k_cross_walls[i];
        EXPECT_FALSE(solidAt(w, 0.0, 9.0)) << "wall " << w;
        EXPECT_TRUE(solidAt(w, 5.0, 9.0)) << "wall " << w;
        EXPECT_TRUE(solidAt(w, -5.0, 9.0)) << "wall " << w;
    }
    EXPECT_FALSE(solidAt(132.0, 14.5, 9.0));
    EXPECT_TRUE(solidAt(126.0, 14.5, 9.0));
    EXPECT_TRUE(solidAt(146.5, 0.0, 9.0));
    EXPECT_NEAR(surface(100.0, 0.0), k_top_z, 0.001);
    EXPECT_NEAR(surface(132.0, 0.0), k_top_z, 0.001);
}

// -- Pillars ---------------------------------------------------------------------------------

struct Pillar {
    char const* zone;
    double x, y, top_r;
    double from_deg, to_deg;
};
std::array<Pillar, 4> const k_pillars = {
    Pillar{"pillar_a", k_x_a, k_y_n, k_r_a, 90.0, 0.0},
    Pillar{"pillar_b", k_x_b, k_y_n, k_r_cap, 180.0, 90.0},
    Pillar{"pillar_c", k_x_b, -k_y_n, k_r_cap, 270.0, 180.0},
    Pillar{"pillar_d", k_x_a, -k_y_n, k_r_a, 0.0, -90.0},
};

TEST(TutorialNextMapTest, PillarTopsCapsAndStoppers) {
    for (Pillar const& p : k_pillars) {
        EXPECT_NEAR(surface(p.x, p.y), k_top_z, 0.001) << p.zone;
        double const mid = (p.from_deg + p.to_deg) / 2.0 * std::numbers::pi / 180.0;
        double const open = mid + std::numbers::pi;
        double const inner = p.top_r - 1.0;
        EXPECT_NEAR(surface(p.x + inner * std::cos(open), p.y + inner * std::sin(open)), k_top_z,
                    0.001)
            << p.zone;
        double const rim = p.top_r - 0.25;
        EXPECT_TRUE(solidAt(p.x + rim * std::cos(mid), p.y + rim * std::sin(mid), k_top_z + 1.0))
            << p.zone;
        EXPECT_FALSE(solidAt(p.x + rim * std::cos(open), p.y + rim * std::sin(open), k_top_z + 1.0))
            << p.zone;
        double const outside = p.top_r + 0.5;
        EXPECT_FALSE(
            solidAt(p.x + outside * std::cos(open), p.y + outside * std::sin(open), k_top_z - 0.5))
            << p.zone;
    }
    EXPECT_TRUE(solidAt(k_x_b + k_r_cap - 0.5, k_y_n, k_top_z - 0.5));
    EXPECT_TRUE(solidAt(k_x_b + k_r_cap - 0.5, -k_y_n, k_top_z - 0.5));
}

TEST(TutorialNextMapTest, LegBGapIsTheDesignedGap) {
    double b_east = k_x_b;
    while (solidAt(b_east + 0.01, k_y_n, k_top_z - 0.5)) b_east += 0.01;
    double a_west = k_x_a;
    while (solidAt(a_west - 0.01, k_y_n, k_top_z - 0.5)) a_west -= 0.01;
    EXPECT_NEAR(a_west - b_east, k_leg_b_gap, 0.1);
}

// -- Zones -----------------------------------------------------------------------------------

TEST(TutorialNextMapTest, CourseZonesExistOnceWithASpan) {
    std::vector<std::string> const names = {
        "start",         "move_left", "move_right", "step",     "bowl_exit",       "building",
        "gap",           "valley",    "entry_1",    "entry_2",  "entry_3",         "entry_4",
        "room_1",        "room_2",    "room_3",     "room_4",   "grenade_targets", "boss",
        "balcony_north", "roof",      "roof_edge",  "pillar_a", "pillar_b",        "pillar_c",
        "pillar_d"};
    for (std::string const& name : names) {
        auto const count = std::count_if(nextMap().zones.begin(), nextMap().zones.end(),
                                         [&](MapZone const& z) { return z.name == name; });
        ASSERT_EQ(count, 1) << name;
        MapZone const& zone = *std::find_if(nextMap().zones.begin(), nextMap().zones.end(),
                                            [&](MapZone const& z) { return z.name == name; });
        EXPECT_EQ(zone.kind, MapZoneKind::k_course) << name;
        EXPECT_TRUE(zone.z_span.has_value()) << name;
        if (name.starts_with("entry_")) {
            RegionAabbMm const box = planShapeAabbMm(zone.footprint, nextMap().region_points);
            EXPECT_GE(box.max_x_mm - box.min_x_mm, 2000.0) << name;
        }
    }
}

TEST(TutorialNextMapTest, SpawnZoneSpansContainTheirSurface) {
    ASSERT_FALSE(nextMap().spawn_zones.empty());
    for (SpawnZone const& s : nextMap().spawn_zones) {
        ASSERT_TRUE(s.z_span.has_value());
        RegionPoint const a = planShapeAnchorMm(s.footprint, nextMap().region_points);
        double const z =
            spawnSurfaceHeight(nextMap(), a.x_mm * mm, a.y_mm * mm).numerical_value_in(mm);
        EXPECT_GE(z, s.z_span->min_mm) << a.x_mm << "," << a.y_mm;
        EXPECT_LE(z, s.z_span->max_mm) << a.x_mm << "," << a.y_mm;
    }
}

// -- Physics ---------------------------------------------------------------------------------

/// \brief Metres to whole millimetres, rounded.
std::int64_t toMm(double m) { return std::llround(m * 1000.0); }

/// \brief The highest feet z among `samples`, metres. \pre `samples` is not empty.
double highestZ(std::vector<course_dims::Sample> const& samples) {
    std::int64_t top = samples.front().z_mm;
    for (course_dims::Sample const& s : samples) top = std::max(top, s.z_mm);
    return static_cast<double>(top) / 1000.0;
}

TEST(TutorialNextMapPhysicsTest, NoSuitClimbsTheVolcanoFromTheTerrace) {
    double const a = k_terrace_angles[0];
    for (suit::SuitType suit : k_suits) {
        std::vector<course_dims::FlightPlan> plans;
        course_dims::FlightPlan climb;
        climb.forward = false;
        plans.push_back(climb);
        for (std::int32_t jump : {0, 4, 8}) {
            course_dims::FlightPlan disc;
            disc.disc = true;
            disc.jump_tick = jump;
            plans.push_back(disc);
        }
        for (course_dims::FlightPlan const& plan : plans) {
            course_dims::Maneuver m;
            m.suit = suit;
            m.feet_x_mm = toMm(k_crater_x + 45.0 * std::cos(a));
            m.feet_y_mm = toMm(k_crater_y + 45.0 * std::sin(a));
            m.feet_z_mm = toMm(k_terrace_z + 0.5);
            m.yaw = yawToQuantum(a + std::numbers::pi);
            m.plan = plan;
            m.max_ticks = 1200;
            EXPECT_LT(highestZ(course_dims::runManeuver(nextMap(), m)), k_rim_z - 5.0)
                << static_cast<int>(suit) << " disc=" << plan.disc << " jump=" << plan.jump_tick;
        }
    }
}

TEST(TutorialNextMapPhysicsTest, NoSuitClimbsOutOfTheTrench) {
    for (suit::SuitType suit : k_suits) {
        course_dims::Maneuver m;
        m.suit = suit;
        m.feet_x_mm = toMm(52.0);
        m.feet_y_mm = 0;
        m.feet_z_mm = toMm(-48.5);
        m.plan.forward = false;
        m.max_ticks = 1200;
        EXPECT_LT(highestZ(course_dims::runManeuver(nextMap(), m)), k_lowland_z)
            << static_cast<int>(suit);
    }
}

/// \brief Whether any sample after the settled one is grounded on B's cap (within R_CAP of
///   its centre, at most 1 m below TOP_Z).
bool landsOnB(std::vector<course_dims::Sample> const& samples) {
    return std::any_of(samples.begin() + 1, samples.end(), [](course_dims::Sample const& s) {
        double const x = static_cast<double>(s.x_mm) / 1000.0;
        double const y = static_cast<double>(s.y_mm) / 1000.0;
        return s.grounded && std::hypot(x - k_x_b, y - k_y_n) <= k_r_cap &&
               static_cast<double>(s.z_mm) / 1000.0 >= k_top_z - 1.0;
    });
}

/// \brief A light-suit manoeuvre from 2 m inside A's west edge, heading -x, flying `plan`.
course_dims::Maneuver fromA(course_dims::FlightPlan const& plan) {
    course_dims::Maneuver m;
    m.suit = suit::SuitType::k_light;
    m.feet_x_mm = toMm(k_x_a - k_r_a + 2.0);
    m.feet_y_mm = toMm(k_y_n);
    m.feet_z_mm = toMm(k_top_z + 0.5);
    m.yaw = yawToQuantum(std::numbers::pi);
    m.plan = plan;
    m.max_ticks = 900;
    return m;
}

// ISSUE 26-10-26-15 Decide: how leg B becomes a disc-only crossing
TEST(TutorialNextMapPhysicsTest, LightJetHeldJumpJetNeverLandsOnB) {
    course_dims::FlightPlan plan;
    EXPECT_FALSE(landsOnB(course_dims::runManeuver(nextMap(), fromA(plan))));
}

TEST(TutorialNextMapPhysicsTest, LightDiscJumpReachesB) {
    bool landed = false;
    for (std::int32_t jump : {0, 2, 4}) {
        for (std::int64_t behind : {500, 1000}) {
            for (std::int32_t jet : {100, 150, 200, 250, 300, -1}) {
                course_dims::FlightPlan plan;
                plan.disc = true;
                plan.jump_tick = jump;
                plan.aim_behind_mm = behind;
                plan.jet_ticks = jet;
                if (landsOnB(course_dims::runManeuver(nextMap(), fromA(plan)))) {
                    landed = true;
                    break;
                }
            }
            if (landed) break;
        }
        if (landed) break;
    }
    EXPECT_TRUE(landed);
}

}  // namespace
}  // namespace unbound
