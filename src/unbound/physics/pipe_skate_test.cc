/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// A joined pipe chain -- straight, 90 degree corner, straight, bowl -- built in C++ as the bake
// lays it out (the bowl as bowlEndsFor documents it; the sim never reads the joined flags), ridden
// two ways: a capsule swept along the floor through queryStructureContacts (no contact jump at any
// join), and a ski-held suit stepped down the chain with step() (speed kept, no launch, never left
// inside the solid). Light and heavy.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_pi = std::numbers::pi;
constexpr double k_pipe_r = 6000.0;
constexpr double k_wall = 300.0;
constexpr double k_len = 20000.0;
constexpr double k_corner_r = 20000.0;
constexpr double k_cz = 6000.0;  // pipe axes; the floor of every piece is at z = 0
constexpr std::array<suit::SuitType, 2> k_suits = {suit::SuitType::k_light,
                                                   suit::SuitType::k_heavy};

StructurePrimitive halfPipe(double cx, double cy, double yaw) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = k_cz;
    s.yaw_rad = yaw;
    s.radius_mm = k_pipe_r;
    s.thickness_mm = k_wall;
    s.sweep_start_rad = -k_pi / 2.0;
    s.sweep_rad = k_pi;
    s.length_mm = k_len;
    return s;
}

// Straight A along +y (x = 0, y in [-L/2, L/2]), a left corner about (-R, L/2) through 90 degrees,
// straight C along -x (y = L/2 + R), and a bowl closing C's far end.
std::vector<StructurePrimitive> chain() {
    StructurePrimitive const a = halfPipe(0.0, 0.0, 0.0);
    StructurePrimitive corner = halfPipe(-k_corner_r, k_len / 2.0, 0.0);
    corner.kind = StructureKind::k_bend;
    corner.length_mm = 0.0;
    corner.bend_radius_mm = k_corner_r;
    corner.bend_rad = k_pi / 2.0;
    StructurePrimitive const c =
        halfPipe(-k_corner_r - k_len / 2.0, k_len / 2.0 + k_corner_r, k_pi / 2.0);
    StructurePrimitive bowl = c;  // bowlEndsFor's end bowl: on C's axis at its +y end
    bowl.kind = StructureKind::k_bend;
    bowl.center_x_mm = c.center_x_mm - k_len / 2.0;
    bowl.length_mm = 0.0;
    bowl.bend_radius_mm = 0.0;
    bowl.bend_rad = k_pi;
    bowl.sweep_start_rad = 0.0;
    bowl.sweep_rad = c.sweep_rad / 2.0;
    return {a, corner, c, bowl};
}

GameMap chainMap() {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    // The terrain lies far below the pipes, so the pipe floor is the only surface in reach.
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return -20000.0; }));
    buildRegionIndex(&map);
    map.structures = chain();
    return map;
}

// A point on the chain's floor at arc length t from A's start, with the floor's inward normal
// there (the direction toward the ridden section's centre). Walks A, the corner, C, then up the
// bowl's floor.
struct FloorPoint {
    Vec3<double> p;
    Vec3<double> n;
};
FloorPoint floorAt(double t) {
    double const corner_len = k_corner_r * k_pi / 2.0;
    if (t <= k_len) return {{0.0, -k_len / 2.0 + t, 0.0}, {0.0, 0.0, 1.0}};
    t -= k_len;
    if (t <= corner_len) {
        double const phi = t / k_corner_r;
        return {{-k_corner_r + k_corner_r * std::cos(phi), k_len / 2.0 + k_corner_r * std::sin(phi),
                 0.0},
                {0.0, 0.0, 1.0}};
    }
    t -= corner_len;
    double const cy = k_len / 2.0 + k_corner_r;
    if (t <= k_len) return {{-k_corner_r - t, cy, 0.0}, {0.0, 0.0, 1.0}};
    t -= k_len;
    double const theta = t / k_pipe_r;  // up the bowl, away from straight down
    double const ex = -k_corner_r - k_len;
    return {{ex - k_pipe_r * std::sin(theta), cy, k_cz - k_pipe_r * std::cos(theta)},
            {std::sin(theta), 0.0, std::cos(theta)}};
}

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    double const c = dot(a, b) / (magnitude(a) * magnitude(b));
    return std::acos(std::clamp(c, -1.0, 1.0));
}

// The deepest contact of the upright capsule whose axis bottom is `bottom`.
struct Deepest {
    bool found = false;
    SurfaceContact contact;
};
Deepest deepestContact(std::span<StructurePrimitive const> solids, Vec3<double> const& bottom,
                       Capsule const& capsule) {
    Vec3<Length> const b{bottom.x * mm, bottom.y * mm, bottom.z * mm};
    Vec3<Length> const top{b.x, b.y, b.z + Length{capsule.segment_length_mm}};
    Deepest out;
    for (SurfaceContact const& c :
         queryStructureContacts(solids, b, top, Length{capsule.radius_mm})) {
        if (!out.found || c.penetration > out.contact.penetration) {
            out.found = true;
            out.contact = c;
        }
    }
    return out;
}

constexpr double k_deg = k_pi / 180.0;

PlayerState skierAt(suit::SuitType suit, Vec3<double> feet_mm, Vec3<double> v_m_s) {
    PlayerState p;
    p.spawn.agent_id = 3;
    p.spawn.suit_type = suit;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(feet_mm.x)),
                                                  exactLengthFromMm(std::llround(feet_mm.y)),
                                                  exactLengthFromMm(std::llround(feet_mm.z))};
    p.live.body.prev_position = p.live.body.position;
    auto mms = [](double v) { return std::llround(v * 1000.0) * mm / s; };
    p.live.body.velocity = Vec3<ExactSpeed>{mms(v_m_s.x), mms(v_m_s.y), mms(v_m_s.z)};
    p.live.body.skiing = true;
    p.live.body.grounded = true;
    p.live.body.ski_normal = Vec3<double>{0.0, 0.0, 1.0};
    p.live.body.ski_heading = Vec3<double>{0.0, 1.0, 0.0};
    return p;
}

Vec3<double> feetMm(PlayerState const& p) {
    return {static_cast<double>(p.live.body.position.x.numerical_value_in(mm)),
            static_cast<double>(p.live.body.position.y.numerical_value_in(mm)),
            static_cast<double>(p.live.body.position.z.numerical_value_in(mm))};
}
Vec3<double> velocityMms(PlayerState const& p) {
    return {static_cast<double>(p.live.body.velocity.x.numerical_value_in(mm / s)),
            static_cast<double>(p.live.body.velocity.y.numerical_value_in(mm / s)),
            static_cast<double>(p.live.body.velocity.z.numerical_value_in(mm / s))};
}

}  // namespace

// A capsule sinking 1 mm into the floor, moved 300 mm a step (30 m/s at 10 ms) along the whole
// chain: every step has a contact, its depth stays near the sink and under 2 mm, its normal is the
// floor's, and across each join the normal turns no more than 2 degrees.
TEST(PipeSkate, ACapsuleSweptAlongTheFloorCrossesEveryJoinWithoutAContactJump) {
    std::vector<StructurePrimitive> const solids = chain();
    double const total = 2.0 * k_len + k_corner_r * k_pi / 2.0 + k_pipe_r * (k_pi / 3.0);
    for (suit::SuitType suit : k_suits) {
        Capsule const capsule = suitCapsule(suit);
        double const r = capsule.radius_mm.numerical_value_in(mm);
        double const sink = 1.0;
        Vec3<double> prev_normal{0.0, 0.0, 1.0};
        double const step = 300.0;
        for (double t = 500.0; t <= total; t += step) {
            FloorPoint const f = floorAt(t);
            Vec3<double> const bottom = f.p + f.n * (r - sink);
            Deepest const d = deepestContact(solids, bottom, capsule);
            ASSERT_TRUE(d.found) << suit::name(suit) << " t " << t;
            EXPECT_QUANTITY_NEAR(d.contact.penetration, sink * mm, 0.5 * mm)
                << suit::name(suit) << " t " << t;
            EXPECT_LT(d.contact.penetration, 2.0 * mm) << suit::name(suit) << " t " << t;
            EXPECT_LT(angleBetween(d.contact.normal, f.n), 0.5 * k_deg)
                << suit::name(suit) << " t " << t;
            if (t <= total - k_pipe_r * (k_pi / 3.0)) {  // the flat-floored part: chain joins
                EXPECT_LT(angleBetween(d.contact.normal, prev_normal), 2.0 * k_deg)
                    << suit::name(suit) << " t " << t;
            }
            prev_normal = d.contact.normal;
        }
    }
}

// A ski-held suit (no jet, view fixed along +y: only the pipe steers) starts down A at 12 m/s and
// is stepped with step(). Along the chain it keeps most of its speed and never gains any (no stop,
// no launch), follows the corner onto C, rides into the bowl and comes back out; on every tick the
// ski field finds the pipe, its normal turns under 2 degrees, the suit stays below the rims, and
// its capsule is never left 2 mm or more inside a structure.
TEST(PipeSkate, ASkiHeldSuitRidesTheChainIntoTheBowlAndBack) {
    GameMap const map = chainMap();
    double const bowl_x = -k_corner_r - k_len;  // C's far end, where the bowl begins
    double const c_y = k_len / 2.0 + k_corner_r;
    for (suit::SuitType suit : k_suits) {
        std::string const name(suit::name(suit));
        Capsule const capsule = suitCapsule(suit);
        double const r = capsule.radius_mm.numerical_value_in(mm);
        double const layer = Length{k_ski_layer}.numerical_value_in(mm);
        double const v0 = 12.0;  // m/s
        PlayerState s = skierAt(suit, {0.0, -k_len / 2.0 + 1000.0, layer}, {0.0, v0, 0.0});
        PlayerInputState in;
        in.controls.ski_held = true;
        in.controls.view_yaw = 16384;  // along +y
        MovementConstraint const constraint = freeHeading();
        Vec3<double> prev_normal{0.0, 0.0, 1.0};
        bool reached_c = false;
        bool reached_bowl = false;
        bool came_back = false;
        for (int tick = 1; tick <= 1200; ++tick) {
            TickPoint const now =
                tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
            in.controls.tick = now;
            s = step(s, in, now, map, constraint, map.structures).state;
            Vec3<double> const f = feetMm(s);
            Vec3<double> const v = velocityMms(s);
            double const speed = magnitude(v) / 1000.0;
            if (!reached_bowl) {
                EXPECT_GT(speed, 0.4 * v0) << name << " tick " << tick;
                EXPECT_LT(speed, 1.02 * v0) << name << " tick " << tick;
            }
            if (!reached_c && f.x < -k_corner_r) {
                reached_c = true;
                EXPECT_NEAR(f.y, c_y, k_pipe_r) << name << " leaves the corner inside C";
                EXPECT_LT(v.x, 0.0) << name << " leaves the corner along C";
            }
            reached_bowl = reached_bowl || f.x < bowl_x;
            came_back = came_back || (reached_bowl && f.x > bowl_x + 2000.0);
            EXPECT_LT(f.z, k_cz) << name << " tick " << tick;  // below every rim
            Deepest const d =
                deepestContact(map.structures, f + Vec3<double>{0.0, 0.0, r}, capsule);
            if (d.found) EXPECT_LT(d.contact.penetration, 2.0 * mm) << name << " tick " << tick;
            SkiSurface const surface = skiSurface(
                map, map.structures, Vec3<Length>{f.x * mm, f.y * mm, f.z * mm}, capsule, skiUp(s));
            ASSERT_TRUE(surface.found) << name << " tick " << tick;
            EXPECT_LT(angleBetween(surface.normal, prev_normal), 2.0 * k_deg)
                << name << " tick " << tick;
            prev_normal = surface.normal;
        }
        EXPECT_TRUE(reached_c) << name;
        EXPECT_TRUE(reached_bowl) << name;
        EXPECT_TRUE(came_back) << name;
    }
}

namespace {

// One level half-pipe A along +y with a bowl at each end, laid out as bowlEndsFor documents: the
// start bowl on the -u side at y = -L/2, the end bowl on the u side at y = +L/2.
GameMap bowledPipeMap() {
    GameMap map = chainMap();
    StructurePrimitive const a = halfPipe(0.0, 0.0, 0.0);
    StructurePrimitive start = a;
    start.kind = StructureKind::k_bend;
    start.length_mm = 0.0;
    start.center_y_mm = -k_len / 2.0;
    start.bend_radius_mm = 0.0;
    start.bend_rad = k_pi;
    start.sweep_rad = a.sweep_rad / 2.0;
    start.sweep_start_rad = -start.sweep_rad;
    StructurePrimitive end = start;
    end.center_y_mm = k_len / 2.0;
    end.sweep_start_rad = 0.0;
    map.structures = {a, start, end};
    return map;
}

}  // namespace

// A ski-held suit rides A into the start bowl and the end bowl, setting off each way: it climbs
// each bowl and comes back, and every tick finds the pipe, turns its normal under 2 degrees,
// stays below the rims and is never left 2 mm or more inside a structure.
TEST(PipeSkate, ASkiHeldSuitRidesIntoBothBowlsEitherWay) {
    GameMap const map = bowledPipeMap();
    for (suit::SuitType suit : k_suits) {
        for (double dir : {-1.0, 1.0}) {
            std::string const name = std::string(suit::name(suit)) + (dir < 0 ? " -y" : " +y");
            Capsule const capsule = suitCapsule(suit);
            double const r = capsule.radius_mm.numerical_value_in(mm);
            double const layer = Length{k_ski_layer}.numerical_value_in(mm);
            PlayerState s = skierAt(suit, {0.0, 0.0, layer}, {0.0, dir * 10.0, 0.0});
            s.live.body.ski_heading = Vec3<double>{0.0, dir, 0.0};
            PlayerInputState in;
            in.controls.ski_held = true;
            in.controls.view_yaw = dir < 0 ? 49152 : 16384;
            MovementConstraint const constraint = freeHeading();
            Vec3<double> prev_normal{0.0, 0.0, 1.0};
            bool in_start = false;
            bool in_end = false;
            bool back_from_first = false;
            for (int tick = 1; tick <= 900; ++tick) {
                TickPoint const now =
                    tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
                in.controls.tick = now;
                s = step(s, in, now, map, constraint, map.structures).state;
                Vec3<double> const f = feetMm(s);
                in_start = in_start || f.y < -k_len / 2.0;
                in_end = in_end || f.y > k_len / 2.0;
                bool const first = dir < 0 ? in_start : in_end;
                back_from_first =
                    back_from_first || (first && std::abs(f.y) < k_len / 2.0 - 2000.0);
                EXPECT_LT(f.z, k_cz) << name << " tick " << tick;
                Deepest const d =
                    deepestContact(map.structures, f + Vec3<double>{0.0, 0.0, r}, capsule);
                if (d.found) EXPECT_LT(d.contact.penetration, 2.0 * mm) << name << " tick " << tick;
                SkiSurface const surface =
                    skiSurface(map, map.structures, Vec3<Length>{f.x * mm, f.y * mm, f.z * mm},
                               capsule, skiUp(s));
                ASSERT_TRUE(surface.found) << name << " tick " << tick;
                EXPECT_LT(angleBetween(surface.normal, prev_normal), 2.0 * k_deg)
                    << name << " tick " << tick;
                prev_normal = surface.normal;
            }
            EXPECT_TRUE(in_start) << name;
            EXPECT_TRUE(in_end) << name;
            EXPECT_TRUE(back_from_first) << name;
        }
    }
}

namespace {

// --- a ski lock steered in one straight structure half pipe, on its +x wall ---

constexpr std::array<suit::SuitType, 3> k_every_suit = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::uint16_t k_view_py = 16384;  // right is +x, into the +x wall

GameMap straightPipeMap() {
    GameMap map = chainMap();
    map.structures = {halfPipe(0.0, 0.0, 0.0)};
    return map;
}

// At the ski layer of the wall `theta` up from the pipe's bottom, riding +y near the pipe's start.
PlayerState onPipeWall(suit::SuitType suit, double theta, double speed) {
    double const r = suitCapsule(suit).radius_mm.numerical_value_in(mm);
    double const reach = k_pipe_r - r - Length{k_ski_layer}.numerical_value_in(mm);
    Vec3<double> const feet{reach * std::sin(theta), -k_len / 2.0 + 500.0,
                            k_cz - reach * std::cos(theta) - r};
    return skierAt(suit, feet, {0.0, speed, 0.0});
}

PlayerInputState lockHeld(bool toward, bool away) {
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_view_py;
    in.controls.move_right = toward;
    in.controls.move_left = away;
    return in;
}

struct PipeRide {
    GameMap const& map;
    int tick = 0;
    PlayerState once(PlayerState const& from, PlayerInputState in) {
        ++tick;
        TickPoint const now = tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
        in.controls.tick = now;
        return step(from, in, now, map, freeHeading(), map.structures).state;
    }
};

double speedOf(PlayerState const& p) { return magnitude(velocityMms(p)); }

void expectExitWithinTheBound(PlayerState const& last, PlayerState const& next,
                              std::string const& name) {
    Speed const speed = speedOf(last) * mm / s;
    double const bound =
        Speed{skiEdgeCap(speed) * k_physics_tick + Acceleration{k_gravity} * k_physics_tick}
            .numerical_value_in(mm / s);
    EXPECT_LE(speedOf(last) - speedOf(next), bound + 2.0) << name;
}

}  // namespace

TEST(PipeLockSteer, TheSideKeysClimbAndDescendAgainstAnUnsteeredTwin) {
    GameMap const map = straightPipeMap();
    constexpr int k_ticks = 25;
    for (suit::SuitType suit : k_every_suit) {
        std::string const name(suit::name(suit));
        PlayerState const start = onPipeWall(suit, 75.0 * k_deg, 14.0);
        auto const ride = [&](PlayerInputState const& in) {
            PipeRide pipe{map};
            PlayerState p = start;
            for (int t = 0; t < k_ticks; ++t) {
                p = pipe.once(p, in);
                EXPECT_TRUE(p.live.body.ski_locked) << name << " tick " << t;
            }
            return p;
        };
        PlayerState const level = ride(lockHeld(false, false));
        PlayerState const up = ride(lockHeld(true, false));
        PlayerState const down = ride(lockHeld(false, true));
        EXPECT_GT(feetMm(up).z, feetMm(level).z) << name;
        EXPECT_LT(speedOf(up), speedOf(level)) << name;
        EXPECT_LT(feetMm(down).z, feetMm(level).z) << name;
    }
}

TEST(PipeLockSteer, SteeringDownPastTheLockBandLeavesForSkiingWithinTheExitBound) {
    GameMap const map = straightPipeMap();
    for (suit::SuitType suit : k_every_suit) {
        std::string const name(suit::name(suit));
        PipeRide pipe{map};
        PlayerState p = pipe.once(onPipeWall(suit, 66.0 * k_deg, 14.0), lockHeld(false, false));
        ASSERT_TRUE(p.live.body.ski_locked) << name;
        bool exited = false;
        for (int t = 0; t < 120 && !exited; ++t) {
            PlayerState const next = pipe.once(p, lockHeld(false, true));
            if (!next.live.body.ski_locked) {
                exited = true;
                EXPECT_TRUE(next.live.body.skiing) << name;
                // At the 60 degree contour, not earlier.
                EXPECT_GE(next.live.body.ski_normal.z, k_ski_lock_max_up_cos - 1e-3) << name;
                EXPECT_LT(p.live.body.ski_normal.z, k_ski_lock_max_up_cos + 1e-3) << name;
                expectExitWithinTheBound(p, next, name);
            }
            p = next;
        }
        EXPECT_TRUE(exited) << name;
    }
}

TEST(PipeLockSteer, SteeringUpPastTheOverhangEndsTheLockWithinTheExitBound) {
    // The bore runs on past its equator here, so the lock meets the overhang and not a rim.
    GameMap map = straightPipeMap();
    map.structures[0].sweep_start_rad = -0.75 * k_pi;
    map.structures[0].sweep_rad = 1.5 * k_pi;
    for (suit::SuitType suit : k_every_suit) {
        std::string const name(suit::name(suit));
        PipeRide pipe{map};
        PlayerState p = pipe.once(onPipeWall(suit, 80.0 * k_deg, 14.0), lockHeld(false, false));
        ASSERT_TRUE(p.live.body.ski_locked) << name;
        double const start_z = feetMm(p).z;
        bool exited = false;
        for (int t = 0; t < 120 && !exited; ++t) {
            PlayerState const next = pipe.once(p, lockHeld(true, false));
            if (!next.live.body.ski_locked) {
                exited = true;
                EXPECT_GT(feetMm(next).z, start_z) << name;
                // Step 12's reason: no lock face bears the body at the end feet. The last locked
                // face lay in the top of the band: an upright capsule's upper body meets the bore
                // near the equator, so the lock ends a little before the face itself overhangs.
                Vec3<double> const f = feetMm(next);
                SkiSurface const end =
                    skiSurface(map, map.structures, Vec3<Length>{f.x * mm, f.y * mm, f.z * mm},
                               suitCapsule(suit), skiUp(next));
                EXPECT_FALSE(end.found && isSkiLockFace(end.normal, skiUp(next))) << name;
                EXPECT_LT(p.live.body.ski_normal.z, 0.2) << name;
                expectExitWithinTheBound(p, next, name);
            }
            p = next;
        }
        EXPECT_TRUE(exited) << name;
    }
}

}  // namespace unbound
