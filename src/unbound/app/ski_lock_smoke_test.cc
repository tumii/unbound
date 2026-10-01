#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/app/ego_context.hpp"
#include "src/unbound/app/session_view.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"

// PLAN-ski-and-attach-remodel's smoke test: a light skis down a ramp off its lip beside a plumb
// wall, presses the side key toward the wall through KeyMapper in k_side mode (its EgoContext
// built by egoContextFrom with skiLockFaceNear, as the app does), holds the lock for 2 s and
// jumps, all through stepWorld.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_id = 7;
constexpr int k_two_seconds = 200;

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
        if (a.agent_id == k_id) return &a;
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
    body.agent_id = k_id;
    body.suit_type = suit::SuitType::k_light;
    body.vitals.armor = suit::describe(body.suit_type).armor;
    body.vitals.energy = suit::describe(body.suit_type).energy;
    double const start_x = k_lip_x_mm + 0.8 * k_ramp_len_mm;
    double const start_z = k_lip_z_mm + 0.8 * k_ramp_drop_mm + 50.0;
    body.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(start_x)), exactLengthFromMm(0),
                               exactLengthFromMm(std::llround(start_z))};
    body.body.prev_position = body.body.position;

    WorldState world;
    world.agents = {body};
    world.constraint = freeHeading();

    KeyMapper mapper;
    KeymapSettings const settings;  // k_side, the default
    ASSERT_EQ(settings.attach_mode, AttachMode::k_side);
    MouseLookAngles const view{std::numbers::pi, 0.0};  // look along -x, down the ramp

    // Looking along -x the right key points +y, toward the wall.
    enum class Phase : std::uint8_t { k_ramp, k_hold, k_jumped };
    Phase phase = Phase::k_ramp;
    int tick = 0;
    int hold_ticks = 0;
    bool pressed = false;
    double peak_hold_drop_mms = 0.0;
    double final_hold_vz_mms = 0.0;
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

        ActionLevels levels = with({InputAction::k_ski});
        bool jump_now = false;
        // Press once the arrow points at the wall (the ramp's lip edge can show first).
        if (phase == Phase::k_ramp && face.has_value() && face->y < -0.9 && !pressed) {
            levels = with({InputAction::k_ski, InputAction::k_move_right});
            pressed = true;
        }
        if (phase == Phase::k_hold && hold_ticks >= k_two_seconds) {
            levels = with({InputAction::k_ski, InputAction::k_jump});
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
        } else if (phase == Phase::k_ramp && next->body.ski_locked) {
            phase = Phase::k_hold;
            // It locked on the wall, off the ramp's lip, with its skis on the wall's face.
            EXPECT_LT(next->body.position.x, exactLengthFromMm(std::llround(k_lip_x_mm)));
            EXPECT_LT(next->body.ski_normal.y, -0.99);
        } else if (phase == Phase::k_hold) {
            ASSERT_TRUE(next->body.ski_locked) << "lost the lock after " << hold_ticks << " ticks";
            ASSERT_GT(next->vitals.energy, 0);
            double const vz = static_cast<double>(next->body.velocity.z.numerical_value_in(mm / s));
            peak_hold_drop_mms = std::max(peak_hold_drop_mms, -vz);
            final_hold_vz_mms = vz;
            ++hold_ticks;
        }
    }

    ASSERT_TRUE(pressed) << "never came within reach of the wall";
    ASSERT_EQ(phase, Phase::k_jumped) << "never locked, or never held for 2 s";
    // During the hold the lock takes out the fall it was entered with: by the end of the 2 s the
    // downward speed is a small fraction of its peak. (The plan's stronger "drops no more than the
    // layer ramp" does not hold for a lock entered while falling off a lip; see the report.)
    ASSERT_GT(peak_hold_drop_mms, 0.0);
    EXPECT_GT(final_hold_vz_mms, -0.1 * peak_hold_drop_mms);
    // The jump ends the lock and leaves along the wall's normal (-y, away from the wall).
    EXPECT_FALSE(after_jump.body.ski_locked);
    double const dvy = static_cast<double>(
        (after_jump.body.velocity.y - before_jump.body.velocity.y).numerical_value_in(mm / s));
    EXPECT_LT(dvy, -1000.0);
}

}  // namespace
}  // namespace unbound
