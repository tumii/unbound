#include "tools/course_dims/maneuvers.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

// course_dims/maneuvers.hpp: the probe map's surfaces, the runner's samples, the platform flight,
// the per-suit search and the JSON line, per the header's own docs.
namespace unbound::course_dims {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

GameMap const& map() {
    static GameMap const k_probe = probeMap();
    return k_probe;
}

Maneuver climbManeuver(std::int32_t jump_tick, std::int32_t max_ticks) {
    Maneuver m;
    m.feet_x_mm = k_climb_spot_x_mm;
    m.plan.jump_tick = jump_tick;
    m.plan.forward = false;
    m.max_ticks = max_ticks;
    return m;
}

TEST(ProbeMapTest, SurfacesAreThePlatformTopAndTheFloor) {
    EXPECT_EQ(spawnSurfaceHeight(map(), -50000.0 * mm, 0.0 * mm).numerical_value_in(mm),
              static_cast<double>(k_platform_top_mm));
    EXPECT_EQ(spawnSurfaceHeight(map(), static_cast<double>(k_climb_spot_x_mm) * mm, 0.0 * mm)
                  .numerical_value_in(mm),
              0.0);
}

TEST(RunManeuverTest, SettledSampleIsGroundedAtTheStart) {
    std::vector<Sample> const samples = runManeuver(map(), climbManeuver(0, 10));
    ASSERT_FALSE(samples.empty());
    EXPECT_TRUE(samples[0].grounded);
    EXPECT_LE(std::llabs(samples[0].x_mm - k_climb_spot_x_mm), 50);
    EXPECT_LE(std::llabs(samples[0].y_mm), 50);
    EXPECT_LE(std::llabs(samples[0].z_mm), 50);
}

TEST(RunManeuverTest, SurvivableRunHasMaxTicksPlusOneSamples) {
    EXPECT_EQ(runManeuver(map(), climbManeuver(0, 300)).size(), 301U);
}

TEST(RunManeuverTest, TwoCallsAreEqual) {
    EXPECT_EQ(runManeuver(map(), climbManeuver(0, 200)), runManeuver(map(), climbManeuver(0, 200)));
}

TEST(RunManeuverTest, ZeroTicksGivesOneSample) {
    EXPECT_EQ(runManeuver(map(), climbManeuver(0, 0)).size(), 1U);
}

TEST(RunManeuverTest, StaysGroundedUntilTheJumpThenRises) {
    std::vector<Sample> const samples = runManeuver(map(), climbManeuver(5, 300));
    ASSERT_GT(samples.size(), 6U);
    for (std::size_t i = 0; i <= 5; ++i) {
        EXPECT_TRUE(samples[i].grounded);
        EXPECT_LE(std::llabs(samples[i].z_mm - samples[0].z_mm), 50);
    }
    bool rose = false;
    for (std::size_t i = 6; i < samples.size(); ++i)
        rose = rose || samples[i].z_mm > samples[0].z_mm;
    EXPECT_TRUE(rose);
}

std::int64_t apexZ(std::vector<Sample> const& samples) {
    std::int64_t top = samples.front().z_mm;
    for (Sample const& s : samples) top = std::max(top, s.z_mm);
    return top;
}

Maneuver jetHold(std::int32_t jet_ticks) {
    Maneuver m = climbManeuver(4, 300);
    m.plan.jet_ticks = jet_ticks;
    return m;
}

TEST(RunManeuverTest, JetTicksDefaultsToTheWholeRun) {
    EXPECT_EQ(FlightPlan{}.jet_ticks, -1);
    Maneuver m = climbManeuver(4, 300);
    std::vector<Sample> const held = runManeuver(map(), m);
    EXPECT_GT(apexZ(held), apexZ(runManeuver(map(), jetHold(0))));
}

TEST(RunManeuverTest, BoundedJetHoldMatchesTheWholeRunUntilItsRelease) {
    constexpr std::int32_t k_hold = 30;
    std::vector<Sample> const held = runManeuver(map(), jetHold(-1));
    std::vector<Sample> const bounded = runManeuver(map(), jetHold(k_hold));
    ASSERT_EQ(held.size(), bounded.size());
    // Ticks 0..jump_tick+hold run the same inputs: the state before the release tick agrees.
    std::size_t const same = 4 + k_hold + 1;
    for (std::size_t i = 0; i < same; ++i) EXPECT_EQ(held[i], bounded[i]) << "sample " << i;
    EXPECT_NE(held, bounded);
}

TEST(RunManeuverTest, LongerJetHoldClimbsAtLeastAsHigh) {
    std::int64_t previous = apexZ(runManeuver(map(), jetHold(0)));
    for (std::int32_t hold : {10, 40, 120, -1}) {
        std::int64_t const apex = apexZ(runManeuver(map(), jetHold(hold)));
        EXPECT_GE(apex, previous) << "jet_ticks=" << hold;
        previous = apex;
    }
    EXPECT_GT(apexZ(runManeuver(map(), jetHold(-1))), apexZ(runManeuver(map(), jetHold(0))));
}

TEST(RunManeuverTest, ZeroJetTicksIsTheJumpWithoutThrust) {
    Maneuver no_jet = jetHold(0);
    Maneuver no_thrust = jetHold(-1);
    no_thrust.plan.thrust_z = 0;
    EXPECT_LE(apexZ(runManeuver(map(), no_jet)), apexZ(runManeuver(map(), no_thrust)));
}

TEST(FlyFromPlatformTest, JetJumpFliesForEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        FlightPlan const plan;
        FlightResult const result = flyFromPlatform(map(), suit, plan);
        EXPECT_GT(result.reach_mm, 0);
        EXPECT_GE(result.apex_gain_mm, 0);
        EXPECT_GT(result.flight_ticks, 0);
        EXPECT_EQ(result, flyFromPlatform(map(), suit, plan));
    }
}

TEST(MeasureSuitTest, BestDiscPlanReproducesAndBeatsTheCorners) {
    for (suit::SuitType const suit : k_suits) {
        SuitDims const dims = measureSuit(map(), suit);
        EXPECT_EQ(dims.suit, suit);
        EXPECT_EQ(flyFromPlatform(map(), suit, dims.disc_plan), dims.disc_jump);
        EXPECT_GT(dims.jet_climb_mm, 0);
        for (std::int32_t const jump_tick : {0, 10}) {
            for (std::int64_t const aim : {std::int64_t{0}, std::int64_t{1500}}) {
                FlightPlan plan;
                plan.disc = true;
                plan.jump_tick = jump_tick;
                plan.aim_behind_mm = aim;
                EXPECT_GE(dims.disc_jump.reach_mm, flyFromPlatform(map(), suit, plan).reach_mm);
            }
        }
    }
}

TEST(MeasureSuitTest, JumpJetIsThePlainPlatformFlight) {
    FlightPlan plan;
    plan.disc = false;
    plan.jump_tick = 0;
    EXPECT_EQ(measureSuit(map(), suit::SuitType::k_medium).jump_jet,
              flyFromPlatform(map(), suit::SuitType::k_medium, plan));
}

TEST(MeasureAllTest, SmokeYieldsThreeNamedSuitsWithNonNegativeNumbers) {
    std::vector<SuitDims> const all = measureAll(probeMap());
    ASSERT_EQ(all.size(), 3U);
    for (std::size_t i = 0; i < all.size(); ++i) EXPECT_EQ(all[i].suit, k_suits[i]);
    std::string const json = dimsJson(all);
    std::size_t const light = json.find("\"suit\":\"light\"");
    std::size_t const medium = json.find("\"suit\":\"medium\"");
    std::size_t const heavy = json.find("\"suit\":\"heavy\"");
    ASSERT_NE(light, std::string::npos);
    ASSERT_NE(medium, std::string::npos);
    ASSERT_NE(heavy, std::string::npos);
    EXPECT_LT(light, medium);
    EXPECT_LT(medium, heavy);
    EXPECT_EQ(json.find('-'), std::string::npos) << json;
}

TEST(DimsJsonTest, DocumentedShapeAndKeyOrder) {
    SuitDims light;
    light.suit = suit::SuitType::k_light;
    light.disc_jump = FlightResult{1, 2, 3};
    light.disc_plan.jump_tick = 4;
    light.disc_plan.fire_tick = 5;
    light.disc_plan.aim_behind_mm = 6;
    light.jump_jet = FlightResult{7, 8, 9};
    light.jet_climb_mm = 10;
    SuitDims heavy = light;
    heavy.suit = suit::SuitType::k_heavy;
    heavy.jet_climb_mm = 11;
    std::array<SuitDims, 2> const dims = {light, heavy};
    EXPECT_EQ(dimsJson(dims),
              "{\"suits\":[{\"suit\":\"light\",\"disc_jump_reach_mm\":1,\"disc_jump_apex_mm\":2,"
              "\"disc_jump_ticks\":3,\"disc_plan\":{\"jump_tick\":4,\"fire_tick\":5,"
              "\"aim_behind_mm\":6},\"jump_jet_reach_mm\":7,\"jump_jet_apex_mm\":8,"
              "\"jet_climb_mm\":10},{\"suit\":\"heavy\",\"disc_jump_reach_mm\":1,"
              "\"disc_jump_apex_mm\":2,\"disc_jump_ticks\":3,\"disc_plan\":{\"jump_tick\":4,"
              "\"fire_tick\":5,\"aim_behind_mm\":6},\"jump_jet_reach_mm\":7,"
              "\"jump_jet_apex_mm\":8,\"jet_climb_mm\":11}]}");
    EXPECT_EQ(dimsJson({}), "{\"suits\":[]}");
}

}  // namespace
}  // namespace unbound::course_dims
