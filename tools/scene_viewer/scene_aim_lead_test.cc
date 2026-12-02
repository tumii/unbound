/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_aim_lead.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces) -- mm, s unqualified

using unbound::ExactSpeed;
using unbound::InventorySlot;
using unbound::PlayerState;
using unbound::Vec3;
using unbound::Vec3d;
using unbound::WorldState;
using unbound::tools::agentCapsuleCentre;
using unbound::tools::interceptDirection;
using unbound::tools::k_lead_refine_passes;
using unbound::tools::laggedAim;
using unbound::tools::leadAim;
using unbound::tools::LeadSolution;
using unbound::tools::RoundFlight;
using unbound::tools::roundFlight;
using unbound::tools::SceneAim;
using unbound::tools::simulatedMiss;
using unbound::weapon::WeaponType;

double length(Vec3d const& v) { return std::sqrt(dot(v, v)); }

void expectUnitNear(Vec3d const& expected, Vec3d const& actual, double tolerance) {
    Vec3d const e = unbound::normalized(expected);
    EXPECT_NEAR(e.x, actual.x, tolerance);
    EXPECT_NEAR(e.y, actual.y, tolerance);
    EXPECT_NEAR(e.z, actual.z, tolerance);
}

constexpr auto slotIndex(InventorySlot slot) { return static_cast<std::uint8_t>(slot); }

// -- roundFlight -----------------------------------------------------------------------------

TEST(RoundFlightTest, EveryLaunchingWeaponReportsItsRowsSpeedDragAndGravity) {
    double const gravity = unbound::k_gravity.numerical_value_in(mm / (s * s));
    int checked = 0;
    for (auto const& row : unbound::weapon::k_weapons) {
        if (row.launch_speed <= 0 * mm / s) continue;
        SCOPED_TRACE(std::string(unbound::weapon::name(row.type)));
        RoundFlight const flight = roundFlight(row.type);
        auto const& body = unbound::weapon::describe(unbound::weapon::projectile(row.type));
        EXPECT_DOUBLE_EQ(flight.speed_mm_s,
                         static_cast<double>(row.launch_speed.numerical_value_in(mm / s)));
        EXPECT_DOUBLE_EQ(flight.drag_per_mm, body.air_drag.numerical_value_in(mp_units::one / mm));
        EXPECT_EQ(flight.gravity_mm_s2, body.affected_by_gravity ? gravity : 0.0);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(RoundFlightTest, TheDiscFliesWithoutGravityAndTheGrenadeWithIt) {
    EXPECT_EQ(roundFlight(WeaponType::k_disc_launcher_m).gravity_mm_s2, 0.0);
    EXPECT_EQ(roundFlight(WeaponType::k_grenade_launcher_l).gravity_mm_s2,
              unbound::k_gravity.numerical_value_in(mm / (s * s)));
}

// -- interceptDirection ----------------------------------------------------------------------

RoundFlight const k_plain{.speed_mm_s = 100'000.0, .drag_per_mm = 0.0, .gravity_mm_s2 = 0.0};

TEST(InterceptDirectionTest, AStillPairWithoutGravityPointsAtTheTarget) {
    Vec3d const origin{1000.0, -2000.0, 1500.0};
    Vec3d const target{31000.0, 4000.0, 2500.0};
    for (int const passes : {0, k_lead_refine_passes}) {
        LeadSolution const lead = interceptDirection(origin, {}, target, {}, k_plain, passes);
        EXPECT_TRUE(lead.reachable) << passes;
        expectUnitNear(target - origin, lead.direction, 1e-6);
        EXPECT_NEAR(length(lead.direction), 1.0, 1e-9);
        EXPECT_GE(lead.range_mm, 1000.0);
    }
}

// The documented identity: with zero drag and no refinement the round and the target meet within
// 1 mm after `flight_s`.
void expectInterceptIdentity(Vec3d origin, Vec3d shooter_velocity, Vec3d target,
                             Vec3d target_velocity, RoundFlight const& flight) {
    LeadSolution const lead =
        interceptDirection(origin, shooter_velocity, target, target_velocity, flight, 0);
    ASSERT_TRUE(lead.reachable);
    double const t = lead.flight_s;
    Vec3d const round = origin + (shooter_velocity + lead.direction * flight.speed_mm_s) * t -
                        Vec3d{0.0, 0.0, flight.gravity_mm_s2 * t * t / 2.0};
    Vec3d const met = target + target_velocity * t;
    EXPECT_LT(length(round - met), 1.0);
    EXPECT_GE(lead.range_mm, 1000.0);
}

TEST(InterceptDirectionTest, ACrossingTargetIsMetWithoutGravity) {
    expectInterceptIdentity({}, {}, {40000.0, 0.0, 0.0}, {0.0, 8000.0, 0.0}, k_plain);
}

TEST(InterceptDirectionTest, ACrossingTargetIsMetWithGravity) {
    RoundFlight flight = k_plain;
    flight.gravity_mm_s2 = unbound::k_gravity.numerical_value_in(mm / (s * s));
    flight.speed_mm_s = 30'000.0;
    expectInterceptIdentity({}, {}, {40000.0, 0.0, 0.0}, {0.0, 8000.0, 0.0}, flight);
}

TEST(InterceptDirectionTest, ACrossingTargetIsMetFromAMovingShooter) {
    RoundFlight flight = k_plain;
    flight.gravity_mm_s2 = unbound::k_gravity.numerical_value_in(mm / (s * s));
    expectInterceptIdentity({0.0, 0.0, 2000.0}, {5000.0, -3000.0, 1000.0}, {40000.0, 0.0, 0.0},
                            {0.0, 8000.0, 0.0}, flight);
}

TEST(InterceptDirectionTest, ACrossingTargetLeadsAlongItsVelocity) {
    LeadSolution const lead =
        interceptDirection({}, {}, {40000.0, 0.0, 0.0}, {0.0, 8000.0, 0.0}, k_plain, 0);
    EXPECT_GT(lead.direction.y, 0.0);
}

TEST(InterceptDirectionTest, ATargetOutrunningTheRoundIsUnreachableAndAimedAtDirectly) {
    Vec3d const target{20000.0, 5000.0, 0.0};
    Vec3d const away = unbound::normalized(target) * (2.0 * k_plain.speed_mm_s);
    LeadSolution const lead =
        interceptDirection({}, {}, target, away, k_plain, k_lead_refine_passes);
    EXPECT_FALSE(lead.reachable);
    expectUnitNear(target, lead.direction, 1e-9);
    EXPECT_GE(lead.range_mm, 1000.0);
}

TEST(InterceptDirectionTest, RefinementNeverWorsensTheGrenadeLaunchersSimulatedMiss) {
    RoundFlight const flight = roundFlight(WeaponType::k_grenade_launcher_l);
    ASSERT_GT(flight.drag_per_mm, 0.0);
    ASSERT_GT(flight.gravity_mm_s2, 0.0);
    Vec3d const origin{0.0, 0.0, 1500.0};
    Vec3d const target{50000.0, 0.0, 1000.0};
    Vec3d const velocity{0.0, 8000.0, 0.0};
    LeadSolution const raw = interceptDirection(origin, {}, target, velocity, flight, 0);
    LeadSolution const refined =
        interceptDirection(origin, {}, target, velocity, flight, k_lead_refine_passes);
    double const raw_miss =
        length(simulatedMiss(origin, {}, raw.direction, target, velocity, flight));
    double const refined_miss =
        length(simulatedMiss(origin, {}, refined.direction, target, velocity, flight));
    EXPECT_LE(refined_miss, raw_miss);
}

// -- simulatedMiss ---------------------------------------------------------------------------

TEST(SimulatedMissTest, AStraightLineThroughAStillTargetMissesByUnderOneMm) {
    Vec3d const miss = simulatedMiss({}, {}, {1.0, 0.0, 0.0}, {20000.0, 0.0, 0.0}, {}, k_plain);
    EXPECT_LT(length(miss), 1.0);
}

TEST(SimulatedMissTest, TheSameLineOffsetSidewaysMissesByTheOffset) {
    for (double const d : {250.0, 3000.0}) {
        Vec3d const miss = simulatedMiss({}, {}, {1.0, 0.0, 0.0}, {20000.0, d, 0.0}, {}, k_plain);
        EXPECT_NEAR(length(miss), d, 1.0) << d;
    }
}

// -- leadAim ---------------------------------------------------------------------------------

// A parsed two-agent scene on the flat floor; agent 1 stands `x_mm` out along +x.
WorldState twoAgentWorld(std::vector<std::string_view> args) {
    args.insert(args.begin(), {"--out", "/tmp/s"});
    std::variant<unbound::tools::SceneScript, std::string> const parsed =
        unbound::tools::parseSceneArgs(args);
    if (std::holds_alternative<std::string>(parsed)) {
        ADD_FAILURE() << std::get<std::string>(parsed);
        return {};
    }
    return unbound::tools::buildSceneSetup(std::get<unbound::tools::SceneScript>(parsed),
                                           unbound::flatFloor(), unbound::GameConfig{})
        .world;
}

WorldState discDuel() {
    return twoAgentWorld({"--suit", "medium", "--weapons", "sword,disc_launcher_m", "--slot", "1",
                          "--agent", "suit=medium,x=30000,y=4000,yaw=180"});
}

// `aim_at`'s facing of `target`'s capsule centre from `shooter`'s eye.
std::pair<std::uint16_t, std::int16_t> facing(PlayerState const& shooter,
                                              PlayerState const& target) {
    auto const centre = agentCapsuleCentre(target);
    auto const eye = unbound::eyePoint(shooter);
    double const dx =
        static_cast<double>(unbound::toMillimeters(centre.x)) - eye.x.numerical_value_in(mm);
    double const dy =
        static_cast<double>(unbound::toMillimeters(centre.y)) - eye.y.numerical_value_in(mm);
    double const dz =
        static_cast<double>(unbound::toMillimeters(centre.z)) - eye.z.numerical_value_in(mm);
    return {unbound::yawToQuantum(std::atan2(dy, dx)),
            unbound::pitchToQuantum(std::atan2(dz, std::hypot(dx, dy)))};
}

int yawGap(std::uint16_t a, std::uint16_t b) {
    return std::abs(static_cast<int>(static_cast<std::int16_t>(static_cast<std::uint16_t>(a - b))));
}

TEST(LeadAimTest, MeleeArmAndEmptySlotsHaveNoLead) {
    WorldState const world = discDuel();
    ASSERT_EQ(world.agents.size(), 2u);
    PlayerState const& shooter = world.agents[0];
    PlayerState const& target = world.agents[1];
    EXPECT_FALSE(leadAim(shooter, slotIndex(InventorySlot::k_melee), target).has_value());
    EXPECT_FALSE(leadAim(shooter, slotIndex(InventorySlot::k_arm), target).has_value());
    std::uint8_t const empty = slotIndex(InventorySlot::k_weapon_4);
    ASSERT_EQ(shooter.spawn.loadout.weapons[empty], WeaponType::k_none);
    EXPECT_FALSE(leadAim(shooter, empty, target).has_value());
}

TEST(LeadAimTest, AStillPairWithADiscFacesAsAimAtDoes) {
    WorldState const world = discDuel();
    ASSERT_EQ(world.agents.size(), 2u);
    PlayerState const& shooter = world.agents[0];
    PlayerState const& target = world.agents[1];
    std::uint8_t const slot = slotIndex(InventorySlot::k_weapon_1);
    ASSERT_EQ(shooter.spawn.loadout.weapons[slot], WeaponType::k_disc_launcher_m);
    std::optional<SceneAim> const aim = leadAim(shooter, slot, target);
    ASSERT_TRUE(aim.has_value());
    auto const [yaw, pitch] = facing(shooter, target);
    EXPECT_LE(yawGap(aim->view_yaw, yaw), 1);
    EXPECT_LE(std::abs(aim->view_pitch - pitch), 1);
}

TEST(LeadAimTest, ACrossingTargetIsLedAheadAlongItsVelocity) {
    WorldState world = twoAgentWorld({"--suit", "medium", "--weapons", "sword,pistol,impaler_m",
                                      "--slot", "2", "--agent", "suit=medium,x=50000,yaw=180"});
    ASSERT_EQ(world.agents.size(), 2u);
    PlayerState& target = world.agents[1];
    target.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 8000 * mm / s, 0 * mm / s};
    std::optional<SceneAim> const aim =
        leadAim(world.agents[0], slotIndex(InventorySlot::k_weapon_2), target);
    ASSERT_TRUE(aim.has_value());
    auto const centre = agentCapsuleCentre(target);
    // The velocity is +y only, so the dot product with it is the aim point's y lead.
    EXPECT_GT(unbound::toMillimeters(aim->aim_target.y) - unbound::toMillimeters(centre.y), 0);
}

// -- laggedAim -------------------------------------------------------------------------------

SceneAim solvedAt(PlayerState const& shooter, std::uint16_t yaw, std::int16_t pitch) {
    auto const eye = unbound::eyePoint(shooter);
    SceneAim aim;
    aim.view_yaw = yaw;
    aim.view_pitch = pitch;
    aim.aim_target = {
        unbound::exactLengthFromMm(std::llround(eye.x.numerical_value_in(mm)) + 20000),
        unbound::exactLengthFromMm(std::llround(eye.y.numerical_value_in(mm))),
        unbound::exactLengthFromMm(std::llround(eye.z.numerical_value_in(mm)))};
    return aim;
}

PlayerState lookingAt(std::uint16_t yaw, std::int16_t pitch) {
    WorldState const world = discDuel();
    PlayerState shooter = world.agents.empty() ? PlayerState{} : world.agents[0];
    shooter.live.look.view_yaw = yaw;
    shooter.live.look.view_pitch = pitch;
    return shooter;
}

TEST(LaggedAimTest, ZeroLagReturnsTheSolvedAimUnchanged) {
    PlayerState const shooter = lookingAt(1000, 0);
    SceneAim const solved = solvedAt(shooter, 9000, 300);
    SceneAim const out = laggedAim(shooter, solved, 0);
    EXPECT_EQ(out.view_yaw, solved.view_yaw);
    EXPECT_EQ(out.view_pitch, solved.view_pitch);
    EXPECT_EQ(out.aim_target.x, solved.aim_target.x);
    EXPECT_EQ(out.aim_target.y, solved.aim_target.y);
    EXPECT_EQ(out.aim_target.z, solved.aim_target.z);
}

TEST(LaggedAimTest, APositiveLagMovesTheViewByAlphaOfTheGap) {
    for (std::int64_t const lag :
         {std::int64_t{40}, std::int64_t{250}, unbound::tools::k_scene_aim_lag_max_ms}) {
        PlayerState const shooter = lookingAt(1000, -200);
        SceneAim const out = laggedAim(shooter, solvedAt(shooter, 9000, 600), lag);
        double const alpha = 10.0 / (static_cast<double>(lag) + 10.0);
        EXPECT_EQ(out.view_yaw, static_cast<std::uint16_t>(1000 + std::llround(alpha * 8000.0)))
            << lag;
        EXPECT_EQ(out.view_pitch, static_cast<std::int16_t>(-200 + std::llround(alpha * 800.0)))
            << lag;
    }
}

TEST(LaggedAimTest, TheYawTakesTheShortWayAcrossTheSeam) {
    std::int64_t const lag = 90;  // alpha = 0.1
    PlayerState const from_low = lookingAt(100, 0);
    SceneAim const down = laggedAim(from_low, solvedAt(from_low, 65436, 0), lag);  // -200 short
    EXPECT_EQ(down.view_yaw, static_cast<std::uint16_t>(100 - 20));
    PlayerState const from_high = lookingAt(65436, 0);
    SceneAim const up = laggedAim(from_high, solvedAt(from_high, 100, 0), lag);  // +200 short
    EXPECT_EQ(up.view_yaw, static_cast<std::uint16_t>(65436 + 20));
}

TEST(LaggedAimTest, RepeatedCallsConvergeWithinTheRoundingBand) {
    for (std::int64_t const lag : {std::int64_t{30}, std::int64_t{500}}) {
        PlayerState shooter = lookingAt(60000, 2000);
        SceneAim const solved = solvedAt(shooter, 3000, -1500);
        double const alpha = 10.0 / (static_cast<double>(lag) + 10.0);
        int const band = static_cast<int>(std::ceil(0.5 / alpha));
        for (int i = 0; i < 5000; ++i) {
            SceneAim const step = laggedAim(shooter, solved, lag);
            shooter.live.look.view_yaw = step.view_yaw;
            shooter.live.look.view_pitch = step.view_pitch;
        }
        EXPECT_LE(yawGap(shooter.live.look.view_yaw, solved.view_yaw), band) << lag;
        EXPECT_LE(std::abs(shooter.live.look.view_pitch - solved.view_pitch), band) << lag;
    }
}

}  // namespace
