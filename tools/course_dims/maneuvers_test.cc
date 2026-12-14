/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/course_dims/maneuvers.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/controls.hpp"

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

// FlightPlan's documented inputs for manoeuvre tick `t` of `m`, without the disc.
PlayerInputState planInput(Maneuver const& m, std::int32_t t) {
    FlightPlan const& plan = m.plan;
    PlayerInputState in;
    in.controls.view_yaw = m.yaw;
    in.controls.move_forward = plan.forward;
    in.intents.jump_pressed = t == plan.jump_tick;
    bool const jet =
        t > plan.jump_tick && (plan.jet_ticks == -1 || t <= plan.jump_tick + plan.jet_ticks);
    in.controls.jet_held = jet;
    in.controls.thrust_z = jet ? plan.thrust_z : std::int8_t{0};
    return in;
}

TEST(RunScriptedTest, AControllerReproducingAPlanGivesRunManeuversSamples) {
    for (std::int32_t const jet_ticks : {-1, 0, 40}) {
        Maneuver m = climbManeuver(4, 300);
        m.plan.forward = true;
        m.plan.jet_ticks = jet_ticks;
        std::vector<Sample> const scripted =
            runScripted(map(), m, [&m](std::int32_t t, Sample const&) { return planInput(m, t); });
        EXPECT_EQ(scripted, runManeuver(map(), m)) << "jet_ticks=" << jet_ticks;
    }
}

TEST(RunScriptedTest, AControllerReproducingADiscPlanGivesRunManeuversSamples) {
    Maneuver m;
    m.feet_x_mm = k_platform_edge_x_mm - k_takeoff_setback_mm;
    m.feet_z_mm = k_platform_top_mm;
    m.max_ticks = 300;
    m.plan.disc = true;
    m.plan.jump_tick = 4;
    m.plan.fire_tick = 0;
    m.plan.aim_behind_mm = 1000;
    std::optional<Sample> first;
    std::vector<Sample> const scripted =
        runScripted(map(), m, [&](std::int32_t t, Sample const& last) {
            if (t == 0) first = last;
            PlayerInputState in = planInput(m, t);
            if (t == m.plan.fire_tick)
                in.controls.aim_target = Vec3Point<ExactLength>{
                    exactLengthFromMm(first->x_mm - m.plan.aim_behind_mm),
                    exactLengthFromMm(first->y_mm), exactLengthFromMm(first->z_mm)};
            in.intents.fire_pressed = t == m.plan.fire_tick;
            in.controls.fire_held = t == m.plan.fire_tick;
            return in;
        });
    EXPECT_EQ(scripted, runManeuver(map(), m));
}

TEST(RunScriptedTest, AnAirborneDiscShotAimsBehindTheFeetOfTheStateBeforeTheShot) {
    Maneuver m;
    m.feet_x_mm = k_platform_edge_x_mm - k_takeoff_setback_mm;
    m.feet_z_mm = k_platform_top_mm;
    m.max_ticks = 300;
    m.plan.disc = true;
    m.plan.jump_tick = 5;
    m.plan.fire_tick = 20;
    m.plan.aim_behind_mm = 1000;
    std::optional<Sample> first;
    std::vector<Sample> const scripted =
        runScripted(map(), m, [&](std::int32_t t, Sample const& last) {
            if (t == 0) first = last;
            PlayerInputState in = planInput(m, t);
            if (t == m.plan.fire_tick)
                in.controls.aim_target = Vec3Point<ExactLength>{
                    exactLengthFromMm(last.x_mm - m.plan.aim_behind_mm),
                    exactLengthFromMm(last.y_mm), exactLengthFromMm(first->z_mm)};
            in.intents.fire_pressed = t == m.plan.fire_tick;
            in.controls.fire_held = t == m.plan.fire_tick;
            return in;
        });
    std::vector<Sample> const planned = runManeuver(map(), m);
    ASSERT_GT(planned.size(), static_cast<std::size_t>(m.plan.fire_tick));
    EXPECT_FALSE(planned[static_cast<std::size_t>(m.plan.fire_tick)].grounded)
        << "the shot is fired in the air";
    EXPECT_EQ(scripted, planned);
}

TEST(RunScriptedTest, AnAirborneStartIsSampledAtThePlacedFeetAndVelocity) {
    Maneuver m;
    m.feet_x_mm = k_climb_spot_x_mm;
    m.feet_y_mm = 3000;
    m.feet_z_mm = 20000;
    m.airborne = true;
    m.start_vx_mm_s = 1500;
    m.start_vy_mm_s = -700;
    m.start_vz_mm_s = 2500;
    m.max_ticks = 50;
    std::vector<Sample> const samples =
        runScripted(map(), m, [](std::int32_t, Sample const&) { return PlayerInputState{}; });
    ASSERT_FALSE(samples.empty());
    EXPECT_EQ(samples[0].x_mm, m.feet_x_mm);
    EXPECT_EQ(samples[0].y_mm, m.feet_y_mm);
    EXPECT_EQ(samples[0].z_mm, m.feet_z_mm);
    EXPECT_EQ(samples[0].vx_mm_s, m.start_vx_mm_s);
    EXPECT_EQ(samples[0].vy_mm_s, m.start_vy_mm_s);
    EXPECT_EQ(samples[0].vz_mm_s, m.start_vz_mm_s);
    EXPECT_FALSE(samples[0].grounded);
    EXPECT_EQ(samples.size(), 51U);
}

TEST(RunScriptedTest, TheControllerSeesTheLatestSample) {
    Maneuver m = climbManeuver(0, 30);
    std::vector<Sample> seen;
    std::vector<Sample> const samples =
        runScripted(map(), m, [&seen](std::int32_t, Sample const& last) {
            seen.push_back(last);
            return PlayerInputState{};
        });
    ASSERT_EQ(seen.size(), 30U);
    for (std::size_t t = 0; t < seen.size(); ++t) EXPECT_EQ(seen[t], samples[t]) << t;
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
        for (std::int32_t const jump_tick : {0, 30}) {
            for (std::int32_t const delay : {5, 40}) {
                for (std::int64_t const aim : {std::int64_t{0}, std::int64_t{1500}}) {
                    FlightPlan plan;
                    plan.disc = true;
                    plan.jump_tick = jump_tick;
                    plan.fire_tick = jump_tick + delay;
                    plan.aim_behind_mm = aim;
                    EXPECT_GE(dims.disc_jump.reach_mm, flyFromPlatform(map(), suit, plan).reach_mm);
                }
            }
        }
    }
}

TEST(MeasureSuitTest, BestDiscPlanIsOneOfTheSearchedAirborneShots) {
    for (suit::SuitType const suit : k_suits) {
        FlightPlan const plan = measureSuit(map(), suit).disc_plan;
        EXPECT_TRUE(plan.disc);
        EXPECT_GT(plan.fire_tick, plan.jump_tick);
        std::array<std::int32_t, 5> const jumps = {0, 5, 10, 20, 30};
        std::array<std::int32_t, 7> const delays = {5, 10, 15, 20, 25, 30, 40};
        std::array<std::int64_t, 4> const aims = {0, 500, 1000, 1500};
        EXPECT_NE(std::ranges::find(jumps, plan.jump_tick), jumps.end()) << plan.jump_tick;
        EXPECT_NE(std::ranges::find(delays, plan.fire_tick - plan.jump_tick), delays.end())
            << plan.fire_tick - plan.jump_tick;
        EXPECT_NE(std::ranges::find(aims, plan.aim_behind_mm), aims.end()) << plan.aim_behind_mm;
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

TEST(MeasureAllTest, SmokeTheShotUnderTheFeetAddsLiftForEverySuit) {
    for (SuitDims const& dims : measureAll(probeMap()))
        EXPECT_GT(dims.disc_jump.apex_gain_mm, dims.jump_jet.apex_gain_mm)
            << static_cast<int>(dims.suit);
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
