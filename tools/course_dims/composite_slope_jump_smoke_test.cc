/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "src/unbound/input/keymap.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "tools/course_dims/maneuvers.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/jump_cooldown.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"

// End to end through the real KeyMapper and GameServer::tick(): up_jump_jet held while skiing up a
// steep plane flies exactly like jet + up; downhill it still jumps; held on flat ground it never
// leaves a grounded tick idle.
namespace unbound::course_dims {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::int32_t k_ticks = 300;
constexpr double k_start_speed_mm_s = 10000.0;
constexpr std::int64_t k_start_offset_mm = 40000;

// A 160 m x 160 m plane z = slope * x (falling along -x), with its analytic normal baked in.
GameMap tiltedPlane(double slope) {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, slope, 0.0, [slope](double x, double) { return slope * x; }));
    buildRegionIndex(&map);
    return map;
}

Vec3d planeNormal(double slope) {
    double const len = std::sqrt(slope * slope + 1.0);
    return Vec3d{-slope / len, 0.0, 1.0 / len};
}

// Placed on the plane's surface moving along it at k_start_speed_mm_s, uphill (+x) or downhill.
Maneuver onThePlane(suit::SuitType suit, double slope, bool uphill) {
    Maneuver m;
    m.suit = suit;
    m.max_ticks = k_ticks;
    m.airborne = true;
    double const dir = uphill ? 1.0 : -1.0;
    m.feet_x_mm = uphill ? -k_start_offset_mm : k_start_offset_mm;
    m.feet_z_mm = std::llround(slope * static_cast<double>(m.feet_x_mm));
    m.yaw = uphill ? 0 : 32768;
    double const len = std::sqrt(slope * slope + 1.0);
    m.start_vx_mm_s = std::llround(dir * k_start_speed_mm_s / len);
    m.start_vz_mm_s = std::llround(dir * k_start_speed_mm_s * slope / len);
    return m;
}

ActionLevels with(std::initializer_list<InputAction> actions) {
    ActionLevels levels{};
    for (InputAction a : actions) levels[static_cast<std::size_t>(a)] = true;
    return levels;
}

// One scripted run driven by the real KeyMapper. The ego context comes from each sample; the jump
// cooldown, which a sample does not carry, is tracked the way physics runs it.
struct MappedRun {
    std::vector<Sample> samples;
    std::vector<PlayerInputState> inputs;
};

MappedRun runMapped(GameMap const& map, Maneuver const& m, double slope, ActionLevels const& keys) {
    MappedRun run;
    KeyMapper mapper;
    NanosecondI64 cooldown = 0 * ns;
    Vec3d const normal = planeNormal(slope);
    Controller const controller = [&](std::int32_t t, Sample const& last) {
        EgoContext ego;
        ego.has_body = true;
        ego.grounded = last.grounded;
        ego.attached = last.ski_locked;
        ego.suit_type = m.suit;
        ego.velocity_mm_s =
            Vec3d{static_cast<double>(last.vx_mm_s), static_cast<double>(last.vy_mm_s),
                  static_cast<double>(last.vz_mm_s)};
        ego.ski_normal = last.grounded ? normal : Vec3d{};
        ego.jump_cooldown_remaining = cooldown;
        PlayerInputState const input =
            mapper.map(keys, ego, KeymapSettings{}, tickFromNanos(t * k_physics_tick_ns), Vec3d{},
                       MouseLookAngles{});
        bool const jumped =
            input.intents.jump_pressed && last.grounded && jumpCooldownOpen(cooldown);
        cooldown = jumped ? k_jump_min_interval : decayedJumpCooldown(cooldown);
        run.inputs.push_back(input);
        return input;
    };
    run.samples = runScripted(map, m, controller);
    return run;
}

ActionLevels const k_ujj = with({InputAction::k_ski, InputAction::k_up_jump_jet});
ActionLevels const k_jet_up = with({InputAction::k_ski, InputAction::k_jet, InputAction::k_up});

TEST(CompositeSlopeJumpSmoke, UphillUpJumpJetFliesExactlyLikeJetPlusUp) {
    constexpr double k_slope = 0.4;
    GameMap const map = tiltedPlane(k_slope);
    for (suit::SuitType const suit : k_suits) {
        Maneuver const m = onThePlane(suit, k_slope, true);
        MappedRun const ujj = runMapped(map, m, k_slope, k_ujj);
        MappedRun const jet_up = runMapped(map, m, k_slope, k_jet_up);
        ASSERT_EQ(ujj.samples.size(), static_cast<std::size_t>(k_ticks + 1))
            << static_cast<int>(suit);
        EXPECT_EQ(ujj.samples, jet_up.samples) << static_cast<int>(suit);
        // It travels uphill and is grounded at some point, so the gate was actually exercised.
        EXPECT_GT(ujj.samples.back().x_mm, ujj.samples.front().x_mm) << static_cast<int>(suit);
        bool any_grounded = false;
        for (Sample const& s : ujj.samples) any_grounded = any_grounded || s.grounded;
        EXPECT_TRUE(any_grounded) << static_cast<int>(suit);
    }
}

TEST(CompositeSlopeJumpSmoke, DownhillUpJumpJetStillJumps) {
    constexpr double k_slope = 0.4;
    GameMap const map = tiltedPlane(k_slope);
    for (suit::SuitType const suit : k_suits) {
        MappedRun const ujj = runMapped(map, onThePlane(suit, k_slope, false), k_slope, k_ujj);
        bool any_jump = false;
        for (PlayerInputState const& in : ujj.inputs)
            any_jump = any_jump || in.intents.jump_pressed;
        EXPECT_TRUE(any_jump) << static_cast<int>(suit);
    }
}

TEST(CompositeSlopeJumpSmoke, HeldOnFlatGroundNoGroundedTickIsIdle) {
    GameMap const map = tiltedPlane(0.0);
    Maneuver m = onThePlane(suit::SuitType::k_light, 0.0, true);
    ActionLevels const keys =
        with({InputAction::k_ski, InputAction::k_up_jump_jet, InputAction::k_move_forward});
    MappedRun const run = runMapped(map, m, 0.0, keys);
    ASSERT_EQ(run.samples.size(), static_cast<std::size_t>(k_ticks + 1));
    ASSERT_EQ(run.inputs.size(), static_cast<std::size_t>(k_ticks));
    std::int32_t grounded_ticks = 0;
    for (std::size_t t = 0; t < run.inputs.size(); ++t) {
        if (!run.samples[t].grounded) continue;
        ++grounded_ticks;
        EXPECT_TRUE(run.inputs[t].controls.jet_held || run.inputs[t].intents.jump_pressed)
            << "tick " << t;
    }
    EXPECT_GT(grounded_ticks, 1);
}

}  // namespace
}  // namespace unbound::course_dims
