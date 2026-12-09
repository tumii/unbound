/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A bounded layer pair (MapLayer::pair_bounded) in the sim: pinchDepth ignores the pair outside
// its footprints, and a body of each suit stepped through stepWorld meets the footprint's border as
// a cliff, walks under the hollow part, walks off the top onto the ground outside and drops onto
// that ground through where the pair's stray samples lie.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <functional>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

// 17x17 samples 2 m apart (+-16 m), flat ground at 0. Pair 1..2 is bounded by a square footprint
// with its border at +-7.3 m, off the lattice. Inside the authored square (|x|, |y| <= 8 m) the
// slab is hollow on the west (underside 3 m, top 4 m) and sits on the ground on the east (a 4 m
// cliff); beyond it the pair's samples are wrong (underside 0.5 m, top 20 m), which a column that
// still counted the pair would read as solid.
constexpr std::uint32_t k_n = 17;
constexpr double k_cell_mm = 2000.0;
constexpr double k_authored_mm = 8000.0;
constexpr double k_border_mm = 7300.0;
constexpr double k_hollow_underside_mm = 3000.0;
constexpr double k_slab_top_mm = 4000.0;
constexpr double k_wrong_underside_mm = 500.0;
constexpr double k_wrong_top_mm = 20'000.0;

bool authored(double x_mm, double y_mm) {
    return std::abs(x_mm) <= k_authored_mm && std::abs(y_mm) <= k_authored_mm;
}

double undersideMm(double x_mm, double y_mm) {
    if (!authored(x_mm, y_mm)) return k_wrong_underside_mm;
    if (x_mm <= -2000.0) return k_hollow_underside_mm;
    if (x_mm >= 0.0) return 0.0;
    return k_hollow_underside_mm * (-x_mm / 2000.0);
}

GameMap boundedSlab() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    auto const layer = [](std::function<double(double, double)> const& h) {
        return map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, h);
    };
    map.layers.push_back(layer([](double, double) { return 0.0; }));
    map.layers.push_back(layer(undersideMm));
    map.layers.push_back(
        layer([](double x, double y) { return authored(x, y) ? k_slab_top_mm : k_wrong_top_mm; }));
    map.layers[1].pair_bounded = true;

    Region footprint;
    footprint.shape = RegionShape::k_polygon;
    footprint.sign = RegionSign::k_solid;
    footprint.extent = RegionExtent::k_layer_gap;
    footprint.base_layer = 1;
    footprint.first_point = 0;
    footprint.point_count = 4;
    map.region_points = {{-k_border_mm, -k_border_mm},
                         {k_border_mm, -k_border_mm},
                         {k_border_mm, k_border_mm},
                         {-k_border_mm, k_border_mm}};
    map.regions.push_back(footprint);
    buildRegionIndex(&map);
    return map;
}

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

double heightMm(suit::SuitType type) { return suitCapsule(type).heightMm().numerical_value_in(mm); }
double radiusMm(suit::SuitType type) { return suitCapsule(type).radiusMm().numerical_value_in(mm); }

// --- pinchDepth ---------------------------------------------------------------

TEST(LayerPairBoundedPinch, OutsideTheFootprintAStrayLowCeilingDoesNotPinch) {
    GameMap const map = boundedSlab();
    for (suit::SuitType const type : k_suits) {
        MilliMeterF64 const height = suitCapsule(type).heightMm();
        ASSERT_GT(height, k_wrong_underside_mm * mm);
        for (double const x : {-12'000.0, 12'000.0}) {
            EXPECT_QUANTITY_EQ(0.0 * mm, pinchDepth(map, 0, x * mm, 0.0 * mm, height, 0.0 * mm))
                << x;
        }
    }
}

TEST(LayerPairBoundedPinch, InsideTheFootprintALowCeilingStillPinches) {
    GameMap const map = boundedSlab();
    constexpr double k_x_mm = -1000.0;  // underside at half the hollow height
    for (suit::SuitType const type : k_suits) {
        MilliMeterF64 const height = suitCapsule(type).heightMm();
        ASSERT_GT(height, undersideMm(k_x_mm, 0.0) * mm);
        EXPECT_GT(pinchDepth(map, 0, k_x_mm * mm, 0.0 * mm, height, 0.0 * mm), 0.0 * mm);
    }
}

// --- smoke through stepWorld ----------------------------------------------------

constexpr std::uint64_t k_id = 1;

PlayerState agentAt(suit::SuitType type, double x_mm, double z_mm) {
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = type;
    p.live.vitals.energy = suit::describe(type).energy;
    p.live.vitals.armor = suit::describe(type).armor;
    Vec3Point<ExactLength> const feet{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                      exactLengthFromMm(std::llround(z_mm))};
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    return p;
}

double xMm(PlayerState const& p) {
    return static_cast<double>(toMillimeters(p.live.body.position.x));
}
double zMm(PlayerState const& p) {
    return static_cast<double>(toMillimeters(p.live.body.position.z));
}

// The default movement constraint clamps to the origin/+x slice: right is +x, left is -x.
WorldInput walkInput(int direction) {
    WorldInput in;
    PlayerInputState input;
    input.controls.move_right = direction > 0;
    input.controls.move_left = direction < 0;
    in.agent_inputs.assign(1, input);
    return in;
}

int ticksFor(double seconds) {
    return static_cast<int>(seconds * 1e9 / static_cast<double>(k_physics_tick_ns));
}

// The body's axis column at several heights over its own extent: never inside solid.
void expectNotInsideSolid(GameMap const& map, PlayerState const& p, char const* what, int tick) {
    double const h = heightMm(p.spawn.suit_type);
    for (double const f : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        double const z = zMm(p) + f * h;
        EXPECT_FALSE(insideSolid(map, xMm(p) * mm, 0.0 * mm, z * mm, k_ground_epsilon_mm * mm))
            << what << " tick " << tick << " x " << xMm(p) << " z " << z;
    }
}

// Steps `w` under `input` for at most `ticks`, checking every tick, until `done` holds.
template <typename Done>
WorldState run(WorldState w, GameMap const& map, WorldInput const& input, int ticks,
               char const* what, Done done) {
    for (int t = 0; t < ticks; ++t) {
        w = stepWorld(w, input, map);
        if (w.agents.size() != 1) {
            ADD_FAILURE() << what << ": agent gone at tick " << t;
            return w;
        }
        expectNotInsideSolid(map, w.agents[0], what, t);
        if (done(w.agents[0])) return w;
    }
    return w;
}

// How far a stopped walker may sit from the cliff face: one tick of travel at the top running
// speed, the most a single step can carry it past or short of the contact.
constexpr double k_one_run_tick_mm = (k_run_top_speed * k_physics_tick).numerical_value_in(mm);

TEST(LayerPairBoundedSmoke, WalkingIntoTheBorderCliffStopsOneRadiusOut) {
    GameMap const map = boundedSlab();
    for (suit::SuitType const type : k_suits) {
        WorldState w;
        w.agents.push_back(agentAt(type, 12'000.0, 0.0));
        w = run(w, map, walkInput(-1), ticksFor(8.0), "cliff",
                [](PlayerState const&) { return false; });
        PlayerState const& p = w.agents.at(0);
        EXPECT_NEAR(xMm(p), k_border_mm + radiusMm(type), k_one_run_tick_mm)
            << static_cast<int>(type);
        EXPECT_NEAR(zMm(p), 0.0, k_ground_epsilon_mm) << static_cast<int>(type);
    }
}

TEST(LayerPairBoundedSmoke, WalkingUnderTheHollowPartAndBackOut) {
    GameMap const map = boundedSlab();
    for (suit::SuitType const type : k_suits) {
        ASSERT_LT(heightMm(type), k_hollow_underside_mm);
        WorldState w;
        w.agents.push_back(agentAt(type, -12'000.0, 0.0));
        w = run(w, map, walkInput(1), ticksFor(8.0), "under, in",
                [](PlayerState const& p) { return xMm(p) > -4000.0; });
        ASSERT_GT(xMm(w.agents.at(0)), -4000.0) << static_cast<int>(type);
        EXPECT_NEAR(zMm(w.agents[0]), 0.0, k_ground_epsilon_mm);
        w = run(w, map, walkInput(-1), ticksFor(8.0), "under, out",
                [](PlayerState const& p) { return xMm(p) < -11'000.0; });
        EXPECT_LT(xMm(w.agents.at(0)), -11'000.0) << static_cast<int>(type);
        EXPECT_NEAR(zMm(w.agents[0]), 0.0, k_ground_epsilon_mm);
    }
}

TEST(LayerPairBoundedSmoke, WalkingOffTheTopLandsOnTheGroundOutside) {
    GameMap const map = boundedSlab();
    for (suit::SuitType const type : k_suits) {
        WorldState w;
        w.agents.push_back(agentAt(type, 5000.0, k_slab_top_mm));
        // Clear of the rim by more than a radius: the footprint no longer overhangs the slab.
        double const clear_mm = k_border_mm + radiusMm(type) + 100.0;
        w = run(
            w, map, walkInput(1), ticksFor(8.0), "off the top",
            [clear_mm](PlayerState const& p) { return xMm(p) > clear_mm && p.live.body.grounded; });
        PlayerState const& p = w.agents.at(0);
        EXPECT_GT(xMm(p), clear_mm) << static_cast<int>(type);
        EXPECT_TRUE(p.live.body.grounded) << static_cast<int>(type);
        EXPECT_NEAR(zMm(p), 0.0, k_ground_epsilon_mm) << static_cast<int>(type);
    }
}

TEST(LayerPairBoundedSmoke, DroppingOutsideLandsOnTheGround) {
    GameMap const map = boundedSlab();
    for (suit::SuitType const type : k_suits) {
        WorldState w;
        // Between the stray underside and top samples, where the pair would be solid if counted.
        w.agents.push_back(agentAt(type, 12'000.0, 6000.0));
        WorldInput idle;
        idle.agent_inputs.assign(1, PlayerInputState{});
        w = run(w, map, idle, ticksFor(8.0), "drop",
                [](PlayerState const& p) { return p.live.body.grounded; });
        PlayerState const& p = w.agents.at(0);
        EXPECT_TRUE(p.live.body.grounded) << static_cast<int>(type);
        EXPECT_NEAR(zMm(p), 0.0, k_ground_epsilon_mm) << static_cast<int>(type);
        EXPECT_NEAR(xMm(p), 12'000.0, 1.0) << static_cast<int>(type);
    }
}

}  // namespace
}  // namespace unbound
