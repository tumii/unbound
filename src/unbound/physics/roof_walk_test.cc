/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// pinchDepth's over-the-slab zero case: a body whose lowest point is on the upper half of the slab
// that closes the void passes over it, below the middle the positive depth stands; the other zero
// cases are unchanged. Then the tunnel shape through stepWorld: a bounded pair whose floor layer
// dives inside the footprint under a slab continuing the outside surface is walkable on top, and
// its closing wedge still stops a body walking inside the void.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>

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

constexpr std::uint32_t k_n = 9;
constexpr double k_cell_mm = 2000.0;

GameMap flatLayers(std::initializer_list<double> heights_mm) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    for (double const h : heights_mm) {
        map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm,
                                                             [h](double, double) { return h; }));
    }
    buildRegionIndex(&map);
    return map;
}

// A void 0..1000 mm closed by a slab 1000..3000 mm (middle 2000 mm); a 2000 mm body does not fit.
constexpr double k_floor_mm = 0.0;
constexpr double k_slab_bottom_mm = 1000.0;
constexpr double k_slab_top_mm = 3000.0;
constexpr double k_slab_middle_mm = (k_slab_bottom_mm + k_slab_top_mm) / 2.0;
constexpr double k_body_mm = 2000.0;
constexpr double k_raw_depth_mm = k_body_mm - (k_slab_bottom_mm - k_floor_mm);

MilliMeterF64 pinchAt(GameMap const& map, double bottom_mm, double body_mm = k_body_mm) {
    return pinchDepth(map, 0, 1000.0 * mm, -1000.0 * mm, body_mm * mm, bottom_mm * mm);
}

GameMap slabOverVoid() { return flatLayers({k_floor_mm, k_slab_bottom_mm, k_slab_top_mm}); }

TEST(RoofWalkPinch, FixtureHasAPositiveRawDepth) { ASSERT_GT(k_raw_depth_mm, 0.0); }

TEST(RoofWalkPinch, ABodyStandingOnTheSlabsTopIsNotPinched) {
    EXPECT_QUANTITY_EQ(0.0 * mm, pinchAt(slabOverVoid(), k_slab_top_mm));
}

TEST(RoofWalkPinch, ABodyAboveTheSlabIsNotPinched) {
    EXPECT_QUANTITY_EQ(0.0 * mm, pinchAt(slabOverVoid(), k_slab_top_mm + 5000.0));
}

TEST(RoofWalkPinch, ABodyInsideTheSlabAboveItsMiddleIsNotPinched) {
    EXPECT_QUANTITY_EQ(0.0 * mm, pinchAt(slabOverVoid(), k_slab_middle_mm + 500.0));
}

TEST(RoofWalkPinch, ABodyInsideTheSlabBelowItsMiddleIsPinchedByTheRawDepth) {
    EXPECT_QUANTITY_EQ(k_raw_depth_mm * mm, pinchAt(slabOverVoid(), k_slab_middle_mm - 500.0));
}

TEST(RoofWalkPinch, ABodyInTheVoidUnderTheSlabIsPinchedByTheRawDepth) {
    EXPECT_QUANTITY_EQ(k_raw_depth_mm * mm, pinchAt(slabOverVoid(), k_floor_mm));
}

TEST(RoofWalkPinch, OneMillimetreAboveTheMiddleIsNotPinched) {
    EXPECT_QUANTITY_EQ(0.0 * mm, pinchAt(slabOverVoid(), k_slab_middle_mm + 1.0));
}

TEST(RoofWalkPinch, ExactlyAtTheMiddleIsNotPinched) {
    EXPECT_QUANTITY_EQ(0.0 * mm, pinchAt(slabOverVoid(), k_slab_middle_mm));
}

TEST(RoofWalkPinch, OneMillimetreBelowTheMiddleIsPinchedByTheRawDepth) {
    EXPECT_QUANTITY_EQ(k_raw_depth_mm * mm, pinchAt(slabOverVoid(), k_slab_middle_mm - 1.0));
}

TEST(RoofWalkPinch, RockWithNoFiniteTopAboveTheVoidStillPinchesFarAboveIt) {
    GameMap const map = flatLayers({k_floor_mm, k_slab_bottom_mm});
    EXPECT_QUANTITY_EQ(k_raw_depth_mm * mm, pinchAt(map, k_slab_top_mm + 5000.0));
}

TEST(RoofWalkPinch, NoUpperLayerIsNeverPinched) {
    GameMap const map = flatLayers({k_floor_mm});
    EXPECT_QUANTITY_EQ(0.0 * mm, pinchAt(map, k_floor_mm));
}

TEST(RoofWalkPinch, AVoidTallerThanTheBodyGivesTheNegativeRawDepth) {
    constexpr double k_short_mm = 400.0;
    EXPECT_QUANTITY_EQ((k_short_mm - k_slab_bottom_mm) * mm,
                       pinchAt(slabOverVoid(), k_floor_mm, k_short_mm));
}

// --- the tunnel shape through stepWorld -------------------------------------------------------

// 17x17 samples 2 m apart (+-16 m). Outside |x| < 6 m all three layers lie on the surface at 6 m.
// Inside, the floor layer dives to 0 and the ceiling to 3 m, while the top layer carries on as the
// surface: one cell inside each border the floor and ceiling ramp up to the surface, so the void
// closes in a wedge under a slab that continues the outside ground. The pair is bounded by the
// footprint |x| <= 6 m.
constexpr std::uint32_t k_tn = 17;
constexpr double k_border_mm = 6000.0;
constexpr double k_surface_mm = 6000.0;
constexpr double k_void_floor_mm = 0.0;
constexpr double k_ceiling_mm = 3000.0;

bool insideFootprint(double x_mm) { return std::abs(x_mm) < k_border_mm - 1.0; }

GameMap tunnelUnderHill() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_tn, k_tn, k_cell_mm);
    auto const layer = [](std::function<double(double, double)> const& h) {
        return map_fixtures_detail::buildLayer(k_tn, k_tn, k_cell_mm, h);
    };
    map.layers.push_back(layer(
        [](double x, double) { return insideFootprint(x) ? k_void_floor_mm : k_surface_mm; }));
    map.layers.push_back(
        layer([](double x, double) { return insideFootprint(x) ? k_ceiling_mm : k_surface_mm; }));
    map.layers.push_back(layer([](double, double) { return k_surface_mm; }));
    map.layers[1].pair_bounded = true;

    Region footprint;
    footprint.shape = RegionShape::k_polygon;
    footprint.sign = RegionSign::k_solid;
    footprint.extent = RegionExtent::k_layer_gap;
    footprint.base_layer = 1;
    footprint.first_point = 0;
    footprint.point_count = 4;
    constexpr double k_far_mm = 20'000.0;
    map.region_points = {{-k_border_mm, -k_far_mm},
                         {k_border_mm, -k_far_mm},
                         {k_border_mm, k_far_mm},
                         {-k_border_mm, k_far_mm}};
    map.regions.push_back(footprint);
    buildRegionIndex(&map);
    return map;
}

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

double heightMm(suit::SuitType type) { return suitCapsule(type).heightMm().numerical_value_in(mm); }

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

void expectNotInsideSolid(GameMap const& map, PlayerState const& p, int tick) {
    double const h = heightMm(p.spawn.suit_type);
    for (double const f : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        double const z = zMm(p) + f * h;
        EXPECT_FALSE(insideSolid(map, xMm(p) * mm, 0.0 * mm, z * mm, k_ground_epsilon_mm * mm))
            << "tick " << tick << " x " << xMm(p) << " z " << z;
    }
}

TEST(RoofWalkSmoke, EverySuitWalksAcrossTheRoofAndOutTheOtherSide) {
    GameMap const map = tunnelUnderHill();
    for (suit::SuitType const type : k_suits) {
        for (int const dir : {1, -1}) {
            WorldState w;
            w.agents.push_back(agentAt(type, -dir * 12'000.0, k_surface_mm));
            int stalled = 0;
            int longest_stall = 0;
            double prev_x = xMm(w.agents[0]);
            for (int t = 0; t < ticksFor(10.0); ++t) {
                w = stepWorld(w, walkInput(dir), map);
                ASSERT_EQ(w.agents.size(), 1U);
                PlayerState const& p = w.agents[0];
                expectNotInsideSolid(map, p, t);
                double const x = xMm(p);
                if (std::abs(x) < k_border_mm + k_cell_mm) {
                    stalled = (x - prev_x) * dir > 0.0 ? 0 : stalled + 1;
                    longest_stall = std::max(longest_stall, stalled);
                }
                prev_x = x;
                if (x * dir > 12'000.0) break;
            }
            PlayerState const& p = w.agents.at(0);
            EXPECT_GT(xMm(p) * dir, k_border_mm + k_cell_mm)
                << static_cast<int>(type) << " dir " << dir;
            EXPECT_NEAR(zMm(p), k_surface_mm, k_ground_epsilon_mm)
                << static_cast<int>(type) << " dir " << dir;
            EXPECT_LT(longest_stall, ticksFor(0.25)) << static_cast<int>(type) << " dir " << dir;
        }
    }
}

TEST(RoofWalkSmoke, WalkingInsideTheVoidTowardTheClosingWedgeIsStillStopped) {
    GameMap const map = tunnelUnderHill();
    for (suit::SuitType const type : k_suits) {
        ASSERT_LT(heightMm(type), k_ceiling_mm - k_void_floor_mm);
        for (int const dir : {1, -1}) {
            WorldState w;
            w.agents.push_back(agentAt(type, 0.0, k_void_floor_mm));
            for (int t = 0; t < ticksFor(8.0); ++t) {
                w = stepWorld(w, walkInput(dir), map);
                ASSERT_EQ(w.agents.size(), 1U);
                expectNotInsideSolid(map, w.agents[0], t);
            }
            PlayerState const& p = w.agents.at(0);
            EXPECT_LT(xMm(p) * dir, k_border_mm) << static_cast<int>(type) << " dir " << dir;
            EXPECT_LT(zMm(p), k_ceiling_mm) << static_cast<int>(type) << " dir " << dir;
        }
    }
}

}  // namespace
}  // namespace unbound
