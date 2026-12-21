/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The shipped maps/ubd_cave.map.ubd's axis walls as a body meets them (gen_cave.py's Contract:
// walls, tunnels, highway). A skiing suit passes each wall's outer tunnel, and a skier on the
// highway's ride bottom passes each wall's highway tunnel keeping most of its speed; on every tick
// its feet are out of the terrain and its body out of every structure. Every suit walks through
// each house (gen_cave.py's Contract: houses, cellars): in at the front door, up the ramp, out onto
// the balcony; down the ramp into the cellar and through the hallway into the other house; and
// back down from the upper floor. The smokes drive the heavy's outer-tunnel run and its walk
// through one wall's cellar hallway through stepWorld, the app's own entry.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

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

// gen_cave.py's Contract (mm): each house's middle 124 m out along its wall, `house_length_m`
// 14 m; the cellar floor.
constexpr double k_house_at = 124000.0;
constexpr double k_house_length = 14000.0;
constexpr double k_cellar_floor = 9000.0;
constexpr double k_upper_floor = 14500.0;
constexpr double k_sides[] = {1.0, -1.0};

// World point (mm) of plan point (a, b) in metres of the house on side `sg` of wall `deg`, at
// height z (mm): u = house_centre_m + house_length_m / 2 - a, v = sg (wall_half_thickness_m + b).
Vec3<double> plan(double deg, double sg, double a_m, double b_m, double z) {
    double const u = k_house_at + 0.5 * k_house_length - a_m * 1000.0;
    double const v = sg * (k_wall_half + b_m * 1000.0);
    double const c = std::cos(rad(deg));
    double const sn = std::sin(rad(deg));
    return {u * c - v * sn, u * sn + v * c, z};
}

double horizontalMm(Vec3<double> const& a, Vec3<double> const& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// One walking leg's input: `move_forward` held, the view turned toward `to` from the feet.
PlayerInputState walkToward(PlayerState const& p, Vec3<double> const& to) {
    Vec3<double> const f = feetMm(p);
    PlayerInputState in;
    in.controls.move_forward = true;
    in.controls.view_yaw = yawOf(std::atan2(to.y - f.y, to.x - f.x));
    return in;
}

// Walks `p` through `legs` in order, each reached within 300 mm horizontally within 1500 ticks,
// energy refilled, failing on a buried tick or a missed leg. Steps through step(), or through
// stepWorld when `through_world` is set, carrying one WorldState across every tick.
bool walk(PlayerState* p, std::vector<Vec3<double>> const& legs, std::string const& what,
          bool through_world = false) {
    GameMap const& map = caveMap();
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents = {*p};
    int tick = 0;
    for (std::size_t leg = 0; leg < legs.size(); ++leg) {
        bool reached = false;
        for (int n = 0; n < 1500 && !reached; ++n) {
            ++tick;
            TickPoint const now =
                tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
            PlayerInputState in = walkToward(*p, legs[leg]);
            in.controls.tick = now;
            p->live.vitals.energy = suit::describe(p->spawn.suit_type).energy;
            if (through_world) {
                w.agents[0] = *p;
                WorldInput input;
                input.agent_inputs = {in};
                w = stepWorld(w, input, map);
                EXPECT_EQ(w.agents.size(), 1u) << what << " tick " << tick;
                if (w.agents.size() != 1u) return false;
                *p = w.agents[0];
            } else {
                *p = step(*p, in, now, map, freeHeading(), map.structures).state;
            }
            std::string const why = buried(*p);
            EXPECT_TRUE(why.empty()) << what << " leg " << leg << " tick " << tick << ": " << why;
            if (!why.empty()) return false;
            reached = horizontalMm(feetMm(*p), legs[leg]) <= 300.0;
        }
        Vec3<double> const f = feetMm(*p);
        EXPECT_TRUE(reached) << what << " missed leg " << leg << ", ended at " << f.x << "," << f.y
                             << "," << f.z;
        if (!reached) return false;
    }
    return true;
}

std::string houseName(double deg, double sg, suit::SuitType suit) {
    return std::to_string(deg) + " deg side " + std::to_string(sg) + " " +
           std::string{suit::name(suit)};
}

// Route A: from outside the front in at the door, up the ramp, along the corridor onto the balcony.
std::vector<Vec3<double>> routeA(double deg, double sg) {
    return {plan(deg, sg, 7.0, 9.0, 0.0), plan(deg, sg, 8.0, 8.8, 0.0),
            plan(deg, sg, 8.0, 1.0, 0.0), plan(deg, sg, 6.0, 1.0, 0.0),
            plan(deg, sg, 6.0, 9.2, 0.0), plan(deg, sg, 6.0, 12.0, 0.0)};
}

// Route B: from the hall onto the landing, down into the cellar, through the hallway under the
// wall into the other house's cellar, up its ramp onto its landing and into its hall.
std::vector<Vec3<double>> routeB(double deg, double sg) {
    return {plan(deg, sg, 6.0, 7.5, 0.0), plan(deg, sg, 6.0, 0.6, 0.0),
            plan(deg, -sg, 6.0, 0.6, 0.0), plan(deg, -sg, 6.0, 7.5, 0.0),
            plan(deg, -sg, 6.0, 9.0, 0.0)};
}

// Route C: from the upper floor to the platform, down the ramp, through the hall and out.
std::vector<Vec3<double>> routeC(double deg, double sg) {
    return {plan(deg, sg, 6.0, 1.0, 0.0), plan(deg, sg, 8.0, 1.0, 0.0),
            plan(deg, sg, 8.0, 8.8, 0.0), plan(deg, sg, 7.0, 9.0, 0.0),
            plan(deg, sg, 7.0, 14.0, 0.0)};
}

TEST(UbdCaveWallsSim, EverySuitWalksInAtEachHousesDoorUpTheRampAndOutOntoTheBalcony) {
    for (double const deg : k_wall_deg) {
        for (double const sg : k_sides) {
            for (suit::SuitType const suit : k_suits) {
                PlayerState p = skier(suit, plan(deg, sg, 7.0, 14.0, k_outer_floor + 50.0), {});
                std::vector<Vec3<double>> const legs = routeA(deg, sg);
                if (!walk(&p, legs, "route A " + houseName(deg, sg, suit))) continue;
                EXPECT_NEAR(feetMm(p).z, k_upper_floor, 100.0)
                    << "route A " << houseName(deg, sg, suit) << " not on the balcony";
            }
        }
    }
}

TEST(UbdCaveWallsSim, EverySuitWalksDownEachCellarThroughTheHallwayAndUpIntoTheOtherHouse) {
    for (double const deg : k_wall_deg) {
        for (double const sg : k_sides) {
            for (suit::SuitType const suit : k_suits) {
                PlayerState p = skier(suit, plan(deg, sg, 6.0, 9.0, k_outer_floor + 50.0), {});
                if (!walk(&p, routeB(deg, sg), "route B " + houseName(deg, sg, suit))) continue;
                EXPECT_GE(feetMm(p).z, k_outer_floor - 100.0)
                    << "route B " << houseName(deg, sg, suit) << " still under the hall's floor";
            }
        }
    }
}

TEST(UbdCaveWallsSim, EverySuitWalksFromEachUpperFloorDownTheRampAndOutOfTheFront) {
    for (double const deg : k_wall_deg) {
        for (double const sg : k_sides) {
            for (suit::SuitType const suit : k_suits) {
                PlayerState p = skier(suit, plan(deg, sg, 6.0, 5.0, k_upper_floor + 50.0), {});
                if (!walk(&p, routeC(deg, sg), "route C " + houseName(deg, sg, suit))) continue;
                EXPECT_NEAR(feetMm(p).z, k_outer_floor, 100.0)
                    << "route C " << houseName(deg, sg, suit) << " not on the outer floor";
            }
        }
    }
}

TEST(UbdCaveWallsSim, AHeavyDroppedDownEachDownChannelLandsOnTheCellarFloor) {
    GameMap const& map = caveMap();
    for (double const deg : k_wall_deg) {
        for (double const sg : k_sides) {
            PlayerState p =
                skier(suit::SuitType::k_heavy, plan(deg, sg, 6.0, 0.5, k_outer_floor + 500.0), {});
            std::string const what = std::to_string(deg) + " deg side " + std::to_string(sg);
            for (int tick = 1; tick <= 300; ++tick) {
                TickPoint const now =
                    tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
                PlayerInputState in;
                in.controls.tick = now;
                p = step(p, in, now, map, freeHeading(), map.structures).state;
                std::string const why = buried(p);
                ASSERT_TRUE(why.empty()) << what << " tick " << tick << ": " << why;
            }
            EXPECT_NEAR(feetMm(p).z, k_cellar_floor, 60.0) << what;
            EXPECT_TRUE(p.live.body.grounded) << what;
        }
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

TEST(UbdCaveWallsSim, SmokeAHeavyWalksThroughThePlusXWallsCellarHallwayThroughStepWorld) {
    PlayerState p =
        skier(suit::SuitType::k_heavy, plan(0.0, 1.0, 6.0, 9.0, k_outer_floor + 50.0), {});
    ASSERT_TRUE(walk(&p, routeB(0.0, 1.0), "route B through stepWorld", true));
    EXPECT_GE(feetMm(p).z, k_outer_floor - 100.0);
}

}  // namespace
}  // namespace unbound
