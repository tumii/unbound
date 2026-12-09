/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Every suit through the rabbit_hole tunnels on the real maps/ubd_rabbit_hole.map.ubd: the main W-E
// tunnel and both N-S cross tunnels, end to end both ways, holding move_forward along the axis,
// never buried and ending back on the hill surface; a body dropped down the shaft lands at the
// flag stand. The smoke case walks the main tunnel through stepWorld, the path the game runs.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

constexpr TickPoint k_step_now = tickFromNanos(k_physics_tick_ns);
constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};
constexpr std::size_t k_tunnel_ceiling_layer = 1;
constexpr std::size_t k_surface_layer = 2;

GameMap const& rabbitHole() {
    static GameMap const k_map = loadMap("maps/ubd_rabbit_hole.map.ubd");
    return k_map;
}

int ticksFor(double seconds) {
    return static_cast<int>(std::lround(seconds / k_physics_tick.numerical_value_in(s)));
}

double layerMm(std::size_t layer, double x_mm, double y_mm) {
    return layerSurfaceAt(rabbitHole(), layer, x_mm * mm, y_mm * mm)
        .height_mm.numerical_value_in(mm);
}

double xMm(PlayerState const& st) {
    return static_cast<double>(toMillimeters(st.live.body.position.x));
}
double yMm(PlayerState const& st) {
    return static_cast<double>(toMillimeters(st.live.body.position.y));
}
double zMm(PlayerState const& st) {
    return static_cast<double>(toMillimeters(st.live.body.position.z));
}

PlayerState makeAgent(suit::SuitType t, double x_mm, double y_mm, double z_mm) {
    PlayerState st;
    st.spawn.agent_id = 1;
    st.spawn.suit_type = t;
    st.live.vitals.energy = suit::describe(t).energy;
    st.live.vitals.armor = suit::describe(t).armor;
    st.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                                   exactLengthFromMm(std::llround(y_mm)),
                                                   exactLengthFromMm(std::llround(z_mm))};
    st.live.body.prev_position = st.live.body.position;
    return st;
}

bool centreBuried(suit::SuitType t, PlayerState const& st) {
    double const centre = zMm(st) + suitCapsule(t).heightMm().numerical_value_in(mm) / 2.0;
    return insideSolid(rabbitHole(), xMm(st) * mm, yMm(st) * mm, centre * mm,
                       k_ground_epsilon_mm * mm);
}

std::uint16_t yawOf(double turns) {
    return static_cast<std::uint16_t>(std::llround(turns * k_angle_units_per_turn) & 0xffff);
}

struct Walk {
    char const* name;
    double x0_mm, y0_mm;
    double dir_x, dir_y;  // unit axis direction of travel
    double goal_mm;       // the coordinate along the axis to pass
};

std::string describe(Walk const& w, suit::SuitType t) {
    return std::string(w.name) + " suit " + std::to_string(static_cast<int>(t));
}

double alongAxis(Walk const& w, PlayerState const& st) {
    return w.dir_x * xMm(st) + w.dir_y * yMm(st);
}

double walkYawTurns(Walk const& w) { return std::atan2(w.dir_y, w.dir_x) / (2.0 * M_PI); }

// The covered stretch of a tunnel, as a band of |coordinate along the walk axis| (the contract's
// 12 < |x| < 64 m on the main tunnel, 5 < |y| < 19.5 m on the cross tunnels).
struct Covered {
    double lo_mm, hi_mm;
};

// Walks `w` holding move_forward (and ski when `ski`): never buried, reaches the goal within 160 s.
// With `covered`, the body must pass below layer 1 (under the slab) somewhere on that stretch;
// with `end_on_surface`, it must end on layer 2.
void expectWalkCompletes(Walk const& w, suit::SuitType t, std::optional<Covered> covered,
                         bool end_on_surface = true, bool ski = false) {
    std::string const what = describe(w, t) + (ski ? " skiing" : " walking");
    PlayerState st = makeAgent(t, w.x0_mm, w.y0_mm, layerMm(k_surface_layer, w.x0_mm, w.y0_mm));
    PlayerInputState in;
    in.controls.move_forward = true;
    in.controls.ski_held = ski;
    in.controls.view_yaw = yawOf(walkYawTurns(w));
    int const limit = ticksFor(160.0);
    bool reached = false;
    bool under_slab = false;
    for (int tick = 0; tick < limit && !reached; ++tick) {
        st = step(st, in, k_step_now, rabbitHole(), freeHeading()).state;
        ASSERT_FALSE(centreBuried(t, st)) << what << " buried at tick " << tick << " (" << xMm(st)
                                          << ", " << yMm(st) << ", " << zMm(st) << ")";
        if (covered.has_value()) {
            double const a = std::abs(alongAxis(w, st));
            if (a > covered->lo_mm && a < covered->hi_mm &&
                zMm(st) < layerMm(k_tunnel_ceiling_layer, xMm(st), yMm(st))) {
                under_slab = true;
            }
        }
        reached = alongAxis(w, st) > w.goal_mm;
    }
    ASSERT_TRUE(reached) << what << " stopped at (" << xMm(st) << ", " << yMm(st) << ", " << zMm(st)
                         << ")";
    if (covered.has_value()) EXPECT_TRUE(under_slab) << what << " never passed under the slab";
    if (end_on_surface) {
        EXPECT_NEAR(zMm(st), layerMm(k_surface_layer, xMm(st), yMm(st)), 100.0)
            << what << " not on the surface at (" << xMm(st) << ", " << yMm(st) << ")";
    }
}

constexpr Covered k_main_covered{12000.0, 64000.0};
constexpr Covered k_cross_covered{5000.0, 19500.0};

constexpr Walk k_main_west{"main tunnel east to west", 112000.0, 0.0, -1.0, 0.0, 107000.0};
constexpr Walk k_main_east{"main tunnel west to east", -112000.0, 0.0, 1.0, 0.0, 107000.0};

TEST(RabbitHoleWalkTest, EverySuitWalksTheMainTunnelEndToEndBothWays) {
    for (suit::SuitType const t : k_suits) {
        expectWalkCompletes(k_main_west, t, k_main_covered);
        expectWalkCompletes(k_main_east, t, k_main_covered);
    }
}

TEST(RabbitHoleWalkTest, EverySuitWalksBothCrossTunnelsEndToEndBothWays) {
    for (double const x : {-50000.0, 50000.0}) {
        Walk const south{
            x < 0 ? "west cross tunnel north to south" : "east cross tunnel north to south",
            x,
            47500.0,
            0.0,
            -1.0,
            42500.0};
        Walk const north{
            x < 0 ? "west cross tunnel south to north" : "east cross tunnel south to north",
            x,
            -47500.0,
            0.0,
            1.0,
            42500.0};
        for (suit::SuitType const t : k_suits) {
            expectWalkCompletes(south, t, k_cross_covered);
            expectWalkCompletes(north, t, k_cross_covered);
        }
    }
}

// The bounding box of the trench region (a polygon void) containing plan point (x, y).
struct Box {
    double lo_x, hi_x, lo_y, hi_y;
};
std::optional<Box> trenchAt(double x_mm, double y_mm) {
    GameMap const& map = rabbitHole();
    for (Region const& r : map.regions) {
        if (r.shape != RegionShape::k_polygon || r.point_count == 0) continue;
        Box b{1e300, -1e300, 1e300, -1e300};
        for (std::uint32_t i = 0; i < r.point_count; ++i) {
            RegionPoint const& v = map.region_points[r.first_point + i];
            b.lo_x = std::min(b.lo_x, v.x_mm);
            b.hi_x = std::max(b.hi_x, v.x_mm);
            b.lo_y = std::min(b.lo_y, v.y_mm);
            b.hi_y = std::max(b.hi_y, v.y_mm);
        }
        if (x_mm >= b.lo_x && x_mm <= b.hi_x && y_mm >= b.lo_y && y_mm <= b.hi_y) return b;
    }
    return std::nullopt;
}

// Into a trench mouth off its centreline, close to the mouth corners where layer 2 is raised one
// quantum: from 12 m outside the mouth edge to 1 m short of the portal edge, walking and skiing.
TEST(RabbitHoleWalkTest, EverySuitEntersTheMainTrenchMouthNearItsCorners) {
    for (double const y : {-4500.0, 4500.0}) {
        std::optional<Box> const trench = trenchAt(80000.0, y);  // the east trench
        ASSERT_TRUE(trench.has_value()) << "no trench on y = " << y;
        Walk const w{y < 0 ? "east trench mouth y = -4.5 m" : "east trench mouth y = +4.5 m",
                     trench->hi_x + 12000.0,
                     y,
                     -1.0,
                     0.0,
                     -(trench->lo_x + 1000.0)};
        for (suit::SuitType const t : k_suits) {
            for (bool const ski : {false, true}) {
                expectWalkCompletes(w, t, std::nullopt, /*end_on_surface=*/false, ski);
            }
        }
    }
}

TEST(RabbitHoleWalkTest, EverySuitEntersACrossTrenchMouthNearItsCorner) {
    std::optional<Box> const trench = trenchAt(47500.0, 25000.0);  // the north-east trench
    ASSERT_TRUE(trench.has_value());
    Walk const w{"north-east trench mouth x = 47.5 m",
                 47500.0,
                 trench->hi_y + 12000.0,
                 0.0,
                 -1.0,
                 -(trench->lo_y + 1000.0)};
    for (suit::SuitType const t : k_suits) {
        for (bool const ski : {false, true}) {
            expectWalkCompletes(w, t, std::nullopt, /*end_on_surface=*/false, ski);
        }
    }
}

TEST(RabbitHoleWalkTest, EverySuitDroppedDownTheShaftComesToRestAtTheFlagStand) {
    ASSERT_EQ(rabbitHole().objectives.size(), 1u);
    double const flag_z = rabbitHole().objectives.front().z_mm;
    for (suit::SuitType const t : k_suits) {
        PlayerState st = makeAgent(t, 0.0, 0.0, 33000.0);
        for (int tick = 0; tick < ticksFor(10.0); ++tick) {
            st = step(st, PlayerInputState{}, k_step_now, rabbitHole(), freeHeading()).state;
            ASSERT_FALSE(centreBuried(t, st))
                << "suit " << static_cast<int>(t) << " buried at tick " << tick;
        }
        EXPECT_GE(zMm(st), flag_z - 1.0) << "suit " << static_cast<int>(t);
        EXPECT_LE(zMm(st), flag_z + 300.0) << "suit " << static_cast<int>(t);
    }
}

// The skate pit in the +x, +y quadrant (the pits are mirror images), and its plan centre: the
// middle of its vertices' bounding box.
struct PitAim {
    Region const* region;
    double cx_mm, cy_mm;
};
std::optional<PitAim> northEastPit() {
    GameMap const& map = rabbitHole();
    for (Region const& r : map.regions) {
        if (r.extent != RegionExtent::k_z_span || r.point_count == 0) continue;
        double lo_x = 1e300, hi_x = -1e300, lo_y = 1e300, hi_y = -1e300;
        for (std::uint32_t i = 0; i < r.point_count; ++i) {
            RegionPoint const& v = rabbitHole().region_points[r.first_point + i];
            lo_x = std::min(lo_x, v.x_mm);
            hi_x = std::max(hi_x, v.x_mm);
            lo_y = std::min(lo_y, v.y_mm);
            hi_y = std::max(hi_y, v.y_mm);
        }
        PitAim const p{&r, (lo_x + hi_x) / 2.0, (lo_y + hi_y) / 2.0};
        if (p.cx_mm > 0.0 && p.cy_mm > 0.0) return p;
    }
    return std::nullopt;
}

constexpr double k_pit_run_up_mm = 20000.0;  // start this far outside the pit centre
constexpr double k_pit_inside_mm = 1000.0;   // the feet count as in once this deep past the rim
constexpr double k_pit_entry_s = 3.0;

// Feet at least k_pit_inside_mm past the rim along the run: inside the polygon, and so is the
// point that far back towards the start.
bool pastTheRim(PitAim const& pit, double x_mm, double y_mm) {
    GameMap const& map = rabbitHole();
    return pointInRegionFootprint(map, *pit.region, x_mm, y_mm) &&
           pointInRegionFootprint(map, *pit.region, x_mm, y_mm + k_pit_inside_mm);
}

// From the pad 20 m north of the pit centre, skiing south at x = c_x, every suit's
// feet pass 1 m inside the pit within 3 s; the rim does not hold it.
TEST(RabbitHoleWalkTest, EverySuitSkiingFromItsPadCrossesTheSkatePitRim) {
    std::optional<PitAim> const pit = northEastPit();
    ASSERT_TRUE(pit.has_value());
    double const x0 = pit->cx_mm, y0 = pit->cy_mm + k_pit_run_up_mm;
    ASSERT_FALSE(pointInRegionFootprint(rabbitHole(), *pit->region, x0, y0));
    for (suit::SuitType const t : k_suits) {
        PlayerState st = makeAgent(t, x0, y0, layerMm(k_surface_layer, x0, y0));
        PlayerInputState in;
        in.controls.move_forward = true;
        in.controls.ski_held = true;
        in.controls.view_yaw = yawOf(-0.25);  // facing -y
        bool in_pit = false;
        for (int tick = 0; tick < ticksFor(k_pit_entry_s) && !in_pit; ++tick) {
            st = step(st, in, k_step_now, rabbitHole(), freeHeading()).state;
            ASSERT_FALSE(centreBuried(t, st)) << "suit " << static_cast<int>(t) << " buried";
            in_pit = pastTheRim(*pit, xMm(st), yMm(st));
        }
        EXPECT_TRUE(in_pit) << "suit " << static_cast<int>(t) << " held at (" << xMm(st) << ", "
                            << yMm(st) << ", " << zMm(st) << ")";
    }
}

// Smoke: a medium suit skis from its pad into the north-east skate pit through stepWorld.
TEST(RabbitHoleWalkTest, SmokeMediumSuitSkisIntoASkatePitThroughStepWorld) {
    std::optional<PitAim> const pit = northEastPit();
    ASSERT_TRUE(pit.has_value());
    double const x0 = pit->cx_mm, y0 = pit->cy_mm + k_pit_run_up_mm;
    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(
        makeAgent(suit::SuitType::k_medium, x0, y0, layerMm(k_surface_layer, x0, y0)));
    PlayerInputState in;
    in.controls.move_forward = true;
    in.controls.ski_held = true;
    in.controls.view_yaw = yawOf(-0.25);
    WorldInput input;
    input.agent_inputs = {in};
    bool in_pit = false;
    for (int tick = 0; tick < ticksFor(k_pit_entry_s) && !in_pit; ++tick) {
        world = stepWorld(world, input, rabbitHole());
        ASSERT_EQ(world.agents.size(), 1u);
        in_pit = pastTheRim(*pit, xMm(world.agents[0]), yMm(world.agents[0]));
    }
    PlayerState const& st = world.agents[0];
    EXPECT_TRUE(in_pit) << "held at (" << xMm(st) << ", " << yMm(st) << ", " << zMm(st) << ")";
}

// Smoke: the main tunnel end to end through stepWorld, the entry point the game steps.
TEST(RabbitHoleWalkTest, SmokeMediumSuitWalksTheMainTunnelThroughStepWorld) {
    constexpr suit::SuitType k_suit = suit::SuitType::k_medium;
    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(makeAgent(k_suit, k_main_west.x0_mm, 0.0,
                                     layerMm(k_surface_layer, k_main_west.x0_mm, 0.0)));
    PlayerInputState in;
    in.controls.move_forward = true;
    in.controls.view_yaw = yawOf(walkYawTurns(k_main_west));
    WorldInput input;
    input.agent_inputs = {in};
    bool reached = false;
    for (int tick = 0; tick < ticksFor(160.0) && !reached; ++tick) {
        world = stepWorld(world, input, rabbitHole());
        ASSERT_EQ(world.agents.size(), 1u);
        ASSERT_FALSE(centreBuried(k_suit, world.agents[0])) << "buried at tick " << tick;
        reached = alongAxis(k_main_west, world.agents[0]) > k_main_west.goal_mm;
    }
    PlayerState const& st = world.agents[0];
    ASSERT_TRUE(reached) << "stopped at (" << xMm(st) << ", " << yMm(st) << ", " << zMm(st) << ")";
    EXPECT_NEAR(zMm(st), layerMm(k_surface_layer, xMm(st), yMm(st)), 100.0);
}

// Beside the main +x mouth, on the rock outside its y = 5 m edge: a void never pushes a body
// standing outside its footprint, so a body there neither slides into the mouth nor drifts.
constexpr double k_mouth_edge_y_mm = 5000.0;

TEST(RabbitHoleEdgeTest, EverySuitStandingBesideTheMainMouthEdgeStaysPut) {
    for (suit::SuitType const t : k_suits) {
        for (double const x : {80000.0, 85000.0, 90000.0, 95000.0}) {
            for (double const y0 : {5100.0, 5500.0}) {
                std::string const what = "suit " + std::to_string(static_cast<int>(t)) + " at (" +
                                         std::to_string(x) + ", " + std::to_string(y0) + ")";
                PlayerState st = makeAgent(t, x, y0, layerMm(k_surface_layer, x, y0));
                for (int tick = 0; tick < ticksFor(3.0); ++tick) {
                    st =
                        step(st, PlayerInputState{}, k_step_now, rabbitHole(), freeHeading()).state;
                }
                EXPECT_NEAR(yMm(st), y0, 50.0) << what;
                EXPECT_NEAR(zMm(st), layerMm(k_surface_layer, xMm(st), yMm(st)), 100.0) << what;
            }
        }
    }
}

TEST(RabbitHoleEdgeTest, EverySuitWalkingAlongTheMainMouthEdgeNeverCrossesIt) {
    for (suit::SuitType const t : k_suits) {
        for (double const y0 : {5300.0, 5500.0, 6000.0, 7000.0}) {
            std::string const what =
                "suit " + std::to_string(static_cast<int>(t)) + " y0 " + std::to_string(y0);
            PlayerState st = makeAgent(t, 99000.0, y0, layerMm(k_surface_layer, 99000.0, y0));
            PlayerInputState in;
            in.controls.move_forward = true;
            in.controls.view_yaw = yawOf(0.5);  // facing -x, toward the hood
            bool reached = false;
            for (int tick = 0; tick < ticksFor(60.0) && !reached; ++tick) {
                st = step(st, in, k_step_now, rabbitHole(), freeHeading()).state;
                ASSERT_GE(yMm(st), k_mouth_edge_y_mm)
                    << what << " crossed the edge at tick " << tick << " x " << xMm(st);
                reached = xMm(st) < 72000.0;
            }
            EXPECT_TRUE(reached) << what << " stopped at x " << xMm(st);
        }
    }
}

// Smoke: along the main mouth's edge through stepWorld, ending on layer 2 beside the mouth.
TEST(RabbitHoleEdgeTest, SmokeMediumSuitWalksAlongTheMainMouthEdgeThroughStepWorld) {
    constexpr suit::SuitType k_suit = suit::SuitType::k_medium;
    constexpr double k_y0 = 5500.0;
    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(
        makeAgent(k_suit, 99000.0, k_y0, layerMm(k_surface_layer, 99000.0, k_y0)));
    PlayerInputState in;
    in.controls.move_forward = true;
    in.controls.view_yaw = yawOf(0.5);
    WorldInput input;
    input.agent_inputs = {in};
    bool reached = false;
    for (int tick = 0; tick < ticksFor(60.0) && !reached; ++tick) {
        world = stepWorld(world, input, rabbitHole());
        ASSERT_EQ(world.agents.size(), 1u);
        ASSERT_GE(yMm(world.agents[0]), k_mouth_edge_y_mm) << "crossed the edge at tick " << tick;
        reached = xMm(world.agents[0]) < 72000.0;
    }
    PlayerState const& st = world.agents[0];
    ASSERT_TRUE(reached) << "stopped at (" << xMm(st) << ", " << yMm(st) << ", " << zMm(st) << ")";
    EXPECT_GE(yMm(st), k_mouth_edge_y_mm);
    EXPECT_NEAR(zMm(st), layerMm(k_surface_layer, xMm(st), yMm(st)), 100.0);
}

}  // namespace
}  // namespace unbound
