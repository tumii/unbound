/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The shipped maps/ubd_cave.map.ubd's axis walls as a body meets them (gen_cave.py's Contract:
// walls, tunnels, highway). A skiing suit passes each wall's outer tunnel, and a skier on the
// highway's ride bottom passes each wall's highway tunnel keeping most of its speed; on every tick
// its feet are out of the terrain and its body out of every structure. The smoke drives the heavy's
// outer-tunnel run through stepWorld, the app's own entry.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

constexpr double k_pi = std::numbers::pi;
// gen_cave.py's Contract geometry (mm): the wall's half thickness, the outer tunnel on the outer
// floor, the highway's ride bottom at the pipe's lowest point.
constexpr double k_wall_half = 2000.0;
constexpr double k_outer_tunnel_at = 145000.0;
constexpr double k_outer_floor = 11500.0;
constexpr double k_highway = 101333.3;
constexpr double k_ride_bottom = 9500.0;
constexpr double k_wall_deg[] = {0.0, 90.0, 180.0, 270.0};

GameMap const& caveMap() {
    static GameMap const k_map = loadMap("maps/ubd_cave.map.ubd");
    return k_map;
}

double rad(double deg) { return deg * k_pi / 180.0; }

std::uint16_t yawOf(double heading_rad) {
    double turns = heading_rad / (2.0 * k_pi);
    turns -= std::floor(turns);
    return static_cast<std::uint16_t>(std::llround(turns * 65536.0) & 0xffff);
}

PlayerState skier(suit::SuitType suit, Vec3<double> feet_mm, Vec3<double> v_mm_s) {
    PlayerState p;
    p.spawn.agent_id = 1;
    p.spawn.suit_type = suit;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(feet_mm.x)),
                                                  exactLengthFromMm(std::llround(feet_mm.y)),
                                                  exactLengthFromMm(std::llround(feet_mm.z))};
    p.live.body.prev_position = p.live.body.position;
    auto mms = [](double v) { return static_cast<std::int64_t>(std::llround(v)) * (mm / s); };
    p.live.body.velocity = Vec3<ExactSpeed>{mms(v_mm_s.x), mms(v_mm_s.y), mms(v_mm_s.z)};
    return p;
}

Vec3<double> feetMm(PlayerState const& p) {
    return {static_cast<double>(toMillimeters(p.live.body.position.x)),
            static_cast<double>(toMillimeters(p.live.body.position.y)),
            static_cast<double>(toMillimeters(p.live.body.position.z))};
}

double speedMmS(PlayerState const& p) {
    Vec3<Speed> const v{p.live.body.velocity};
    return magnitude(v).numerical_value_in(mm / s);
}

// The tick's failure, empty when the feet are out of the terrain and the body points (feet + 0.3 m,
// mid-height, head - 0.3 m) are out of every structure.
std::string buried(PlayerState const& p) {
    GameMap const& map = caveMap();
    Vec3<double> const f = feetMm(p);
    if (insideSolid(map, f.x * mm, f.y * mm, f.z * mm, k_ground_epsilon_mm * mm)) {
        return "feet in terrain";
    }
    double const h = suitCapsule(p.spawn.suit_type).heightMm().numerical_value_in(mm);
    for (double const dz : {300.0, h / 2.0, h - 300.0}) {
        Vec3<double> const q{f.x, f.y, f.z + dz};
        for (StructurePrimitive const& s : map.structures) {
            if (structureContainsPoint(s, q))
                return "body in a structure at +" + std::to_string(dz);
        }
    }
    return {};
}

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

// The outer-tunnel run of wall `deg`: 6 m before the near face on the tunnel's line, feet 50 mm
// over the outer floor, 6 m/s along the wall normal, ski held, view along the normal.
struct TunnelRun {
    PlayerState start;
    PlayerInputState input;
    Vec3<double> normal;
    Vec3<double> axis_point;
};

TunnelRun tunnelRun(double deg, suit::SuitType suit) {
    double const c = std::cos(rad(deg));
    double const sn = std::sin(rad(deg));
    Vec3<double> const n{-sn, c, 0.0};
    Vec3<double> const axis{k_outer_tunnel_at * c, k_outer_tunnel_at * sn, 0.0};
    double const back = k_wall_half + 6000.0;
    TunnelRun run{skier(suit, {axis.x - back * n.x, axis.y - back * n.y, k_outer_floor + 50.0},
                        {6000.0 * n.x, 6000.0 * n.y, 0.0}),
                  PlayerInputState{}, n, axis};
    run.input.controls.ski_held = true;
    run.input.controls.view_yaw = yawOf(rad(deg + 90.0));
    return run;
}

double acrossMm(TunnelRun const& run, PlayerState const& p) {
    Vec3<double> const f = feetMm(p);
    return (f.x - run.axis_point.x) * run.normal.x + (f.y - run.axis_point.y) * run.normal.y;
}

TEST(UbdCaveWallsSim, EverySuitSkisThroughEachWallsOuterTunnel) {
    GameMap const& map = caveMap();
    for (double const deg : k_wall_deg) {
        for (suit::SuitType const suit : k_suits) {
            TunnelRun run = tunnelRun(deg, suit);
            PlayerState p = run.start;
            bool through = false;
            for (int tick = 1; tick <= 600 && !through; ++tick) {
                TickPoint const now =
                    tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
                run.input.controls.tick = now;
                p.live.vitals.energy = suit::describe(suit).energy;
                p = step(p, run.input, now, map, freeHeading(), map.structures).state;
                std::string const why = buried(p);
                ASSERT_TRUE(why.empty())
                    << deg << " deg " << suit::name(suit) << " tick " << tick << ": " << why;
                through = acrossMm(run, p) >= k_wall_half + 6000.0;
            }
            EXPECT_TRUE(through) << deg << " deg " << suit::name(suit) << " ended "
                                 << acrossMm(run, p) << " mm across";
        }
    }
}

// Counter-clockwise polar angle (degrees) of the feet, unwrapped near `ref_deg`.
double angleNear(PlayerState const& p, double ref_deg) {
    Vec3<double> const f = feetMm(p);
    double a = std::atan2(f.y, f.x) * 180.0 / k_pi;
    while (a < ref_deg - 180.0) a += 360.0;
    while (a > ref_deg + 180.0) a -= 360.0;
    return a;
}

TEST(UbdCaveWallsSim, AHeavyAndALightRideTheHighwayThroughEachWallKeepingMostSpeed) {
    GameMap const& map = caveMap();
    constexpr double k_v0 = 20000.0;
    for (double const deg : k_wall_deg) {
        for (suit::SuitType const suit : {suit::SuitType::k_heavy, suit::SuitType::k_light}) {
            double const a0 = rad(deg - 12.0);
            Vec3<double> const t{-std::sin(a0), std::cos(a0), 0.0};
            PlayerState p = skier(
                suit, {k_highway * std::cos(a0), k_highway * std::sin(a0), k_ride_bottom + 50.0},
                {k_v0 * t.x, k_v0 * t.y, 0.0});
            PlayerInputState in;
            in.controls.ski_held = true;
            bool past = false;
            for (int tick = 1; tick <= 900 && !past; ++tick) {
                TickPoint const now =
                    tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
                in.controls.tick = now;
                // The view follows the ring's tangent where the skier is.
                in.controls.view_yaw = yawOf(rad(angleNear(p, deg) + 90.0));
                p.live.vitals.energy = suit::describe(suit).energy;
                p = step(p, in, now, map, freeHeading(), map.structures).state;
                std::string const why = buried(p);
                ASSERT_TRUE(why.empty())
                    << deg << " deg " << suit::name(suit) << " tick " << tick << ": " << why;
                past = angleNear(p, deg) >= deg + 6.0;
            }
            EXPECT_TRUE(past) << deg << " deg " << suit::name(suit) << " ended at "
                              << angleNear(p, deg) << " deg";
            EXPECT_GE(speedMmS(p), 0.7 * k_v0) << deg << " deg " << suit::name(suit);
        }
    }
}

// --- houses and cellars ---

// gen_cave.py's Contract (mm): each house centred 124 m out along its wall, the front's inner face
// 9.7 m from the axis, the cellar floor; the ground hatch 3 m further out than the centre.
constexpr double k_house_at = 124000.0;
constexpr double k_front_inner = 9700.0;
constexpr double k_cellar_floor = 9000.0;
constexpr double k_sides[] = {1.0, -1.0};

// World point `along` out on wall `deg`'s axis and `across` along its normal, at height z.
Vec3<double> wallPoint(double deg, double along, double across, double z) {
    double const c = std::cos(rad(deg));
    double const sn = std::sin(rad(deg));
    return {along * c - across * sn, along * sn + across * c, z};
}

// The feet's coordinate across wall `deg` (along its normal).
double acrossWall(double deg, PlayerState const& p) {
    Vec3<double> const f = feetMm(p);
    return -f.x * std::sin(rad(deg)) + f.y * std::cos(rad(deg));
}

// Steps `p` with `in` for up to `ticks`, energy refilled, failing on a buried tick; stops once
// `done` holds. Returns whether it did.
template <typename Done>
bool runUntil(PlayerState* p, PlayerInputState in, int ticks, Done done, std::string const& what) {
    GameMap const& map = caveMap();
    for (int tick = 1; tick <= ticks; ++tick) {
        TickPoint const now = tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
        in.controls.tick = now;
        p->live.vitals.energy = suit::describe(p->spawn.suit_type).energy;
        *p = step(*p, in, now, map, freeHeading(), map.structures).state;
        std::string const why = buried(*p);
        EXPECT_TRUE(why.empty()) << what << " tick " << tick << ": " << why;
        if (!why.empty()) return false;
        if (done(*p)) return true;
    }
    return false;
}

// Skiing at 5 m/s across wall `deg` toward decreasing `across` when `sg` is +1 (increasing when
// -1).
PlayerInputState skiAcross(double deg, double sg) {
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.view_yaw = yawOf(rad(deg + (sg > 0.0 ? -90.0 : 90.0)));
    return in;
}

TEST(UbdCaveWallsSim, AHeavyAndALightSkiInThroughEachHousesDoor) {
    for (double const deg : k_wall_deg) {
        for (double const sg : k_sides) {
            for (suit::SuitType const suit : {suit::SuitType::k_heavy, suit::SuitType::k_light}) {
                Vec3<double> const v = wallPoint(deg, 0.0, -sg * 5000.0, 0.0);
                PlayerState p = skier(
                    suit, wallPoint(deg, k_house_at, sg * (10000.0 + 4000.0), k_outer_floor + 50.0),
                    v);
                std::string const what = std::to_string(deg) + " deg side " + std::to_string(sg) +
                                         " " + std::string{suit::name(suit)};
                bool const in = runUntil(
                    &p, skiAcross(deg, sg), 400,
                    [&](PlayerState const& q) {
                        return sg * acrossWall(deg, q) <= k_front_inner - 2000.0;
                    },
                    what);
                EXPECT_TRUE(in) << what << " ended " << acrossWall(deg, p) << " mm across";
            }
        }
    }
}

TEST(UbdCaveWallsSim, AHeavyDropsThroughEachGroundHatchOntoTheCellarFloor) {
    for (double const deg : k_wall_deg) {
        for (double const sg : k_sides) {
            PlayerState p = skier(suit::SuitType::k_heavy,
                                  wallPoint(deg, k_house_at + 3000.0, sg * 3500.0, 12000.0), {});
            std::string const what = std::to_string(deg) + " deg side " + std::to_string(sg);
            std::optional<int> below;
            int tick = 0;
            runUntil(
                &p, PlayerInputState{}, 300,
                [&](PlayerState const& q) {
                    ++tick;
                    if (!below && feetMm(q).z < 9300.0) below = tick;
                    return false;
                },
                what);
            EXPECT_TRUE(below.has_value()) << what << " ended at z " << feetMm(p).z;
            EXPECT_NEAR(feetMm(p).z, k_cellar_floor, 60.0) << what;
            EXPECT_TRUE(p.live.body.grounded) << what;
        }
    }
}

TEST(UbdCaveWallsSim, AHeavySkisThroughEachPassageFromOneCellarToTheOther) {
    for (double const deg : k_wall_deg) {
        PlayerState p = skier(suit::SuitType::k_heavy,
                              wallPoint(deg, k_house_at, 6000.0, k_cellar_floor + 50.0),
                              wallPoint(deg, 0.0, -5000.0, 0.0));
        std::string const what = std::to_string(deg) + " deg";
        bool const through = runUntil(
            &p, skiAcross(deg, 1.0), 400,
            [&](PlayerState const& q) { return acrossWall(deg, q) <= -6000.0; }, what);
        EXPECT_TRUE(through) << what << " ended " << acrossWall(deg, p) << " mm across";
    }
}

TEST(UbdCaveWallsSim, SmokeAHeavySkisThroughThePlusXWallsOuterTunnelThroughStepWorld) {
    GameMap const& map = caveMap();
    TunnelRun const run = tunnelRun(0.0, suit::SuitType::k_heavy);
    WorldState w;
    w.rules.constraint = freeHeading();  // the 3D game's free heading, not the 2D slice
    w.agents = {run.start};
    bool through = false;
    for (int tick = 1; tick <= 600 && !through; ++tick) {
        w.agents[0].live.vitals.energy = suit::describe(suit::SuitType::k_heavy).energy;
        PlayerInputState in = run.input;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
        WorldInput input;
        input.agent_inputs = {in};
        w = stepWorld(w, input, map);
        ASSERT_EQ(w.agents.size(), 1u) << tick;
        std::string const why = buried(w.agents[0]);
        ASSERT_TRUE(why.empty()) << "tick " << tick << ": " << why;
        through = acrossMm(run, w.agents[0]) >= k_wall_half + 6000.0;
    }
    Vec3<double> const end = feetMm(w.agents[0]);
    EXPECT_TRUE(through) << "ended " << acrossMm(run, w.agents[0]) << " mm across at " << end.x
                         << "," << end.y << "," << end.z;
}

}  // namespace
}  // namespace unbound
