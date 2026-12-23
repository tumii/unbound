/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// stepProjectile's stages 1, 3 and 9 for bouncing rounds: rolling and flying over joints between
// flush solids, along grooves, into corners and gaps too small to fit. Where a joint must not be
// felt, the same shot over one unbroken solid is the reference.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;
using weapon::WeaponType;

// Every tick is stepped at the same young age, so a fused grenade stays inside its bounce window.
constexpr TickPoint k_now = tickFromNanos(k_physics_tick_ns);
constexpr double k_tick_s = static_cast<double>(k_physics_tick_ns) * 1e-9;
constexpr double k_rounding_mm = 1.0;
constexpr int k_offsets = 40;
constexpr std::array k_rollers{WeaponType::k_ball_launcher, WeaponType::k_grenade_bouncy_explosive};
constexpr std::array k_roll_speeds{5'000.0, 20'000.0, 40'000.0};
// The contract's bounds for a round crossing a joint.
constexpr double k_max_off_mm_s = 300.0;
constexpr double k_least_kept = 0.4;

double gravity() { return k_gravity.numerical_value_in(mm / (s * s)); }

// The speed of a fall through the 1 mm a whole-mm position can sit off its surface: what rounding
// alone may add to a round's speed off a face.
double roundingHopSpeed() { return std::sqrt(2.0 * gravity() * k_rounding_mm); }

GameMap floorAt(double floor_mm) {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [floor_mm](double, double) { return floor_mm; }));
    buildRegionIndex(&map);
    return map;
}

// `solids` over a floor no round here comes near.
GameMap mapOf(std::vector<StructurePrimitive> const& solids) {
    GameMap map = floorAt(-20'000.0);
    map.structures = solids;
    return map;
}

StructurePrimitive box(V centre, V half, double pitch = 0.0, double roll = 0.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = centre.x;
    s.center_y_mm = centre.y;
    s.center_z_mm = centre.z;
    s.half_x_mm = half.x;
    s.half_y_mm = half.y;
    s.half_z_mm = half.z;
    s.pitch_rad = pitch;
    s.roll_rad = roll;
    return s;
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

double contactRadius(WeaponType w) {
    weapon::ProjectileType const body = weapon::projectile(w);
    if (body == weapon::ProjectileType::k_shockwave) return 0.0;
    return weapon::describe(body).radius.numerical_value_in(mm);
}

std::string nameOf(WeaponType w) { return std::string(weapon::name(w)); }

// How a round rode along a surface: its highest speed off it, and the least part of a tick's
// travel, as its velocity asked for it along the ride, that a tick kept.
struct Ride {
    double off_mm_s = 0.0;
    double kept = std::numeric_limits<double>::infinity();
    double advance_mm = 0.0;
};

// Rides `p` along `along` (unit) until it advanced `length_mm`; `normal_at(centre)` is the
// surface's outward unit normal there.
template <typename NormalAt>
Ride rideAlong(ProjectileState p, GameMap const& map, V along, double length_mm,
               NormalAt const& normal_at) {
    Ride ride;
    V const start = posOf(p);
    int const max_ticks =
        3 * static_cast<int>(std::ceil(length_mm / (magnitude(velOf(p)) * k_tick_s)));
    for (int t = 0; t < max_ticks && ride.advance_mm < length_mm; ++t) {
        ProjectileState const next = stepProjectile(p, map, k_now);
        double const asked = dot(velOf(p), along) * k_tick_s;
        double const moved = dot(posOf(next) - posOf(p), along);
        ride.kept = std::min(ride.kept, asked > 0.0 ? moved / asked : -1.0);
        ride.off_mm_s = std::max(ride.off_mm_s, dot(velOf(next), normal_at(posOf(next))));
        ride.advance_mm = dot(posOf(next) - start, along);
        p = next;
    }
    return ride;
}

Ride rideAlong(ProjectileState const& p, GameMap const& map, V along, double length_mm, V normal) {
    return rideAlong(p, map, along, length_mm, [normal](V) { return normal; });
}

// Rolls ball and grenade at every speed from many starts across the joint at `joint` (a point of
// the surface) and compares each with the same shot on `unbroken`.
void expectJointNotFelt(GameMap const& joined, GameMap const& unbroken, V joint, V along,
                        V normal) {
    for (WeaponType const w : k_rollers) {
        for (double const speed : k_roll_speeds) {
            double const travel = speed * k_tick_s;
            double const before = 2.0 * travel + 100.0;
            for (int i = 0; i < k_offsets; ++i) {
                V const start =
                    joint - along * (before + travel * i / k_offsets) + normal * contactRadius(w);
                SCOPED_TRACE(::testing::Message()
                             << nameOf(w) << " at " << speed << " mm/s from (" << start.x << ", "
                             << start.y << ", " << start.z << ")");
                ProjectileState const p = roundAt(w, start, along * speed);
                double const length = 2.0 * (before + travel);
                Ride const over = rideAlong(p, joined, along, length, normal);
                Ride const plain = rideAlong(p, unbroken, along, length, normal);
                EXPECT_GE(over.advance_mm, length) << "it did not get across";
                EXPECT_LT(over.off_mm_s, k_max_off_mm_s);
                EXPECT_LE(over.off_mm_s, plain.off_mm_s + roundingHopSpeed());
                EXPECT_GE(over.kept, k_least_kept);
            }
        }
    }
}

}  // namespace

// --- rolling over joints -------------------------------------------------------------------------

TEST(RoundJointTest, RollingOverTwoAbuttingBoxesIsNotFelt) {
    struct Tops {
        double from;
        double to;
    };
    V const half{8000.0, 8000.0, 500.0};
    for (Tops const tops :
         {Tops{0.0, 0.0}, Tops{0.3, 0.3}, Tops{0.7, 0.7}, Tops{0.3, 0.7}, Tops{0.7, 0.3}}) {
        StructurePrimitive const from = box({-half.x, 0.0, 3000.0 + tops.from - half.z}, half);
        StructurePrimitive const to = box({half.x, 0.0, 3000.0 + tops.to - half.z}, half);
        GameMap const unbroken =
            mapOf({box({0.0, 0.0, from.center_z_mm}, {2.0 * half.x, half.y, half.z})});
        for (bool const from_first : {true, false}) {
            GameMap const joined =
                mapOf(from_first ? std::vector{from, to} : std::vector{to, from});
            for (V const along : {V{1.0, 0.0, 0.0}, V{0.8, 0.6, 0.0}}) {
                SCOPED_TRACE(::testing::Message()
                             << "tops +" << tops.from << " and +" << tops.to << ", from first "
                             << from_first << ", along y " << along.y);
                expectJointNotFelt(joined, unbroken, {0.0, 0.0, 3000.0 + tops.from}, along,
                                   {0.0, 0.0, 1.0});
            }
        }
    }
}

TEST(RoundJointTest, RollingOverTwoBoxesTiltedAlikeIsNotFelt) {
    V const half{8000.0, 8000.0, 500.0};
    // Down along +x, steeper, and up.
    for (double const pitch : {0.1, 0.3, -0.1}) {
        V const along{std::cos(pitch), 0.0, -std::sin(pitch)};
        V const normal{std::sin(pitch), 0.0, std::cos(pitch)};
        V const joint{0.0, 0.0, 3000.0};
        V const middle = joint - normal * half.z;
        GameMap const joined = mapOf(
            {box(middle - along * half.x, half, pitch), box(middle + along * half.x, half, pitch)});
        GameMap const unbroken = mapOf({box(middle, {2.0 * half.x, half.y, half.z}, pitch)});
        SCOPED_TRACE(::testing::Message() << "pitch " << pitch);
        // Uphill the slow rounds would roll back; their joints are the level ones.
        if (pitch > 0.0) {
            expectJointNotFelt(joined, unbroken, joint, along, normal);
        } else {
            expectJointNotFelt(joined, unbroken, joint, along * -1.0, normal);
        }
    }
}

TEST(RoundJointTest, RollingFromTheGroundOntoASlabIsNotFelt) {
    V const half{8000.0, 8000.0, 500.0};
    GameMap const ground = floorAt(0.0);
    for (double const up : {0.0, 0.4}) {
        SCOPED_TRACE(::testing::Message() << "slab " << up << " mm up");
        GameMap joined = ground;
        joined.structures = {box({half.x, 0.0, up - half.z}, half)};
        expectJointNotFelt(joined, ground, {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 0.0, 1.0});
    }
}

TEST(RoundJointTest, RollingAlongAPipesBottomIntoItsBendIsNotFelt) {
    GameMap const map = loadMap("maps/ubd_skatepark.map.ubd");
    auto const at = [&](StructureKind kind, double x, double y) -> StructurePrimitive const* {
        for (StructurePrimitive const& s : map.structures) {
            if (s.kind == kind && std::abs(s.center_x_mm - x) < 1.0 &&
                std::abs(s.center_y_mm - y) < 1.0) {
                return &s;
            }
        }
        return nullptr;
    };
    StructurePrimitive const* const arc = at(StructureKind::k_arc, 40'000.0, -220'000.0);
    StructurePrimitive const* const bend = at(StructureKind::k_bend, 0.0, -240'000.0);
    ASSERT_NE(arc, nullptr);
    ASSERT_NE(bend, nullptr);
    V const axis_point{arc->center_x_mm, arc->center_y_mm, arc->center_z_mm};
    V const bend_centre{bend->center_x_mm, bend->center_y_mm, bend->center_z_mm};
    V along{-std::sin(arc->yaw_rad), std::cos(arc->yaw_rad), 0.0};
    if (dot(bend_centre - axis_point, along) < 0.0) along = along * -1.0;
    V const joint_axis = axis_point + along * (arc->length_mm / 2.0);
    V const joint = joint_axis - V{0.0, 0.0, arc->radius_mm};
    ASSERT_TRUE(structureContainsPoint(*arc, joint - along * 10.0 - V{0.0, 0.0, 10.0}))
        << "setup: the pipe's wall is under its axis";
    ASSERT_TRUE(structureContainsPoint(*bend, joint + along * 10.0 - V{0.0, 0.0, 10.0}))
        << "setup: the bend goes on from the arc's end";
    // From the surface toward the pipe's centreline, straight in the arc and circular in the bend.
    auto const inward = [&](V p) {
        V const rel = p - joint_axis;
        double const ahead = dot(rel, along);
        V centreline = joint_axis + along * ahead;
        if (ahead > 0.0) {
            V const out{p.x - bend_centre.x, p.y - bend_centre.y, 0.0};
            centreline = bend_centre + out * (bend->bend_radius_mm / magnitude(out));
        }
        V const n = centreline - p;
        return n * (1.0 / magnitude(n));
    };
    for (WeaponType const w : k_rollers) {
        for (double const speed : k_roll_speeds) {
            double const travel = speed * k_tick_s;
            for (int i = 0; i < k_offsets; ++i) {
                double const before = travel + 20.0 + travel * i / k_offsets;
                SCOPED_TRACE(::testing::Message() << nameOf(w) << " at " << speed << " mm/s, "
                                                  << before << " mm before the joint");
                ProjectileState const p = roundAt(
                    w, joint - along * before + V{0.0, 0.0, contactRadius(w)}, along * speed);
                double const length = before + 2.0 * travel;
                Ride const ride = rideAlong(p, map, along, length, inward);
                EXPECT_GE(ride.advance_mm, length) << "it did not get across";
                EXPECT_LT(ride.off_mm_s, k_max_off_mm_s);
                EXPECT_GE(ride.kept, k_least_kept);
            }
        }
    }
}

// The other side of the lift: a step of 50 mm is met at its top edge, and a wall across a joint at
// its face, on whichever tick the round reaches it.
TEST(RoundJointTest, AStepOrAWallAcrossAJointStopsTheRound) {
    constexpr double k_top = 3000.0;
    V const half{8000.0, 8000.0, 500.0};
    for (double const step : {50.0, 1000.0}) {
        GameMap const map =
            mapOf({box({-half.x, 0.0, k_top - half.z}, half),
                   box({half.x, 0.0, k_top - half.z}, {half.x, half.y, half.z + step})});
        for (WeaponType const w : k_rollers) {
            double const radius = contactRadius(w);
            // The centre's height over the edge, 0 when it meets the face below it.
            double const over = std::max(0.0, radius - step);
            double const stop_x = -std::sqrt(radius * radius - over * over);
            V const normal{stop_x / radius, 0.0, over / radius};
            for (double const speed : k_roll_speeds) {
                double const travel = speed * k_tick_s;
                for (int i = 0; i < k_offsets; ++i) {
                    double const start_x = stop_x - 2.0 - travel - travel * i / k_offsets;
                    SCOPED_TRACE(::testing::Message()
                                 << nameOf(w) << " at " << speed << " mm/s from x " << start_x
                                 << ", step " << step);
                    ProjectileState p =
                        roundAt(w, {start_x, 0.0, k_top + radius}, {speed, 0.0, 0.0});
                    bool met = false;
                    for (int t = 0; t < 5 && !met; ++t) {
                        p = stepProjectile(p, map, k_now);
                        V const c = posOf(p);
                        V const nearest{0.0, 0.0, std::min(c.z, k_top + step)};
                        ASSERT_LE(c.x, 0.0) << "past the step at tick " << t;
                        ASSERT_GE(magnitude(c - nearest), radius - 2.0 * k_rounding_mm)
                            << "into the step at tick " << t;
                        met = dot(velOf(p), normal) > 0.0;
                    }
                    ASSERT_TRUE(met) << "it never bounced off the step";
                    EXPECT_LT(velOf(p).x, 0.0) << "it was not turned back";
                }
            }
        }
    }
}

// --- flying along flush faces --------------------------------------------------------------------

TEST(RoundJointTest, ATickAlongTwoFlushFacesEndsWhereItWouldOnOneUnbrokenFace) {
    constexpr double k_long = 6000.0;
    struct Frame {
        char const* name;
        V normal;
        V along;
        V across;
    };
    std::array const frames{
        Frame{"floor", {0, 0, 1}, {1, 0, 0}, {0, 1, 0}},
        Frame{"ceiling", {0, 0, -1}, {1, 0, 0}, {0, 1, 0}},
        Frame{"wall, level", {0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
        Frame{"wall, down", {1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
        Frame{"wall, up", {-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
    };
    auto const slab = [&](Frame const& f, double from, double to, double face) {
        V const a = f.along * from + f.normal * (face - 1000.0) - f.across * k_long;
        V const b = f.along * to + f.normal * face + f.across * k_long;
        V const size = b - a;
        return box((a + b) * 0.5,
                   {std::abs(size.x) / 2.0, std::abs(size.y) / 2.0, std::abs(size.z) / 2.0});
    };
    struct Flight {
        WeaponType weapon;
        double speed;
    };
    for (Flight const flight :
         {Flight{WeaponType::k_boom_blaster, launchSpeedMmPerSecond(WeaponType::k_boom_blaster)},
          Flight{WeaponType::k_grenade_bouncy_explosive, 20'000.0}}) {
        double const travel = flight.speed * k_tick_s;
        double const radius = contactRadius(flight.weapon);
        for (Frame const& f : frames) {
            // Gravity's own pull off the face in this tick (a ceiling) is no kick.
            double const pull =
                weapon::describe(weapon::projectile(flight.weapon)).affected_by_gravity
                    ? std::max(0.0, -f.normal.z * gravity() * k_tick_s)
                    : 0.0;
            for (double const inside : {0.0, 0.3, 0.6, 0.9}) {
                GameMap const joined =
                    mapOf({slab(f, -k_long, 0.0, inside), slab(f, 0.0, k_long, inside)});
                GameMap const unbroken = mapOf({slab(f, -k_long, k_long, inside)});
                for (int i = 0; i <= k_offsets; ++i) {
                    double const before = std::floor(travel * i / k_offsets);
                    SCOPED_TRACE(::testing::Message()
                                 << nameOf(flight.weapon) << ", " << f.name << ", " << inside
                                 << " mm inside, " << before << " mm before the joint");
                    ProjectileState const p =
                        roundAt(flight.weapon, f.normal * radius - f.along * before,
                                f.along * flight.speed);
                    ProjectileState const over = stepProjectile(p, joined, k_now);
                    ProjectileState const plain = stepProjectile(p, unbroken, k_now);
                    EXPECT_LE(magnitude(posOf(over) - posOf(plain)), 2.0 * k_rounding_mm);
                    EXPECT_LE(magnitude(velOf(over) - velOf(plain)), roundingHopSpeed());
                    EXPECT_GE(dot(posOf(over) - posOf(p), f.along), 0.5 * travel);
                    if (radius > 0.0) EXPECT_LT(dot(velOf(over), f.normal) - pull, 100.0);
                }
            }
        }
    }
}

// --- crevices ------------------------------------------------------------------------------------

namespace {

// A groove of two box faces, each leaning `lean` from level, its bottom line through (0, 0, 3000)
// falling by `slope` along +x.
struct Groove {
    double lean;
    double slope;
    [[nodiscard]] V down() const { return {std::cos(slope), 0.0, -std::sin(slope)}; }
    [[nodiscard]] V up() const { return {std::sin(slope), 0.0, std::cos(slope)}; }
    [[nodiscard]] V bottom() const { return {0.0, 0.0, 3000.0}; }
    [[nodiscard]] std::vector<StructurePrimitive> solids() const {
        std::vector<StructurePrimitive> out;
        for (double const roll : {lean, -lean}) {
            V const face = up() * std::cos(lean) + V{0.0, -std::sin(roll), 0.0};
            V const half{40'000.0, 1500.0, 400.0};
            out.push_back(box(bottom() - face * half.z, half, slope, roll));
        }
        return out;
    }
    // The centre of a round resting on both faces.
    [[nodiscard]] V seat(double radius) const {
        return bottom() + up() * (radius / std::cos(lean));
    }
};

constexpr double k_deg = std::numbers::pi / 180.0;

}  // namespace

TEST(RoundJointTest, ARoundInASlopingGrooveRollsDownIt) {
    constexpr int k_ticks = 200;
    for (double const lean : {45.0 * k_deg, 60.0 * k_deg}) {
        for (double const slope : {10.0 * k_deg, 20.0 * k_deg}) {
            Groove const groove{lean, slope};
            GameMap const map = mapOf(groove.solids());
            for (WeaponType const w : k_rollers) {
                for (int i = 0; i < 10; ++i) {
                    SCOPED_TRACE(::testing::Message()
                                 << nameOf(w) << ", lean " << lean / k_deg << ", slope "
                                 << slope / k_deg << ", start " << i);
                    ProjectileState p =
                        roundAt(w, groove.seat(contactRadius(w)) + groove.down() * (7.3 * i),
                                groove.down() * 1000.0);
                    V const start = posOf(p);
                    int stalls = 0;
                    for (int t = 0; t < k_ticks; ++t) {
                        ProjectileState const next = stepProjectile(p, map, k_now);
                        double const asked = magnitude(velOf(p)) * k_tick_s;
                        double const moved = magnitude(posOf(next) - posOf(p));
                        if (t >= 40 && moved < asked / 5.0) ++stalls;
                        p = next;
                    }
                    EXPECT_LE(stalls, 2);
                    EXPECT_GT(dot(posOf(p) - start, groove.down()), 1000.0 * k_ticks * k_tick_s)
                        << "it gained on its start speed";
                }
            }
        }
    }
}

TEST(RoundJointTest, AWallAcrossAGrooveStopsTheRound) {
    constexpr double k_wall_at = 1500.0;
    Groove const groove{45.0 * k_deg, 20.0 * k_deg};
    std::vector<StructurePrimitive> solids = groove.solids();
    solids.push_back(box(groove.bottom() + groove.down() * (k_wall_at + 50.0),
                         {50.0, 1500.0, 1500.0}, groove.slope));
    GameMap const map = mapOf(solids);
    double const slow = k_roll_speeds.front();
    for (WeaponType const w : k_rollers) {
        for (double const speed : k_roll_speeds) {
            SCOPED_TRACE(::testing::Message() << nameOf(w) << " at " << speed << " mm/s");
            double const radius = contactRadius(w);
            ProjectileState p = roundAt(w, groove.seat(radius), groove.down() * speed);
            bool met = false;
            for (int t = 0; t < (speed > slow ? 40 : 6000); ++t) {
                p = stepProjectile(p, map, k_now);
                met = met || p.scratch.impact_solid == 2;
                ASSERT_LE(dot(posOf(p) - groove.bottom(), groove.down()),
                          k_wall_at - radius + 2.0 * k_rounding_mm)
                    << "tick " << t;
            }
            EXPECT_TRUE(met);
            // The fast ones may bounce out of the groove later; the slow ones come to rest in it.
            if (speed > slow) continue;
            EXPECT_LT(magnitude(velOf(p)), 0.1 * slow) << "it came to rest";
            EXPECT_NEAR(dot(posOf(p) - groove.bottom(), groove.down()), k_wall_at - radius,
                        5.0 * k_rounding_mm)
                << "against the wall";
        }
    }
}

TEST(RoundJointTest, ARoundPressedIntoACornerOfThreeFacesStaysInFrontOfAllThree) {
    for (double const inside : {0.0, 0.3, 0.7}) {
        StructurePrimitive const floor = box({0.0, 0.0, -500.0 + inside}, {5000.0, 5000.0, 500.0});
        StructurePrimitive const wall_x =
            box({500.0 - inside, 0.0, 2000.0}, {500.0, 5000.0, 2500.0});
        StructurePrimitive const wall_y =
            box({0.0, 500.0 - inside, 2000.0}, {5000.0, 500.0, 2500.0});
        GameMap const map = mapOf({floor, wall_x, wall_y});
        for (WeaponType const w :
             {WeaponType::k_ball_launcher, WeaponType::k_grenade_bouncy_explosive,
              WeaponType::k_boom_blaster}) {
            double const radius = contactRadius(w);
            for (V const dir : {V{0.6, 0.64, -0.48}, V{0.1, 0.99, -0.1}, V{0.99, 0.1, -0.1},
                                V{0.1, 0.1, -0.99}}) {
                SCOPED_TRACE(::testing::Message() << nameOf(w) << ", " << inside << " mm inside, "
                                                  << dir.x << ", " << dir.y << ", " << dir.z);
                V const seat{-radius, -radius, radius};
                ProjectileState p = roundAt(w, seat, dir * 20'000.0);
                for (int t = 0; t < 30; ++t) {
                    p = stepProjectile(p, map, k_now);
                    V const c = posOf(p);
                    ASSERT_LE(c.x + radius, 2.0 * k_rounding_mm) << "tick " << t;
                    ASSERT_LE(c.y + radius, 2.0 * k_rounding_mm) << "tick " << t;
                    ASSERT_GE(c.z - radius, -2.0 * k_rounding_mm) << "tick " << t;
                    if (t > 0) continue;
                    EXPECT_LE(magnitude(c - seat), 3.0 * k_rounding_mm) << "nowhere to go";
                    EXPECT_LE(dot(velOf(p), V{1.0, 0.0, 0.0}), 0.0);
                    EXPECT_LE(dot(velOf(p), V{0.0, 1.0, 0.0}), 0.0);
                    EXPECT_GE(dot(velOf(p), V{0.0, 0.0, 1.0}), 0.0);
                }
            }
        }
    }
}

// --- gaps too small ------------------------------------------------------------------------------

TEST(RoundJointTest, AGrenadeWhoseGapIsLowerThanItselfStaysWhereTheTickStarted) {
    WeaponType const w = WeaponType::k_grenade_bouncy_explosive;
    double const radius = contactRadius(w);
    GameMap map = floorAt(0.0);
    for (double const missing : {3.0, 10.0, 40.0}) {
        double const underside = 2.0 * radius - missing;
        map.structures = {box({0.0, 0.0, underside + 500.0}, {5000.0, 5000.0, 500.0})};
        for (double const speed : k_roll_speeds) {
            SCOPED_TRACE(::testing::Message() << missing << " mm too low, " << speed << " mm/s");
            ProjectileState const p = roundAt(w, {0.0, 0.0, radius}, {speed, 0.0, 0.0});
            V const moved = posOf(stepProjectile(p, map, k_now)) - posOf(p);
            EXPECT_EQ(magnitude(moved), 0.0);
        }
    }
}

// A solid's underside coming down toward the floor: a grenade driven into the narrowing gap is
// never pressed into the floor nor into the solid.
TEST(RoundJointTest, AGrenadeDrivenIntoANarrowingGapStaysOutOfFloorAndSolid) {
    WeaponType const w = WeaponType::k_grenade_bouncy_explosive;
    double const radius = contactRadius(w);
    for (double const pitch : {0.1, 0.3, 0.6}) {
        GameMap map = floorAt(0.0);
        V const half{2000.0, 3000.0, 300.0};
        V const down{std::cos(pitch), 0.0, -std::sin(pitch)};
        V const normal{std::sin(pitch), 0.0, std::cos(pitch)};
        // The underside meets the floor at x = 0.
        map.structures = {box(normal * half.z - down * half.x, half, pitch)};
        double const fits_until = -radius / std::tan(pitch / 2.0);
        for (double const speed : k_roll_speeds) {
            for (int i = 0; i < k_offsets; ++i) {
                double const start_x = fits_until - 20.0 - speed * k_tick_s * i / k_offsets;
                SCOPED_TRACE(::testing::Message()
                             << "pitch " << pitch << ", " << speed << " mm/s from x " << start_x);
                ProjectileState p = roundAt(w, {start_x, 0.0, radius}, {speed, 0.0, 0.0});
                for (int t = 0; t < 40; ++t) {
                    p = stepProjectile(p, map, k_now);
                    V const c = posOf(p);
                    ASSERT_GE(c.z, radius - k_rounding_mm) << "tick " << t;
                    ASSERT_FALSE(structureContainsPoint(map.structures[0], c)) << "tick " << t;
                }
            }
        }
    }
}

}  // namespace unbound
