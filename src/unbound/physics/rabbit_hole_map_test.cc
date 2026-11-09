// Every suit through the rabbit_hole tunnels on the real maps/rabbit_hole.fpsmap: the main W-E
// tunnel and both N-S cross tunnels, end to end both ways, holding move_forward along the axis,
// never buried and ending back on the hill surface; a body dropped down the shaft lands at the
// flag stand. The smoke case walks the main tunnel through stepWorld, the path the game runs.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <string>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"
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
constexpr std::size_t k_surface_layer = 2;

GameMap const& rabbitHole() {
    static GameMap const k_map = loadMap("maps/rabbit_hole.fpsmap");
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

void expectWalkCompletes(Walk const& w, suit::SuitType t) {
    std::string const what = describe(w, t);
    PlayerState st = makeAgent(t, w.x0_mm, w.y0_mm, layerMm(k_surface_layer, w.x0_mm, w.y0_mm));
    PlayerInputState in;
    in.controls.move_forward = true;
    in.controls.view_yaw = yawOf(walkYawTurns(w));
    int const limit = ticksFor(80.0);
    bool reached = false;
    for (int tick = 0; tick < limit && !reached; ++tick) {
        st = step(st, in, k_step_now, rabbitHole(), freeHeading()).state;
        ASSERT_FALSE(centreBuried(t, st)) << what << " buried at tick " << tick << " (" << xMm(st)
                                          << ", " << yMm(st) << ", " << zMm(st) << ")";
        reached = alongAxis(w, st) > w.goal_mm;
    }
    ASSERT_TRUE(reached) << what << " stopped at (" << xMm(st) << ", " << yMm(st) << ", " << zMm(st)
                         << ")";
    EXPECT_NEAR(zMm(st), layerMm(k_surface_layer, xMm(st), yMm(st)), 100.0)
        << what << " not on the surface at (" << xMm(st) << ", " << yMm(st) << ")";
}

constexpr Walk k_main_west{"main tunnel east to west", 62000.0, 0.0, -1.0, 0.0, 57000.0};
constexpr Walk k_main_east{"main tunnel west to east", -62000.0, 0.0, 1.0, 0.0, 57000.0};

TEST(RabbitHoleWalkTest, EverySuitWalksTheMainTunnelEndToEndBothWays) {
    for (suit::SuitType const t : k_suits) {
        expectWalkCompletes(k_main_west, t);
        expectWalkCompletes(k_main_east, t);
    }
}

TEST(RabbitHoleWalkTest, EverySuitWalksBothCrossTunnelsEndToEndBothWays) {
    for (double const x : {-25000.0, 25000.0}) {
        Walk const south{
            x < 0 ? "west cross tunnel north to south" : "east cross tunnel north to south",
            x,
            35000.0,
            0.0,
            -1.0,
            30000.0};
        Walk const north{
            x < 0 ? "west cross tunnel south to north" : "east cross tunnel south to north",
            x,
            -35000.0,
            0.0,
            1.0,
            30000.0};
        for (suit::SuitType const t : k_suits) {
            expectWalkCompletes(south, t);
            expectWalkCompletes(north, t);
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

// Smoke: the main tunnel end to end through stepWorld, the entry point the game steps.
TEST(RabbitHoleWalkTest, SmokeMediumSuitWalksTheMainTunnelThroughStepWorld) {
    constexpr suit::SuitType k_suit = suit::SuitType::k_medium;
    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(
        makeAgent(k_suit, k_main_west.x0_mm, 0.0, layerMm(k_surface_layer, 62000.0, 0.0)));
    PlayerInputState in;
    in.controls.move_forward = true;
    in.controls.view_yaw = yawOf(walkYawTurns(k_main_west));
    WorldInput input;
    input.agent_inputs = {in};
    bool reached = false;
    for (int tick = 0; tick < ticksFor(80.0) && !reached; ++tick) {
        world = stepWorld(world, input, rabbitHole());
        ASSERT_EQ(world.agents.size(), 1u);
        ASSERT_FALSE(centreBuried(k_suit, world.agents[0])) << "buried at tick " << tick;
        reached = alongAxis(k_main_west, world.agents[0]) > k_main_west.goal_mm;
    }
    PlayerState const& st = world.agents[0];
    ASSERT_TRUE(reached) << "stopped at (" << xMm(st) << ", " << yMm(st) << ", " << zMm(st) << ")";
    EXPECT_NEAR(zMm(st), layerMm(k_surface_layer, xMm(st), yMm(st)), 100.0);
}

}  // namespace
}  // namespace unbound
