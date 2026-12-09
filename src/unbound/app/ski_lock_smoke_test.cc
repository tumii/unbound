/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>

#include "src/unbound/input/keymap.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/shell/ego_context.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

// Smoke test: a light skis down a ramp off its lip beside a plumb
// wall, holds the attach key at the wall through KeyMapper in k_hold mode (its EgoContext
// built by egoContextFrom with skiLockFaceNear, as the app does), holds the lock for 2 s and
// jumps, all through stepWorld.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_id = 7;
constexpr int k_two_seconds = 200;
// A jump from the lock pushes along the face normal (|n.y| > 0.99 here) with the full jump
// impulse and drops any velocity into the face, so the y change carries most of that impulse.
constexpr double k_min_jump_off_speed_mm_s = 0.9 * k_jump_impulse.numerical_value_in(mm / s);

// The ramp (a wedge, descending along -x) ends in a lip 3 m above the floor; the wall runs along
// x on the +y side of the path, its -y face 250 mm beyond the capsule.
constexpr double k_lip_x_mm = 4000.0;
constexpr double k_lip_z_mm = 3000.0;
constexpr double k_ramp_len_mm = 8000.0;
constexpr double k_ramp_drop_mm = 2000.0;
constexpr double k_wall_gap_mm = 250.0;

double lightRadiusMm() {
    return suitCapsule(suit::SuitType::k_light).radiusMm().numerical_value_in(mm);
}

GameMap rampIntoWall() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);

    StructurePrimitive ramp;  // top face rises along +x from the lip
    ramp.kind = StructureKind::k_wedge;
    ramp.center_x_mm = k_lip_x_mm + k_ramp_len_mm / 2.0;
    ramp.center_y_mm = -1000.0;
    ramp.center_z_mm = k_lip_z_mm + k_ramp_drop_mm / 2.0;
    ramp.half_x_mm = k_ramp_len_mm / 2.0;
    ramp.half_y_mm = 1000.0;
    ramp.half_z_mm = k_ramp_drop_mm / 2.0;
    map.structures.push_back(ramp);

    StructurePrimitive wall;
    double const face_y = lightRadiusMm() + k_wall_gap_mm;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 0.0;
    wall.center_y_mm = face_y + 1000.0;
    wall.center_z_mm = 6000.0;
    wall.half_x_mm = 30'000.0;
    wall.half_y_mm = 1000.0;
    wall.half_z_mm = 6000.0;
    map.structures.push_back(wall);
    return map;
}

PlayerState const* findAgent(WorldState const& w) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == k_id) return &a;
    }
    return nullptr;
}

ActionLevels with(std::initializer_list<InputAction> actions) {
    ActionLevels levels{};
    for (InputAction a : actions) levels[static_cast<std::size_t>(a)] = true;
    return levels;
}

TEST(SkiLockSmokeTest, SkiOffARampLockOntoTheWallHoldAndJumpAway) {
    GameMap const map = rampIntoWall();

    // At rest near the ramp's high end, standing on its slope.
    PlayerState body;
    body.spawn.agent_id = k_id;
    body.spawn.suit_type = suit::SuitType::k_light;
    body.live.vitals.armor = suit::describe(body.spawn.suit_type).armor;
    body.live.vitals.energy = suit::describe(body.spawn.suit_type).energy;
    double const start_x = k_lip_x_mm + 0.8 * k_ramp_len_mm;
    double const start_z = k_lip_z_mm + 0.8 * k_ramp_drop_mm + 50.0;
    body.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(start_x)), exactLengthFromMm(0),
                               exactLengthFromMm(std::llround(start_z))};
    body.live.body.prev_position = body.live.body.position;

    WorldState world;
    world.agents = {body};
    world.rules.constraint = freeHeading();

    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    settings.attach_with_ski = false;
    MouseLookAngles const view{std::numbers::pi, 0.0};  // look along -x, down the ramp

    enum class Phase : std::uint8_t { k_ramp, k_hold, k_jumped };
    Phase phase = Phase::k_ramp;
    int tick = 0;
    int hold_ticks = 0;
    bool pressed = false;
    double lock_z_mm = 0.0;
    // z on the first hold tick the entry fall is arrested: vz >= 0, or the stored (whole-mm)
    // height no longer moves.
    std::optional<double> arrest_z_mm;
    double prev_z_mm = 0.0;
    double lowest_after_arrest_mm = 0.0;
    PlayerState before_jump;
    PlayerState after_jump;

    for (int t = 0; t < 1000 && phase != Phase::k_jumped; ++t) {
        PlayerState const* me = findAgent(world);
        ASSERT_NE(me, nullptr);
        std::optional<Vec3<double>> const face = skiLockFaceNear(*me, map, map.structures);
        SessionView sv;
        sv.local.has_body = true;
        sv.local.state = *me;
        std::optional<Vec3d> face_d;
        if (face) face_d = Vec3d{face->x, face->y, face->z};
        EgoContext const ego = app::egoContextFrom(sv, face_d);

        // Press once the arrow points at the wall (the ramp's lip edge can show first).
        if (phase == Phase::k_ramp && face.has_value() && face->y < -0.9 && !pressed) {
            pressed = true;
        }
        ActionLevels levels = pressed ? with({InputAction::k_ski, InputAction::k_attach})
                                      : with({InputAction::k_ski});
        bool jump_now = false;
        if (phase == Phase::k_hold && hold_ticks >= k_two_seconds) {
            levels = with({InputAction::k_ski, InputAction::k_attach, InputAction::k_jump});
            jump_now = true;
        }
        ++tick;
        PlayerInputState const in = mapper.map(
            levels, ego, settings,
            tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns), Vec3d{}, view);

        WorldInput input;
        input.agent_inputs.push_back(in);
        WorldState const prev_world = world;
        world = stepWorld(world, input, map);
        PlayerState const* next = findAgent(world);
        ASSERT_NE(next, nullptr) << "died at tick " << t;

        if (jump_now) {
            before_jump = *findAgent(prev_world);
            after_jump = *next;
            phase = Phase::k_jumped;
        } else if (phase == Phase::k_ramp && next->live.body.ski_locked) {
            phase = Phase::k_hold;
            // It locked on the wall, off the ramp's lip, with its skis on the wall's face.
            EXPECT_LT(next->live.body.position.x, exactLengthFromMm(std::llround(k_lip_x_mm)));
            EXPECT_LT(next->live.body.ski_normal.y, -0.99);
            lock_z_mm = static_cast<double>(next->live.body.position.z.numerical_value_in(mm));
        } else if (phase == Phase::k_hold) {
            ASSERT_TRUE(next->live.body.ski_locked)
                << "lost the lock after " << hold_ticks << " ticks";
            ASSERT_GT(next->live.vitals.energy, 0);
            double const vz =
                static_cast<double>(next->live.body.velocity.z.numerical_value_in(mm / s));
            double const z = static_cast<double>(next->live.body.position.z.numerical_value_in(mm));
            if (!arrest_z_mm && (vz >= 0.0 || (hold_ticks > 0 && z == prev_z_mm))) {
                arrest_z_mm = z;
                lowest_after_arrest_mm = z;
            }
            if (arrest_z_mm) lowest_after_arrest_mm = std::min(lowest_after_arrest_mm, z);
            prev_z_mm = z;
            ++hold_ticks;
        }
    }

    ASSERT_TRUE(pressed) << "never came within reach of the wall";
    ASSERT_EQ(phase, Phase::k_jumped) << "never locked, or never held for 2 s";
    // The lock arrests the fall it was entered with (off the lip) during the hold, far above the
    // floor: the entry drop stays within one ski field range.
    ASSERT_TRUE(arrest_z_mm.has_value()) << "the lock never arrested the entry fall";
    double const entry_drop_mm = lock_z_mm - *arrest_z_mm;
    EXPECT_LT(entry_drop_mm, Length{k_ski_range}.numerical_value_in(mm));
    // From the arrest on, the height drops no more than the layer ramp.
    double const hold_drop_mm = *arrest_z_mm - lowest_after_arrest_mm;
    EXPECT_LE(hold_drop_mm, Length{k_ski_layer_ramp}.numerical_value_in(mm));
    ::testing::Test::RecordProperty("lip_to_lock_mm", std::to_string(k_lip_z_mm - lock_z_mm));
    ::testing::Test::RecordProperty("entry_drop_mm", std::to_string(entry_drop_mm));
    ::testing::Test::RecordProperty("hold_drop_mm", std::to_string(hold_drop_mm));
    // The jump ends the lock and leaves along the wall's normal (-y, away from the wall).
    EXPECT_FALSE(after_jump.live.body.ski_locked);
    double const dvy =
        static_cast<double>((after_jump.live.body.velocity.y - before_jump.live.body.velocity.y)
                                .numerical_value_in(mm / s));
    EXPECT_LT(dvy, -k_min_jump_off_speed_mm_s);
}

}  // namespace
}  // namespace unbound
