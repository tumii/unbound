/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// stepProjectile's "Contacts of a free round": a round stops at, bounces off or bursts on the
// first surface on its path, whatever its size and speed; a face touched at the start is slid
// along; a surface the round did not reach changes nothing.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;
using weapon::WeaponType;

constexpr TickPoint k_first_step = tickFromNanos(k_physics_tick_ns);
constexpr double k_tick_s = static_cast<double>(k_physics_tick_ns) * 1e-9;
// Stored positions are whole mm.
constexpr double k_rounding_mm = 1.0;
// Rounding on every axis plus one tick of gravity and drag.
constexpr double k_line_slack_mm = 3.0;

// A 160 m x 160 m map with a flat floor at `floor_mm` and, when `ceiling_mm` is above it, a flat
// ceiling.
GameMap levelMap(double floor_mm, double ceiling_mm = -1.0e9) {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [floor_mm](double, double) { return floor_mm; }));
    if (ceiling_mm > floor_mm) {
        map.layers.push_back(map_fixtures_detail::buildLayer(
            k_n, k_n, k_cell, [ceiling_mm](double, double) { return ceiling_mm; }));
    }
    buildRegionIndex(&map);
    return map;
}

// A floor no round here comes near.
GameMap openMap() { return levelMap(-20'000.0); }

StructurePrimitive box(V centre, V half) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = centre.x;
    s.center_y_mm = centre.y;
    s.center_z_mm = centre.z;
    s.half_x_mm = half.x;
    s.half_y_mm = half.y;
    s.half_z_mm = half.z;
    return s;
}

// A wall facing -x: its face at `face_x`, `thickness` deep, far taller and wider than any shot.
StructurePrimitive wallAt(double face_x, double thickness) {
    return box({face_x + thickness / 2.0, 0.0, 0.0}, {thickness / 2.0, 5000.0, 10'000.0});
}

ProjectileState roundAt(WeaponType w, V at, V velocity_mm_s) {
    ProjectileState p;
    p.spawn.id = 1;
    p.spawn.owner = 99;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = tickFromNanos(0);
    p.live.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(at.x)),
                                             exactLengthFromMm(std::llround(at.y)),
                                             exactLengthFromMm(std::llround(at.z))};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{std::llround(velocity_mm_s.x) * (mm / s),
                                       std::llround(velocity_mm_s.y) * (mm / s),
                                       std::llround(velocity_mm_s.z) * (mm / s)};
    return p;
}

V posOf(ProjectileState const& p) {
    return {static_cast<double>(toMillimeters(p.live.position.x)),
            static_cast<double>(toMillimeters(p.live.position.y)),
            static_cast<double>(toMillimeters(p.live.position.z))};
}

V velOf(ProjectileState const& p) {
    return {static_cast<double>(p.live.velocity.x.numerical_value_in(mm / s)),
            static_cast<double>(p.live.velocity.y.numerical_value_in(mm / s)),
            static_cast<double>(p.live.velocity.z.numerical_value_in(mm / s))};
}

// The radius a round meets solids with: its body's, and 0 for a shockwave part.
double contactRadius(WeaponType w) {
    weapon::ProjectileType const body = weapon::projectile(w);
    if (body == weapon::ProjectileType::k_shockwave) return 0.0;
    return weapon::describe(body).radius.numerical_value_in(mm);
}

std::string nameOf(WeaponType w) { return std::string(weapon::name(w)); }

void expectSameMotion(ProjectileState const& a, ProjectileState const& b) {
    EXPECT_QUANTITY_EQ(a.live.position.x, b.live.position.x);
    EXPECT_QUANTITY_EQ(a.live.position.y, b.live.position.y);
    EXPECT_QUANTITY_EQ(a.live.position.z, b.live.position.z);
    EXPECT_QUANTITY_EQ(a.live.velocity.x, b.live.velocity.x);
    EXPECT_QUANTITY_EQ(a.live.velocity.y, b.live.velocity.y);
    EXPECT_QUANTITY_EQ(a.live.velocity.z, b.live.velocity.z);
}

// The distance of `p` from the straight line the round set out along.
double offLine(V p, ProjectileState const& start) {
    V const d = velOf(start);
    V const rel = p - posOf(start);
    return magnitude(rel - d * (dot(rel, d) / dot(d, d)));
}

// The distance of `p` from an untilted, unyawed box; 0 inside it.
double boxDistance(StructurePrimitive const& b, V p) {
    V const out{std::max(0.0, std::abs(p.x - b.center_x_mm) - b.half_x_mm),
                std::max(0.0, std::abs(p.y - b.center_y_mm) - b.half_y_mm),
                std::max(0.0, std::abs(p.z - b.center_z_mm) - b.half_z_mm)};
    return magnitude(out);
}

constexpr std::array k_bouncers{WeaponType::k_grenade_bouncy_explosive,
                                WeaponType::k_grenade_launcher_s, WeaponType::k_ball_launcher,
                                WeaponType::k_boom_blaster};

}  // namespace

// --- thin solids ---------------------------------------------------------------------------------

TEST(RoundFirstHitTest, NoFastRoundPassesAThinBoxFromAnyStartWithinATick) {
    constexpr int k_offsets = 140;
    constexpr double k_face_x = 60'000.0;
    for (WeaponType const w :
         {WeaponType::k_boom_blaster, WeaponType::k_railgun, WeaponType::k_chaingun_s}) {
        double const speed = launchSpeedMmPerSecond(w);
        double const radius = contactRadius(w);
        // A little short of the tick's travel, so drag never leaves the last start out of reach.
        double const reach = speed * k_tick_s * 0.98;
        for (double const thickness : {100.0, 600.0, 1200.0}) {
            GameMap map = openMap();
            map.structures.push_back(wallAt(k_face_x, thickness));
            for (int i = 0; i <= k_offsets; ++i) {
                double const gap = std::floor(reach * i / k_offsets);
                SCOPED_TRACE(::testing::Message()
                             << nameOf(w) << ", " << thickness << " mm box, " << gap << " mm off");
                ProjectileState const next = stepProjectile(
                    roundAt(w, {k_face_x - radius - gap, 0.0, 3000.0}, {speed, 0.0, 0.0}), map,
                    k_first_step);
                EXPECT_NEAR(posOf(next).x + radius, k_face_x, k_rounding_mm);
                EXPECT_EQ(next.scratch.impact_solid, 0);
                if (weapon::projectile(w) == weapon::ProjectileType::k_shockwave) {
                    EXPECT_LT(next.live.velocity.x, 0 * mm / s);
                    EXPECT_EQ(next.live.shockwave_hits.bounces, 1);
                } else {
                    EXPECT_TRUE(next.live.should_despawn);
                }
            }
        }
    }
}

// --- the first surface answers, the later one does not -------------------------------------------

namespace {

// A steep shot from 200 mm above a floor (below a ceiling) at z = 0 toward a wall ahead: it meets a
// wall 200 mm ahead before that face, and that face before a wall 560 mm ahead.
constexpr double k_near_wall_mm = 200.0;
constexpr double k_late_wall_mm = 560.0;

ProjectileState downShot(WeaponType w) {
    return roundAt(w, {0.0, 0.0, 200.0}, {60'000.0, 0.0, -40'000.0});
}
ProjectileState upShot(WeaponType w) {
    return roundAt(w, {0.0, 0.0, -200.0}, {60'000.0, 0.0, 40'000.0});
}

GameMap withWall(GameMap map, double face_x) {
    map.structures.push_back(wallAt(face_x, 100.0));
    return map;
}

}  // namespace

TEST(RoundFirstHitTest, AWallMetBeforeTheFloorAnswersAsIfThereWereNoFloor) {
    for (WeaponType const w : k_bouncers) {
        SCOPED_TRACE(nameOf(w));
        ProjectileState const with_floor =
            stepProjectile(downShot(w), withWall(levelMap(0.0), k_near_wall_mm), k_first_step);
        ProjectileState const without =
            stepProjectile(downShot(w), withWall(openMap(), k_near_wall_mm), k_first_step);
        expectSameMotion(with_floor, without);
        EXPECT_LT(with_floor.live.velocity.x, 0 * mm / s) << "the wall turned it back";
        EXPECT_LT(with_floor.live.velocity.z, 0 * mm / s) << "it still falls toward the floor";
        EXPECT_EQ(with_floor.scratch.impact_solid, 0);
    }
}

TEST(RoundFirstHitTest, AFloorMetBeforeTheWallAnswersAsIfThereWereNoWall) {
    for (WeaponType const w : k_bouncers) {
        SCOPED_TRACE(nameOf(w));
        ProjectileState const with_wall =
            stepProjectile(downShot(w), withWall(levelMap(0.0), k_late_wall_mm), k_first_step);
        ProjectileState const without = stepProjectile(downShot(w), levelMap(0.0), k_first_step);
        expectSameMotion(with_wall, without);
        EXPECT_GT(with_wall.live.velocity.x, 0 * mm / s) << "the wall was not reached";
        EXPECT_GT(with_wall.live.velocity.z, 0 * mm / s) << "the floor turned it up";
        EXPECT_EQ(with_wall.scratch.impact_solid, -1);
    }
}

TEST(RoundFirstHitTest, AWallMetBeforeTheCeilingAnswersAsIfThereWereNoCeiling) {
    for (WeaponType const w : k_bouncers) {
        SCOPED_TRACE(nameOf(w));
        ProjectileState const with_ceiling = stepProjectile(
            upShot(w), withWall(levelMap(-20'000.0, 0.0), k_near_wall_mm), k_first_step);
        ProjectileState const without =
            stepProjectile(upShot(w), withWall(openMap(), k_near_wall_mm), k_first_step);
        expectSameMotion(with_ceiling, without);
        EXPECT_LT(with_ceiling.live.velocity.x, 0 * mm / s);
        EXPECT_GT(with_ceiling.live.velocity.z, 0 * mm / s) << "it still rises";
        EXPECT_EQ(with_ceiling.scratch.impact_solid, 0);
    }
}

TEST(RoundFirstHitTest, ACeilingMetBeforeTheWallAnswersAsIfThereWereNoWall) {
    GameMap const cave = levelMap(-20'000.0, 0.0);
    for (WeaponType const w : k_bouncers) {
        SCOPED_TRACE(nameOf(w));
        ProjectileState const with_wall =
            stepProjectile(upShot(w), withWall(cave, k_late_wall_mm), k_first_step);
        ProjectileState const without = stepProjectile(upShot(w), cave, k_first_step);
        expectSameMotion(with_wall, without);
        EXPECT_GT(with_wall.live.velocity.x, 0 * mm / s);
        EXPECT_LT(with_wall.live.velocity.z, 0 * mm / s) << "the ceiling turned it down";
        EXPECT_EQ(with_wall.scratch.impact_solid, -1);
    }
}

TEST(RoundFirstHitTest, AFlagThatMeetsAWallBeforeTheGroundDoesNotLandThatTick) {
    WeaponType const w = WeaponType::k_flag_throw;
    ASSERT_TRUE(contactRule(downShot(w), k_first_step).lands);
    ProjectileState const lands = stepProjectile(downShot(w), levelMap(0.0), k_first_step);
    ASSERT_EQ(lands.live.motion, ProjectileMotion::k_stuck) << "setup: the ground is in reach";

    ProjectileState const next =
        stepProjectile(downShot(w), withWall(levelMap(0.0), k_near_wall_mm), k_first_step);
    EXPECT_EQ(next.live.motion, ProjectileMotion::k_free);
    EXPECT_FALSE(next.scratch.stuck_this_tick);
    EXPECT_LT(next.live.velocity.z, 0 * mm / s) << "it keeps falling";
    EXPECT_NEAR(posOf(next).x + contactRadius(w), k_near_wall_mm, k_rounding_mm);
}

// --- faces touched at the start ------------------------------------------------------------------

TEST(RoundFirstHitTest, ARoundOnASlabStillStopsAtTheThinWallAhead) {
    constexpr double k_slab_top = 3000.0;
    constexpr double k_wall_x = 500.0;
    GameMap map = openMap();
    map.structures.push_back(box({0.0, 0.0, k_slab_top - 200.0}, {4000.0, 4000.0, 200.0}));
    map.structures.push_back(wallAt(k_wall_x, 100.0));
    for (WeaponType const w : k_bouncers) {
        double const radius = contactRadius(w);
        // Touching, just above, slightly inside.
        for (double const height : {0.0, 1.0, -1.0}) {
            SCOPED_TRACE(::testing::Message() << nameOf(w) << " " << height << " mm off the slab");
            ProjectileState const next = stepProjectile(
                roundAt(w, {0.0, 0.0, k_slab_top + radius + height}, {100'000.0, 0.0, 0.0}), map,
                k_first_step);
            EXPECT_NEAR(posOf(next).x + radius, k_wall_x, k_rounding_mm);
            EXPECT_LT(next.live.velocity.x, 0 * mm / s);
            EXPECT_GE(posOf(next).z - radius, k_slab_top - k_rounding_mm) << "out of the slab";
            EXPECT_EQ(next.scratch.impact_solid, 1) << "the wall is the kept contact";
        }
    }
}

TEST(RoundFirstHitTest, ANonBouncingRoundStartingInContactBurstsWhereItStarts) {
    constexpr double k_face_x = 1000.0;
    GameMap map = openMap();
    map.structures.push_back(box({-9000.0, 0.0, 3000.0}, {100.0, 100.0, 100.0}));
    map.structures.push_back(wallAt(k_face_x, 100.0));
    for (WeaponType const w :
         {WeaponType::k_disc_launcher_s, WeaponType::k_railgun, WeaponType::k_chaingun_s}) {
        ASSERT_FALSE(contactRule(roundAt(w, {}, {}), k_first_step).bounces) << nameOf(w);
        V const at{k_face_x - contactRadius(w) + 5.0, 0.0, 3000.0};
        for (V const dir : {V{1.0, 0.0, 0.0}, V{0.0, 1.0, 0.0}, V{-1.0, 0.0, 0.0}}) {
            SCOPED_TRACE(::testing::Message() << nameOf(w) << " along " << dir.x << ", " << dir.y);
            ProjectileState const start = roundAt(w, at, dir * launchSpeedMmPerSecond(w));
            ProjectileState const next = stepProjectile(start, map, k_first_step);
            EXPECT_TRUE(next.live.should_despawn);
            EXPECT_EQ(next.scratch.impact_solid, 1);
            EXPECT_QUANTITY_EQ(start.live.position.x, next.live.position.x);
            EXPECT_QUANTITY_EQ(start.live.position.y, next.live.position.y);
            EXPECT_QUANTITY_EQ(start.live.position.z, next.live.position.z);
        }
    }
}

TEST(RoundFirstHitTest, AStickyRoundStartingInContactSticksWhereItStarts) {
    WeaponType const w = WeaponType::k_imploder_s;
    GameMap map = openMap();
    map.structures.push_back(wallAt(1000.0, 100.0));
    ProjectileState const start =
        roundAt(w, {1000.0 - contactRadius(w) + 5.0, 0.0, 3000.0}, {100'000.0, 0.0, 0.0});
    ProjectileState const next = stepProjectile(start, map, k_first_step);
    EXPECT_EQ(next.live.motion, ProjectileMotion::k_stuck);
    EXPECT_EQ(next.scratch.impact_solid, 0);
    EXPECT_QUANTITY_EQ(start.live.position.x, next.live.position.x);
    EXPECT_QUANTITY_EQ(start.live.position.z, next.live.position.z);
}

TEST(RoundFirstHitTest, ABallRollingOnABoxTopKeepsItsHorizontalSpeed) {
    WeaponType const w = WeaponType::k_ball_launcher;
    double const radius = contactRadius(w);
    constexpr double k_speed = 5000.0;
    constexpr int k_ticks = 30;
    // The ball's height is whole mm, so the box top carries the fraction.
    for (double const above : {0.0, 0.3, 0.7, -0.3, -0.7}) {
        SCOPED_TRACE(::testing::Message() << "starting " << above << " mm above the top");
        double const top = 3000.0 - above;
        GameMap map = openMap();
        map.structures.push_back(box({0.0, 0.0, top - 500.0}, {6000.0, 6000.0, 500.0}));
        ProjectileState p = roundAt(w, {0.0, 0.0, 3000.0 + radius}, {k_speed, 0.0, 0.0});
        for (int t = 1; t <= k_ticks; ++t) {
            ProjectileState const next =
                stepProjectile(p, map, tickFromNanos(t * k_physics_tick_ns));
            ASSERT_NEAR(posOf(next).x - posOf(p).x, k_speed * k_tick_s, k_rounding_mm)
                << "tick " << t;
            ASSERT_NEAR(velOf(next).x, k_speed, 0.01 * k_speed) << "tick " << t;
            ASSERT_NEAR(posOf(next).z - radius, top, k_line_slack_mm) << "tick " << t;
            p = next;
        }
    }
}

// Rounds whose surface touches an edge or a corner of a thin box exactly (Pythagorean offsets),
// flying at it: nothing gets into the box or through it.
TEST(RoundFirstHitTest, ARoundTouchingABoxEdgeOrCornerDoesNotGetIntoIt) {
    struct Touch {
        WeaponType weapon;
        // From the touched point to the centre.
        V offset;
        // The touched points' y on the box's -x top edge.
        std::vector<double> edge_y;
    };
    std::vector<Touch> const touches{
        {WeaponType::k_grenade_bouncy_explosive, {-42.0, 0.0, 56.0}, {700.0, 1100.0}},
        {WeaponType::k_ball_launcher, {-90.0, 0.0, 120.0}, {700.0, 1100.0}},
        {WeaponType::k_ball_launcher, {-100.0, -50.0, 100.0}, {0.0}},
        {WeaponType::k_boom_blaster, {0.0, 0.0, 0.0}, {0.0, 700.0}},
    };
    constexpr double k_top = 3000.0;
    constexpr double k_thickness = 100.0;
    StructurePrimitive const thin =
        box({k_thickness / 2.0, 1000.0, 2000.0}, {k_thickness / 2.0, 1000.0, 1000.0});
    StructurePrimitive core = thin;
    core.half_x_mm -= 2.0 * k_rounding_mm;
    core.half_y_mm -= 2.0 * k_rounding_mm;
    core.half_z_mm -= 2.0 * k_rounding_mm;
    GameMap map = openMap();
    map.structures.push_back(thin);
    for (Touch const& t : touches) {
        double const radius = contactRadius(t.weapon);
        ASSERT_NEAR(magnitude(t.offset), radius, 1e-9) << "setup: exactly touching";
        for (double const edge_y : t.edge_y) {
            V const start = V{0.0, edge_y, k_top} + t.offset;
            for (V const dir : {V{0.6, 0.0, -0.8}, V{1.0, 0.0, 0.0}, V{0.0, 0.0, -1.0},
                                V{0.36, 0.48, -0.8}, V{0.8, 0.0, -0.6}}) {
                SCOPED_TRACE(::testing::Message()
                             << nameOf(t.weapon) << " at y " << start.y << " along " << dir.x
                             << ", " << dir.y << ", " << dir.z);
                V const end = posOf(
                    stepProjectile(roundAt(t.weapon, start, dir * 100'000.0), map, k_first_step));
                if (radius > 0.0) {
                    EXPECT_GE(boxDistance(thin, end), radius - 2.0 * k_rounding_mm);
                } else {
                    EXPECT_FALSE(structureContainsPoint(core, end));
                }
                EXPECT_FALSE(end.x > k_thickness && end.z < k_top - 2.0 * k_rounding_mm)
                    << "through the box to (" << end.x << ", " << end.y << ", " << end.z << ")";
            }
        }
    }
}

TEST(RoundFirstHitTest, APartOnAYawedWedgesFootEdgeDoesNotEndInsideIt) {
    // A 45 degree ramp.
    constexpr double k_half = 1000.0;
    double const speed = launchSpeedMmPerSecond(WeaponType::k_boom_blaster);
    V const foot{0.0, 0.0, 3000.0};
    for (double const yaw : {0.0, 0.3, 1.1, 2.5, 4.0}) {
        V const along{std::cos(yaw), std::sin(yaw), 0.0};
        StructurePrimitive wedge;
        wedge.kind = StructureKind::k_wedge;
        wedge.yaw_rad = yaw;
        wedge.half_x_mm = k_half;
        wedge.half_y_mm = k_half;
        wedge.half_z_mm = k_half;
        wedge.center_x_mm = foot.x + along.x * k_half;
        wedge.center_y_mm = foot.y + along.y * k_half;
        wedge.center_z_mm = foot.z + k_half;
        GameMap map = openMap();
        map.structures.push_back(wedge);
        V const slope_out = (V{0.0, 0.0, 1.0} - along) * std::sqrt(0.5);
        for (double const rise : {0.0, 0.1, 0.3, 0.6}) {
            SCOPED_TRACE(::testing::Message() << "yaw " << yaw << " rise " << rise);
            V const dir = (along + V{0.0, 0.0, rise}) * (1.0 / std::sqrt(1.0 + rise * rise));
            ASSERT_TRUE(structureContainsPoint(
                wedge, foot + dir * (speed * k_tick_s * 0.5) + V{0.0, 0.0, 1.0}))
                << "setup: the straight flight runs inside the wedge";
            V const end = posOf(stepProjectile(
                roundAt(WeaponType::k_boom_blaster, foot, dir * speed), map, k_first_step));
            EXPECT_FALSE(structureContainsPoint(wedge, end + slope_out * (3.0 * k_rounding_mm)))
                << "end (" << end.x << ", " << end.y << ", " << end.z << ")";
        }
    }
}

// --- region boundaries ---------------------------------------------------------------------------

namespace {

void addRectangle(GameMap* map, RegionSign sign, V low, V high) {
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = sign;
    r.extent = RegionExtent::k_z_span;
    r.z_min_mm = low.z;
    r.z_max_mm = high.z;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = 4;
    map->region_points.push_back({low.x, low.y});
    map->region_points.push_back({high.x, low.y});
    map->region_points.push_back({high.x, high.y});
    map->region_points.push_back({low.x, high.y});
    map->regions.push_back(r);
}

// A 4 m wide pit, 1 m deep, in a floor at z = 0. Beyond its +y side a second, deeper pit is dug, so
// that side is a boundary without a wall; the -x side has rock.
GameMap openSidedPit() {
    GameMap map = levelMap(0.0);
    addRectangle(&map, RegionSign::k_void, {-2000.0, -2000.0, -1000.0}, {2000.0, 2000.0, 20'000.0});
    addRectangle(&map, RegionSign::k_void, {-3000.0, 1990.0, -2000.0}, {1000.0, 5000.0, 20'000.0});
    buildRegionIndex(&map);
    return map;
}

// From beside the pit's -x rock out over its open +y side.
ProjectileState shotOverTheOpenSide(WeaponType w) {
    return roundAt(w, {-1700.0, 1000.0, -500.0}, {170'000.0, 170'000.0, -10'000.0});
}

}  // namespace

TEST(RoundFirstHitTest, ARegionBoundaryWithoutAWallAtItsHeightIsPassedInAStraightLine) {
    for (WeaponType const w : k_bouncers) {
        SCOPED_TRACE(nameOf(w));
        ProjectileState const start = shotOverTheOpenSide(w);
        ProjectileState const next = stepProjectile(start, openSidedPit(), k_first_step);
        expectSameMotion(next, stepProjectile(start, openMap(), k_first_step));
        EXPECT_GT(posOf(next).y, 2000.0) << "setup: it crossed the boundary";
    }
}

TEST(RoundFirstHitTest, ARealWallBehindABoundaryWithoutOneStopsTheRound) {
    constexpr double k_wall_y = 2300.0;
    GameMap map = openSidedPit();
    addRectangle(&map, RegionSign::k_solid, {-2900.0, k_wall_y, -2000.0}, {900.0, 2400.0, 3000.0});
    buildRegionIndex(&map);
    for (WeaponType const w : k_bouncers) {
        SCOPED_TRACE(nameOf(w));
        ProjectileState const start = shotOverTheOpenSide(w);
        ProjectileState const next = stepProjectile(start, map, k_first_step);
        EXPECT_NEAR(posOf(next).y + contactRadius(w), k_wall_y, k_line_slack_mm);
        EXPECT_LT(next.live.velocity.y, 0 * mm / s);
        EXPECT_LT(offLine(posOf(next), start), k_line_slack_mm);
    }
}

TEST(RoundFirstHitTest, ARoundStoppedByARegionWallIsStillOnItsLine) {
    GameMap const map = halfHeightDivider();
    for (WeaponType const w : k_bouncers) {
        SCOPED_TRACE(nameOf(w));
        ProjectileState const start =
            roundAt(w, {0.0, 1000.0, 1500.0}, {0.0, -100'000.0, -50'000.0});
        ProjectileState const next = stepProjectile(start, map, k_first_step);
        ASSERT_GT(next.live.velocity.y, 0 * mm / s) << "setup: the divider turned it back";
        EXPECT_LT(offLine(posOf(next), start), k_line_slack_mm);
        EXPECT_EQ(next.scratch.impact_solid, -1);
    }
}

// --- on the floor before a region wall
// ------------------------------------------------------------

namespace {

constexpr std::array k_floor_rounds{WeaponType::k_boom_blaster, WeaponType::k_grenade_launcher_s,
                                    WeaponType::k_grenade_bouncy_explosive};
// halfHeightDivider's near side; the thin box stands a little before it.
constexpr double k_divider_y = 200.0;
constexpr double k_guard_y = 300.0;

// A 50 mm thick box standing on the floor, its near face at y = k_guard_y.
StructurePrimitive guardBox(double height) {
    return box({0.0, k_guard_y - 25.0, height / 2.0}, {1000.0, 25.0, height / 2.0});
}

// A round at its launch speed along the floor, its surface `gap` mm off the box's near face.
ProjectileState floorShot(WeaponType w, double gap) {
    double const radius = contactRadius(w);
    return roundAt(w, {0.0, k_guard_y + radius + gap, radius},
                   {0.0, -launchSpeedMmPerSecond(w), 0.0});
}

// Every start from which one tick reaches the box, a few mm apart.
std::vector<double> floorGaps(WeaponType w) {
    double const reach = launchSpeedMmPerSecond(w) * k_tick_s * 0.98;
    std::vector<double> gaps;
    for (double gap = 0.0; gap < reach; gap += 3.0) gaps.push_back(gap);
    return gaps;
}

}  // namespace

TEST(RoundFirstHitTest, ARoundOnTheFloorStopsAtALowBoxStandingBeforeARegionWall) {
    for (double const height : {100.0, 200.0, 600.0}) {
        GameMap map = halfHeightDivider();
        map.structures = {guardBox(height)};
        for (WeaponType const w : k_floor_rounds) {
            int ends_in_divider = 0;
            for (double const gap : floorGaps(w)) {
                SCOPED_TRACE(::testing::Message()
                             << nameOf(w) << ", " << height << " mm high, " << gap << " mm off");
                ProjectileState const start = floorShot(w, gap);
                double const free_y = posOf(start).y + velOf(start).y * k_tick_s;
                if (std::abs(free_y) < k_divider_y) ++ends_in_divider;
                ProjectileState const next = stepProjectile(start, map, k_first_step);
                EXPECT_NEAR(posOf(next).y - contactRadius(w), k_guard_y, 2.0 * k_rounding_mm);
                EXPECT_GT(next.live.velocity.y, 0 * mm / s) << "the box turned it back";
            }
            EXPECT_GT(ends_in_divider, 0) << "setup: " << nameOf(w);
        }
    }
}

TEST(RoundFirstHitTest, ASolidOverheadChangesNothingForARoundOnTheFloorBeforeARegionWall) {
    // 0: no box, the divider itself is met.
    for (double const height : {0.0, 100.0, 200.0}) {
        GameMap open = halfHeightDivider();
        if (height > 0.0) open.structures = {guardBox(height)};
        for (WeaponType const w : k_floor_rounds) {
            double const underside = std::max(height, 2.0 * contactRadius(w)) + 50.0;
            GameMap covered = open;
            covered.structures.push_back(
                box({0.0, 2200.0, underside + 100.0}, {1000.0, 2000.0, 100.0}));
            for (double const gap : floorGaps(w)) {
                SCOPED_TRACE(::testing::Message()
                             << nameOf(w) << ", " << height << " mm high, " << gap << " mm off");
                ProjectileState const start = floorShot(w, gap);
                ProjectileState const under = stepProjectile(start, covered, k_first_step);
                ProjectileState const plain = stepProjectile(start, open, k_first_step);
                expectSameMotion(under, plain);
                EXPECT_EQ(under.scratch.impact_solid, plain.scratch.impact_solid);
            }
        }
    }
}

TEST(RoundFirstHitTest, ARoundRollingOverHillsIsNotChangedByASolidAboveThem) {
    constexpr double k_height = 300.0;
    constexpr double k_length = 3000.0;
    constexpr std::uint32_t k_n = 81;
    GameMap hills;
    map_fixtures_detail::initExtent(&hills, k_n, k_n, 1000.0);
    MapLayer layer = map_fixtures_detail::buildLayer(
        k_n, k_n, 1000.0, [](double x, double) { return k_height * std::sin(x / k_length); });
    for (std::size_t i = 0; i < layer.heights_m.size(); ++i) {
        double const x = (static_cast<double>(i % k_n) - (k_n - 1) / 2.0) * 1000.0;
        double const slope = k_height / k_length * std::cos(x / k_length);
        double const length = std::hypot(slope, 1.0);
        layer.normals_xyz_m[i * 3] = static_cast<float>(-slope / length);
        layer.normals_xyz_m[i * 3 + 2] = static_cast<float>(1.0 / length);
    }
    hills.layers.push_back(layer);
    buildRegionIndex(&hills);
    for (WeaponType const w :
         {WeaponType::k_ball_launcher, WeaponType::k_grenade_bouncy_explosive}) {
        double const radius = contactRadius(w);
        GameMap covered = hills;
        double const underside = k_height + 2.0 * radius + 300.0;
        covered.structures = {box({0.0, 0.0, underside + 100.0}, {30'000.0, 1000.0, 100.0})};
        for (double const speed : {5'000.0, 10'000.0}) {
            SCOPED_TRACE(::testing::Message() << nameOf(w) << " at " << speed << " mm/s");
            // From a trough up over the crest and on.
            double const trough = -std::acos(-1.0) / 2.0 * k_length;
            ProjectileState under = roundAt(w, {trough, 0.0, radius - k_height}, {speed, 0.0, 0.0});
            ProjectileState plain = under;
            for (int t = 0; t < 260; ++t) {
                double const asked = velOf(plain).x * k_tick_s;
                double const from = posOf(plain).x;
                under = stepProjectile(under, covered, k_first_step);
                plain = stepProjectile(plain, hills, k_first_step);
                expectSameMotion(under, plain);
                ASSERT_GE(posOf(plain).x - from, 0.4 * asked - k_rounding_mm) << "tick " << t;
            }
            EXPECT_GT(posOf(plain).x, -trough) << "setup: it got over the crest";
        }
    }
}

// --- impact_solid --------------------------------------------------------------------------------

TEST(RoundFirstHitTest, ImpactSolidNamesTheSolidMetFirstAndIsMinusOneWhenTheMapIsMetFirst) {
    ProjectileState const start = roundAt(WeaponType::k_grenade_bouncy_explosive,
                                          {0.0, 1500.0, 1500.0}, {0.0, -200'000.0, 0.0});
    StructurePrimitive const decoy = box({6000.0, 6000.0, 1000.0}, {100.0, 100.0, 100.0});
    // The divider's near side is at y = 200, its far side at y = -200.
    GameMap solid_first = halfHeightDivider();
    solid_first.structures = {decoy, box({0.0, 700.0, 1500.0}, {500.0, 50.0, 500.0})};
    EXPECT_EQ(stepProjectile(start, solid_first, k_first_step).scratch.impact_solid, 1);

    GameMap map_first = halfHeightDivider();
    map_first.structures = {decoy, box({0.0, -300.0, 1500.0}, {500.0, 50.0, 500.0})};
    ProjectileState const next = stepProjectile(start, map_first, k_first_step);
    ASSERT_GT(next.live.velocity.y, 0 * mm / s) << "setup: the divider turned it back";
    EXPECT_EQ(next.scratch.impact_solid, -1);
}

TEST(RoundFirstHitTest, ImpactSolidIsTheLowestIndexOfSolidsMetAtOnce) {
    GameMap map = openMap();
    map.structures = {box({-9000.0, 0.0, 3000.0}, {100.0, 100.0, 100.0}), wallAt(500.0, 100.0),
                      wallAt(500.0, 100.0)};
    ProjectileState const start =
        roundAt(WeaponType::k_ball_launcher, {0.0, 0.0, 3000.0}, {100'000.0, 0.0, 0.0});
    EXPECT_EQ(stepProjectile(start, map, k_first_step).scratch.impact_solid, 1);
}

TEST(RoundFirstHitTest, ImpactSolidIsTheSolidSlidOnWhenNothingElseIsMet) {
    WeaponType const w = WeaponType::k_ball_launcher;
    GameMap map = openMap();
    map.structures = {box({-9000.0, 0.0, 3000.0}, {100.0, 100.0, 100.0}),
                      box({0.0, 0.0, 2500.0}, {3000.0, 3000.0, 500.0})};
    ProjectileState const rolling =
        roundAt(w, {0.0, 0.0, 3000.0 + contactRadius(w)}, {5000.0, 0.0, -1000.0});
    ProjectileState const next = stepProjectile(rolling, map, k_first_step);
    EXPECT_EQ(next.scratch.impact_solid, 1);
    EXPECT_GT(posOf(next).x, 0.0) << "it slid on";

    ProjectileState const free_flight = roundAt(w, {0.0, 0.0, 4000.0}, {5000.0, 0.0, -1000.0});
    EXPECT_EQ(stepProjectile(free_flight, map, k_first_step).scratch.impact_solid, -1);
}

}  // namespace unbound
