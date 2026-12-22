/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// stepProjectile where a round must not feel a joint: leaving a face beside a flush solid, along
// the inside of a pipe into the next one, out of a trough onto a slab. The same shot over one
// unbroken solid is the reference. A step of 50 mm still stops it, and a round that touches nothing
// takes the exact query's contact.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <ostream>
#include <random>
#include <string>
#include <vector>

#include "src/unbound/physics/first_hit.hpp"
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
using Solids = std::vector<StructurePrimitive>;
using weapon::WeaponType;

// Every tick is stepped at the same young age, so a fused grenade stays inside its bounce window.
constexpr TickPoint k_now = tickFromNanos(k_physics_tick_ns);
constexpr double k_tick_s = static_cast<double>(k_physics_tick_ns) * 1e-9;
constexpr double k_rounding_mm = 1.0;
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr V k_up{0.0, 0.0, 1.0};
constexpr std::array k_rollers{WeaponType::k_ball_launcher, WeaponType::k_grenade_bouncy_explosive,
                               WeaponType::k_grenade_launcher_s};

// The ground `height(x)` on `n` x `n` cells.
template <typename Height>
GameMap groundOf(std::uint32_t n, double cell_mm, Height const& height) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, n, n, cell_mm);
    map.layers.push_back(map_fixtures_detail::buildLayer(
        n, n, cell_mm, [&height](double x, double) { return height(x); }));
    buildRegionIndex(&map);
    return map;
}

// `solids` over a floor no round here comes near.
GameMap mapOf(Solids const& solids) {
    GameMap map = groundOf(81, 2000.0, [](double) { return -20'000.0; });
    map.structures = solids;
    return map;
}

StructurePrimitive box(V centre, V half, double pitch = 0.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = centre.x;
    s.center_y_mm = centre.y;
    s.center_z_mm = centre.z;
    s.half_x_mm = half.x;
    s.half_y_mm = half.y;
    s.half_z_mm = half.z;
    s.pitch_rad = pitch;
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

}  // namespace

// --- leaving a face ------------------------------------------------------------------------------

TEST(RoundSetBackTest, LeavingAFaceAtAShallowAngleTheJointToAFlushBoxIsNotFelt) {
    constexpr double k_same_mm_s = 100.0;
    constexpr double k_top = 3000.0;
    V const half{4000.0, 4000.0, 500.0};
    StructurePrimitive const from = box({-half.x, 0.0, k_top - half.z}, half);
    StructurePrimitive const to = box({half.x, 0.0, k_top - half.z}, half);
    GameMap const unbroken = mapOf({box({0.0, 0.0, k_top - half.z}, {8000.0, half.y, half.z})});
    std::array const joined{mapOf({from, to}), mapOf({to, from})};
    for (WeaponType const w : k_rollers) {
        for (double const slope : {0.03, 0.06, 0.1, 0.14}) {
            for (double const speed : {5'000.0, 20'000.0, 40'000.0}) {
                V const velocity = normalized(V{1.0, 0.0, slope}) * speed;
                for (int before = 0; before <= 40; ++before) {
                    ProjectileState const p =
                        roundAt(w, {-1.0 * before, 0.0, k_top + contactRadius(w)}, velocity);
                    ProjectileState const plain = stepProjectile(p, unbroken, k_now);
                    for (std::size_t order = 0; order < joined.size(); ++order) {
                        SCOPED_TRACE(::testing::Message()
                                     << nameOf(w) << ", slope " << slope << ", " << speed
                                     << " mm/s, " << before << " mm before, order " << order);
                        ProjectileState const over = stepProjectile(p, joined[order], k_now);
                        EXPECT_LE(magnitude(velOf(over) - velOf(plain)), k_same_mm_s);
                        EXPECT_LE(magnitude(posOf(over) - posOf(plain)), 2.0 * k_rounding_mm);
                    }
                }
            }
        }
    }
}

// --- from pipe to pipe ---------------------------------------------------------------------------

namespace {

constexpr double k_roll_speed = 40'000.0;

double shotSpeed(WeaponType w) {
    return contactRadius(w) > 0.0 ? k_roll_speed : launchSpeedMmPerSecond(w);
}

constexpr std::array k_pipe_rounds{WeaponType::k_boom_blaster, WeaponType::k_ball_launcher,
                                   WeaponType::k_grenade_bouncy_explosive,
                                   WeaponType::k_grenade_launcher_s};

// The end of a level pipe: a point of its axis there, the way out of it, the ride radius.
struct PipeEnd {
    V axis;
    V along;
    double ride = 0.0;

    [[nodiscard]] double ahead(V p) const { return dot(p - axis, along); }
    [[nodiscard]] double fromAxis(V p) const { return magnitude(p - axis - along * ahead(p)); }
    // Toward the axis.
    [[nodiscard]] V inward(V p) const { return normalized(axis + along * ahead(p) - p); }
};

struct PipeShot {
    WeaponType weapon;
    // To the pipe, toward the side it is up on.
    double heading;
    // From the bottom.
    double up;
    double before;
};

// A round on the wall, on its way along it.
ProjectileState shotAlong(PipeEnd const& end, PipeShot const& s) {
    V const side{end.along.y, -end.along.x, 0.0};
    V const out = side * std::sin(s.up) - k_up * std::cos(s.up);
    V const round_wall = side * std::cos(s.up) + k_up * std::sin(s.up);
    V const at = end.axis - end.along * s.before + out * (end.ride - contactRadius(s.weapon));
    V const dir = end.along * std::cos(s.heading) + round_wall * std::sin(s.heading);
    return roundAt(s.weapon, at, dir * shotSpeed(s.weapon));
}

// Starts from up to two ticks before the joint.
std::vector<PipeShot> pipeShots() {
    constexpr int k_starts = 30;
    std::vector<PipeShot> out;
    for (WeaponType const w : k_pipe_rounds) {
        for (double const heading : {0.0, 20.0, 45.0, -20.0, -45.0}) {
            double const travel = shotSpeed(w) * k_tick_s * std::cos(heading * k_deg);
            for (double const up : {0.0, 25.0, 50.0}) {
                for (int i = 0; i < k_starts; ++i) {
                    out.push_back(
                        {w, heading * k_deg, up * k_deg, 5.0 + 2.0 * travel * i / k_starts});
                }
            }
        }
    }
    return out;
}

std::ostream& operator<<(std::ostream& out, PipeShot const& s) {
    return out << nameOf(s.weapon) << ", heading " << s.heading / k_deg << ", " << s.up / k_deg
               << " degrees up the wall, " << s.before << " mm before the joint";
}

constexpr int k_pipe_ticks = 4;

// Every shot goes on past the joint of `joined`, and off the wall no faster than in the pipe of
// `unbroken`; `inward(p)` is the joined pipes' wall normal.
template <typename Inward>
void expectPipeJointNotFelt(GameMap const& joined, GameMap const& unbroken, PipeEnd const& end,
                            Inward const& inward) {
    constexpr double k_gain_mm_s = 2'000.0;
    for (PipeShot const& shot : pipeShots()) {
        SCOPED_TRACE(::testing::Message() << shot);
        ProjectileState over = shotAlong(end, shot);
        ProjectileState plain = over;
        double const least = 0.5 * dot(velOf(over), end.along);
        double off_over = 0.0;
        double off_plain = 0.0;
        for (int t = 0; t < k_pipe_ticks; ++t) {
            double const from = end.ahead(posOf(over));
            over = stepProjectile(over, joined, k_now);
            plain = stepProjectile(plain, unbroken, k_now);
            EXPECT_GT(end.ahead(posOf(over)) - from, 0.0) << "tick " << t;
            EXPECT_GT(dot(velOf(over), end.along), least) << "turned back at tick " << t;
            off_over = std::max(off_over, dot(velOf(over), inward(posOf(over))));
            off_plain = std::max(off_plain, dot(velOf(plain), end.inward(posOf(plain))));
        }
        EXPECT_GT(end.ahead(posOf(over)), 0.0) << "it did not get past the joint";
        // A single part may gain a few m/s at a joint, so its speed off the wall is not judged.
        if (contactRadius(shot.weapon) > 0.0) EXPECT_LT(off_over - off_plain, k_gain_mm_s);
    }
}

constexpr double k_ride = 6000.0;

// The lower part of a pipe about the y axis, from y = `from` to y = `to`.
StructurePrimitive pipe(double from, double to, double ride = k_ride) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_y_mm = (from + to) / 2.0;
    s.length_mm = to - from;
    s.radius_mm = ride;
    s.sweep_start_rad = -0.75 * std::numbers::pi;
    s.sweep_rad = 1.5 * std::numbers::pi;
    return s;
}

constexpr PipeEnd k_built_end{{0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, k_ride};

}  // namespace

TEST(RoundSetBackTest, AlongAPipeTheJointToAFlushPipeInLineIsNotFelt) {
    GameMap const unbroken = mapOf({pipe(-9000.0, 9000.0)});
    auto const inward = [](V p) { return k_built_end.inward(p); };
    for (bool const from_first : {true, false}) {
        SCOPED_TRACE(::testing::Message() << "from first " << from_first);
        StructurePrimitive const from = pipe(-9000.0, 0.0);
        StructurePrimitive const to = pipe(0.0, 9000.0);
        expectPipeJointNotFelt(mapOf(from_first ? Solids{from, to} : Solids{to, from}), unbroken,
                               k_built_end, inward);
    }
}

TEST(RoundSetBackTest, AlongAPipeASmallGapBeforeTheNextPipeIsNotFelt) {
    GameMap const unbroken = mapOf({pipe(-9000.0, 9000.0)});
    auto const inward = [](V p) { return k_built_end.inward(p); };
    for (double const gap : {0.01, 0.1, 0.2}) {
        for (bool const from_first : {true, false}) {
            SCOPED_TRACE(::testing::Message() << gap << " mm gap, from first " << from_first);
            StructurePrimitive const from = pipe(-9000.0, 0.0);
            StructurePrimitive const to = pipe(gap, 9000.0);
            expectPipeJointNotFelt(mapOf(from_first ? Solids{from, to} : Solids{to, from}),
                                   unbroken, k_built_end, inward);
        }
    }
}

TEST(RoundSetBackTest, AlongASkateparkPipeTheJointToItsBendIsNotFelt) {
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
    ASSERT_EQ(arc->slope, 0.0) << "setup: a level pipe";
    V const arc_centre{arc->center_x_mm, arc->center_y_mm, arc->center_z_mm};
    V const bend_centre{bend->center_x_mm, bend->center_y_mm, bend->center_z_mm};
    V along{-std::sin(arc->yaw_rad), std::cos(arc->yaw_rad), 0.0};
    if (dot(bend_centre - arc_centre, along) < 0.0) along = along * -1.0;
    PipeEnd const end{arc_centre + along * (arc->length_mm / 2.0), along, arc->radius_mm};
    V const side{along.y, -along.x, 0.0};
    for (double const up : {0.0, 25.0 * k_deg, 50.0 * k_deg}) {
        V const in_wall = end.axis + (side * std::sin(up) - k_up * std::cos(up)) *
                                         (arc->radius_mm + arc->thickness_mm / 2.0);
        ASSERT_TRUE(structureContainsPoint(*arc, in_wall - along * 10.0)) << "setup: " << up;
        ASSERT_TRUE(structureContainsPoint(*bend, in_wall + along * 10.0)) << "setup: " << up;
    }
    // The same arc, some ticks' travel longer past the joint.
    constexpr double k_longer = 10'000.0;
    StructurePrimitive longer = *arc;
    longer.length_mm += k_longer;
    longer.center_x_mm += along.x * k_longer / 2.0;
    longer.center_y_mm += along.y * k_longer / 2.0;
    GameMap unbroken = map;
    unbroken.structures = {longer};
    unbroken.structure_grid = {};
    // Straight in the arc, circular in the bend.
    auto const inward = [&](V p) {
        if (end.ahead(p) <= 0.0) return end.inward(p);
        V const out{p.x - bend_centre.x, p.y - bend_centre.y, 0.0};
        return normalized(bend_centre + normalized(out) * bend->bend_radius_mm - p);
    };
    expectPipeJointNotFelt(map, unbroken, end, inward);
}

namespace {

constexpr double k_step = 50.0;

// Flies every shot at a joint to a pipe k_step narrower and calls check(state, tick, stopped) after
// each tick; `stopped` is false until the step took the round's way along the pipe, on that tick
// included. A ball met at the step's edge at an angle keeps a crawl of it.
template <typename Check>
void flyAtNarrowerPipe(Check const& check) {
    for (bool const from_first : {true, false}) {
        StructurePrimitive const from = pipe(-9000.0, 0.0);
        StructurePrimitive const to = pipe(0.0, 9000.0, k_ride - k_step);
        GameMap const map = mapOf(from_first ? Solids{from, to} : Solids{to, from});
        for (PipeShot const& shot : pipeShots()) {
            // It must start before the end face, not at it.
            if (shot.before < contactRadius(shot.weapon) + 5.0) continue;
            SCOPED_TRACE(::testing::Message() << shot);
            ProjectileState p = shotAlong(k_built_end, shot);
            double const crawl = 0.1 * dot(velOf(p), k_built_end.along);
            bool stopped = false;
            for (int t = 0; t < k_pipe_ticks; ++t) {
                p = stepProjectile(p, map, k_now);
                check(p, t, stopped);
                stopped = stopped || dot(velOf(p), k_built_end.along) <= crawl;
            }
            EXPECT_TRUE(stopped) << "it never met the step";
        }
    }
}

// How far the round reaches into the first pipe's wall, negative inside the bore.
double intoWall(ProjectileState const& p) {
    return k_built_end.fromAxis(posOf(p)) + contactRadius(p.spawn.weapon) - k_ride;
}

}  // namespace

TEST(RoundSetBackTest, AlongAPipeAFiftyMillimetreNarrowerPipeStopsTheRound) {
    flyAtNarrowerPipe([](ProjectileState const& p, int t, bool stopped) {
        double const ahead = k_built_end.ahead(posOf(p));
        double const over = std::max(0.0, k_ride - k_step - k_built_end.fromAxis(posOf(p)));
        EXPECT_LE(ahead, k_rounding_mm) << "past the step at tick " << t;
        EXPECT_GE(std::hypot(ahead, over), contactRadius(p.spawn.weapon) - 2.0 * k_rounding_mm)
            << "in the end face at tick " << t;
        if (!stopped) EXPECT_LE(intoWall(p), 2.0 * k_rounding_mm) << "tick " << t;
    });
}

TEST(RoundSetBackTest, TurnedBackAtANarrowerPipeTheRoundStaysOutOfTheWallItRunsAlong) {
    flyAtNarrowerPipe([](ProjectileState const& p, int t, bool stopped) {
        if (stopped) EXPECT_LE(intoWall(p), 2.0 * k_rounding_mm) << "tick " << t;
    });
}

// --- from ground that rises ----------------------------------------------------------------------

// Level ground, then a ramp, then a slab whose top goes on with the ramp: a round that crosses
// both edges in one tick ends far above the level it started on.
TEST(RoundSetBackTest, OutOfATroughOntoAFlushSlabTheEdgeIsNotFelt) {
    V const half{3000.0, 3000.0, 500.0};
    int crossed_both = 0;
    int level_path_meets_slab = 0;
    for (double const slope : {0.05, 0.1}) {
        for (double const ramp : {100.0, 200.0}) {
            GameMap const ground =
                groundOf(161, 100.0, [&](double x) { return slope * std::max(0.0, x + ramp); });
            double const pitch = -std::atan(slope);
            V const uphill{std::cos(pitch), 0.0, -std::sin(pitch)};
            V const normal{std::sin(pitch), 0.0, std::cos(pitch)};
            V const edge{0.0, 0.0, slope * ramp};
            GameMap joined = ground;
            joined.structures = {box(edge + uphill * half.x - normal * half.z, half, pitch)};
            for (WeaponType const w : k_rollers) {
                for (double const speed : {20'000.0, 40'000.0}) {
                    double const travel = speed * k_tick_s;
                    for (double before = 5.0; before <= 2.0 * travel; before += 10.0) {
                        SCOPED_TRACE(::testing::Message()
                                     << nameOf(w) << ", slope " << slope << ", ramp " << ramp
                                     << ", " << speed << " mm/s, " << before
                                     << " mm before the ramp");
                        ProjectileState over =
                            roundAt(w, {-ramp - before, 0.0, contactRadius(w)}, {speed, 0.0, 0.0});
                        ProjectileState plain = over;
                        // A sweep held to the level it starts on would run into the slab's end.
                        MovingBody const level{.bottom_mm = posOf(over) + k_up * k_rounding_mm,
                                               .motion_mm = {travel, 0.0, 0.0},
                                               .radius_mm = contactRadius(w)};
                        if (firstSolidHit(joined.structures, level)) ++level_path_meets_slab;
                        for (int t = 0; t < 4; ++t) {
                            double const from = posOf(over).x;
                            double const asked = velOf(over).x * k_tick_s;
                            over = stepProjectile(over, joined, k_now);
                            plain = stepProjectile(plain, ground, k_now);
                            if (from < -ramp && posOf(plain).x > 0.0) ++crossed_both;
                            ASSERT_GE(posOf(over).x - from, 0.9 * asked) << "tick " << t;
                            ASSERT_LE(dot(velOf(over) - velOf(plain), normal), 300.0)
                                << "tick " << t;
                        }
                    }
                }
            }
        }
    }
    EXPECT_GT(crossed_both, 0) << "setup: some ticks cross the whole ramp";
    EXPECT_GT(level_path_meets_slab, 0) << "setup: the slab stands above the level";
}

// --- touching nothing ----------------------------------------------------------------------------

TEST(RoundSetBackTest, ARoundThatTouchesNothingAtItsStartEndsWhereTheExactQueryDoes) {
    constexpr int k_shots = 4000;
    StructurePrimitive ball;
    ball.kind = StructureKind::k_sphere;
    ball.center_x_mm = 1500.0;
    ball.radius_mm = 400.0;
    Solids const solids{box({0.0, 0.0, -1500.0}, {1500.0, 1500.0, 100.0}, 0.2),
                        box({-1200.0, 300.0, 0.0}, {50.0, 600.0, 900.0}), ball,
                        pipe(-2500.0, 2500.0, 3000.0)};
    GameMap const map = mapOf(solids);
    GameMap const open = mapOf({});
    std::mt19937_64 rng(6);
    auto const uniform = [&rng](double lo, double hi) {
        return lo + (hi - lo) * static_cast<double>(rng() >> 11U) * 0x1.0p-53;
    };
    int hits = 0;
    int misses = 0;
    for (int n = 0; n < k_shots; ++n) {
        WeaponType const w = k_pipe_rounds[rng() % k_pipe_rounds.size()];
        double const radius = contactRadius(w);
        V const at{std::round(uniform(-2000, 2000)), std::round(uniform(-2000, 2000)),
                   std::round(uniform(-2000, 2000))};
        V const raw{uniform(-1, 1), uniform(-1, 1), uniform(-1, 1)};
        double const speed = uniform(5'000, 90'000);
        if (magnitude(raw) < 0.1) continue;
        // Well clear of every solid.
        if (firstSolidHit(solids, {.bottom_mm = at, .motion_mm = {}, .radius_mm = radius + 5.0})) {
            continue;
        }
        ProjectileState const start = roundAt(w, at, normalized(raw) * speed);
        ProjectileState const free = stepProjectile(start, open, k_now);
        V const path = velOf(free) * k_tick_s;
        ASSERT_LE(magnitude(posOf(free) - at - path), k_rounding_mm) << "setup: a straight path";
        std::optional<SolidHit> const want =
            firstSolidHit(solids, {.bottom_mm = at, .motion_mm = path, .radius_mm = radius});
        SCOPED_TRACE(::testing::Message() << "shot " << n << ", " << nameOf(w));
        ProjectileState const next = stepProjectile(start, map, k_now);
        EXPECT_LE(magnitude(posOf(next) - at - path * (want ? want->hit.t : 1.0)), k_rounding_mm);
        if (want) {
            ++hits;
            EXPECT_EQ(next.scratch.impact_solid, static_cast<int>(want->solid_index));
            EXPECT_GE(dot(velOf(next), want->hit.normal), -1.0) << "it was not turned off the face";
        } else {
            ++misses;
            EXPECT_EQ(next.scratch.impact_solid, -1);
            EXPECT_EQ(magnitude(velOf(next) - velOf(free)), 0.0);
        }
    }
    EXPECT_GT(hits, 100);
    EXPECT_GT(misses, 100);
}

}  // namespace unbound
