/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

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

// Smoke test: every suit rides along a wall on ski and forward with default keys, through KeyMapper
// (its EgoContext built by egoContextFrom with skiLockFaceNear, as the app does) and stepWorld,
// holds the side key toward the wall, then the one away from it, and jumps off.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_id = 7;
constexpr double k_face_y_mm = 2000.0;
constexpr int k_settle_ticks = 20;
constexpr int k_steer_ticks = 60;

// A tall wall along x on the +y side of the path.
GameMap wallAlongX() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_y_mm = k_face_y_mm + 1000.0;
    wall.center_z_mm = 12'000.0;
    wall.half_x_mm = 40'000.0;
    wall.half_y_mm = 1000.0;
    wall.half_z_mm = 12'000.0;
    map.structures.push_back(wall);
    return map;
}

ActionLevels with(std::initializer_list<InputAction> actions) {
    ActionLevels levels{};
    for (InputAction a : actions) levels[static_cast<std::size_t>(a)] = true;
    return levels;
}

struct Session {
    GameMap const& map;
    WorldState world;
    KeyMapper mapper;
    KeymapSettings settings{};
    int tick = 0;

    PlayerState const& me() const { return world.agents.front(); }
    PlayerState const& advance(ActionLevels const& levels) {
        std::optional<Vec3<double>> const face = skiLockFaceNear(me(), map, map.structures);
        SessionView view;
        view.local.has_body = true;
        view.local.state = me();
        std::optional<Vec3d> face_d;
        if (face) face_d = Vec3d{face->x, face->y, face->z};
        EgoContext const ego = app::egoContextFrom(view, face_d);
        ++tick;
        WorldInput input;
        input.agent_inputs.push_back(
            mapper.map(levels, ego, settings,
                       tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns), Vec3d{},
                       MouseLookAngles{0.0, 0.0}));  // look along +x: left is +y, into the wall
        world = stepWorld(world, input, map);
        return me();
    }
};

double zMm(PlayerState const& p) {
    return static_cast<double>(p.live.body.position.z.numerical_value_in(mm));
}

TEST(SkiLockSteerSmokeTest, RideAWallClimbDescendAndJumpOff) {
    GameMap const map = wallAlongX();
    for (suit::SuitType suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState body;
        body.spawn.agent_id = k_id;
        body.spawn.suit_type = suit;
        body.live.vitals.armor = suit::describe(suit).armor;
        body.live.vitals.energy = suit::describe(suit).energy;
        double const radius = suitCapsule(suit).radiusMm().numerical_value_in(mm);
        double const layer = Length{k_ski_layer}.numerical_value_in(mm);
        body.live.body.position = Vec3Point<ExactLength>{
            exactLengthFromMm(-30'000),
            exactLengthFromMm(std::llround(k_face_y_mm - radius - layer)), exactLengthFromMm(8000)};
        body.live.body.prev_position = body.live.body.position;
        body.live.body.velocity.x = 14'000 * mm / s;

        Session session{map};
        session.world.agents = {body};
        session.world.rules.constraint = freeHeading();

        ActionLevels const ride = with({InputAction::k_ski, InputAction::k_move_forward});
        for (int t = 0; t < k_settle_ticks; ++t) session.advance(ride);
        ASSERT_TRUE(session.me().live.body.ski_locked) << suit::name(suit);

        double const at_press = zMm(session.me());
        ActionLevels const toward =
            with({InputAction::k_ski, InputAction::k_move_forward, InputAction::k_move_left});
        for (int t = 0; t < k_steer_ticks; ++t) {
            ASSERT_TRUE(session.advance(toward).live.body.ski_locked) << suit::name(suit);
        }
        double const top = zMm(session.me());
        EXPECT_GT(top, at_press) << suit::name(suit);

        ActionLevels const away =
            with({InputAction::k_ski, InputAction::k_move_forward, InputAction::k_move_right});
        for (int t = 0; t < 2 * k_steer_ticks; ++t) {
            ASSERT_TRUE(session.advance(away).live.body.ski_locked) << suit::name(suit);
        }
        EXPECT_LT(zMm(session.me()), top) << suit::name(suit);

        session.advance(
            with({InputAction::k_ski, InputAction::k_move_forward, InputAction::k_jump}));
        EXPECT_FALSE(session.me().live.body.ski_locked) << suit::name(suit);
    }
}

}  // namespace
}  // namespace unbound
